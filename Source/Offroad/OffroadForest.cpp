#include "OffroadForest.h"

#include "Async/Async.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Offroad.h"
#include "OffroadMap.h"
#include "OffroadMesh.h"
#include "OffroadStyle.h"
#include "StaticMeshAttributes.h"
#include "Tasks/Task.h"
#include "UObject/StrongObjectPtr.h"

using offroad::World;

namespace
{
	// Un epicea tout simple, de 7 m de haut pour une taille de 1 : un tronc et neuf etages de branches qui retombent.
	UStaticMesh* MakeTree(bool bNear)
	{
		FMeshDescription Shape;
		FStaticMeshAttributes Attributes(Shape);
		Attributes.Register();
		const FPolygonGroupID Group = Shape.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Arbre");
		const auto Face = [&](const FVector3f (&P)[3], const FVector3f (&N)[3], const FVector4f (&C)[3])
		{
			const bool bTurn = FVector3f::DotProduct(FVector3f::CrossProduct(P[2] - P[0], P[1] - P[0]), N[0] + N[1] + N[2]) < 0.0f;
			TArray<FVertexInstanceID, TInlineAllocator<3>> Corners;
			for (const int32 I : { 0, bTurn ? 2 : 1, bTurn ? 1 : 2 })
			{
				const FVertexID V = Shape.CreateVertex();
				Attributes.GetVertexPositions()[V] = P[I] * 100.0f;
				const FVertexInstanceID Corner = Shape.CreateVertexInstance(V);
				Attributes.GetVertexInstanceNormals()[Corner] = N[I].GetSafeNormal();
				Attributes.GetVertexInstanceTangents()[Corner] = FVector3f(1, 0, 0);
				Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
				Attributes.GetVertexInstanceColors()[Corner] = C[I];
				Attributes.GetVertexInstanceUVs().Set(Corner, 0, FVector2f::ZeroVector);
				Corners.Add(Corner);
			}
			Shape.CreatePolygon(Group, Corners);
		};
		const auto Ring = [](float I, int32 Sides, float Radius, float Z, float Turn) { const float A = 2.0f * PI * (I + Turn) / Sides; return FVector3f(Radius * FMath::Cos(A), Radius * FMath::Sin(A), Z); };
		const auto Cone = [&](int32 Sides, float Low, float High, float Radius, float Turn, const FVector4f& Dark, const FVector4f& Light)
		{
			for (int32 I = 0; I < Sides; ++I)
			{
				const FVector3f A = Ring(I, Sides, Radius, Low, Turn), B = Ring(I + 1, Sides, Radius, Low, Turn), Top(0, 0, High);
				const FVector3f NA(A.X, A.Y, 0.55f * Radius), NB(B.X, B.Y, 0.55f * Radius);
				Face({ A, B, Top }, { NA, NB, FVector3f(NA + NB) }, { Dark, Dark, Light });
				// Le dessous, sombre.
				if (bNear) { Face({ A, B, FVector3f(0, 0, Low + 0.35f) }, { FVector3f(0, 0, -1), FVector3f(0, 0, -1), FVector3f(0, 0, -1) }, { Dark * 0.5f, Dark * 0.5f, Dark * 0.35f }); }
			}
		};
		const FVector4f Dark(0.016f, 0.036f, 0.014f, 1), Light(0.045f, 0.085f, 0.030f, 1), Bark(0.085f, 0.055f, 0.036f, 1);
		if (bNear)
		{
			for (int32 I = 0; I < 6; ++I)
			{
				const FVector3f A = Ring(I, 6, 0.17f, -0.6f, 0), B = Ring(I + 1, 6, 0.17f, -0.6f, 0), C = Ring(I, 6, 0.12f, 1.9f, 0), D = Ring(I + 1, 6, 0.12f, 1.9f, 0);
				const FVector3f NA(A.X, A.Y, 0), NB(B.X, B.Y, 0);
				Face({ A, B, D }, { NA, NB, NB }, { Bark, Bark, Bark });
				Face({ A, D, C }, { NA, NB, NA }, { Bark, Bark, Bark });
			}
			// Chaque etage est une etoile : le bout des branches est clair, le creux entre elles est sombre.
			constexpr int32 Tiers = 9;
			for (int32 T = 0; T < Tiers; ++T)
			{
				const float Up = static_cast<float>(T) / (Tiers - 1), Low = 0.95f + 5.35f * Up, Radius = FMath::Lerp(1.62f, 0.26f, FMath::Pow(Up, 0.85f)), High = Low + FMath::Lerp(1.55f, 0.95f, Up);
				const int32 Arms = Up < 0.35f ? 8 : Up < 0.75f ? 7 : 5;
				const auto Dice = [T](int32 K) { return static_cast<float>(offroad::noise::Lattice(T * 31 + K, T * 7 - K * 3)); };
				const float Turn = Dice(40);
				const FVector3f Top(0, 0, High), Under(0, 0, Low + 0.32f * Radius);
				for (int32 I = 0; I < Arms; ++I)
				{
					const auto Hollow = [&](int32 K) { return Ring(K - 0.5f, Arms, Radius * (0.48f + 0.10f * Dice(20 + K % Arms)), Low + 0.20f * Radius, Turn); };
					const float Long = Radius * (0.84f + 0.34f * Dice(I));
					const FVector3f L = Hollow(I), R = Hollow(I + 1), Tip = Ring(I + 0.3f * (Dice(10 + I) - 0.5f), Arms, Long, Low - 0.16f * Long, Turn);
					const auto Lit = [&](const FVector3f& P) { return FVector3f(P.X, P.Y, 0.6f * Radius); };
					const FVector4f Deep = Dark * 0.55f, End = Light * (0.75f + 0.35f * Up), Heart = Dark * 0.8f;
					Face({ Top, L, Tip }, { Lit(Tip), Lit(L), Lit(Tip) }, { Heart, Deep, End });
					Face({ Top, Tip, R }, { Lit(Tip), Lit(Tip), Lit(R) }, { Heart, End, Deep });
					const FVector3f Down(0, 0, -1);
					Face({ L, Tip, Under }, { Down, Down, Down }, { Dark * 0.3f, Dark * 0.6f, Dark * 0.2f });
					Face({ Tip, R, Under }, { Down, Down, Down }, { Dark * 0.6f, Dark * 0.3f, Dark * 0.2f });
				}
			}
		}
		else { Cone(5, 0.6f, 4.9f, 1.35f, 0.0f, Dark * 0.7f, Dark); Cone(5, 2.9f, 7.2f, 0.88f, 0.5f, Dark * 0.9f, Light * 0.7f); }

		UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), bNear ? TEXT("ArbreProche") : TEXT("ArbreLoin"), RF_Transient);
		UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Arbre.M_Arbre"));
		if (!Look) { UE_LOG(LogOffroad, Error, TEXT("Materiau M_Arbre absent : lancer Tools/make-materials.sh")); }
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Look, TEXT("Arbre"), TEXT("Arbre")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Mesh->BuildFromMeshDescriptions({ &Shape }, Params);
		return Mesh;
	}

	UStaticMesh* TreeMesh(bool bNear)
	{
		static TStrongObjectPtr<UStaticMesh> Made[2];
		TStrongObjectPtr<UStaticMesh>& Mesh = Made[bNear ? 0 : 1];
		if (!Mesh) { Mesh.Reset(MakeTree(bNear)); }
		return Mesh.Get();
	}
}

namespace
{
	// Le sapin de dessin anime : six jupes de branches qui retombent, festonnees, claires au bout.
	// Couleurs : rouge pour la clarte, vert pour la hauteur, bleu pour le tronc.
	UStaticMesh* MakeToonTree(int32 Seed, bool bNear)
	{
		const auto Dice = [Seed](int32 K) { return static_cast<float>(offroad::noise::Lattice(Seed * 71 + K * 3, K * 7 - Seed * 13)); };
		FOffroadMesh M;
		const auto Ring = [&M](int32 Sides, float Z, TFunctionRef<FOffroadMesh::FPoint(float)> At) { const int32 First = M.Points.Num(); for (int32 I = 0; I <= Sides; ++I) { M.Points.Add(At(2.0f * UE_PI * I / Sides)); } return First; };
		const auto Join = [&M](int32 A, int32 B, int32 Sides) { for (int32 I = 0; I < Sides; ++I) { M.Quad(A + I, A + I + 1, B + I + 1, B + I); } };
		const float LeanX = 0.05f * (Dice(1) - 0.5f), LeanY = 0.05f * (Dice(2) - 0.5f);
		const int32 Tiers = bNear ? 7 : 4, Sides = bNear ? 36 : 7;
		const float Tall = 7.2f, Wide = 1.62f + 0.25f * Dice(3);
		const auto Middle = [&](float Z) { return FVector3f(LeanX * Z * Z * 0.25f, LeanY * Z * Z * 0.25f, Z); };
		if (bNear)
		{
			const auto Trunk = [&](float Z, float R) { return Ring(8, Z, [&](float A) { const FVector3f N(FMath::Cos(A), FMath::Sin(A), 0.1f); return FOffroadMesh::FPoint{ Middle(Z) + FVector3f(N.X, N.Y, 0) * R, N.GetSafeNormal(), FVector4f(0, 0, 1, 1) }; }); };
			const int32 A = Trunk(-0.8f, 0.24f), B = Trunk(1.6f, 0.15f);
			Join(A, B, 8);
		}
		for (int32 T = 0; T < Tiers; ++T)
		{
			const float Up = static_cast<float>(T) / Tiers, Next = static_cast<float>(T + 1) / Tiers;
			const float Low = 0.72f + (Tall - 1.35f) * Up, High = FMath::Min(Tall, 0.72f + (Tall - 1.35f) * Next + 0.85f);
			const float Out = Wide * FMath::Pow(1.0f - Up, 0.86f) + 0.10f;
			const int32 Arms = FMath::Max(6, 11 - T);
			const float Turn = Dice(10 + T) * 6.28f, Droop = 0.30f * Out;
			// Du haut de la jupe au bout des branches, puis dessous.
			const auto Skirt = [&](float Part, bool bUnder)
			{
				return Ring(Sides, 0, [&](float A)
				{
					const float Wave = 0.5f + 0.5f * FMath::Cos(A * Arms + Turn), Point = FMath::Pow(Wave, 0.65f);
					const float Long = Out * (0.80f + 0.20f * Point) * (0.93f + 0.14f * static_cast<float>(offroad::noise::Lattice(static_cast<int32>(A * Arms / 6.2832f + 0.5f) % Arms + T * 17, Seed)));
					const float R = FMath::Lerp(0.02f, Long, FMath::Pow(Part, 0.92f));
					// Le dessous est presque plat : il ne doit jamais traverser le dessus.
					const float Z = bUnder && Part < 1.0f ? Low - 0.4f * Droop : FMath::Lerp(High, Low, FMath::Pow(Part, 0.78f)) - Droop * FMath::Pow(Part, 3.0f) * (0.35f + 0.65f * Point);
					FVector3f N(FMath::Cos(A), FMath::Sin(A), 0.0f);
					const FVector3f At = Middle(Z) + FVector3f(N.X, N.Y, 0) * R;
					N.Z = bUnder ? -1.2f : 0.55f + 0.35f * Part;
					const float Lit = bUnder ? 0.0f : 0.12f + 0.88f * Part * (0.45f + 0.55f * Point);
					return FOffroadMesh::FPoint{ At, N.GetSafeNormal(), FVector4f(Lit, Up, 0, 1) };
				});
			};
			const int32 Rows = bNear ? 5 : 2;
			int32 Last = Skirt(0.0f, false);
			for (int32 Row = 1; Row <= Rows; ++Row) { const int32 Now = Skirt(static_cast<float>(Row) / Rows, false); Join(Last, Now, Sides); Last = Now; }
			if (bNear) { const int32 Rim = Skirt(1.0f, true), Core = Skirt(0.30f, true); Join(Rim, Core, Sides); }
		}
		return M.Make(TEXT("Sapin"), OffroadStyle::Material(TEXT("Arbre")));
	}

	// Le sapin realiste vu de loin : son portrait sur trois plans qui se croisent. Cote et place des images : voir OffroadPortraitTest.
	UStaticMesh* MakePortrait(int32 Kind, double Frame)
	{
		FOffroadMesh M;
		for (int32 Turn = 0; Turn < OffroadTrees::Turns; ++Turn)
		{
			const float A = UE_PI * Turn / OffroadTrees::Turns, Size = static_cast<float>(Frame);
			const FVector3f Fore(FMath::Cos(A), FMath::Sin(A), 0), Right(-Fore.Y, Fore.X, 0);
			const int32 Tile = Kind * OffroadTrees::Turns + Turn, First = M.Points.Num();
			for (int32 I = 0; I < 2; ++I)
			{
				for (int32 J = 0; J < 2; ++J)
				{
					M.Add(Right * ((I - 0.5f) * 0.5f * Size) + FVector3f(0, 0, J * Size), Fore, FVector4f(1, 1, 1, 1),
						FVector2f(static_cast<float>(Tile % OffroadTrees::Columns + I) / OffroadTrees::Columns, static_cast<float>(Tile / OffroadTrees::Columns + 1 - J) / OffroadTrees::Rows));
				}
			}
			M.Quad(First, First + 2, First + 3, First + 1);
		}
		return M.Make(TEXT("SapinLoin"), OffroadStyle::Material(TEXT("Arbre")));
	}

	struct FKindSet { TArray<OffroadTrees::FKind> All; TArray<TStrongObjectPtr<UStaticMesh>> Keep; };
	FKindSet MakeKinds(bool bNear, const FKindSet* Close = nullptr)
	{
		FKindSet Set;
		const auto Add = [&Set](UStaticMesh* Mesh, double HighM, const FVector& Middle, double WideM = 1.6) { if (Mesh) { Set.All.Add({ Mesh, HighM, Middle, WideM }); Set.Keep.Emplace(Mesh); } };
		if (OffroadStyle::IsReal() && !bNear && Close && Close->All.Num() == 6)
		{
			for (int32 I = 0; I < Close->All.Num(); ++I)
			{
				OffroadTrees::FKind Whole = Close->All[I];
				if (const int32 Low = OffroadTrees::SkirtOf(I); Low >= 0) { Whole.WideM = FMath::Max(Whole.WideM, Close->All[Low].WideM * Whole.HighM * 0.55 / Close->All[Low].HighM); }
				Add(MakePortrait(I, OffroadTrees::FrameM(Whole)), Whole.HighM, FVector::ZeroVector, Whole.WideM);
			}
		}
		else if (OffroadStyle::IsReal())
		{
			// Trois grands sapins, puis trois jeunes. Nanite s'occupe des details selon la distance.
			for (const TCHAR* Name : { TEXT("fir_tree_01/fir_tree_01_2k_fir_tree_01_a_LOD0"), TEXT("fir_tree_01/fir_tree_01_2k_fir_tree_01_b_LOD0"), TEXT("fir_tree_01/fir_tree_01_2k_fir_tree_01_c_LOD0"),
				TEXT("fir_sapling_medium/fir_sapling_medium_1k_fir_sapling_medium_a_LOD0"), TEXT("fir_sapling_medium/fir_sapling_medium_1k_fir_sapling_medium_b_LOD0"), TEXT("fir_sapling_medium/fir_sapling_medium_1k_fir_sapling_medium_c_LOD0") })
			{
				if (UStaticMesh* Mesh = OffroadStyle::Scan(Name)) { const FBoxSphereBounds Box = Mesh->GetBounds(); UE_LOG(LogOffroad, Display, TEXT("%s : %.1f m de haut, branches a %.1f m"), Name, (Box.Origin.Z + Box.BoxExtent.Z) * 0.01, 0.005 * (Box.BoxExtent.X + Box.BoxExtent.Y)); Add(Mesh, (Box.Origin.Z + Box.BoxExtent.Z) * 0.01, FVector(Box.Origin.X, Box.Origin.Y, 0) * 0.01, 0.01 * FMath::Max(Box.BoxExtent.X, Box.BoxExtent.Y)); }
			}
		}
		else if (OffroadStyle::IsToon()) { for (int32 I = 0; I < 3; ++I) { Add(MakeToonTree(I + 1, bNear), 7.2, FVector::ZeroVector); } }
		if (Set.All.IsEmpty()) { Add(TreeMesh(bNear), 7.0, FVector::ZeroVector); }
		return Set;
	}
}

TConstArrayView<OffroadTrees::FKind> OffroadTrees::Kinds(bool bNear)
{
	static const FKindSet Close = MakeKinds(true), Far = MakeKinds(false, &Close);
	return (bNear ? Close : Far).All;
}

int32 OffroadTrees::SkirtOf(int32 Kind) { return OffroadStyle::IsReal() && Kind < 3 ? 3 + Kind % 2 : -1; }

FOffroadTree OffroadTrees::Skirt(const FOffroadTree& Tree) { return { Tree.At, Tree.Size * 0.55f, Tree.Yaw + 77.0f }; }

double OffroadTrees::FrameM(const FKind& Kind) { return FMath::Max(1.03 * Kind.HighM, 4.2 * Kind.WideM); }

int32 OffroadTrees::KindOf(const FOffroadTree& Tree)
{
	const int32 Luck = static_cast<int32>(Tree.Yaw * 7.0f);
	if (!OffroadStyle::IsReal()) { return Luck % 3; }
	// Chaque scan reste pres de sa vraie taille : un jeune sapin agrandi trois fois aurait des aiguilles de geant.
	const float High = Tree.Size * 8.75f;
	if (High < 9.5f) { return 3 + Luck % 3; }
	return High < 13.5f && Luck / 3 % 4 ? 3 + Luck % 2 : Luck % 3;
}

FTransform OffroadTrees::Place(const FOffroadTree& Tree, const FKind& Kind)
{
	const FRotator Turn(0, Tree.Yaw, 0);
	const double Scale = Tree.Size * 7.0 * (OffroadStyle::IsReal() ? 1.25 : 1.0) / Kind.HighM;
	return FTransform(Turn, (Tree.At - Turn.RotateVector(Kind.Middle * Scale)) * 100.0, FVector(Scale));
}

void OffroadTrees::In(const FIntPoint& Cell, TArray<FOffroadTree>& Out)
{
	const World& Map = OffroadMap::World();
	Out.Reset();
	if (!Map.IsLoaded()) { return; }
	constexpr int32 Sites = 6;
	constexpr double Every = 32.0 / Sites;
	for (int32 I = 0; I < Sites; ++I)
	{
		for (int32 J = 0; J < Sites; ++J)
		{
			const int64 SX = static_cast<int64>(Cell.X) * Sites + I, SY = static_cast<int64>(Cell.Y) * Sites + J;
			const auto Dice = [&](int64 K) { return offroad::noise::Lattice(SX * 11 + K, SY * 13 - K * 5); };
			const double X = (SX + Dice(1)) * Every, Y = (SY + Dice(2)) * Every;
			const double Dense = Map.ForestAt(X, Y);
			if (Dense < 0.12 || Dice(3) > Dense * 0.92) { continue; }
			// Le terrain d'essai a ses propres arbres, et rien ne cache la vue devant son banc.
			if (offroad::valley::Outside(X, Y) < 3.0 || (offroad::valley::OnTestGround && X > 285.0 && X < 420.0 && FMath::Abs(Y) < 110.0)) { continue; }
			const offroad::TrailSpot Piste = Map.NearPiste(X, Y);
			// Un vrai sentier se faufile entre les troncs, bordes de sapins plus jeunes : les branches des grands pendraient en travers.
			const bool bHike = Piste.Kind == offroad::PathKind::Hike;
			if (Piste.Off < Piste.Half + (bHike ? 1.0 : Piste.Kind == offroad::PathKind::Forest ? 1.9 : 2.2) || Map.NearBisse(X, Y).Off < 1.9) { continue; }
			const offroad::WaterSpot Water = Map.WaterAt(X, Y);
			if (Water.Found && (Water.Lake || Water.Off < Water.HalfWidth + 2.5)) { continue; }
			const double H = Map.HeightM(X, Y);
			const double RiseX = Map.PreparedM(X + 3.0, Y) - Map.PreparedM(X - 3.0, Y), RiseY = Map.PreparedM(X, Y + 3.0) - Map.PreparedM(X, Y - 3.0);
			if (FMath::Max(FMath::Abs(RiseX), FMath::Abs(RiseY)) > 7.8) { continue; }
			// Plus petits pres de la limite des arbres.
			const double High = 1.0 - 0.5 * offroad::noise::Smooth(1900.0, 2300.0, H + World::GarageAltM);
			double Size = FMath::Lerp(1.15, 2.4, FMath::Square(Dice(4))) * High;
			if (bHike) { Size = FMath::Min(Size, (Piste.Off - Piste.Half + 0.35) / 2.6); }
			// Dans une pente, le pied s'enfonce : sinon ses racines flotteraient cote vallee.
			const double Sunk = 0.15 + 0.32 * Size * FMath::Min(1.2, FVector2D(RiseX, RiseY).Size() / 6.0);
			Out.Add({ FVector(X, Y, H - Sunk), static_cast<float>(Size), static_cast<float>(Dice(5) * 360.0) });
		}
	}
}

UInstancedStaticMeshComponent* OffroadTrees::AddMeshes(AActor* Owner, bool bNear)
{
	UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(Owner);
	Mesh->SetStaticMesh(Kinds(bNear)[0].Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(bNear);
	OffroadStyle::KeepOutOfLighting(Mesh);
	Mesh->SetupAttachment(Owner->GetRootComponent());
	Mesh->RegisterComponent();
	return Mesh;
}

AOffroadForest::AOffroadForest()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	PrimaryActorTick.bCanEverTick = true;
}

int32 AOffroadForest::TreeCount() const
{
	int32 Count = 0;
	for (const auto& Pair : Patches) { Count += Pair.Value.Trees.Num(); }
	return Count;
}

namespace
{
	// Ce que chaque arbre dit a son materiau : sa teinte, sa distance de bascule, son pied en metres.
	constexpr int32 Says = 5;
	void Say(const FOffroadTree& Tree, TArray<float>& Out) { Out.Append({ Tree.Yaw / 360.0f, static_cast<float>(AOffroadForest::SwitchM(Tree)), static_cast<float>(Tree.At.X), static_cast<float>(Tree.At.Y), static_cast<float>(Tree.At.Z) }); }
}

UInstancedStaticMeshComponent* AOffroadForest::Take(UStaticMesh* Mesh, bool bNear)
{
	UInstancedStaticMeshComponent* One = nullptr;
	if (Free.Num() > 0) { One = Free.Pop(); }
	else { One = OffroadTrees::AddMeshes(this, bNear); Meshes.Add(One); if (OffroadStyle::IsReal()) { One->SetNumCustomDataFloats(Says); } }
	One->SetStaticMesh(Mesh);
	One->SetCastShadow(bNear || OffroadStyle::IsReal());
	return One;
}

void AOffroadForest::Hide(FPatch& Patch)
{
	for (TArray<UInstancedStaticMeshComponent*>* Some : { &Patch.Shown, &Patch.Scans })
	{
		for (UInstancedStaticMeshComponent* Mesh : *Some) { if (Mesh) { Mesh->ClearInstances(); Free.Add(Mesh); } }
		Some->Reset();
	}
	Patch.Seen.Reset();
	Patch.bShown = Patch.bScans = false;
}

void AOffroadForest::Show(FPatch& Patch, bool bNear)
{
	Hide(Patch);
	const bool bReal = OffroadStyle::IsReal();
	const TConstArrayView<OffroadTrees::FKind> Kinds = OffroadTrees::Kinds(bNear && !bReal);
	TArray<TArray<FTransform>, TInlineAllocator<8>> Places;
	TArray<TArray<float>, TInlineAllocator<8>> Words;
	TArray<TArray<int32>, TInlineAllocator<8>> Whose;
	Places.SetNum(Kinds.Num()); Words.SetNum(Kinds.Num()); Whose.SetNum(Kinds.Num());
	for (int32 I = 0; I < Patch.Trees.Num(); ++I)
	{
		const FOffroadTree& Tree = Patch.Trees[I];
		const int32 Kind = OffroadTrees::KindOf(Tree) % Kinds.Num();
		Places[Kind].Add(OffroadTrees::Place(Tree, Kinds[Kind]));
		if (bReal) { Say(Tree, Words[Kind]); Whose[Kind].Add(I); }
	}
	Patch.Shown.SetNumZeroed(Kinds.Num());
	if (bReal) { Patch.Seen.SetNum(Patch.Trees.Num()); }
	for (int32 Kind = 0; Kind < Kinds.Num(); ++Kind)
	{
		if (Places[Kind].IsEmpty()) { continue; }
		UInstancedStaticMeshComponent* Mesh = Patch.Shown[Kind] = Take(Kinds[Kind].Mesh, bNear);
		if (!bReal) { Mesh->AddInstances(Places[Kind], false, true); continue; }
		const TArray<FPrimitiveInstanceId> Ids = Mesh->AddInstancesById(Places[Kind], true, false);
		Mesh->SetCustomDataById(Ids, Words[Kind]);
		for (int32 K = 0; K < Ids.Num(); ++K) { Patch.Seen[Whose[Kind][K]].Portrait = Ids[K]; }
	}
	Patch.bNear = bNear;
	Patch.bShown = true;
}

void AOffroadForest::Follow(FPatch& Patch, const FVector& Eye)
{
	const TConstArrayView<OffroadTrees::FKind> Near = OffroadTrees::Kinds(true), Far = OffroadTrees::Kinds(false);
	// Unreal recalcule l'ombre de tout un dessin des qu'un de ses arbres change : un dessin par carre, et des changements par lots.
	// Rien ne bouge tant qu'aucun arbre n'est presse. Sinon, le lot prend aussi ceux qui le seraient bientot.
	const auto Wants = [&Eye](const FOffroadTree& Tree, const FSeen& Seen, double EarlyM, double LateM)
	{
		const double Past = FVector::Distance(Tree.At, Eye) - SwitchM(Tree);
		return TPair<bool, bool>(Past < 0.5 * FadeM + (Seen.Scan.IsValid() ? LateM : EarlyM), Past > -0.5 * FadeM - (Seen.Portrait.IsValid() ? LateM : EarlyM));
	};
	bool bPressed = false;
	for (int32 I = 0; I < Patch.Trees.Num() && !bPressed; ++I)
	{
		const TPair<bool, bool> Want = Wants(Patch.Trees[I], Patch.Seen[I], 1.5, 14.0);
		bPressed = Want.Key != Patch.Seen[I].Scan.IsValid() || Want.Value != Patch.Seen[I].Portrait.IsValid();
	}
	if (!bPressed) { return; }
	const auto Drawn = [this, &Patch, &Near](int32 Kind)
	{
		if (Patch.Scans.IsEmpty()) { Patch.Scans.SetNumZeroed(Near.Num()); }
		if (!Patch.Scans[Kind]) { Patch.Scans[Kind] = Take(Near[Kind].Mesh, true); }
		return Patch.Scans[Kind];
	};
	const auto Put = [](UInstancedStaticMeshComponent* Mesh, const FTransform& Place, const FOffroadTree& Tree)
	{
		TArray<float> Words;
		Say(Tree, Words);
		const FPrimitiveInstanceId Id = Mesh->AddInstanceById(Place, true);
		Mesh->SetCustomDataById(Id, Words);
		return Id;
	};
	const auto Drop = [](UInstancedStaticMeshComponent* Mesh, FPrimitiveInstanceId& Id) { if (Id.IsValid()) { Mesh->RemoveInstanceById(Id); Id = FPrimitiveInstanceId(); } };
	Patch.bScans = false;
	for (int32 I = 0; I < Patch.Trees.Num(); ++I)
	{
		const FOffroadTree& Tree = Patch.Trees[I];
		FSeen& Seen = Patch.Seen[I];
		// L'arbre est deja la quand son fondu commence, et ne clignote pas si l'on s'arrete a la limite.
		const auto [bScan, bPortrait] = Wants(Tree, Seen, 8.0, 10.0);
		Patch.bScans |= bScan;
		if (bScan == Seen.Scan.IsValid() && bPortrait == Seen.Portrait.IsValid()) { continue; }
		const int32 Kind = OffroadTrees::KindOf(Tree) % Near.Num(), Low = OffroadTrees::SkirtOf(Kind);
		if (bScan && !Seen.Scan.IsValid())
		{
			Seen.Scan = Put(Drawn(Kind), OffroadTrees::Place(Tree, Near[Kind]), Tree);
			if (Low >= 0 && Low < Near.Num()) { Seen.Low = Put(Drawn(Low), OffroadTrees::Place(OffroadTrees::Skirt(Tree), Near[Low]), Tree); }
		}
		if (!bScan && Seen.Scan.IsValid()) { Drop(Patch.Scans[Kind], Seen.Scan); if (Seen.Low.IsValid()) { Drop(Patch.Scans[Low], Seen.Low); } }
		if (bPortrait && !Seen.Portrait.IsValid()) { Seen.Portrait = Put(Patch.Shown[Kind], OffroadTrees::Place(Tree, Far[Kind]), Tree); }
		if (!bPortrait) { Drop(Patch.Shown[Kind], Seen.Portrait); }
	}
	// Plus aucun sapin detaille ici : ses dessins vides servent ailleurs.
	if (!Patch.bScans)
	{
		for (UInstancedStaticMeshComponent* Mesh : Patch.Scans) { if (Mesh) { Mesh->ClearInstances(); Free.Add(Mesh); } }
		Patch.Scans.Reset();
	}
}

int32 AOffroadForest::WrongCount(int32& ScanCount, int32& Both) const
{
	ScanCount = Both = 0;
	int32 Wrong = 0, Low = 0, Drawn = 0;
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (!OffroadStyle::IsReal() || !Local || !Local->PlayerCameraManager) { return 0; }
	const FVector Eye = Local->PlayerCameraManager->GetCameraLocation() * 0.01;
	for (const auto& Pair : Patches)
	{
		const FPatch& Patch = Pair.Value;
		if (!Patch.bShown) { continue; }
		int32 Portraits = 0, Expected = 0;
		for (int32 I = 0; I < Patch.Trees.Num(); ++I)
		{
			const FSeen& Seen = Patch.Seen[I];
			const double Past = FVector::Distance(Patch.Trees[I].At, Eye) - SwitchM(Patch.Trees[I]);
			const bool bScan = Seen.Scan.IsValid(), bPortrait = Seen.Portrait.IsValid();
			ScanCount += bScan; Low += Seen.Low.IsValid(); Both += bScan && bPortrait; Expected += bPortrait;
			Wrong += (Past < 0.5 * FadeM && !bScan) || (Past > -0.5 * FadeM && !bPortrait) || (Past > 0.5 * FadeM + 16.0 && bScan) || (Past < -0.5 * FadeM - 16.0 && bPortrait);
		}
		for (const UInstancedStaticMeshComponent* Mesh : Patch.Shown) { Portraits += Mesh ? Mesh->GetInstanceCount() : 0; }
		Wrong += FMath::Abs(Portraits - Expected);
		for (const UInstancedStaticMeshComponent* Mesh : Patch.Scans) { Drawn += Mesh ? Mesh->GetInstanceCount() : 0; }
	}
	return Wrong + FMath::Abs(Drawn - ScanCount - Low);
}

void AOffroadForest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (!Local || !Local->PlayerCameraManager || !FApp::CanEverRender()) { return; }
	const FVector Head = Local->PlayerCameraManager->GetCameraLocation() * 0.01;
	const FVector2D Eye = FVector2D(Local->PlayerCameraManager->GetCameraLocation()) * 0.01;
	const auto Away = [&](const FIntPoint& At) { return FVector2D::Distance(Eye, (FVector2D(At.X, At.Y) + 0.5) * PatchM); };
	const double Above = FMath::Max(0.0, Local->PlayerCameraManager->GetCameraLocation().Z * 0.01 - OffroadMap::World().HeightM(Eye.X, Eye.Y));

	// Les plus proches d'abord.
	const FIntPoint Here(FMath::FloorToInt32(Eye.X / PatchM), FMath::FloorToInt32(Eye.Y / PatchM));
	constexpr int32 Reach = static_cast<int32>(FarM / PatchM) + 1;
	for (int32 Ring = 0; Ring <= Reach && Waiting < 8; ++Ring)
	{
		for (int32 X = -Ring; X <= Ring && Waiting < 8; ++X)
		{
			for (int32 Y = -Ring; Y <= Ring && Waiting < 8; Y += (FMath::Abs(X) == Ring ? 1 : FMath::Max(1, 2 * Ring)))
			{
				const FIntPoint At = Here + FIntPoint(X, Y);
				if (Patches.Contains(At) || Away(At) > FarM) { continue; }
				Patches.Add(At);
				++Waiting;
				TWeakObjectPtr<AOffroadForest> Self(this);
				UE::Tasks::Launch(UE_SOURCE_LOCATION, [Self, At]
				{
					TArray<FOffroadTree> All, Trees;
					constexpr int32 Side = static_cast<int32>(PatchM / 32.0);
					for (int32 I = 0; I < Side; ++I)
					{
						for (int32 J = 0; J < Side; ++J)
						{
							OffroadTrees::In(FIntPoint(At.X * Side + I, At.Y * Side + J), Trees);
							All.Append(Trees);
						}
					}
					AsyncTask(ENamedThreads::GameThread, [Self, At, All = MoveTemp(All)]() mutable
					{
						AOffroadForest* Forest = Self.Get();
						if (!Forest) { return; }
						--Forest->Waiting;
						if (FPatch* Patch = Forest->Patches.Find(At)) { Patch->Trees = MoveTemp(All); Patch->bReady = true; }
					});
				}, UE::Tasks::ETaskPriority::BackgroundLow);
			}
		}
	}

	bComplete = Waiting == 0;
	int32 Budget = 3;
	const bool bReal = OffroadStyle::IsReal();
	for (auto It = Patches.CreateIterator(); It; ++It)
	{
		FPatch& Patch = It.Value();
		const FIntPoint At = It.Key();
		const double Far = Away(At) + Above;
		if (Patch.bReady && Away(At) > FarM + PatchM) { Hide(Patch); It.RemoveCurrent(); continue; }
		if (!Patch.bReady || Patch.Trees.IsEmpty()) { continue; }
		const bool bNear = !bReal && (Far < NearM || (Patch.bNear && Far < NearM + 40.0));
		if (!Patch.bShown || bNear != Patch.bNear)
		{
			if (Budget-- <= 0) { bComplete = false; continue; }
			Show(Patch, bNear);
			bComplete = false;
		}
		if (bReal && (Patch.bScans || Away(At) < LastM + FadeM + 0.71 * PatchM)) { Follow(Patch, Head); }
	}
}
