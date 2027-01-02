#include "OffroadItemActor.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "OffroadPartShapes.h"
#include "OffroadShapes.h"
#include "OffroadTerrain.h"

AOffroadItemActor::AOffroadItemActor()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AOffroadItemActor::Setup(const offroad::Item& InObject)
{
	Object = InObject;
	const offroad::ItemSpec& Spec = *Object.Spec;
	if (OffroadPartShapes::Draws(Spec))
	{
		using OffroadPartShapes::EPose;
		const OffroadPartShapes::FShape& Drawn = OffroadPartShapes::Of(Spec, Object.Condition, EPose::Loose);
		Shape = OffroadPartShapes::Add(this, GetRootComponent(), Spec, Object.Condition, EPose::Loose, Drawn.Rest);
		UBoxComponent* Hull = NewObject<UBoxComponent>(this);
		Hull->SetBoxExtent(Drawn.Size * 0.5);
		Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
		Hull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		Hull->SetupAttachment(GetRootComponent());
		Hull->SetRelativeLocation(FVector(0, 0, Drawn.Size.Z * 0.5));
		Hull->RegisterComponent();
		AddInstanceComponent(Hull);
		return;
	}
	const FVector Size = OffroadShapes::SizeOf(Spec);
	const bool bRound = Spec.Kind == offroad::ItemKind::RearShaft || Spec.Kind == offroad::ItemKind::FrontShaft || Spec.Id == "buche";
	const bool bWheel = Spec.Kind == offroad::ItemKind::Wheel;

	// Un cylindre est dresse : on le couche pour qu'il soit long selon X.
	const FVector ShapeSize = bRound ? FVector(Size.Z, Size.Y, Size.X) : Size;
	const FRotator Lying = bRound ? FRotator(90, 0, 0) : FRotator::ZeroRotator;
	Shape = OffroadShapes::Add(this, GetRootComponent(), bRound || bWheel ? OffroadShapes::EShape::Cylinder : OffroadShapes::EShape::Cube,
		FVector(0, 0, Size.Z * 0.5), ShapeSize, OffroadShapes::ColorOf(Spec), Lying);

	Shape->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Shape->SetCollisionResponseToAllChannels(ECR_Ignore);
	Shape->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	if (CarriesWheels())
	{
		Shape->SetCollisionResponseToChannel(ECC_Wheel, ECR_Block);
	}
}

AOffroadItemActor* AOffroadItemActor::Drop(UWorld* World, const offroad::Item& Object, const FVector& Near, float YawDeg)
{
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Near + FVector(0, 0, 80), Near - FVector(0, 0, 600), ECC_Wheel);
	const FVector Normal = bHit ? FVector(Hit.ImpactNormal) : FVector::UpVector;
	const FVector Forward = FRotator(0, YawDeg, 0).Vector();
	FVector Spot = bHit ? FVector(Hit.ImpactPoint) : Near;
	if (const AOffroadTerrain* Ground = bHit ? Cast<AOffroadTerrain>(Hit.GetActor()) : nullptr) { Spot.Z += 100.0 * Ground->GrainM(Spot.X * 0.01, Spot.Y * 0.01); }
	return Place(World, Object, FTransform(FRotationMatrix::MakeFromZX(Normal, Forward).ToQuat(), Spot));
}

AOffroadItemActor* AOffroadItemActor::Place(UWorld* World, const offroad::Item& Object, const FTransform& Where)
{
	AOffroadItemActor* Actor = World->SpawnActor<AOffroadItemActor>(AOffroadItemActor::StaticClass(), Where);
	Actor->Setup(Object);
	return Actor;
}

AOffroadItemActor* AOffroadItemActor::Find(const UWorld* World, uint32 Uid)
{
	for (TActorIterator<AOffroadItemActor> It(World); It; ++It) { if (It->GetItem().Uid == Uid && !It->IsActorBeingDestroyed()) { return *It; } }
	return nullptr;
}

void AOffroadItemActor::Follow(const offroad::Item& InObject, const FTransform& Where)
{
	Object = InObject;
	if (OffroadPartShapes::Draws(*Object.Spec)) { OffroadPartShapes::SetWear(Shape, Object.Condition); }
	if (!GetActorTransform().Equals(Where, 0.01)) { SetActorTransform(Where, false, nullptr, ETeleportType::TeleportPhysics); }
}
