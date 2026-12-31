#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadScree.generated.h"

class UInstancedStaticMeshComponent;

struct FOffroadStone
{
	FVector At;          // centre, en metres
	FVector Size;        // largeur, longueur et hauteur, en metres
	FRotator Turn;
	FLinearColor Color;  // celle de la photo a cet endroit
};

namespace OffroadStones
{
	// Les blocs d'un carre de 32 m, de 0,5 a 1,6 m : toujours les memes, chez tous les joueurs. Ils arretent la jeep.
	void Blocks(const FIntPoint& Cell, TArray<FOffroadStone>& Out);
	// Les cailloux du meme carre, pour les yeux seulement : les roues sentent deja les bosses du pierrier.
	void Small(const FIntPoint& Cell, TArray<FOffroadStone>& Out);
	// Les blocs mouilles des torrents, dans le lit et sur les rives : plus nombreux et plus gros dans les pentes, aucun aux gues.
	void Torrent(const FIntPoint& Cell, TArray<FOffroadStone>& Out);
	// Les petites pierres serrees au bord de l'eau, pour les yeux seulement.
	void Shore(const FIntPoint& Cell, TArray<FOffroadStone>& Out);
	// Le bois mort en travers des torrents, la ou une foret est proche. Size.X est la longueur du tronc.
	constexpr double LogM = 7.0, LogRadiusM = 0.23;
	void Logs(const FIntPoint& Cell, TArray<FOffroadStone>& Out);
}

// Les pierriers autour de la camera, la ou les photos aeriennes en montrent.
UCLASS()
class AOffroadScree : public AActor
{
	GENERATED_BODY()

public:
	AOffroadScree();
	virtual void Tick(float DeltaSeconds) override;
	int32 StoneCount() const;
	bool IsComplete() const { return Layers[0].bComplete && Layers[1].bComplete && Layers[2].bComplete && Layers[3].bComplete && Layers[4].bComplete; }
	int32 WetCount() const;

private:
	struct FPatch
	{
		TArray<FTransform> Places;
		TArray<float> Colors;
		UInstancedStaticMeshComponent* Mesh = nullptr;
		bool bReady = false;
	};
	struct FLayer
	{
		int32 Side;            // carres de 32 m par cote
		double FarM;
		enum EKind : uint8 { Blocks, Small, Torrent, Logs, Shore } Kind;
		TMap<FIntPoint, FPatch> Patches;
		TArray<UInstancedStaticMeshComponent*> Free;
		int32 Waiting = 0;
		bool bComplete = false;
	};
	void Follow(FLayer& Layer, int32 Which, const FVector2D& Eye);

	FLayer Layers[5] = { { 4, 620.0, FLayer::Blocks }, { 1, 105.0, FLayer::Small }, { 1, 380.0, FLayer::Torrent }, { 2, 420.0, FLayer::Logs }, { 1, 120.0, FLayer::Shore } };
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
};
