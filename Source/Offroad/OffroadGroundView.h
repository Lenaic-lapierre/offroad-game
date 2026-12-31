#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/GroundField.h"
#include "OffroadTerrain.h"
#include "OffroadGroundView.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// Dessine le sol autour de la camera, par blocs de 64 m. Plus loin, AOffroadHorizon prend le relais.
// Trois niveaux :
//  - grille de 5 cm avec crampons, autour de la jeep et sur les traces fraiches ;
//  - grille de 10 cm sur les pistes abimees proches, 20 cm plus loin ;
//  - grille de 20 cm pour les vieilles traces ;
//  - grille de 1 m la ou personne n'est passe.
UCLASS()
class AOffroadGroundView : public AActor
{
	GENERATED_BODY()

public:
	AOffroadGroundView();
	void Build(AOffroadTerrain* Terrain, const FVector& Focus);
	void Refresh(AOffroadTerrain* Terrain, const FVector& Focus);

	// Vrai si ce bloc de 64 m est entierement dessine ici : le lointain peut s'effacer.
	bool Covers(const FIntPoint& Block) const { const FBlock* B = Blocks.Find(Block); return B && B->Built == 16 && B->LeaveFrame == 0; }
	bool IsComplete() const { return bComplete; }
	int32 DetailedTiles() const { return Shown.Num(); }
	int32 BlockCount() const { return Blocks.Num(); }

	static constexpr double BlockM = 64.0, NearM = 105.0;

private:
	struct FArrays
	{
		TArray<FVector> Vertices, Normals;
		TArray<FVector2D> UV0, Tread, State, Ways;
		TArray<FColor> Colors;
		TArray<int32> Triangles;
		void Reset();
	};
	struct FDetail
	{
		UProceduralMeshComponent* Mesh = nullptr;
		uint32 Version = 0;
		int32 Frame = 0;
	};
	struct FBlock
	{
		int32 Built = 0;        // morceaux de 16 m deja faits, sur 16
		int32 LeaveFrame = 0;   // en train de laisser la place au lointain
	};

	// Ajoute une tuile de 4 m. Step : 1, 2, 4 ou 20 noeuds de 5 cm entre deux sommets. bMarked : quelqu'un y a laisse des traces.
	void AddTile(const AOffroadTerrain* Terrain, const FGroundCell& Cell, int32 TX, int32 TY, int32 Step, bool bMarked, const FVector& Origin, FArrays& Out);
	void BuildChunk(const AOffroadTerrain* Terrain, const FIntPoint& Chunk);
	// Continue un bloc. Faux si son sol n'est pas encore calcule.
	bool Advance(AOffroadTerrain* Terrain, const FIntPoint& At, FBlock& Block, bool bNow);
	void Remove(const FIntPoint& At);
	void Reveal(const FIntPoint& At);
	bool Has(const FIntPoint& Tile) const;
	UProceduralMeshComponent* TakeMesh(const FVector& Origin);
	void GiveBack(UProceduralMeshComponent* Mesh);

	static constexpr int32 ChunkTiles = 4, BlockChunks = 4;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;   // garde tout en vie
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Material;

	TMap<FIntPoint, FBlock> Blocks;
	TMap<FIntPoint, UProceduralMeshComponent*> Chunks;
	TMap<FIntPoint, FDetail> Shown;
	TMap<FIntPoint, uint32> OldVersions;
	TArray<UProceduralMeshComponent*> Free;
	TSet<FIntPoint> DirtyChunks;
	TMap<FIntPoint, bool> RoughChunks;    // morceaux de piste abimee. Vrai : dessine en fin, car proche
	FVector Eye = FVector::ZeroVector;
	FArrays Work;
	std::vector<offroad::GroundNode> Nodes;
	bool bComplete = false;
	int32 Frame = 0;
};
