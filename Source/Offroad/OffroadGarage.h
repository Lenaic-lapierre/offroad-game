#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/EngineBuild.h"
#include "OffroadGarage.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

// Le garage : l'atelier, le palan et l'etabli ou poser un moteur.
UCLASS()
class AOffroadGarage : public AActor
{
	GENERATED_BODY()

public:
	AOffroadGarage();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	bool Contains(const FVector& Location) const;
	FVector StandLocation() const { return GetActorLocation() + FVector(150, 330, 95); }

	// La chaine transporte le moteur entre la jeep et l'etabli. FromTrunk : c'est un bloc pris dans le coffre.
	void StartHoist(const FVector& JeepEngine, bool bToStand, bool bInFromTrunk = false);
	// Ou est l'origine du dessin d'un moteur pose sur l'etabli.
	FVector StandEngineAt() const { return StandLocation() + FVector(0, 0, 13); }
	// Sort l'ancien moteur, puis pose le nouveau. A appeler apres l'echange : l'etabli contient deja l'ancien.
	void StartExchange(const FVector& JeepEngine, double NewLengthCm);
	bool IsHoistBusy() const { return HoistTime >= 0.0; }
	bool IsMovingJeepEngine() const { return IsHoistBusy() && !bFromTrunk; }
	void SetLiftHeight(double Cm) { LiftCm = Cm; }

	// Le dernier voyage de la chaine. Les autres jeux le rejouent.
	struct FHoist
	{
		uint8 Count = 0;
		double Time = -1.0;
		uint8 Leg = 0;
		bool bToStand = true, bFromTrunk = false, bExchange = false;
		double NewLengthCm = 70.0;
		FVector From = FVector::ZeroVector;
	};
	FHoist GetHoist() const;
	void FollowHoist(const FHoist& Seen);

	// Moteur pose sur l'etabli. Vide au depart.
	offroad::EngineBuild Stand;

private:
	static constexpr double HoistSeconds = 7.0;
	void DrawChain(const FVector& HookWorld);

	UPROPERTY()
	TObjectPtr<USceneComponent> StandEngine;
	UPROPERTY()
	TObjectPtr<USceneComponent> NewEngine;   // pendant un echange
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> StandParts;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> NewParts;
	uint32 StandLook = 0;
	double StandLength = 70.0;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Trolley;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Chain;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> LiftArms;

	double HoistTime = -1.0;
	uint8 HoistCount = 0;
	bool bExchange = false;
	bool bHoistToStand = true;
	bool bFromTrunk = false;
	int32 ExchangeLeg = 0;        // 0 : pas d'echange, 1 : l'ancien sort, 2 : le nouveau entre
	double NewLength = 70.0;
	FVector HoistFrom = FVector::ZeroVector;
	double LiftCm = 0.0;
};
