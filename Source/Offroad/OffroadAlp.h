#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadAlp.generated.h"

// Les alpages : un chalet et un drapeau au bord de la piste. On enregistre la partie au drapeau, touche E.
// Il y en a un aussi au garage de depart.
UCLASS(NotBlueprintable)
class AOffroadAlp : public AActor
{
	GENERATED_BODY()

public:
	struct FAlp
	{
		FString Name;
		FVector2D At = FVector2D::ZeroVector;   // metres
		double LowM = 0.0, HighM = 0.0;         // le sol sous le chalet
		double Yaw = 0.0;                       // la facade regarde la piste
		FVector2D Piste = FVector2D::ZeroVector;
		double Trees = 0.0;
		FVector Flag = FVector::ZeroVector;     // cm : la boite accrochee au mat, a hauteur de main
	};

	AOffroadAlp();
	static AOffroadAlp* Get(const UWorld* World);
	// Les alpages, sans le garage.
	static const TArray<FAlp>& Spots();
	void Build();

	// Le premier est le garage.
	const TArray<FAlp>& List() const { return Alps; }
	int32 Nearest(const FVector2D& AtM, double& FarM) const;
	// L'alpage autour de cet endroit, ou -1.
	int32 Visited(const FVector& Where, int32 Before) const;
	static constexpr double ReachM = 45.0;
	// Le drapeau qu'on regarde d'assez pres pour le toucher, ou -1.
	// Rien ne pousse et rien n'a roule ici : la place d'un chalet. Peut s'appeler d'une tache de fond.
	static bool IsYard(double X, double Y);
	int32 FlagSeen(const FVector& Eye, const FVector& Way) const;
	// Les lampes au-dessus des portes.
	void LightDoors(bool bOn) const;

private:
	void BuildChalet(FAlp& Alp);
	void BuildFlag(FAlp& Alp, USceneComponent* Here, const FVector& Foot);

	TArray<FAlp> Alps;
	UPROPERTY()
	TArray<TObjectPtr<class UPointLightComponent>> DoorLamps;
};
