#include "OffroadPlayerController.h"

#include "Engine/World.h"
#include "OffroadLink.h"

void AOffroadPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController() && GetNetMode() == NM_Client) { SetInputMode(FInputModeGameOnly()); }
}

void AOffroadPlayerController::SendData(const TArray<uint8>& Data)
{
	if (GetNetMode() == NM_Client) { ServerData(Data); } else { ClientData(Data); }
}

void AOffroadPlayerController::SendJeep(const TArray<uint8>& Move, uint32 Received)
{
	if (GetNetMode() == NM_Client) { ServerJeep(Move, Received); } else { ClientJeep(Move, Received); }
}

void AOffroadPlayerController::ServerData_Implementation(const TArray<uint8>& Data)
{
	if (AOffroadLink* Link = AOffroadLink::Get(GetWorld())) { Link->ReceiveData(this, Data); }
}

void AOffroadPlayerController::ClientData_Implementation(const TArray<uint8>& Data)
{
	if (AOffroadLink* Link = AOffroadLink::Get(GetWorld())) { Link->ReceiveData(this, Data); }
}

void AOffroadPlayerController::ServerJeep_Implementation(const TArray<uint8>& Move, uint32 Received)
{
	if (AOffroadLink* Link = AOffroadLink::Get(GetWorld())) { Link->ReceiveJeep(this, Move, Received); }
}

void AOffroadPlayerController::ClientJeep_Implementation(const TArray<uint8>& Move, uint32 Received)
{
	if (AOffroadLink* Link = AOffroadLink::Get(GetWorld())) { Link->ReceiveJeep(this, Move, Received); }
}
