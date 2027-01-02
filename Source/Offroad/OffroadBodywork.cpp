#include "OffroadBodywork.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OffroadBodyworkShapes.h"
#include "OffroadLamps.h"
#include "OffroadStyle.h"

// --- La peinture --------------------------------------------------------------

const TArray<FJeepPaint::FTint>& FJeepPaint::Tints()
{
	// L'ordre est enregistre dans les parties : ajouter a la fin seulement.
	static const TArray<FTint> All = {
		{ TEXT("vert foncé"), FLinearColor(0.005f, 0.021f, 0.010f) }, { TEXT("sable"), FLinearColor(0.430f, 0.310f, 0.170f) }, { TEXT("blanc"), FLinearColor(0.760f, 0.760f, 0.730f) },
		{ TEXT("noir"), FLinearColor(0.006f, 0.006f, 0.007f) }, { TEXT("gris"), FLinearColor(0.130f, 0.140f, 0.150f) }, { TEXT("rouge"), FLinearColor(0.330f, 0.012f, 0.010f) },
		{ TEXT("bleu"), FLinearColor(0.012f, 0.055f, 0.230f) }, { TEXT("orange"), FLinearColor(0.720f, 0.150f, 0.010f) }, { TEXT("jaune"), FLinearColor(0.780f, 0.440f, 0.015f) },
		{ TEXT("kaki"), FLinearColor(0.095f, 0.100f, 0.040f) } };
	return All;
}

const TCHAR* FJeepPaint::PanelName(int32 Panel)
{
	static const TCHAR* const Names[] = { TEXT("caisse"), TEXT("capot"), TEXT("portière gauche"), TEXT("portière droite"), TEXT("calandre"), TEXT("aile avant gauche"), TEXT("aile avant droite"),
		TEXT("aile arrière gauche"), TEXT("aile arrière droite"), TEXT("porte arrière"), TEXT("toit") };
	static_assert(UE_ARRAY_COUNT(Names) == Panels);
	return Panel >= 0 && Panel < Panels ? Names[Panel] : TEXT("toute la voiture");
}

bool FJeepPaint::FCoat::Decode(uint8 Code, FCoat& Out)
{
	if ((Code & 0x7F) >= Tints().Num()) { return false; }
	Out.Tint = Code & 0x7F;
	Out.bMatte = (Code & 0x80) != 0;
	return true;
}

void FJeepPaint::Set(uint8 Panel, const FCoat& Coat)
{
	for (int32 I = 0; I < Panels; ++I) { if (Panel == WholeCar || Panel == I) { Of[I] = Coat; } }
}

bool FJeepPaint::operator==(const FJeepPaint& O) const
{
	for (int32 I = 0; I < Panels; ++I) { if (!(Of[I] == O.Of[I])) { return false; } }
	return true;
}

TArray<uint8> FJeepPaint::Write() const
{
	TArray<uint8> Out = { static_cast<uint8>(Panels) };
	for (const FCoat& Coat : Of) { Out.Add(Coat.Code()); }
	return Out;
}

bool FJeepPaint::Read(const uint8* Data, int32 Count)
{
	if (Count < 1 || Count != Data[0] + 1) { return false; }
	FJeepPaint New;
	// Une teinte inconnue vient d'un jeu plus recent : la piece garde la couleur d'origine.
	for (int32 I = 0; I < FMath::Min<int32>(Data[0], Panels); ++I) { FCoat::Decode(Data[1 + I], New.Of[I]); }
	*this = New;
	return true;
}

// --- Montage ------------------------------------------------------------------

void UOffroadBodywork::Build(USceneComponent* HoodPivot, UOffroadLamps* Lamps)
{
	using namespace OffroadBodyworkShapes;
	for (float& One : Wear) { One = 0.45f; }
	AActor* Owner = GetOwner();
	const auto Point = [Owner](USceneComponent* Parent, const FVector& At)
	{
		USceneComponent* Made = NewObject<USceneComponent>(Owner);
		Made->SetupAttachment(Parent);
		Made->SetRelativeLocation(At);
		Made->RegisterComponent();
		return Made;
	};
	for (int32 I = 0; I < static_cast<int32>(EPanel::Count); ++I)
	{
		const EPanel Panel = static_cast<EPanel>(I);
		USceneComponent* Parent = Panel == EPanel::Hood ? HoodPivot : Panel == EPanel::Spare ? Roots[static_cast<int32>(EPanel::Tailgate)].Get() : this;
		Roots.Add(Point(Parent, Panel == EPanel::Hood ? FVector::ZeroVector : Panel == EPanel::Spare ? PivotOf(Panel) - PivotOf(EPanel::Tailgate) : PivotOf(Panel)));
	}
	BackGlass = Point(Root(EPanel::Roof), BackGlassPivot);
	const FVector Spots[] = { FVector(-20, 0, 110), FVector(178, 0, -2), FVector(56, 70, 42), FVector(24, 0, 111), FVector(-184, -60, 0) };
	static_assert(UE_ARRAY_COUNT(Spots) == static_cast<int32>(EPlace::Count));
	for (const FVector& Spot : Spots) { Places.Add(Point(this, Spot)); }

	for (const FPieceMesh& Piece : All())
	{
		USceneComponent* Parent = Piece.bBackGlass ? BackGlass.Get() : Root(Piece.Panel);
		UStaticMeshComponent* Mesh = AddPiece(Owner, Parent, Piece);
		if (Piece.Look == ELook::Paint) { Coated.Add({ static_cast<int32>(Piece.Panel), Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)) }); }
		if (Lamps && Piece.Look == ELook::HeadLens) { Lamps->AddLens(Mesh, UOffroadLamps::ELens::Head); }
		if (Lamps && Piece.Look == ELook::TailLens) { Lamps->AddLens(Mesh, UOffroadLamps::ELens::Tail); }
		if (Lamps && Piece.Look == ELook::ReverseLens) { Lamps->AddLens(Mesh, UOffroadLamps::ELens::Reverse); }
	}
	AddWheel(Root(EPanel::Spare), false);
	Root(EPanel::Spare)->SetRelativeRotation(FRotator(0, 90, 0));   // l'exterieur de la roue vers l'arriere
	for (int32 I = 0; I < FJeepPaint::Panels; ++I) { Refresh(I); }
}

void UOffroadBodywork::AddWheel(USceneComponent* Parent, bool bLeft)
{
	for (const OffroadBodyworkShapes::FPieceMesh& Piece : OffroadBodyworkShapes::Wheel(bLeft)) { OffroadBodyworkShapes::AddPiece(GetOwner(), Parent, Piece); }
}

void UOffroadBodywork::AddSteeringWheel(USceneComponent* Parent)
{
	for (const OffroadBodyworkShapes::FPieceMesh& Piece : OffroadBodyworkShapes::SteeringWheel()) { OffroadBodyworkShapes::AddPiece(GetOwner(), Parent, Piece); }
}

void UOffroadBodywork::Refresh(int32 Panel)
{
	const FJeepPaint::FCoat& Coat = Paint.Of[Panel];
	for (const FCoated& One : Coated)
	{
		UMaterialInstanceDynamic* Look = One.Look.Get();
		if (One.Panel != Panel || !Look) { continue; }
		Look->SetVectorParameterValue(TEXT("Color"), FJeepPaint::Tints()[Coat.Tint].Color);
		Look->SetScalarParameterValue(TEXT("Mat"), Coat.bMatte ? 1.0f : 0.0f);
		Look->SetScalarParameterValue(TEXT("Usure"), Wear[Panel]);
	}
}

void UOffroadBodywork::SetPaint(const FJeepPaint& New)
{
	for (int32 I = 0; I < FJeepPaint::Panels; ++I)
	{
		if (Paint.Of[I] == New.Of[I]) { continue; }
		Paint.Of[I] = New.Of[I];
		Refresh(I);
	}
}

void UOffroadBodywork::SetWear(EPanel Panel, float InWear)
{
	Wear[static_cast<int32>(Panel)] = InWear;
	if (Panel < EPanel::Painted) { Refresh(static_cast<int32>(Panel)); }
}

int32 UOffroadBodywork::Aimed(const FVector& From, const FVector& Way) const
{
	// Des boites simples, comme on montre une piece du doigt. La premiere rencontree gagne ; a egalite, la plus petite.
	struct FTarget { EPanel Panel; FBox Box; };
	static const FTarget Targets[] = {
		{ EPanel::Hood, FBox(FVector(46, -63, 22), FVector(164, 63, 42)) }, { EPanel::Grille, FBox(FVector(160, -56, -5), FVector(169, 56, 38)) },
		{ EPanel::FenderFrontLeft, FBox(FVector(64, -88, -16), FVector(173, -56, 22)) }, { EPanel::FenderFrontRight, FBox(FVector(64, 56, -16), FVector(173, 88, 22)) },
		{ EPanel::FenderRearLeft, FBox(FVector(-172, -88, -18), FVector(-70, -69, 23)) }, { EPanel::FenderRearRight, FBox(FVector(-172, 69, -18), FVector(-70, 88, 23)) },
		{ EPanel::DoorLeft, FBox(FVector(-58, -71, -13), FVector(38, -60, 101)) }, { EPanel::DoorRight, FBox(FVector(-58, 60, -13), FVector(38, 71, 101)) },
		{ EPanel::Tailgate, FBox(FVector(-201, -46, -7), FVector(-176, 46, 41)) }, { EPanel::Roof, FBox(FVector(-177, -66, 42), FVector(-58, 66, 110)) }, { EPanel::Roof, FBox(FVector(-60, -63, 101), FVector(24, 63, 110)) },
		{ EPanel::Tub, FBox(FVector(-177, -69.5, -20), FVector(64, 69.5, 41)) }, { EPanel::Tub, FBox(FVector(18, -67, 41), FVector(47, 67, 103)) } };
	const FVector Ray = Way.GetSafeNormal();
	double Best = 400.0;
	int32 Found = -1;
	for (const FTarget& T : Targets)
	{
		if (T.Box.IsInsideOrOn(From)) { continue; }
		double Enter = 0.0, Leave = Best;
		for (int32 Axis = 0; Axis < 3 && Enter <= Leave; ++Axis)
		{
			if (FMath::Abs(Ray[Axis]) < 1.0e-9) { if (From[Axis] < T.Box.Min[Axis] || From[Axis] > T.Box.Max[Axis]) { Enter = 1.0e9; } continue; }
			const double A = (T.Box.Min[Axis] - From[Axis]) / Ray[Axis], B = (T.Box.Max[Axis] - From[Axis]) / Ray[Axis];
			Enter = FMath::Max(Enter, FMath::Min(A, B));
			Leave = FMath::Min(Leave, FMath::Max(A, B));
		}
		if (Enter <= Leave && Enter < Best - 0.01) { Best = Enter; Found = static_cast<int32>(T.Panel); }
	}
	return Found;
}

// --- Portieres et porte arriere -------------------------------------------------

void UOffroadBodywork::OpenDoor(uint8 Seat) { DoorTime[Seat == 2 ? 1 : 0] = 0.75; }

void UOffroadBodywork::OpenTailgate() { TailgateTime = 2.2; }

void UOffroadBodywork::Animate(float DeltaSeconds)
{
	for (int32 I = 0; I < 2; ++I)
	{
		DoorTime[I] = FMath::Max(0.0, DoorTime[I] - DeltaSeconds);
		const double Want = DoorTime[I] > 0.0 ? 58.0 : 0.0;
		if (DoorAngle[I] == Want) { continue; }
		DoorAngle[I] = FMath::FInterpConstantTo(FMath::FInterpTo(DoorAngle[I], Want, DeltaSeconds, 6.0), Want, DeltaSeconds, 8.0);
		Root(I == 0 ? EPanel::DoorLeft : EPanel::DoorRight)->SetRelativeRotation(FRotator(0, I == 0 ? DoorAngle[I] : -DoorAngle[I], 0));
	}
	TailgateTime = FMath::Max(0.0, TailgateTime - DeltaSeconds);
	const double Want = bTailgateHeld || TailgateTime > 0.0 ? 88.0 : 0.0;
	if (TailgateAngle == Want) { return; }
	TailgateAngle = FMath::FInterpConstantTo(FMath::FInterpTo(TailgateAngle, Want, DeltaSeconds, 4.5), Want, DeltaSeconds, 10.0);
	Root(EPanel::Tailgate)->SetRelativeRotation(FRotator(0, -TailgateAngle, 0));
	BackGlass->SetRelativeRotation(FRotator(-TailgateAngle * 0.85, 0, 0));
}
