#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadDam.generated.h"

// Le mur du grand barrage. Le relief de 4 m est trop grossier pour une face lisse : elle est dessinee devant lui.
UCLASS(NotBlueprintable)
class AOffroadDam : public AActor
{
	GENERATED_BODY()

public:
	AOffroadDam();
	void Build();

private:
	UPROPERTY()
	TObjectPtr<class UProceduralMeshComponent> Wall;
};
