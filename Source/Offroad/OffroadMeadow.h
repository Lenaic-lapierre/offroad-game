#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadMeadow.generated.h"

class AOffroadTerrain;
class UInstancedStaticMeshComponent;

// L'herbe haute et les fleurs autour de la camera, la ou la carte dit qu'il y a de l'herbe. Pour les yeux seulement.
// Seulement dans les styles realiste et cartoon.
UCLASS()
class AOffroadMeadow : public AActor
{
	GENERATED_BODY()

public:
	AOffroadMeadow();
	void Build(AOffroadTerrain* InTerrain) { Terrain = InTerrain; }
	virtual void Tick(float DeltaSeconds) override;
	bool IsComplete() const { return bComplete; }
	// Pour les essais : combien de petits cailloux en relief autour d'un point, et leur altitude moyenne, en metres.
	int32 FineNear(const FVector2D& At, double RadiusM, double& MeanM) const;

private:
	struct FPatch
	{
		TArray<TArray<FTransform>> Places;                       // par sorte de plante
		TArray<UInstancedStaticMeshComponent*> Shown, Fine;      // tout ce qui est dessine ; dont les petits cailloux
		bool bReady = false, bShown = false;
		uint32 Marks = 0, Seen = 0;                              // les traces de roues au moment du calcul, et a la derniere visite
	};
	TMap<FIntPoint, FPatch> Patches;
	TArray<UInstancedStaticMeshComponent*> Free;
	// Calcule un carre, ou le refait. Faux si son sol n'est pas encore pret.
	bool Launch(const FIntPoint& At);
	int32 Waiting = 0;
	float Checked = 0.0f;
	bool bComplete = false;
	UPROPERTY()
	TObjectPtr<AOffroadTerrain> Terrain;
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
};
