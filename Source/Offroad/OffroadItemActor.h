#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/Items.h"
#include "OffroadItemActor.generated.h"

class UStaticMeshComponent;

// Un objet pose dans le monde. Les planches et les buches portent les roues.
UCLASS()
class AOffroadItemActor : public AActor
{
	GENERATED_BODY()

public:
	AOffroadItemActor();

	// Pose l'objet au sol, incline comme le terrain.
	static AOffroadItemActor* Drop(UWorld* World, const offroad::Item& Object, const FVector& Near, float YawDeg);

	static AOffroadItemActor* Place(UWorld* World, const offroad::Item& Object, const FTransform& Where);
	static AOffroadItemActor* Find(const UWorld* World, uint32 Uid);
	// Le meme objet, vu par celui qui a la main.
	void Follow(const offroad::Item& InObject, const FTransform& Where);

	const offroad::Item& GetItem() const { return Object; }
	// Une planche ou une buche : les roues montent dessus.
	bool CarriesWheels() const { return Object.Spec && (Object.Spec->Id == "planche" || Object.Spec->Id == "buche"); }

private:
	void Setup(const offroad::Item& InObject);

	offroad::Item Object;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Shape;
};
