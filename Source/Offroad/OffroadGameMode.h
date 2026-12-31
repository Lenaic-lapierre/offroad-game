#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "OffroadGameMode.generated.h"

// Chez l'hote, ou seul : lance la partie et place les joueurs. AOffroadGameState construit la vallee.
UCLASS()
class AOffroadGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AOffroadGameMode();
	virtual void StartPlay() override;
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;

private:
	FTransform ArrivalPlace() const;
};
