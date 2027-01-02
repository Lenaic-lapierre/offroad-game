#include "OffroadShowroom.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "OffroadPartShapes.h"
#include "OffroadShapes.h"
#include "OffroadSim/World.h"
#include "OffroadStyle.h"

using namespace offroad;
using OffroadShapes::ToF;

namespace
{
	constexpr double Worn = 0.45;           // un exemplaire use : rouille, et ce que cela coute a la conduite
	constexpr double DeckCm = 8.0;          // hauteur des planchers
	constexpr double RowCm = 122.0;
	// Le bord avant de chaque rangee de colonnes. L'allee est entre les deux.
	constexpr double BankY[2] = { -1040.0, -1720.0 };
}

AOffroadShowroom::AOffroadShowroom()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AOffroadShowroom* AOffroadShowroom::Get(const UWorld* World)
{
	TActorIterator<AOffroadShowroom> It(World);
	return It ? *It : nullptr;
}

EngineBuild AOffroadShowroom::MakeEngine(const ItemSpec& Block, double Condition)
{
	EngineBuild Motor;
	const WorkContext Shop{ true, true, true, -1 };
	std::optional<Item> Hand = MakeItem(Block.Id, Condition);
	Motor.InstallBlock(Hand, Shop);
	const ItemSpec* Head = nullptr;
	const ItemSpec* Piston = nullptr;
	for (const ItemSpec& S : Catalogue())
	{
		if (S.Kind == ItemKind::CylinderHead && S.Fits == Block.Fits && (!Head || S.Grade == Block.Grade)) { Head = &S; }
		if (S.Kind == ItemKind::Piston && S.Bore == Block.Bore && (!Piston || S.Grade == Block.Grade)) { Piston = &S; }
	}
	for (int32 C = 0; Piston && C < Block.Cylinders; ++C) { Hand = MakeItem(Piston->Id, Condition); Motor.InstallPiston(C, Hand, Shop, false); }
	if (Head) { Hand = MakeItem(Head->Id, Condition); Motor.Install(EngineSlot::Head, Hand, Shop); }
	const bool bSport = Block.Grade == 2;
	Hand = MakeItem(bSport ? "admission_sport" : "admission_origine", Condition);
	Motor.Install(EngineSlot::Intake, Hand, Shop);
	Hand = MakeItem(bSport ? "echappement_sport" : "echappement_origine", Condition);
	Motor.Install(EngineSlot::Exhaust, Hand, Shop);
	if (bSport) { Hand = MakeItem("turbo_sport", Condition); Motor.Install(EngineSlot::Turbo, Hand, Shop); }
	return Motor;
}

int32 AOffroadShowroom::IndexOf(const UPrimitiveComponent* Hull) const
{
	return Hulls.IndexOfByPredicate([Hull](const TObjectPtr<UBoxComponent>& One) { return One == Hull; });
}

void AOffroadShowroom::Build()
{
	// Une colonne par sorte de piece, du plus use, devant, au meilleur, au fond.
	struct FColumn { TArray<FExhibit> Rows; double Wide = 0.0; };
	TArray<FColumn> Banks[2];
	const auto Row = [](const ItemSpec& S, double Condition, bool bEngine) { FExhibit E; E.Spec = &S; E.Condition = Condition; E.bEngine = bEngine; return E; };
	const auto Put = [&](int32 Bank, double Wide, bool bEngine, TFunctionRef<bool(const ItemSpec&)> Mine)
	{
		FColumn C;
		C.Wide = Wide;
		for (int32 Grade = 0; Grade < 3; ++Grade)
		{
			for (const ItemSpec& S : Catalogue())
			{
				if (S.Grade != Grade || !Mine(S)) { continue; }
				if (Grade == 0) { C.Rows.Add(Row(S, Worn, bEngine)); }
				C.Rows.Add(Row(S, 1.0, bEngine));
			}
		}
		if (C.Rows.Num() > 0) { Banks[Bank].Add(MoveTemp(C)); }
	};
	TArray<const ItemSpec*> Blocks;
	for (const ItemSpec& S : Catalogue()) { if (S.Kind == ItemKind::EngineBlock && S.Grade == 0) { Blocks.Add(&S); } }
	// Les V d'abord, du plus petit au plus gros.
	Blocks.StableSort([](const ItemSpec& A, const ItemSpec& B) { return A.Banks != B.Banks ? A.Banks > B.Banks : A.Cylinders != B.Cylinders ? A.Cylinders < B.Cylinders : A.DisplacementL < B.DisplacementL; });
	for (const ItemSpec* Base : Blocks) { Put(0, OffroadPartShapes::EngineLength(*Base) + 62.0, true, [Base](const ItemSpec& S) { return S.Kind == ItemKind::EngineBlock && S.Fits == Base->Fits; }); }
	for (const ItemSpec* Base : Blocks) { Put(0, OffroadPartShapes::EngineLength(*Base) + 40.0, false, [Base](const ItemSpec& S) { return S.Kind == ItemKind::CylinderHead && S.Fits == Base->Fits; }); }
	TArray<int32> Bores;
	for (const ItemSpec& S : Catalogue()) { if (S.Kind == ItemKind::Piston) { Bores.AddUnique(S.Bore); } }
	Bores.Sort();
	for (const int32 Bore : Bores) { Put(0, 60.0, false, [Bore](const ItemSpec& S) { return S.Kind == ItemKind::Piston && S.Bore == Bore; }); }
	struct FKind { ItemKind Kind; double Wide; };
	for (const FKind& K : { FKind{ ItemKind::Intake, 90 }, FKind{ ItemKind::Exhaust, 140 }, FKind{ ItemKind::Turbo, 75 }, FKind{ ItemKind::Radiator, 90 }, FKind{ ItemKind::Gearbox, 115 }, FKind{ ItemKind::TransferCase, 90 },
		FKind{ ItemKind::FrontShaft, 130 }, FKind{ ItemKind::RearShaft, 155 }, FKind{ ItemKind::FrontAxle, 185 }, FKind{ ItemKind::RearAxle, 185 }, FKind{ ItemKind::Spring, 65 }, FKind{ ItemKind::Damper, 85 }, FKind{ ItemKind::Brake, 75 }, FKind{ ItemKind::Wheel, 105 }, FKind{ ItemKind::Chain, 75 } })
	{
		const int32 From = Banks[1].Num();
		Put(1, K.Wide, false, [&K](const ItemSpec& S) { return S.Kind == K.Kind; });
		// Quatre par colonne : les ressorts et les roues en prennent plusieurs.
		for (int32 I = From; I < Banks[1].Num(); ++I)
		{
			if (Banks[1][I].Rows.Num() <= 4) { continue; }
			FColumn Rest;
			Rest.Wide = K.Wide;
			while (Banks[1][I].Rows.Num() > 4) { Rest.Rows.Insert(Banks[1][I].Rows.Pop(), 0); }
			Banks[1].Insert(MoveTemp(Rest), I + 1);
		}
	}

	const double Left = show::MinX * 100.0 + 40.0, Right = show::MaxX * 100.0 - 40.0;
	for (int32 B = 0; B < 2; ++B)
	{
		double Total = 0.0;
		for (const FColumn& C : Banks[B]) { Total += C.Wide; }
		// Serrees si la place manque, aerees s'il en reste un peu.
		const double Stretch = FMath::Clamp((Right - Left) / Total, 0.5, 1.15);
		if (Stretch < 0.93) { UE_LOG(LogTemp, Warning, TEXT("Place des pieces : rangee %d trop serree (%.2f)"), B, Stretch); }
		double X = 0.5 * (Left + Right - Total * Stretch);
		for (FColumn& C : Banks[B])
		{
			for (int32 R = 0; R < C.Rows.Num(); ++R)
			{
				C.Rows[R].Spot = FVector(X + 0.5 * C.Wide * Stretch, BankY[B] - RowCm * R, DeckCm);
				Exhibits.Add(C.Rows[R]);
			}
			X += C.Wide * Stretch;
		}
		// Un plancher de bois par rang.
		for (int32 R = 0; R < 4; ++R)
		{
			const FLinearColor Wood(0.23f, 0.15f, 0.085f);
			UStaticMeshComponent* Deck = OffroadShapes::Add(this, GetRootComponent(), OffroadShapes::EShape::Cube, FVector(0.5 * (Left + Right), BankY[B] - RowCm * R, 0.5 * DeckCm - 4.0), FVector(FMath::Min(Right - Left, Total * Stretch + 30.0), 96, DeckCm + 8.0), Wood);
			OffroadStyle::Dress(Deck, EStuff::Wood, Wood);
			Deck->SetCollisionProfileName(TEXT("BlockAll"));
			Deck->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
		}
	}
	// Les plus proches du depart d'abord.
	Exhibits.Sort([](const FExhibit& A, const FExhibit& B) { return A.Spot.Y != B.Spot.Y ? A.Spot.Y > B.Spot.Y : A.Spot.X < B.Spot.X; });
}

void AOffroadShowroom::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Une piece par image : le jeu ne se fige pas pendant qu'elles se dessinent.
	if (!IsComplete()) { ShowNext(); }
}

void AOffroadShowroom::ShowNext()
{
	using namespace OffroadPartShapes;
	FExhibit& One = Exhibits[NextShown++];
	TArray<TObjectPtr<UStaticMeshComponent>> Made;
	if (One.bEngine)
	{
		USceneComponent* Root = NewObject<USceneComponent>(this);
		Root->SetupAttachment(GetRootComponent());
		Root->SetRelativeLocation(One.Spot + FVector(0, 0, 25.5));
		Root->RegisterComponent();
		AddEngine(this, Root, MakeEngine(*One.Spec, One.Condition), Made);
		One.Size = FVector(EngineLength(*One.Spec) + 14.0, 72, 64);
	}
	else
	{
		const FShape& Shape = Of(*One.Spec, One.Condition, EPose::Loose);
		FTransform Place = Shape.Rest;
		One.Size = Shape.Size;
		// Le radiateur montre sa face.
		if (One.Spec->Kind == ItemKind::Radiator) { Place = Place * FTransform(FRotator(0, 90, 0)); One.Size = FVector(Shape.Size.Y, Shape.Size.X, Shape.Size.Z); }
		// Un disque et une roue se regardent mieux un peu dresses.
		if (One.Spec->Kind == ItemKind::Brake || One.Spec->Kind == ItemKind::Wheel)
		{
			constexpr double Lean = 62.0;
			const double Flat = Shape.Size.Y, Thick = Shape.Size.Z, S = FMath::Sin(FMath::DegreesToRadians(Lean)), C = FMath::Cos(FMath::DegreesToRadians(Lean));
			Place = Shape.Rest * FTransform(FQuat::Identity, FVector(0, 0, -0.5 * Thick)) * FTransform(FRotator(0, 0, -Lean), FVector(0, 0, 0.5 * (Flat * S + Thick * C)));
			One.Size = FVector(Shape.Size.X, Flat * C + Thick * S, Flat * S + Thick * C);
		}
		Made.Add(Add(this, GetRootComponent(), *One.Spec, One.Condition, EPose::Loose, Place * FTransform(One.Spot)));
	}
	for (UStaticMeshComponent* Mesh : Made) { Mesh->SetCullDistance(9000.0f); }
	One.bShown = true;

	UBoxComponent* Hull = NewObject<UBoxComponent>(this);
	Hull->SetBoxExtent(One.Size * 0.5);
	Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Hull->SetupAttachment(GetRootComponent());
	Hull->SetRelativeLocation(One.Spot + FVector(0, 0, One.Size.Z * 0.5));
	Hull->RegisterComponent();
	AddInstanceComponent(Hull);
	Hulls.Add(Hull);
	if (FApp::CanEverRender()) { Label(One); }
}

void AOffroadShowroom::Label(const FExhibit& One)
{
	// Une petite pancarte inclinee, au bord du plancher, tournee vers la cour.
	const FVector At(One.Spot.X, FMath::Max(One.Spot.Y + 0.5 * One.Size.Y + 10.0, One.Spot.Y + 40.0), DeckCm);
	const FLinearColor Board(0.030f, 0.034f, 0.030f);
	UStaticMeshComponent* Plate = OffroadShapes::Add(this, GetRootComponent(), OffroadShapes::EShape::Cube, At + FVector(0, 0, 9), FVector(46, 1.6, 17), Board, FRotator(0, 0, -35));
	OffroadStyle::Dress(Plate, EStuff::Rubber, Board);
	Plate->SetCullDistance(5000.0f);
	Plate->SetCastShadow(false);
	const bool bGood = One.Spec->Grade == 2, bWorn = One.Condition < 0.70;
	FString Name = ToF(One.Spec->Name);
	if (One.bEngine) { Name.ReplaceInline(TEXT("Bloc"), TEXT("Moteur")); }
	const auto Write = [&](const FString& Value, double Up, double Size, const FColor& Color)
	{
		UTextRenderComponent* Text = NewObject<UTextRenderComponent>(this);
		Text->SetupAttachment(GetRootComponent());
		Text->SetText(FText::FromString(Value));
		Text->SetHorizontalAlignment(EHTA_Center);
		Text->SetVerticalAlignment(EVRTA_TextCenter);
		Text->SetWorldSize(static_cast<float>(Size));
		Text->SetTextRenderColor(Color);
		// Le texte est lisible depuis son axe X : ici vers la cour, et un peu vers le ciel comme la pancarte.
		const FRotator Facing(35, 90, 0);
		Text->SetRelativeLocationAndRotation(At + FVector(0, 0, 9) + Facing.RotateVector(FVector(1.2, 0, Up)), Facing);
		Text->SetCastShadow(false);
		Text->RegisterComponent();
		AddInstanceComponent(Text);
		const double Wide = Text->GetTextLocalSize().Y;
		if (Wide > 43.0) { Text->SetXScale(static_cast<float>(43.0 / Wide)); }
		Text->SetCullDistance(2200.0f);
	};
	Write(Name, 3.3, 5.2, FColor(236, 230, 210));
	Write(ToF(QualityLabel(*One.Spec, One.Condition)), -3.6, 5.6, bGood ? FColor(120, 220, 105) : bWorn ? FColor(255, 110, 60) : FColor(250, 190, 80));
}
