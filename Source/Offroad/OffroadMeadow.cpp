#include "OffroadMeadow.h"

#include "Async/Async.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OffroadMap.h"
#include "OffroadMesh.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"
#include "Tasks/Task.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	constexpr double PatchM = 16.0;

	struct FPlant { TStrongObjectPtr<UStaticMesh> Mesh; FVector Middle; double Share, Low, High; };
	struct FGarden { TArray<FPlant> Plants; int32 Sites = 30; double ReachM = 48.0; TArray<FPlant> Rocks;
		// L'aspect des pierres : la poussiere claire des pistes, la mousse des bois, le gris d'un pierrier.
		static constexpr int32 Looks = 3;
		TStrongObjectPtr<UMaterialInstanceDynamic> Look[Looks];
		TArray<FPlant> Roots;
		// Les petits cailloux des routes d'essai, en deux aspects : poussiere des pistes, terre des bois.
		// Et en trois tailles : les plus petits s'effacent les premiers en s'eloignant, sans ligne visible.
		static constexpr int32 FineLooks = 2, FineSizes = 3;
		static double FineReachM(int32 Size) { return Size == 0 ? 21.0 : Size == 1 ? 31.0 : 0.0; }
		int32 RockAt() const { return Plants.Num(); }
		int32 RootAt() const { return RockAt() + Looks * Rocks.Num(); }
		int32 FineAt() const { return RootAt() + Roots.Num(); }
		int32 Kinds() const { return FineAt() + FineSizes * FineLooks * Rocks.Num(); }
	};

	// Ce que les roues ont creuse dans un carre d'herbe, un point tous les 10 cm. Vide la ou personne n'est passe.
	struct FDug
	{
		static constexpr int32 Tiles = static_cast<int32>(PatchM / offroad::GroundField::TileM), Wide = offroad::GroundField::CoarseNodes + 3;
		TArray<float> Depth[Tiles * Tiles];
		// X et Y en metres depuis le coin du carre.
		double At(double X, double Y) const
		{
			const int32 TX = FMath::Clamp(static_cast<int32>(X / offroad::GroundField::TileM), 0, Tiles - 1), TY = FMath::Clamp(static_cast<int32>(Y / offroad::GroundField::TileM), 0, Tiles - 1);
			const TArray<float>& D = Depth[TX * Tiles + TY];
			if (D.IsEmpty()) { return 0.0; }
			const double GX = FMath::Clamp((X - TX * offroad::GroundField::TileM) * 10.0 + 1.0, 0.0, Wide - 1.001), GY = FMath::Clamp((Y - TY * offroad::GroundField::TileM) * 10.0 + 1.0, 0.0, Wide - 1.001);
			const int32 I = static_cast<int32>(GX), J = static_cast<int32>(GY);
			// CopyTile range les lignes selon Y.
			const auto Read = [&](int32 A, int32 B) { return static_cast<double>(D[B * Wide + A]); };
			return FMath::Lerp(FMath::Lerp(Read(I, J), Read(I + 1, J), GX - I), FMath::Lerp(Read(I, J + 1), Read(I + 1, J + 1), GX - I), GY - J);
		}
	};

	// Une touffe : des brins larges qui se courbent. Rouge : hauteur le long du brin.
	UStaticMesh* MakeTuft(int32 Seed)
	{
		const auto Dice = [Seed](int32 K) { return static_cast<float>(offroad::noise::Lattice(Seed * 53 + K * 5, K * 11 - Seed)); };
		FOffroadMesh M;
		const FVector3f Up(0, 0, 1);
		for (int32 B = 0; B < 11; ++B)
		{
			const float Angle = 2.4f * B + Dice(B), Away = 0.15f * FMath::Sqrt(Dice(B + 20)), High = 0.17f + 0.21f * Dice(B + 40), Lean = 0.07f + 0.17f * Dice(B + 60), Wide = 0.017f + 0.010f * Dice(B + 80);
			const FVector3f Way(FMath::Cos(Angle), FMath::Sin(Angle), 0), Side(-Way.Y, Way.X, 0);
			const FVector3f Foot = FVector3f(FMath::Cos(Angle * 1.7f), FMath::Sin(Angle * 1.7f), 0) * Away;
			constexpr int32 Steps = 4;
			int32 Last = -1;
			for (int32 I = 0; I <= Steps; ++I)
			{
				const float T = static_cast<float>(I) / Steps;
				const FVector3f At = Foot + Way * (Lean * T * T) + Up * (High * (T - 0.18f * T * T) - 0.05f * (1.0f - T));
				const float Half = Wide * (1.0f - 0.94f * T * T);
				const int32 L = M.Add(At - Side * Half, Up, FVector4f(T, 0, 0, 1)), R = M.Add(At + Side * Half, Up, FVector4f(T, 0, 0, 1));
				if (Last >= 0) { M.Corners.Append({ Last, Last + 1, R, Last, R, L }); }
				Last = L;
			}
		}
		return M.Make(TEXT("Touffe"), OffroadStyle::Material(TEXT("Herbe")));
	}

	UStaticMesh* MakeFlower()
	{
		FOffroadMesh M;
		const FVector3f Up(0, 0, 1);
		for (int32 F = 0; F < 3; ++F)
		{
			const auto Dice = [F](int32 K) { return static_cast<float>(offroad::noise::Lattice(F * 37 + K, K * 3 + F)); };
			const FVector3f Foot(0.16f * (Dice(1) - 0.5f), 0.16f * (Dice(2) - 0.5f), 0), Head = Foot + FVector3f(0.05f * (Dice(3) - 0.5f), 0.05f * (Dice(4) - 0.5f), 0.24f + 0.12f * Dice(5));
			for (int32 Turn = 0; Turn < 2; ++Turn)
			{
				const FVector3f Side = Turn ? FVector3f(0.006f, 0, 0) : FVector3f(0, 0.006f, 0);
				const int32 A = M.Add(Foot - Side, Up, FVector4f(0.1f, 0, 0, 1)), B = M.Add(Foot + Side, Up, FVector4f(0.1f, 0, 0, 1)), C = M.Add(Head + Side, Up, FVector4f(0.7f, 0, 0, 1)), D = M.Add(Head - Side, Up, FVector4f(0.7f, 0, 0, 1));
				M.Corners.Append({ A, B, C, A, C, D });
			}
			const int32 Heart = M.Add(Head + Up * 0.012f, Up, FVector4f(0.9f, 1, 1, 1));
			for (int32 P = 0; P < 6; ++P)
			{
				const auto On = [&](float Angle, float Far, float Rise, float Core) { return M.Add(Head + FVector3f(FMath::Cos(Angle) * Far, FMath::Sin(Angle) * Far, Rise), Up, FVector4f(0.9f, Core, 1, 1)); };
				const float A = 1.0472f * P + Dice(6);
				const int32 L = On(A - 0.42f, 0.030f, 0.010f, 0), T = On(A, 0.046f, 0.016f, 0), R = On(A + 0.42f, 0.030f, 0.010f, 0);
				M.Corners.Append({ Heart, L, T, Heart, T, R });
				const int32 CL = On(A - 0.53f, 0.013f, 0.018f, 1), CR = On(A + 0.53f, 0.013f, 0.018f, 1), Top = On(A, 0.0f, 0.022f, 1);
				M.Corners.Append({ Top, CL, CR });
			}
		}
		return M.Make(TEXT("Fleur"), OffroadStyle::Material(TEXT("Herbe")));
	}

	// Une racine : la meme courbe que celle que sentent les roues.
	UStaticMesh* MakeRoot(int32 Shape, UMaterialInterface* Bark)
	{
		using offroad::Root;
		FOffroadMesh M;
		constexpr int32 Rings = 22, Sides = 9;
		for (int32 I = 0; I <= Rings; ++I)
		{
			const double U = 2.0 * I / Rings - 1.0, E = 0.01;
			const FVector3f Fore = FVector3f(static_cast<float>(2.0 * E * Root::HalfM), static_cast<float>(Root::SideM(U + E, Shape) - Root::SideM(U - E, Shape)), static_cast<float>(Root::RiseM(U + E) - Root::RiseM(U - E))).GetSafeNormal();
			const FVector3f Side = FVector3f::CrossProduct(FVector3f(0, 0, 1), Fore).GetSafeNormal(), Up = FVector3f::CrossProduct(Fore, Side);
			for (int32 J = 0; J <= Sides; ++J)
			{
				const float Angle = 2.0f * UE_PI * J / Sides;
				const FVector3f Out = Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
				// Un peu noueuse.
				const float Thick = static_cast<float>(Root::ThickM(U) * (0.90 + 0.20 * offroad::noise::Value(U * 7.0 + Shape * 9.0, (J % Sides) * 0.8)));
				M.Add(FVector3f(static_cast<float>(U * Root::HalfM), static_cast<float>(Root::SideM(U, Shape)), static_cast<float>(Root::RiseM(U))) + Out * Thick, Out, FVector4f(1, 1, 1, 1), FVector2f(0.5f * J / Sides, static_cast<float>(1.3 * U)));
			}
		}
		for (int32 I = 0; I < Rings; ++I) { for (int32 J = 0; J < Sides; ++J) { const int32 A = I * (Sides + 1) + J; M.Quad(A, A + 1, A + Sides + 2, A + Sides + 1); } }
		return M.Make(TEXT("Racine"), Bark);
	}

	const FGarden& Garden()
	{
		static const FGarden Made = []
		{
			FGarden G;
			const auto Add = [&G](UStaticMesh* Mesh, double Share, double Low, double High)
			{
				if (!Mesh) { return; }
				const FBoxSphereBounds Box = Mesh->GetBounds();
				G.Plants.Add({ TStrongObjectPtr<UStaticMesh>(Mesh), FVector(Box.Origin.X, Box.Origin.Y, 0), Share, Low, High });
			};
			if (OffroadStyle::IsToon())
			{
				G.Sites = 36;
				// Sans ces pierres, la jeep sauterait sur des bosses invisibles.
				for (int32 I = 0; I < 4; ++I) { UStaticMesh* Mesh = FOffroadMesh::Rock(I + 3, 3, 16.0f).Make(TEXT("Rocher"), OffroadStyle::Material(TEXT("Pierre"))); G.Rocks.Add({ TStrongObjectPtr<UStaticMesh>(Mesh), Mesh->GetBounds().Origin, 1.0, 1.0, 1.0 }); }
				for (int32 I = 0; I < 3; ++I) { Add(MakeTuft(I + 1), 0.31, 0.75, 1.45); }
				Add(MakeFlower(), 0.07, 1.1, 1.7);
			}
			else
			{
				G.Sites = 92;
				G.ReachM = 44.0;
				const auto Grass = [](const TCHAR* Name) { return OffroadStyle::Scan(*FString::Printf(TEXT("grass_medium_01/grass_medium_01_2k_grass_medium_01_%s_LOD0"), Name)); };
				Add(Grass(TEXT("large_a")), 0.20, 1.2, 2.1);
				Add(Grass(TEXT("large_b")), 0.18, 1.2, 2.1);
				Add(Grass(TEXT("mid_a")), 0.20, 1.1, 1.9);
				Add(Grass(TEXT("mid_b")), 0.18, 1.1, 1.9);
				Add(Grass(TEXT("tall_a")), 0.08, 1.0, 1.6);
				Add(OffroadStyle::Scan(TEXT("grass_medium_02/grass_medium_02_2k_grass_medium_02_a")), 0.12, 0.8, 1.3);
				Add(OffroadStyle::Scan(TEXT("dandelion_01/dandelion_01_2k_dandelion_01_a_LOD0")), 0.02, 0.9, 1.4);
				Add(OffroadStyle::Scan(TEXT("celandine_01/celandine_01_2k_celandine_01_a_LOD0")), 0.02, 0.9, 1.4);
				for (const TCHAR* Name : { TEXT("rock01"), TEXT("rock03"), TEXT("rock04"), TEXT("rock06") })
				{
					if (UStaticMesh* Mesh = OffroadStyle::Scan(*FString::Printf(TEXT("rock_moss_set_01/rock_moss_set_01_2k_rock_moss_set_01_%s"), Name))) { G.Rocks.Add({ TStrongObjectPtr<UStaticMesh>(Mesh), Mesh->GetBounds().Origin, 1.0, 1.0, 1.0 }); }
				}
				if (G.Rocks.Num() > 0)
				{
					const FLinearColor Tints[] = { FLinearColor(5.0f, 4.7f, 4.1f, 0.30f), FLinearColor(4.6f, 4.4f, 4.0f, 0.30f), FLinearColor(2.6f, 2.62f, 2.65f, 0.12f) };
					for (int32 I = 0; I < FGarden::Looks; ++I)
					{
						G.Look[I].Reset(UMaterialInstanceDynamic::Create(G.Rocks[0].Mesh->GetMaterial(0), GetTransientPackage()));
						G.Look[I]->SetVectorParameterValue(TEXT("Teinte"), Tints[I]);
						// Les pierres prises dans un chemin ont la couleur de sa terre a cet endroit.
						G.Look[I]->SetScalarParameterValue(TEXT("Sol"), I == 0 ? 0.85f : I == 1 ? 0.45f : 0.0f);
					}
				}
			}
			UMaterialInterface* Bark = OffroadStyle::IsToon() ? OffroadStyle::Material(TEXT("Arbre")) : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Decor/fir_tree_01/MI_fir_tree_01_bark.MI_fir_tree_01_bark"));
			if (OffroadStyle::IsReal() && Bark)
			{
				// Du bois mouille et terreux, bien plus sombre qu'un tronc au soleil.
				UMaterialInstanceDynamic* Damp = UMaterialInstanceDynamic::Create(Bark, GetTransientPackage());
				Damp->SetVectorParameterValue(TEXT("Teinte"), FLinearColor(0.62f, 0.50f, 0.39f, 0.9f));
				Bark = Damp;
			}
			for (int32 I = 0; I < 3; ++I) { G.Roots.Add({ TStrongObjectPtr<UStaticMesh>(MakeRoot(I, Bark)), FVector::ZeroVector, 1.0, 1.0, 1.0 }); }
			return G;
		}();
		return Made;
	}
}

AOffroadMeadow::AOffroadMeadow()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	PrimaryActorTick.bCanEverTick = true;
}

// Ce que les roues ont creuse dans ce carre, si Out est donne. Rend un nombre qui change a chaque nouvelle trace.
static uint32 ReadMarks(const AOffroadTerrain& Terrain, const FIntPoint& At, FDug* Out)
{
	uint32 Sum = 0;
	std::vector<offroad::GroundNode> Nodes;
	FScopeLock Lock(&Terrain.GroundLock);
	for (int32 I = 0; I < FDug::Tiles * FDug::Tiles; ++I)
	{
		const int32 TX = At.X * FDug::Tiles + I / FDug::Tiles, TY = At.Y * FDug::Tiles + I % FDug::Tiles;
		const offroad::GroundField::Tile* Tile = Terrain.Field.FindTile(TX, TY);
		if (!Tile) { continue; }
		Sum = HashCombineFast(Sum, HashCombineFast(static_cast<uint32>(I), Tile->Version));
		if (!Out) { continue; }
		Terrain.Field.CopyTile(TX, TY, offroad::GroundField::CoarseStep, Nodes);
		Out->Depth[I].SetNumUninitialized(static_cast<int32>(Nodes.size()));
		for (size_t K = 0; K < Nodes.size(); ++K) { Out->Depth[I][static_cast<int32>(K)] = Nodes[K].DepthM; }
	}
	return Sum;
}

bool AOffroadMeadow::Launch(const FIntPoint& At)
{
	const FGarden& G = Garden();
	// Sur le sol tel qu'il est dessine : on attend que son carre soit calcule.
	const FIntPoint CellAt = FGroundCell::Of((At.X + 0.5) * PatchM, (At.Y + 0.5) * PatchM);
	const FGroundCellRef Cell = Terrain->FindCell(CellAt);
	if (!Cell) { return false; }
	FPatch& Patch = Patches.FindOrAdd(At);
	++Waiting;
	TSharedRef<FDug, ESPMode::ThreadSafe> Dug = MakeShared<FDug, ESPMode::ThreadSafe>();
	Patch.Marks = Patch.Seen = ReadMarks(*Terrain, At, &Dug.Get());
	TWeakObjectPtr<AOffroadMeadow> Self(this);
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Self, At, Cell, CellAt, Dug, &G]
	{
		const offroad::World& Map = OffroadMap::World();
		TArray<TArray<FTransform>> Places;
		Places.SetNum(G.Kinds());
		const FVector2D Corner(CellAt.X * static_cast<double>(FGroundCell::SizeM), CellAt.Y * static_cast<double>(FGroundCell::SizeM));
		const auto GroundM = [&](double X, double Y)
		{
			const double GX = X - Corner.X, GY = Y - Corner.Y;
			const FRoughTile* Tile = Cell->RoughAt(GX, GY);
			return Cell->SurfaceM(GX, GY) + (Tile ? Tile->UpM(FMath::Fmod(GX, 4.0), FMath::Fmod(GY, 4.0)) : 0.0) - Dug->At(X - At.X * PatchM, Y - At.Y * PatchM);
		};
		// Une pierre de cette largeur, dont une part depasse du sol. Taille et centre des scans ramenes a la mesure voulue.
		const auto PutRock = [&](double X, double Y, double WideM, double HighM, double Above, double Turn, double Kind, int32 Look, int32 Fine = -1)
		{
			const int32 Which = FMath::Min(static_cast<int32>(Kind * G.Rocks.Num()), G.Rocks.Num() - 1);
			const FVector Box = G.Rocks[Which].Mesh->GetBounds().BoxExtent;
			const double Flat = FMath::Max(Box.X, Box.Y);
			const FVector Scale(50.0 * WideM / Flat, 50.0 * WideM / Flat, 50.0 * HighM / Box.Z);
			const FRotator Way(0, Turn, 0);
			const FVector Middle(X * 100.0, Y * 100.0, 100.0 * (GroundM(X, Y) + HighM * (Above - 0.5)));
			Places[(Fine >= 0 ? G.FineAt() + Fine * FGarden::FineLooks * G.Rocks.Num() : G.RockAt()) + Look * G.Rocks.Num() + Which].Add(FTransform(Way, Middle - Way.RotateVector(G.Rocks[Which].Middle * Scale), Scale));
		};
		if (G.Rocks.Num() > 0)
		{
			// Les gravillons : partout sur les pistes, plus nombreux au bord que dans les ornieres.
			constexpr int32 Loose = 44;
			for (int32 I = 0; I < Loose * Loose; ++I)
			{
				const int64 SX = static_cast<int64>(At.X) * Loose + I / Loose, SY = static_cast<int64>(At.Y) * Loose + I % Loose;
				const auto Dice = [&](int64 K) { return offroad::noise::Lattice(SX * 31 + K * 5, SY * 37 - K * 3); };
				const double X = (SX + Dice(1)) * PatchM / Loose, Y = (SY + Dice(2)) * PatchM / Loose;
				const offroad::TrailSpot Piste = Map.NearPiste(X, Y);
				if (Piste.Off > Piste.Half + 0.5 || Piste.Mud > 0.3 || (Piste.Kind == offroad::PathKind::Scree && Piste.Own > 0.5) || Map.CoverAt(X, Y) == offroad::Cover::Concrete || offroad::valley::Outside(X, Y) < 25.0) { continue; }
				// Sur le beton, il n'en reste que dans les trous et au bord.
				if (Piste.Kind == offroad::PathKind::Concrete && (offroad::World::SlabOf(Piste, X, Y).Whole > 0.5 || Dice(8) < 0.5)) { continue; }
				const double InRut = FMath::Clamp(FMath::Max(offroad::World::RutM(Piste) * 9.0, offroad::World::HollowM(Piste) * 7.0), 0.0, 0.8);
				if (Dice(3) > (0.35 + 0.65 * offroad::noise::Smooth(0.35, 0.65, offroad::noise::Fbm(X / 4.0, Y / 4.0, 2))) * (1.0 - InRut)) { continue; }
				// Presque pas de cailloux sur la terre d'un sentier de foret.
				const bool bHike = Piste.Kind == offroad::PathKind::Hike, bWoods = Piste.Kind == offroad::PathKind::Forest || (bHike && Map.ForestAt(X, Y) > 0.35);
				if (bWoods && Dice(9) < 0.93 * Piste.Own) { continue; }
				if (bHike && (Dice(10) < 0.45 || Piste.Off > Piste.Half + 0.1)) { continue; }
				const double Large = Dice(4), Wide = 0.035 + 0.075 * Large * Large * Large;
				PutRock(X, Y, Wide, Wide * (0.55 + 0.35 * Dice(5)), 0.62, 360.0 * Dice(6), Dice(7), bWoods ? 1 : 0);
			}
			// Les cailloux de la photo, en vrai relief. Poses a plat et a moitie enterres, ils depassent de un a trois centimetres :
			// le sol n'est plus lisse a l'oeil, mais les roues ne les sentent pas.
			const int32 Metres = OffroadStyle::IsReal() ? static_cast<int32>(PatchM) : 0;
			for (int32 Square = 0; Square < Metres * Metres; ++Square)
			{
				const double SquareX = At.X * PatchM + Square / Metres, SquareY = At.Y * PatchM + Square % Metres;
				const offroad::TrailSpot Around = Map.NearPiste(SquareX + 0.5, SquareY + 0.5);
				if (Around.Rough <= 0.0 || Around.Off > Around.Half + 1.4 || Around.Mud > 0.85) { continue; }
				constexpr int32 Row = 13;
				for (int32 I = 0; I < Row * Row; ++I)
				{
					const int64 SX = (static_cast<int64>(At.X) * Metres + Square / Metres) * Row + I / Row, SY = (static_cast<int64>(At.Y) * Metres + Square % Metres) * Row + I % Row;
					const auto Dice = [&](int64 K) { return offroad::noise::Lattice(SX * 59 + K * 7 + 311, SY * 61 - K * 11); };
					const double X = (SX + Dice(1)) / Row, Y = (SY + Dice(2)) / Row;
					const offroad::TrailSpot Piste = Map.NearPiste(X, Y);
					const bool bHike = Piste.Kind == offroad::PathKind::Hike, bWoods = Piste.Kind == offroad::PathKind::Forest || (bHike && Map.ForestAt(X, Y) > 0.35);
					if (Piste.Rough <= 0.0 || offroad::valley::Outside(X, Y) < 12.0) { continue; }
					if (Piste.Kind == offroad::PathKind::Concrete && offroad::World::SlabOf(Piste, X, Y).Whole > 0.4) { continue; }
					// Serres par endroits, plus rares au fond des ornieres et sur la bande d'herbe. Ils s'arretent en desordre au bord.
					const double InRut = FMath::Clamp(FMath::Max(offroad::World::RutM(Piste) * 7.0, offroad::World::HollowM(Piste) * 5.0), 0.0, 0.7);
					const double Pack = 0.45 + 0.55 * offroad::noise::Smooth(0.30, 0.62, offroad::noise::Fbm(X / 1.4 + 7.0, Y / 1.4, 2));
					const double Grass = FMath::Abs(Piste.Across - offroad::World::RutShiftM(Piste)) < 0.34 ? 0.8 * OffroadMap::MiddleGrass(X, Y, Piste) : 0.0;
					const double Share = (bWoods ? 0.10 : bHike ? 0.45 : 0.95) * Pack * (1.0 - InRut) * (1.0 - Grass) * (1.0 - 0.96 * offroad::noise::Smooth(0.08, 0.62, Piste.Mud)) * (1.0 - offroad::noise::Smooth(Piste.Half - 0.15, Piste.Half + (bHike ? 0.2 : 0.7), Piste.Off));
					if (Dice(3) > Share) { continue; }
					const double Large = Dice(4), Wide = 0.030 + 0.034 * Large + 0.062 * FMath::Pow(Large, 6.0);
					PutRock(X, Y, Wide, Wide * (0.52 + 0.26 * Dice(5)), 0.50, 360.0 * Dice(6), Dice(7), bWoods ? 1 : 0, Large < 0.36 ? 0 : Large < 0.72 ? 1 : 2);
				}
			}
			// Les pierres prises dans la piste : les roues montent dessus.
			for (const offroad::BedStone& Stone : Cell->Stones)
			{
				if (FMath::FloorToInt32(Stone.X / PatchM) != At.X || FMath::FloorToInt32(Stone.Y / PatchM) != At.Y) { continue; }
				const offroad::PathKind Kind = Map.NearPiste(Stone.X, Stone.Y).Kind;
				PutRock(Stone.X, Stone.Y, 2.1 * Stone.RadiusM, 1.9 * Stone.HeightM, 0.55, Stone.Turn, FMath::Frac(Stone.Turn * 0.137), Kind == offroad::PathKind::Forest || (Kind == offroad::PathKind::Hike && Map.ForestAt(Stone.X, Stone.Y) > 0.35) ? 1 : Kind == offroad::PathKind::Scree ? 2 : 0);
			}
		}
		// Les racines suivent la pente du sol entre leurs deux bouts.
		for (const offroad::Root& One : Cell->Roots)
		{
			if (FMath::FloorToInt32(One.X / PatchM) != At.X || FMath::FloorToInt32(One.Y / PatchM) != At.Y) { continue; }
			const auto Z = [&](double Far) { return GroundM(FMath::Clamp(One.X + One.DirX * Far, Corner.X, Corner.X + 31.99), FMath::Clamp(One.Y + One.DirY * Far, Corner.Y, Corner.Y + 31.99)); };
			const double Reach = 0.7 * offroad::Root::HalfM * One.Scale, Fore = Z(Reach), Back = Z(-Reach);
			const FVector Along = FVector(One.DirX * 2.0 * Reach, One.DirY * 2.0 * Reach, Fore - Back).GetSafeNormal();
			Places[G.RootAt() + One.Shape].Add(FTransform(FRotationMatrix::MakeFromXZ(Along, FVector::UpVector).ToQuat(), FVector(One.X * 100.0, One.Y * 100.0, 100.0 * (Fore + Back + Z(0.0)) / 3.0), FVector(One.Scale)));
		}
		const double Every = PatchM / G.Sites;
		for (int32 I = 0; I < G.Sites; ++I)
		{
			for (int32 J = 0; J < G.Sites; ++J)
			{
				const int64 SX = static_cast<int64>(At.X) * G.Sites + I, SY = static_cast<int64>(At.Y) * G.Sites + J;
				const auto Dice = [&](int64 K) { return offroad::noise::Lattice(SX * 19 + K * 3, SY * 23 - K * 5); };
				const double X = (SX + Dice(1)) * Every, Y = (SY + Dice(2)) * Every;
				if (Map.CoverAt(X, Y) != offroad::Cover::Grass) { continue; }
				const offroad::TrailSpot Piste = Map.NearPiste(X, Y);
				// Clairseme au bord de la piste, absent dessus.
				const double Middle = Piste.Rough > 0.0 ? FMath::Abs(Piste.Across - offroad::World::RutShiftM(Piste)) : 9.0;
				const bool bMiddle = Middle < 0.34 && Dice(8) < 0.8 * OffroadMap::MiddleGrass(X, Y, Piste) && offroad::World::HollowM(Piste) < 0.03;
				if ((Piste.Off < Piste.Half + (Piste.Rough > 0.0 ? 0.1 : 0.5) + (Piste.Kind == offroad::PathKind::Hike ? 0.6 : 1.6) * Dice(3) && !bMiddle) || offroad::yard::Outside(X, Y) < 0.2 + 1.4 * Dice(3)) { continue; }
				// Moins d'herbe sous les arbres et par plaques.
				const double Dense = (1.0 - (OffroadStyle::IsReal() ? 0.50 : 0.75) * Map.ForestAt(X, Y)) * (1.0 - 0.30 * OffroadMap::EarthAt(X, Y)) * (0.60 + 0.8 * offroad::noise::Fbm(X / 5.0, Y / 5.0, 2));
				if (Dice(4) > Dense) { continue; }
				const offroad::WaterSpot Water = Map.WaterAt(X, Y);
				if (Water.Found && (Water.Lake || Water.Off < Water.HalfWidth + (Water.Bisse ? 0.12 : 0.6))) { continue; }
				double Luck = Dice(5);
				int32 Kind = 0;
				while (Kind + 1 < G.Plants.Num() && Luck > G.Plants[Kind].Share) { Luck -= G.Plants[Kind].Share; ++Kind; }
				const FPlant& Plant = G.Plants[Kind];
				const double Scale = FMath::Lerp(Plant.Low, Plant.High, Dice(6)) * (0.75 + 0.5 * offroad::noise::Fbm(X / 11.0 + 40.0, Y / 11.0, 2)) * (bMiddle ? 0.6 : 1.0);
				const double Z = GroundM(X, Y);
				// La touffe penche de la moitie de la pente. Le materiau retrouve ainsi l'orientation du pre, et s'eclaire comme lui.
				const auto Near = [&](double DX, double DY) { return GroundM(FMath::Clamp(X + DX, Corner.X, Corner.X + 31.99), FMath::Clamp(Y + DY, Corner.Y, Corner.Y + 31.99)); };
				const FVector Slope = FVector(Near(-0.8, 0.0) - Near(0.8, 0.0), Near(0.0, -0.8) - Near(0.0, 0.8), 1.6).GetSafeNormal();
				const FQuat Turn = FQuat::FindBetweenNormals(FVector::UpVector, (Slope + FVector::UpVector).GetSafeNormal()) * FRotator(0, 360.0 * Dice(7), 0).Quaternion();
				Places[Kind].Add(FTransform(Turn, FVector(X * 100.0, Y * 100.0, Z * 100.0 - 1.0) - Turn.RotateVector(Plant.Middle * Scale), FVector(Scale)));
			}
		}
		AsyncTask(ENamedThreads::GameThread, [Self, At, Places = MoveTemp(Places)]() mutable
		{
			AOffroadMeadow* Meadow = Self.Get();
			if (!Meadow) { return; }
			--Meadow->Waiting;
			if (FPatch* Patch = Meadow->Patches.Find(At)) { Patch->Places = MoveTemp(Places); Patch->bReady = true; Patch->bShown = false; }
		});
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
	return true;
}

int32 AOffroadMeadow::FineNear(const FVector2D& At, double RadiusM, double& MeanM) const
{
	int32 Count = 0;
	MeanM = 0.0;
	for (const auto& Pair : Patches)
	{
		for (const UInstancedStaticMeshComponent* Mesh : Pair.Value.Fine)
		{
			for (int32 I = 0; I < Mesh->GetInstanceCount(); ++I)
			{
				FTransform Stone;
				Mesh->GetInstanceTransform(I, Stone, true);
				const FVector Middle = Stone.TransformPosition(Mesh->GetStaticMesh()->GetBounds().Origin) * 0.01;
				if (FVector2D::Distance(FVector2D(Middle), At) > RadiusM) { continue; }
				++Count;
				MeanM += Middle.Z;
			}
		}
	}
	MeanM /= FMath::Max(1, Count);
	return Count;
}

void AOffroadMeadow::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (!Terrain || !Local || !Local->PlayerCameraManager || !FApp::CanEverRender()) { return; }
	const FGarden& G = Garden();
	const FVector2D Eye = FVector2D(Local->PlayerCameraManager->GetCameraLocation()) * 0.01;
	const auto Away = [&](const FIntPoint& At) { return FVector2D::Distance(Eye, (FVector2D(At.X, At.Y) + 0.5) * PatchM); };
	const FIntPoint Here(FMath::FloorToInt32(Eye.X / PatchM), FMath::FloorToInt32(Eye.Y / PatchM));
	const int32 Reach = static_cast<int32>(G.ReachM / PatchM) + 1;
	bComplete = true;
	for (int32 Ring = 0; Ring <= Reach && Waiting < 6; ++Ring)
	{
		for (int32 X = -Ring; X <= Ring && Waiting < 6; ++X)
		{
			for (int32 Y = -Ring; Y <= Ring && Waiting < 6; Y += (FMath::Abs(X) == Ring ? 1 : FMath::Max(1, 2 * Ring)))
			{
				const FIntPoint At = Here + FIntPoint(X, Y);
				if (Patches.Contains(At) || Away(At) > G.ReachM) { continue; }
				if (!Launch(At)) { bComplete = false; }
			}
		}
	}
	bComplete = bComplete && Waiting == 0;
	// Une roue a creuse ici, puis s'est eloignee : les cailloux et l'herbe descendent avec le sol.
	Checked += DeltaSeconds;
	if (Checked > 0.7 && Waiting < 3)
	{
		Checked = 0.0;
		for (int32 I = 0; I < 9; ++I)
		{
			const FIntPoint At = Here + FIntPoint(I / 3 - 1, I % 3 - 1);
			FPatch* Patch = Patches.Find(At);
			if (!Patch || !Patch->bShown) { continue; }
			const uint32 Now = ReadMarks(*Terrain, At, nullptr);
			if (Now == Patch->Marks || Now != Patch->Seen) { Patch->Seen = Now; continue; }
			if (Launch(At)) { break; }
		}
	}

	int32 Budget = 2;
	for (auto It = Patches.CreateIterator(); It; ++It)
	{
		FPatch& Patch = It.Value();
		if (!Patch.bReady) { continue; }
		if (Away(It.Key()) > G.ReachM + PatchM)
		{
			for (UInstancedStaticMeshComponent* Mesh : Patch.Shown) { Mesh->ClearInstances(); Free.Add(Mesh); }
			It.RemoveCurrent();
			continue;
		}
		if (Patch.bShown) { continue; }
		bComplete = false;
		if (--Budget < 0) { continue; }
		Patch.bShown = true;
		// Un carre refait apres le passage d'une roue : l'ancien s'en va dans la meme image.
		for (UInstancedStaticMeshComponent* Mesh : Patch.Shown) { Mesh->ClearInstances(); Free.Add(Mesh); }
		Patch.Shown.Reset();
		Patch.Fine.Reset();
		for (int32 Kind = 0; Kind < Patch.Places.Num(); ++Kind)
		{
			if (Patch.Places[Kind].IsEmpty()) { continue; }
			UInstancedStaticMeshComponent* Mesh = nullptr;
			if (Free.Num() > 0) { Mesh = Free.Pop(); }
			else
			{
				Mesh = NewObject<UInstancedStaticMeshComponent>(this);
				Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Mesh->SetCastShadow(OffroadStyle::IsReal());
				OffroadStyle::KeepOutOfLighting(Mesh);
				Mesh->SetupAttachment(GetRootComponent());
				Mesh->RegisterComponent();
				Meshes.Add(Mesh);
			}
			const bool bFine = Kind >= G.FineAt(), bRoot = !bFine && Kind >= G.RootAt(), bRock = bFine || (!bRoot && Kind >= G.RockAt());
			const int32 Rock = bFine ? (Kind - G.FineAt()) % (FGarden::FineLooks * G.Rocks.Num()) : Kind - G.RockAt();
			const int32 ReachCm = bFine ? static_cast<int32>(100.0 * FGarden::FineReachM((Kind - G.FineAt()) / (FGarden::FineLooks * G.Rocks.Num()))) : 0;
			Mesh->SetCullDistances(ReachCm, ReachCm);
			Mesh->SetStaticMesh((bRock ? G.Rocks[Rock % G.Rocks.Num()] : bRoot ? G.Roots[Kind - G.RootAt()] : G.Plants[Kind]).Mesh.Get());
			Mesh->SetMaterial(0, bRock ? G.Look[Rock / G.Rocks.Num()].Get() : nullptr);
			// L'ombre des brins : courte et douce, calculee a l'image (OffroadGameState). Les vraies ombres faisaient des trous noirs sous les touffes, et coutaient cher.
			Mesh->SetCastShadow(OffroadStyle::IsReal() && (bRoot || (bRock && !bFine)));
			Mesh->AddInstances(Patch.Places[Kind], false, true);
			Patch.Shown.Add(Mesh);
			if (bFine) { Patch.Fine.Add(Mesh); }
		}
		Patch.Places.Empty();
	}
}
