#include "OffroadGameMode.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "OffroadAutoTest.h"
#include "OffroadCharacter.h"
#include "OffroadGameState.h"
#include "OffroadGarage.h"
#include "OffroadHUD.h"
#include "OffroadJeepPawn.h"
#include "OffroadPlayerController.h"
#include "OffroadSave.h"
#include "OffroadSoundscape.h"
#include "OffroadTerrain.h"

AOffroadGameMode::AOffroadGameMode()
{
	DefaultPawnClass = AOffroadCharacter::StaticClass();
	HUDClass = AOffroadHUD::StaticClass();
	GameStateClass = AOffroadGameState::StaticClass();
	PlayerControllerClass = AOffroadPlayerController::StaticClass();
}

void AOffroadGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	if (GameSession) { GameSession->MaxPlayers = 4; }
}

FTransform AOffroadGameMode::ArrivalPlace() const
{
	const UWorld* World = GetWorld();
	const APlayerController* Host = World->GetFirstPlayerController();
	const FVector Friend = Host && Host->GetPawn() ? Host->GetPawn()->GetActorLocation() * 0.01 : FVector::ZeroVector;
	const AOffroadGameState* Valley = GetGameState<AOffroadGameState>();
	const auto Free = [&](const FVector& Where)
	{
		return !World->OverlapBlockingTestByChannel(Where + FVector(0, 0, 12), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.0f, 90.0f))
			&& (!Valley || !Valley->Terrain || Valley->Terrain->WaterDepthM(Where.X * 0.01, Where.Y * 0.01) < 0.3);
	};
	// Devant le garage, ou a cote de l'hote s'il est deja parti.
	const bool bHome = Friend.Size2D() < 25.0;
	const FVector2D Middle = bHome ? FVector2D(9.0, 0.0) : FVector2D(Friend);
	for (double Far = bHome ? 0.0 : 3.0; Far < 9.0; Far += 1.5)
	{
		for (double Angle = 0.0; Angle < 360.0; Angle += 45.0)
		{
			const FVector2D P = Middle + FVector2D(1, 0).GetRotated(Angle) * Far;
			const FVector Where = AOffroadTerrain::OnGround(P.X, P.Y, 100.0);
			if (!Free(Where)) { continue; }
			const FVector2D To = FVector2D(Friend) - P;
			return FTransform(FRotator(0, FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)), 0), Where);
		}
	}
	return FTransform(FRotator(0, 200, 0), AOffroadTerrain::OnGround(9.0, 1.2, 100.0));
}

void AOffroadGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!HasActorBegunPlay() || !NewPlayer || NewPlayer->IsLocalPlayerController()) { Super::RestartPlayer(NewPlayer); return; }
	RestartPlayerAtTransform(NewPlayer, ArrivalPlace());
}

void AOffroadGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);
	AOffroadCharacter* Who = NewPlayer ? Cast<AOffroadCharacter>(NewPlayer->GetPawn()) : nullptr;
	if (!Who || Who->GetNumber() > 0) { return; }
	uint8 Number = 1;
	const auto Taken = [&] { for (TActorIterator<AOffroadCharacter> It(GetWorld()); It; ++It) { if (It->GetNumber() == Number) { return true; } } return false; };
	while (Taken()) { ++Number; }
	Who->SetNumber(Number);
}

void AOffroadGameMode::StartPlay()
{
	UWorld* World = GetWorld();
	AOffroadGameState* Valley = GetGameState<AOffroadGameState>();
	Valley->BuildValley();
	AOffroadJeepPawn* Jeep = Valley->Jeep;
	AOffroadGarage* Garage = Valley->Garage;
	AOffroadTerrain* Terrain = Valley->Terrain;
	AOffroadSoundscape* Sound = Valley->Sound;

	Super::StartPlay();

	const FTransform Start(FRotator(0, 200, 0), AOffroadTerrain::OnGround(9.0, 3.2, 100.0));
	APlayerController* Player = World->GetFirstPlayerController();
	if (!Player) { Valley->PlaceItems(); return; }
	if (!Player->GetPawn()) { RestartPlayerAtTransform(Player, Start); }
	if (AOffroadCharacter* Character = Cast<AOffroadCharacter>(Player->GetPawn()))
	{
		Character->SetActorTransform(Start, false, nullptr, ETeleportType::ResetPhysics);
		Player->SetControlRotation(FRotator(-8, 200, 0));
		Character->Jeep = Jeep;
		Character->Garage = Garage;
		Character->Terrain = Terrain;
		Sound->SetPlayer(Character);
		Character->Inventory.Backpack = offroad::Grid(6, 7);
		// La partie du dernier alpage, ou une nouvelle.
		const bool bResumed = AOffroadSave::IsWanted() && World->SpawnActor<AOffroadSave>()->Begin(Valley, Character);
		Valley->PlaceItems(!bResumed);

		FString TestPart;
		if (FParse::Value(FCommandLine::Get(), TEXT("OffroadTest="), TestPart) || FParse::Param(FCommandLine::Get(), TEXT("OffroadTest")))
		{
			AOffroadAutoTest* Test = World->SpawnActor<AOffroadAutoTest>();
			Test->Begin(Character, Jeep, Garage, TestPart);
		}
	}
	Player->SetInputMode(FInputModeGameOnly());
}
