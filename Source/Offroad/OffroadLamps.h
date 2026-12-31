#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "OffroadLamps.generated.h"

class UPointLightComponent;
class UPrimitiveComponent;
class USpotLightComponent;

// Les lumieres de la jeep : phares, feux arriere, feu de recul, lueur des cadrans. Attachees a la caisse, elles la suivent partout,
// y compris chez l'autre joueur : l'etat des phares voyage avec la position de la jeep.
UCLASS()
class UOffroadLamps : public USceneComponent
{
	GENERATED_BODY()

public:
	enum class ELens : uint8 { Head, Tail, Reverse };
	void Build();
	// Un verre qui s'allume.
	void AddLens(UPrimitiveComponent* Mesh, ELens Kind) { Lenses.Add({ Mesh, Kind }); }
	// Night : 0 en plein jour, 1 dans la nuit noire.
	void Show(bool bOn, bool bBrake, bool bReverse, double Night);
	bool IsLit() const { return bLit; }
	// Un projecteur regle comme une lampe : l'autre joueur, un chalet ou une lampe de poche s'en servent aussi.
	static USpotLightComponent* MakeSpot(USceneComponent* Parent, const FVector& At, const FRotator& Turn, float Inner, float Outer, float ReachCm, const FLinearColor& Color, bool bShadows);

private:
	UPROPERTY()
	TArray<TObjectPtr<USpotLightComponent>> Heads;
	UPROPERTY()
	TObjectPtr<USpotLightComponent> Flood;
	UPROPERTY()
	TObjectPtr<USpotLightComponent> Back;
	UPROPERTY()
	TArray<TObjectPtr<USpotLightComponent>> Tails;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> Dials;

	struct FLens { TWeakObjectPtr<UPrimitiveComponent> Mesh; ELens Kind = ELens::Head; };
	TArray<FLens> Lenses;
	int32 Shown = -1;
	bool bLit = false;
};
