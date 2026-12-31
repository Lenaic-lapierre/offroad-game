#include "OffroadShapes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OffroadStyle.h"

namespace OffroadShapes
{
	static UStaticMesh* LoadShape(EShape Shape)
	{
		switch (Shape)
		{
		case EShape::Cylinder: return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		case EShape::Sphere: return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		case EShape::Cone: return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		default: return LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		}
	}

	void SetColor(UPrimitiveComponent* Mesh, const FLinearColor& Color)
	{
		UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
		if (!Material)
		{
			UMaterialInterface* Base = OffroadStyle::IsPhoto() ? nullptr : OffroadStyle::Material(TEXT("Objet"));
			if (!Base) { Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")); }
			Material = UMaterialInstanceDynamic::Create(Base, Mesh);
			Mesh->SetMaterial(0, Material);
		}
		Material->SetVectorParameterValue(TEXT("Color"), Color);
	}

	UStaticMeshComponent* Add(AActor* Owner, USceneComponent* Parent, EShape Shape, const FVector& Center,
		const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Owner);
		Mesh->SetStaticMesh(Shape == EShape::Cube && !OffroadStyle::IsPhoto() && FApp::CanEverRender() ? OffroadStyle::SoftCube(SizeCm) : LoadShape(Shape));
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Parent)
		{
			Mesh->SetupAttachment(Parent);
		}
		Mesh->SetRelativeLocationAndRotation(Center, Rotation);
		Mesh->SetRelativeScale3D(SizeCm / 100.0);   // les formes du moteur font 1 m
		Mesh->RegisterComponent();
		Owner->AddInstanceComponent(Mesh);
		SetColor(Mesh, Color);
		if (!OffroadStyle::IsPhoto()) { Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0))->SetVectorParameterValue(TEXT("Taille"), FLinearColor(FVector(SizeCm))); }
		return Mesh;
	}

	FLinearColor ColorOf(const offroad::ItemSpec& Spec)
	{
		using K = offroad::ItemKind;
		switch (Spec.Kind)
		{
		case K::RearShaft: return FLinearColor(0.75f, 0.28f, 0.04f);
		case K::FrontShaft: return FLinearColor(0.30f, 0.30f, 0.32f);
		case K::EngineBlock: return FLinearColor(0.16f, 0.17f, 0.19f);
		case K::CylinderHead: return FLinearColor(0.35f, 0.36f, 0.38f);
		case K::Piston: return FLinearColor(0.60f, 0.60f, 0.62f);
		case K::Intake: return FLinearColor(0.10f, 0.25f, 0.45f);
		case K::Exhaust: return FLinearColor(0.30f, 0.18f, 0.10f);
		case K::Turbo: return FLinearColor(0.55f, 0.50f, 0.42f);
		case K::Radiator: return FLinearColor(0.08f, 0.08f, 0.09f);
		case K::Spring: return FLinearColor(0.55f, 0.05f, 0.04f);
		case K::Damper: return FLinearColor(0.75f, 0.60f, 0.05f);
		case K::Wheel: return FLinearColor(0.02f, 0.02f, 0.02f);
		default: break;
		}
		if (Spec.Id == "planche" || Spec.Id == "buche") { return FLinearColor(0.36f, 0.20f, 0.09f); }
		if (Spec.Id == "boite_outils" || Spec.Id == "jerrican") { return FLinearColor(0.50f, 0.03f, 0.02f); }
		return FLinearColor(0.25f, 0.27f, 0.22f);
	}

	FVector SizeOf(const offroad::ItemSpec& Spec)
	{
		double Height = Spec.WidthCm;
		if (Spec.Id == "planche") { Height = 5.0; }
		if (Spec.Kind == offroad::ItemKind::EngineBlock) { Height = 45.0; }
		if (Spec.Kind == offroad::ItemKind::Radiator) { Height = 12.0; }
		// Une roue posee a plat.
		if (Spec.Kind == offroad::ItemKind::Wheel) { return FVector(Spec.LengthCm, Spec.LengthCm, Spec.WidthCm); }
		return FVector(Spec.LengthCm, Spec.WidthCm, Height);
	}
}
