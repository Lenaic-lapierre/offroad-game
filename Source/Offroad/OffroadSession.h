#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OffroadSession.generated.h"

class UNetDriver;

// Jouer a deux : ouvrir sa partie, rejoindre celle d'un ami, la quitter.
// Survit au changement de monde : les messages et l'adresse ne se perdent pas en route.
UCLASS()
class UOffroadSession : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	enum class EState : uint8 { Alone, Open, Joining, Visiting };

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	static UOffroadSession* Get(const UWorld* World);

	EState GetState() const;
	// Ma partie continue, et devient ouverte aux autres.
	void Open();
	void Join(const FString& Address);
	// Fermer ma partie, quitter celle d'un ami, ou renoncer a le rejoindre.
	void Leave();

	// Une phrase pour le panneau.
	FString Describe() const;
	// Ce qu'un ami doit taper, sur le meme reseau. Vide si ce PC n'est relie a rien.
	TArray<FString> LocalAddresses() const;
	// Le reseau prive de Tailscale : 100.64.0.0 a 100.127.255.255.
	static bool IsTailscale(uint32 Ip) { return (Ip >> 22) == (100u << 2 | 1u); }
	static TArray<uint32> ReadAddresses();
	const FString& GetLastAddress() const { return LastAddress; }
	void Tell(const FString& Text) { News.Add(Text); }
	// Le monde va changer : les messages attendent le suivant.
	void HoldNews() { Leaving = GetWorld(); }
	// Les messages a montrer. Si on change de monde, ils attendent le suivant.
	TArray<FString> TakeNews();
	static bool IsAddress(const FString& Text);

	static constexpr double JoinPatienceS = 20.0;

private:
	bool Watch(float DeltaSeconds);
	void OnFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Kind, const FString& Error);
	int32 PortOf() const;

	FTSTicker::FDelegateHandle Ticker;
	FDelegateHandle Failure;
	FString LastAddress;
	TArray<FString> News;
	double JoinStarted = 0.0;
	TWeakObjectPtr<UWorld> Leaving;
	bool bStayHere = false;     // l'essai de connexion a echoue : garder ma partie
	bool bWelcomed = false;
	// -OffroadOuvrir, -OffroadRejoindre=adresse : sans passer par le panneau.
	void FollowCommandLine();
	bool bToldToOpen = false;
	FString ToldToJoin;
	double RetryAt = 0.0;
	int32 Tries = 0;
};
