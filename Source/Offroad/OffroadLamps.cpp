#include "OffroadLamps.h"

#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SpotLightComponent.h"
#include "OffroadStyle.h"

namespace
{
	// En candelas, a l'echelle du jeu : le soleil y vaut 8,4 lux et la lune 0,16. En plein jour, un phare se voit a peine.
	constexpr double HeadNight = 420.0, HeadDay = 26.0;
	constexpr double FloodNight = 26.0, FloodDay = 2.0;
	constexpr double TailNight = 0.7, BrakeNight = 4.0, BackNight = 34.0, DialsNight = 0.020;
	const FLinearColor Halogen(1.0f, 0.83f, 0.60f), Red(1.0f, 0.035f, 0.015f), Amber(1.0f, 0.55f, 0.20f);

	UPointLightComponent* MakePoint(USceneComponent* Parent, const FVector& At, float ReachCm, const FLinearColor& Color)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(Parent->GetOwner());
		Light->SetupAttachment(Parent);
		Light->SetRelativeLocation(At);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0.0f);
		Light->SetAttenuationRadius(ReachCm);
		Light->SetLightColor(Color);
		Light->SetCastShadows(false);
		Light->SetVisibility(false);
		Light->RegisterComponent();
		return Light;
	}
}

USpotLightComponent* UOffroadLamps::MakeSpot(USceneComponent* Parent, const FVector& At, const FRotator& Turn, float Inner, float Outer, float ReachCm, const FLinearColor& Color, bool bShadows)
{
	USpotLightComponent* Light = NewObject<USpotLightComponent>(Parent->GetOwner());
	Light->SetupAttachment(Parent);
	Light->SetRelativeLocationAndRotation(At, Turn);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.0f);
	Light->SetInnerConeAngle(Inner);
	Light->SetOuterConeAngle(Outer);
	Light->SetAttenuationRadius(ReachCm);
	Light->SetLightColor(Color);
	Light->SetSourceRadius(7.0f);
	Light->SetCastShadows(bShadows);
	Light->SetCastVolumetricShadow(false);
	Light->SetVisibility(false);
	Light->RegisterComponent();
	return Light;
}

void UOffroadLamps::Build()
{
	for (const double Side : { -1.0, 1.0 })
	{
		// Un peu vers le bas, et un peu vers l'exterieur : le milieu du faisceau touche le sol vers 25 m.
		USpotLightComponent* Head = MakeSpot(this, FVector(176, Side * 41, 24), FRotator(-2.2, Side * 1.5, 0), 7.0f, 27.0f, 11000.0f, Halogen, true);
		Head->SetVolumetricScatteringIntensity(5.0f);
		Heads.Add(Head);
		// Vers l'arriere seulement : sinon ils eclairent toute la caisse, et la cabine.
		Tails.Add(MakeSpot(this, FVector(-182, Side * 58, 28), FRotator(-12, 180, 0), 30.0f, 78.0f, 700.0f, Red, false));
	}
	Flood = MakeSpot(this, FVector(178, 0, 26), FRotator(-9, 0, 0), 20.0f, 68.0f, 2600.0f, Halogen, false);
	Back = MakeSpot(this, FVector(-184, 0, 26), FRotator(-10, 180, 0), 18.0f, 64.0f, 2200.0f, FLinearColor(1.0f, 0.93f, 0.82f), false);
	Dials = MakePoint(this, FVector(24, -34, 66), 105.0f, Amber);
}

void UOffroadLamps::Show(bool bOn, bool bBrake, bool bReverse, double Night)
{
	// Rien a refaire tant que rien ne change. La nuit tombe en quarante pas.
	const int32 Dark = FMath::RoundToInt32(Night * 40.0);
	const int32 Now = (bOn ? 1 : 0) | (bBrake ? 2 : 0) | (bReverse ? 4 : 0) | (Dark << 3);
	if (Now == Shown || Heads.IsEmpty()) { return; }
	Shown = Now;
	bLit = bOn;
	// Au crepuscule, le ciel eclaire encore : a pleine force, ils feraient fermer l'oeil et tout le reste serait noir.
	const double N = FMath::Square(Dark / 40.0);
	const auto Set = [](ULightComponent* Light, bool bShine, double Candelas)
	{
		if (bShine) { Light->SetIntensity(static_cast<float>(Candelas)); }
		Light->SetVisibility(bShine);
	};
	for (USpotLightComponent* Head : Heads) { Set(Head, bOn, FMath::Lerp(HeadDay, HeadNight, N)); }
	Set(Flood, bOn, FMath::Lerp(FloodDay, FloodNight, N));
	// En plein jour, seul le verre rouge se voit : inutile d'eclairer l'herbe derriere.
	for (USpotLightComponent* Tail : Tails) { Set(Tail, (bOn || bBrake) && Dark > 2, (bBrake ? BrakeNight : TailNight) * N); }
	Set(Back, bReverse && Dark > 2, BackNight * N);
	Set(Dials, bOn && Dark > 2, DialsNight * N);

	const float Bright = static_cast<float>(FMath::Lerp(1.0, 0.45, N));
	for (const FLens& Lens : Lenses)
	{
		if (!Lens.Mesh.IsValid()) { continue; }
		const float Glow = Lens.Kind == ELens::Head ? (bOn ? 30.0f : 0.0f) : Lens.Kind == ELens::Reverse ? (bReverse ? 9.0f : 0.0f) : bBrake ? 16.0f : bOn ? 2.6f : 0.0f;
		OffroadStyle::Glow(Lens.Mesh.Get(), Glow * Bright);
	}
}
