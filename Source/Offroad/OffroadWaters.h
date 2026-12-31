#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/World.h"
#include "OffroadWaters.generated.h"

class AOffroadJeepPawn;
class AOffroadTerrain;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// L'eau : la mer et les lacs toujours la, les rivieres par troncons de 200 m autour de la camera.
UCLASS()
class AOffroadWaters : public AActor
{
	GENERATED_BODY()

public:
	AOffroadWaters();
	void Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep);
	virtual void Tick(float DeltaSeconds) override;
	int32 PieceCount() const { return Pieces.Num(); }
	// Plus aucun troncon n'attend son dessin.
	bool IsComplete() const { return Asked == 0; }
	// Les petites chutes de la carte, pour leur vapeur et leur bruit. At : le pied, en metres.
	struct FFall { FVector At; FVector2D Flow; double HighM, HalfM; };
	TConstArrayView<FFall> GetFalls() const { return Falls; }

private:
	struct FShape
	{
		TArray<FVector> Vertices, Normals;
		TArray<FVector2D> UV0, Flow;
		TArray<FColor> Colors;
		TArray<int32> Triangles;
	};
	struct FPiece { UProceduralMeshComponent* Mesh = nullptr; bool bReady = false, bWaiting = false; int32 Fine = -1; };
	struct FStretch { FVector2D Middle; int32 Way, From, To; bool bBisse = false; };
	static TSharedPtr<FShape> MakeRiver(const offroad::Trail& Way, int32 River, int32 From, int32 To, const FVector2D& Middle, bool bFine);
	static TSharedPtr<FShape> MakeBisse(const offroad::Trail& Way, int32 River, int32 From, int32 To, const FVector2D& Middle, bool bFine);
	UProceduralMeshComponent* AddMesh(USceneComponent* Parent);
	void BuildStill();

	static constexpr double NearM = 900.0, BisseNearM = 170.0, FineM = 210.0;
	TArray<FFall> Falls;
	int32 Asked = 0;
	std::vector<offroad::Trail> Ways;      // celles de la carte, plus le torrent de la vallee de depart
	int32 FirstBisse = 0;
	TArray<FStretch> Stretches;
	TMap<int32, FPiece> Pieces;
	TArray<UProceduralMeshComponent*> Free;

	UPROPERTY()
	TObjectPtr<AOffroadTerrain> Terrain;
	UPROPERTY()
	TObjectPtr<AOffroadJeepPawn> Jeep;
	UPROPERTY()
	TObjectPtr<USceneComponent> Rivers;    // monte avec la crue
	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RiverLook;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StillLook;
};
