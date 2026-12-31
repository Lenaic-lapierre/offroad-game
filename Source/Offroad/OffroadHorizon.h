#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadHorizon.generated.h"

class AOffroadTerrain;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// Le relief vu de loin, jusqu'a la mer. Des carres de 64 m pres de la camera, jusqu'a 8 km au fond :
// chacun a le meme nombre de points, donc le cout ne depend pas de la taille de la carte.
// Tout ce qu'on voit est la vraie carte : on peut y aller.
UCLASS()
class AOffroadHorizon : public AActor
{
	GENERATED_BODY()

public:
	AOffroadHorizon();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Le banc du point de vue, et vers ou il regarde : plein sud, la vallee de Zinal.
	static FVector2D BenchM() { return FVector2D(302.0, 2.0); }
	static constexpr double BenchYaw = 10.0;

	void SetWeather(double Rain, double Water);
	// Construit tout de suite ce qu'il faut pour cet endroit, en metres.
	void Settle(const FVector& EyeM);
	int32 ShownCount() const { return LastShown; }
	int32 WaitingCount() const { return Waiting + Finished.Num(); }

private:
	static constexpr int32 Quads = 32, Top = 7;         // niveau 0 : 64 m, niveau 7 : 8192 m
	static constexpr double LeafM = 64.0, Sharp = 1.7;  // un carre se divise a moins de 1,7 fois sa taille
	struct FKey
	{
		int32 Level = 0, X = 0, Y = 0;
		bool operator==(const FKey& O) const { return Level == O.Level && X == O.X && Y == O.Y; }
		friend uint32 GetTypeHash(const FKey& K) { return HashCombineFast(HashCombineFast(::GetTypeHash(K.X), ::GetTypeHash(K.Y)), K.Level); }
		double SizeM() const { return LeafM * (1 << Level); }
	};
	struct FShape
	{
		TArray<FVector> Vertices, Normals;
		double Low = 0.0, High = 0.0;
	};
	struct FNode
	{
		UProceduralMeshComponent* Mesh = nullptr;
		double Low = 0.0, High = 0.0;
		int32 Used = 0, Seen = 0;
		bool bReady = false, bVisible = false;
	};
	using FShapeRef = TSharedPtr<FShape, ESPMode::ThreadSafe>;
	static FShapeRef MakeShape(const FKey& Key);
	void Accept(const FKey& Key, const FShapeRef& Shape);
	void Select(const FKey& Key, const FVector& Eye, const AOffroadTerrain* Ground, TArray<FKey>& Missing);
	void Update(const FVector& Eye, TArray<FKey>& Missing);
	void BuildLookout();

	TMap<FKey, FNode> Nodes;
	TArray<TPair<FKey, FShapeRef>> Finished;
	TArray<FKey> Roots;
	TArray<UProceduralMeshComponent*> Free;
	int32 Frame = 0, Waiting = 0, LastShown = 0, Counting = 0;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY()
	TArray<TObjectPtr<UTexture>> Pictures;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Look;
};
