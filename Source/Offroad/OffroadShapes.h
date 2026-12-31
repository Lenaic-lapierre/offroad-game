#pragma once

#include "CoreMinimal.h"
#include "OffroadSim/Items.h"

class AActor;
class UPrimitiveComponent;
class USceneComponent;
class UStaticMeshComponent;

// Formes simples et couleurs : tout le decor du prototype est fait avec ca.
namespace OffroadShapes
{
	enum class EShape : uint8 { Cube, Cylinder, Sphere, Cone };

	// Tailles completes en cm. Le cylindre est dresse selon Z.
	UStaticMeshComponent* Add(AActor* Owner, USceneComponent* Parent, EShape Shape, const FVector& Center,
		const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation = FRotator::ZeroRotator);

	void SetColor(UPrimitiveComponent* Mesh, const FLinearColor& Color);

	FLinearColor ColorOf(const offroad::ItemSpec& Spec);
	// Taille approximative d'un objet pose au sol : longueur, largeur, hauteur.
	FVector SizeOf(const offroad::ItemSpec& Spec);

	inline FString ToF(const std::string& Text) { return FString(UTF8_TO_TCHAR(Text.c_str())); }
	inline FString ToF(const char* Text) { return FString(UTF8_TO_TCHAR(Text)); }
}

// Rayons des roues (voir DefaultEngine.ini).
constexpr ECollisionChannel ECC_Wheel = ECC_GameTraceChannel1;
