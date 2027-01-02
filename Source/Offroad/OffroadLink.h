#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/Link.h"
#include "OffroadSim/Sound.h"
#include "OffroadShare.h"
#include "OffroadLink.generated.h"

class AOffroadJeepPawn;
class AOffroadPlayerController;
class AOffroadTerrain;

// Garde la meme jeep et le meme sol dans tous les jeux relies.
//
// Une seule machine a "la main" : celle qui conduit. Elle calcule la jeep et le sol, sans attendre le reseau.
// Elle envoie ou est la jeep, 30 fois par seconde, et la liste des gestes faits au sol (passages de roue,
// boue qui coule). Les autres montrent la jeep et rejouent la liste. La main passe d'un joueur a l'autre.
// L'hote sert de relais et decide du temps qu'il fait. Seul, cette classe ne fait rien.
UCLASS()
class AOffroadLink : public AActor
{
	GENERATED_BODY()

public:
	AOffroadLink();
	static AOffroadLink* Get(const UWorld* World);
	void Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep);
	virtual void Tick(float DeltaSeconds) override;

	bool HasHand() const { return bHand; }
	// Quelqu'un est relie, et il a recu le sol.
	bool IsLinked() const;
	void AskRain(bool bWant);
	void AskClock(double Hour, double Pace);
	// Deplace la jeep, ici ou chez celui qui la calcule.
	void PlaceJeep(double X, double Y);

	// --- Ce qui est commun (OffroadShare.cpp)
	bool CanPerform(const FDeed& Deed) const;
	void AskDeed(const FDeed& Deed);
	// Un bruit a cet endroit, chez tous.
	void ShareNoise(offroad::Hit Kind, const FVector& Where, double Volume);
	// Un joueur s'en va : ce qu'il portait reste.
	void LeaveBehind(uint8 Number, const offroad::PlayerInventory& Bag, const FVector& Where);
	// Objets au sol, etabli, chaine. Rend une empreinte : la meme chez tous.
	uint64 WriteThings(offroad::Bytes& Out) const;
	// Les objets et l'atelier d'une partie enregistree. Rien ne change si les octets sont illisibles.
	bool RestoreThings(const offroad::Bytes& In) { return ReadThings(In); }

	void ReceiveData(AOffroadPlayerController* From, const TArray<uint8>& Data);
	void ReceiveJeep(AOffroadPlayerController* From, const TArray<uint8>& Move, uint32 Received);

	// Mesures, pour les essais.
	double DelayS() const { return Track.DelayS(); }
	uint64 SentBytes() const;
	int32 Resent = 0;
	double WorstReplayMs = 0.0;
	int32 HeardNoises = 0;
	// Si un tableau est donne, chaque image y ajoute la position calculee ou montree.
	TArray<FString>* Trace = nullptr;

private:
	enum class EMessage : uint8 { Hello, Journal, Asked, All, State, Weather, WantHand, Hand, Resend, Rain, Noise, Place, Things, Deed, Done, Bag, NoiseAt, Clock, Paint };
	struct FPeer
	{
		TWeakObjectPtr<AOffroadPlayerController> Wire;
		offroad::Pipe Pipe;
		bool bReady = false;
		int32 Number = 0;
	};
	struct FNoise { uint8 Hand = 0; double StampS = 0.0, ArrivedS = 0.0; offroad::Hit Kind = offroad::Hit::Count; double Volume = 0.0; };
	struct FBatch { uint8 Hand = 0; double StampS = 0.0, ArrivedS = 0.0; offroad::Bytes Moves; };

	bool IsGuest() const { return GetNetMode() == NM_Client; }
	double Now() const;
	// L'heure a laquelle correspond la position lue maintenant.
	double PoseTime() const;
	FPeer* Find(const AOffroadPlayerController* Wire);
	void UpdatePeers();
	void Handle(FPeer& From, EMessage Kind, const offroad::Bytes& Message);
	void SendTo(FPeer& To, EMessage Kind, const offroad::Bytes& Message) { To.Pipe.Send(static_cast<uint8>(Kind), Message); }
	void SendToAll(EMessage Kind, const offroad::Bytes& Message, const FPeer* Except = nullptr);
	void SendGround(FPeer& To);
	void SendJournal();
	void SendState();
	void SendEverything();
	void Transmit();
	// Rejoue ce qui est arrive. bAll : sans attendre l'instant montre.
	void Replay(bool bAll);
	void GiveHand(FPeer& To);
	void HoldHand(const offroad::JeepMove& Move);
	// Chez l'hote : la main suit le volant. Sans conducteur, elle revient a l'hote.
	void FollowDriver(float DeltaSeconds);
	void SendNoises();
	bool ReadThings(const offroad::Bytes& In);
	// Sans Only : a tous, et seulement si quelque chose a change.
	void SendThings(FPeer* Only = nullptr);
	void SendBag();
	// La couleur des pieces de la jeep. Sans Only : a tous, et seulement si elle a change.
	void SendPaint(FPeer* Only = nullptr);
	void ShareChanges();
	void HandleDeed(const FDeed& Deed);
	void Reply(const FDone& Done);
	bool HandleShared(FPeer& From, EMessage Kind, const offroad::Bytes& Message);
	void SettleAccounts();
	void PlayNoises();
	// Un geste recu doit attendre que la jeep montree en soit la.
	bool IsDue(uint8 Hand, double StampS, double ArrivedS) const;

	UPROPERTY()
	TObjectPtr<AOffroadTerrain> Terrain;
	UPROPERTY()
	TObjectPtr<AOffroadJeepPawn> Jeep;

	TArray<TUniquePtr<FPeer>> Peers;     // chez l'hote : les invites. Chez un invite : l'hote seul
	TWeakObjectPtr<AOffroadPlayerController> Holder;   // chez l'hote : l'invite qui a la main
	double AskTimer = 0.0;
	bool bHand = true;
	uint8 HandCount = 0;                 // augmente a chaque passage de main
	uint8 TrackHand = 0;
	offroad::MoveTrack Track;
	offroad::JeepMove LastShown;
	TArray<FBatch> Pending;
	TArray<FNoise> Noises;
	struct FOrphan { offroad::Item Object; FVector Where; };
	TArray<FOrphan> Orphans;
	struct FGone { uint8 Number = 0; FVector Where; };
	TArray<FGone> Gone;                  // partis avant la reponse a leur demande
	TArray<FDeed> Forwarded;             // chez l'hote : confiees a celui qui a la main
	TArray<FDeed> Parked;                // personne ne peut les faire pour l'instant
	uint64 SeenThings = 0, SeenBag = 0;
	bool bEcho = false;
	uint64 SeenLayout = 0;
	TArray<uint8> SeenPaint;
	double SendTimer = 0.0, StateTimer = 0.0, WeatherTimer = 0.0, CompareTimer = 0.0;
	bool bAwaitsGround = false;
	uint64 SentBefore = 0;               // aux joueurs deja partis
};
