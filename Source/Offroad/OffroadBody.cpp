#include "OffroadBody.h"

#include "Components/StaticMeshComponent.h"
#include "GameFramework/Actor.h"
#include "OffroadShapes.h"

namespace
{
	constexpr double Thigh = 44.0, Shin = 44.0, UpperArm = 29.0, Forearm = 27.0;
}

USceneComponent* UOffroadBody::Joint(USceneComponent* Parent, const FVector& Place)
{
	USceneComponent* Made = NewObject<USceneComponent>(GetOwner());
	Made->SetupAttachment(Parent);
	Made->SetRelativeLocation(Place);
	Made->RegisterComponent();
	Joints.Add(Made);
	return Made;
}

void UOffroadBody::Build(const FLinearColor& Jacket)
{
	using OffroadShapes::EShape;
	const FLinearColor Skin(0.50f, 0.32f, 0.22f), Trousers(0.10f, 0.095f, 0.07f), Boots(0.045f, 0.03f, 0.02f), Pack(0.13f, 0.14f, 0.07f);
	const auto Part = [this](USceneComponent* Parent, EShape Shape, const FVector& Center, const FVector& Size, const FLinearColor& Color)
	{
		return OffroadShapes::Add(GetOwner(), Parent, Shape, Center, Size, Color);
	};
	Part(this, EShape::Cube, FVector(0, 0, 3), FVector(22, 34, 16), Trousers);
	Chest = Joint(this, FVector(0, 0, 8));
	Clothes.Add(Part(Chest, EShape::Cube, FVector(0, 0, 24), FVector(23, 42, 48), Jacket));
	Clothes.Add(Part(Chest, EShape::Cube, FVector(1, 0, 46), FVector(18, 26, 10), Jacket));   // col
	Part(Chest, EShape::Cube, FVector(-20, 0, 26), FVector(17, 32, 40), Pack);
	for (const double Side : { -1.0, 1.0 }) { Part(Chest, EShape::Cube, FVector(12, Side * 13, 26), FVector(2, 5, 44), Pack); }

	Neck = Joint(Chest, FVector(0, 0, 50));
	Part(Neck, EShape::Cylinder, FVector(0, 0, 2), FVector(11, 11, 8), Skin);
	Part(Neck, EShape::Sphere, FVector(1, 0, 14), FVector(21, 18, 24), Skin);
	Part(Neck, EShape::Cube, FVector(12, 0, 12), FVector(4, 4, 5), Skin);                     // nez : on voit ou il regarde
	for (const double Side : { -1.0, 1.0 }) { Part(Neck, EShape::Sphere, FVector(10, Side * 4.2, 16.5), FVector(3, 3, 3), FLinearColor(0.02f, 0.02f, 0.02f)); }
	Hat = Joint(Neck, FVector(0, 0, 20));
	Clothes.Add(Part(Hat, EShape::Cylinder, FVector(0, 0, 3), FVector(22, 20, 8), Jacket));
	Clothes.Add(Part(Hat, EShape::Cube, FVector(13, 0, 0), FVector(12, 16, 1.6), Jacket));

	for (int32 I = 0; I < 2; ++I)
	{
		const double Side = I == 0 ? -1.0 : 1.0;
		Legs[I].Upper = Joint(this, FVector(0, Side * 10, 0));
		Part(Legs[I].Upper, EShape::Cube, FVector(0, 0, -Thigh * 0.5), FVector(16, 15, Thigh + 4), Trousers);
		Legs[I].Lower = Joint(Legs[I].Upper, FVector(0, 0, -Thigh));
		Part(Legs[I].Lower, EShape::Cube, FVector(0, 0, -Shin * 0.45), FVector(13, 13, Shin * 0.9), Trousers);
		Part(Legs[I].Lower, EShape::Cube, FVector(4, 0, -Shin + 1), FVector(27, 12, 11), Boots);

		Arms[I].Upper = Joint(Chest, FVector(0, Side * 26, 43));
		Clothes.Add(Part(Arms[I].Upper, EShape::Cube, FVector(0, 0, -UpperArm * 0.5), FVector(12, 11, UpperArm + 4), Jacket));
		Arms[I].Lower = Joint(Arms[I].Upper, FVector(0, 0, -UpperArm));
		Clothes.Add(Part(Arms[I].Lower, EShape::Cube, FVector(0, 0, -Forearm * 0.5), FVector(10, 9, Forearm), Jacket));
		Part(Arms[I].Lower, EShape::Cube, FVector(0, 0, -Forearm - 4), FVector(8, 7, 10), Skin);
	}
}

void UOffroadBody::Paint(const FLinearColor& Jacket)
{
	for (UStaticMeshComponent* Mesh : Clothes) { OffroadShapes::SetColor(Mesh, Jacket); }
}

// Angles en degres : vers l'avant positif. Les gestes sont adoucis, on ne saute pas d'une pose a l'autre.
void UOffroadBody::Bend(const FLimb& Limb, double& Upper, double& Lower, double WantUpper, double WantLower, double Out, float DeltaSeconds)
{
	Upper = FMath::FInterpTo(Upper, WantUpper, DeltaSeconds, 14.0);
	Lower = FMath::FInterpTo(Lower, WantLower, DeltaSeconds, 14.0);
	Limb.Upper->SetRelativeRotation(FRotator(Upper, 0, Out));
	Limb.Lower->SetRelativeRotation(FRotator(Lower, 0, 0));
}

void UOffroadBody::Pose(const FPose& Now, float DeltaSeconds)
{
	if (!IsBuilt()) { return; }
	const double Fast = FMath::Abs(Now.SpeedMs);
	// 1,8 pas par seconde en marchant, 3 en courant, comme les bruits de pas.
	const double StepsPerS = Fast < 0.15 ? 0.0 : FMath::GetMappedRangeValueClamped(FVector2D(1.5, 5.5), FVector2D(1.8, 3.0), Fast);
	Phase = FMath::Fmod(Phase + UE_PI * StepsPerS * DeltaSeconds * (Now.SpeedMs < 0.0 ? -1.0 : 1.0), UE_TWO_PI);
	const double Swing = Now.bSeated ? 0.0 : FMath::GetMappedRangeValueClamped(FVector2D(0.1, 5.5), FVector2D(0.0, 46.0), Fast);

	for (int32 I = 0; I < 2; ++I)
	{
		const double Side = I == 0 ? -1.0 : 1.0;
		const double S = FMath::Sin(Phase + (I == 0 ? 0.0 : UE_PI)), C = FMath::Cos(Phase + (I == 0 ? 0.0 : UE_PI));
		double LU = Swing * S, LL = -Swing * 1.1 * FMath::Max(0.0, C) - 0.10 * Swing;
		double AU = -Swing * 0.75 * S, AL = 8.0 + Swing * 0.9, Out = Side * 4.0;
		if (Now.bCarrying) { AU = 32.0; AL = 60.0; Out = Side * 2.0; }
		if (Now.bInAir) { LU = 24.0; LL = -48.0; AU = 20.0; AL = 40.0; Out = Side * 18.0; }
		if (Now.bSeated)
		{
			LU = 95.0; LL = -40.0;                         // les pieds sous le tableau de bord
			AU = 28.0; AL = 46.0; Out = Side * 3.0;       // les mains sur les genoux
			if (Now.bDriving)
			{
				// Les mains suivent le volant : l'une monte quand l'autre descend.
				const double Turn = FMath::Clamp(Now.SteerDeg * 0.9, -26.0, 26.0) * Side;
				AU = 58.0 - Turn; AL = 36.0; Out = Side * -8.0;
			}
		}
		Bend(Legs[I], LegUpper[I], LegLower[I], LU, LL, 0.0, DeltaSeconds);
		Bend(Arms[I], ArmUpper[I], ArmLower[I], AU, AL, Out, DeltaSeconds);
	}
	Lean = FMath::FInterpTo(Lean, Now.bSeated ? -11.0 : FMath::Clamp(Now.SpeedMs * 1.6, -4.0, 9.0), DeltaSeconds, 8.0);
	Chest->SetRelativeRotation(FRotator(-Lean, 0, 0));
	Neck->SetRelativeRotation(FRotator(FMath::Clamp(Now.HeadPitch, -55.0, 55.0) + Lean, FMath::Clamp(Now.HeadYaw, -85.0, 85.0), 0));
}
