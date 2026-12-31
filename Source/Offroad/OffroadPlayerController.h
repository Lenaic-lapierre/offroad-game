#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "OffroadPlayerController.generated.h"

// Le fil entre deux jeux. Chaque invite a le sien, present chez lui et chez l'hote.
// Il ne fait que transporter : AOffroadLink fabrique et lit les messages.
UCLASS()
class AOffroadPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;

	// Rien ne se perd, tout arrive dans l'ordre.
	void SendData(const TArray<uint8>& Data);
	// Peut se perdre : le suivant est deja en route.
	void SendJeep(const TArray<uint8>& Move, uint32 Received);

private:
	UFUNCTION(Server, Reliable)
	void ServerData(const TArray<uint8>& Data);
	UFUNCTION(Client, Reliable)
	void ClientData(const TArray<uint8>& Data);
	UFUNCTION(Server, Unreliable)
	void ServerJeep(const TArray<uint8>& Move, uint32 Received);
	UFUNCTION(Client, Unreliable)
	void ClientJeep(const TArray<uint8>& Move, uint32 Received);
};
