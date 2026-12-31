#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/Spray.h"
#include "OffroadSpray.generated.h"

class AOffroadGarage;
class AOffroadJeepPawn;
class AOffroadTerrain;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

// Ce que la jeep laisse dans l'air : poussiere, neige, brouillard d'eau et fumees (des bouffees),
// boue, gouttes, gravillons, mottes et paquets de neige (des morceaux qui retombent).
// Chacun le calcule chez soi, d'apres la jeep qu'il voit : rien a envoyer a l'autre joueur.
UCLASS()
class AOffroadSpray : public AActor
{
	GENERATED_BODY()

public:
	enum class EPuff : uint8 { Dust, Powder, Mist, Exhaust, Steam, Count };
	enum class EBit : uint8 { Mud, Water, Stone, Earth, Snow, Count };

	AOffroadSpray();
	virtual void Tick(float DeltaSeconds) override;
	void Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep, AOffroadGarage* InGarage);

	// Pour les essais : ce qui est en l'air, et ce qui a ete lance depuis le debut.
	int32 PuffsOf(EPuff Kind) const;
	int32 Thrown(EPuff Kind) const { return PuffsMade[static_cast<int32>(Kind)]; }
	int32 Thrown(EBit Kind) const { return BitsMade[static_cast<int32>(Kind)]; }
	FLinearColor LastColor(EPuff Kind) const { return Last[static_cast<int32>(Kind)]; }

private:
	struct FPuff
	{
		FVector At = FVector::ZeroVector, Velocity = FVector::ZeroVector;
		FLinearColor Color = FLinearColor::White;
		double Age = 0.0, Life = 1.0, From = 30.0, To = 150.0, Opacity = 0.2;   // tailles en cm
		double Rise = 0.0, Drag = 1.6, Turn = 0.0, TurnRate = 0.0, FloorZ = -1.0e9;
		float Relief = 0.6f;      // 0 : voile uni, 1 : volutes marquees
		uint8 Sheet = 0;
		EPuff Kind = EPuff::Dust;
	};
	struct FBit { FVector At = FVector::ZeroVector, Velocity = FVector::ZeroVector; FQuat Turn = FQuat::Identity; double Life = 0.0, Size = 0.0; bool bDown = false; };

	void FromWheels(double Dt);
	void FromEngine(double Dt);
	void FromFalls(double Dt);
	double FallRest[3] = {};
	int32 NearFalls[3] = { -1, -1, -1 };
	double FallTimer = 0.0;
	TWeakObjectPtr<class AOffroadWaters> Waters;
	void MovePuffs(double Dt);
	void MoveBits(double Dt);
	void Draw();
	FPuff& Add(EPuff Kind);
	void Throw(EBit Kind, const FVector& At, const FVector& Velocity, double Spread);
	// Combien en lancer cette fois, pour en faire autant par seconde quelle que soit la cadence.
	int32 Owed(double& Rest, double PerSecond, double Dt) const;
	UInstancedStaticMeshComponent* MakeInstances(class UStaticMesh* Shape, int32 Count);

	static constexpr int32 MaxPuffs = 320, MaxBits = 160, Numbers = 9;
	static constexpr int32 PuffKinds = static_cast<int32>(EPuff::Count), BitKinds = static_cast<int32>(EBit::Count);

	UPROPERTY()
	TObjectPtr<AOffroadTerrain> Terrain;
	UPROPERTY()
	TObjectPtr<AOffroadJeepPawn> Jeep;
	UPROPERTY()
	TObjectPtr<AOffroadGarage> Garage;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> PuffMesh;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> PuffLook;
	UPROPERTY()
	TObjectPtr<class UTexture2D> Sheet;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> BitMesh[BitKinds];

	FVector Sunward = FVector::UpVector;
	double Backlight = 0.6;
	TArray<FPuff> Puffs;
	FBit Bits[BitKinds][MaxBits];
	int32 NextBit[BitKinds] = {}, BitsMade[BitKinds] = {}, PuffsMade[PuffKinds] = {};
	FLinearColor Last[PuffKinds];
	bool bBitsShown[BitKinds] = {};
	bool bPuffsShown = false;
	double PuffRest[4] = {}, BitRest[4][BitKinds] = {}, PipeRest = 0.0, SteamRest = 0.0, Beat = 0.0;
	FVector LastLow[4], LastPipe = FVector::ZeroVector;
	bool bHasLast = false;
	int32 Turn = 0;
	FRandomStream Dice{ 7 };
	TArray<FTransform> Places;
	TArray<float> Data;
};
