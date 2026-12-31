#include "OffroadTerrain.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "OffroadForest.h"
#include "OffroadScree.h"
#include "OffroadStyle.h"
#include "OffroadGroundView.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadShapes.h"
#include "ProceduralMeshComponent.h"
#include "Tasks/Task.h"

using offroad::World;
namespace valley = offroad::valley;

// EGround et offroad::Ground se suivent dans le meme ordre.
static_assert(static_cast<int>(EGround::Snow) == static_cast<int>(offroad::Ground::Snow) && static_cast<int>(EGround::Sand) == static_cast<int>(offroad::Ground::Sand));

AOffroadTerrain::AOffroadTerrain()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	PrimaryActorTick.bCanEverTick = true;
}

AOffroadTerrain* AOffroadTerrain::Get(const UWorld* World)
{
	TActorIterator<AOffroadTerrain> It(World);
	return It ? *It : nullptr;
}

void AOffroadTerrain::BeginPlay()
{
	Super::BeginPlay();
	// Autour du garage, le sol est la avant tout le monde. Le terrain d'essai, lui, reste entier.
	const bool bTest = valley::OnTestGround;
	const FIntPoint First = bTest ? FGroundCell::Of(MinX, MinY) : FGroundCell::Of(-45.0, -45.0), Last = bTest ? FGroundCell::Of(MaxX, MaxY) : FGroundCell::Of(45.0, 45.0);
	TArray<FIntPoint> Home;
	for (int32 X = First.X; X <= Last.X; ++X) { for (int32 Y = First.Y; Y <= Last.Y; ++Y) { Home.Add(FIntPoint(X, Y)); } }
	TArray<FGroundCellRef> Made;
	Made.SetNum(Home.Num());
	ParallelFor(Home.Num(), [&](int32 I) { Made[I] = MakeCell(Home[I]); });
	for (int32 I = 0; I < Home.Num(); ++I) { Keep(Home[I], Made[I]); MakeSolid(Home[I]); }
	if (bTest) { BuildScenery(); }
	const TCHAR* Line = FCommandLine::Get();
	if (FCString::Stristr(Line, TEXT("OffroadTest")) || FCString::Stristr(Line, TEXT("OffroadPair"))) { Clock.Set(TestHour); Clock.SetPace(0.0); }
	double Asked = 0.0;
	if (FParse::Value(Line, TEXT("OffroadHeure="), Asked)) { Clock.Set(Asked); }
	if (FParse::Value(Line, TEXT("OffroadRythme="), Asked)) { Clock.SetPace(Asked); }
	View = GetWorld()->SpawnActor<AOffroadGroundView>();
	View->Build(this, FVector::ZeroVector);
}

void AOffroadTerrain::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Start = FPlatformTime::Seconds();
	if (GetNetMode() != NM_Client) { Sky.Step(DeltaSeconds); }
	Clock.Step(DeltaSeconds);
	Rain = static_cast<float>(Sky.Rain);
	Water = static_cast<float>(Sky.Water);
	Pools = static_cast<float>(Sky.Pools);

	FlowTimer += DeltaSeconds;
	TidyTimer += DeltaSeconds;
	WakeTimer += DeltaSeconds;
	Follow();
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (Local && Local->PlayerCameraManager) { Focus = Local->PlayerCameraManager->GetCameraLocation(); }
	// Celui qui a la main fait couler la boue. Les autres rejouent ses gestes (AOffroadLink).
	if (FlowTimer > 1.0 / 15.0)
	{
		const bool bWake = Sky.Rain > 0.1 && WakeTimer > 5.0, bTidy = TidyTimer > 1.0;
		std::vector<offroad::SharedGround::Spot> Near;
		if (bTidy)
		{
			// Le detail reste autour de chaque joueur et de la jeep.
			Near.push_back({ Focus.X * 0.01, Focus.Y * 0.01 });
			for (TActorIterator<APawn> It(GetWorld()); It; ++It) { Near.push_back({ It->GetActorLocation().X * 0.01, It->GetActorLocation().Y * 0.01 }); }
			TidyTimer = 0.0;
		}
		if (bWake) { WakeTimer = 0.0; }
		FScopeLock Lock(&GroundLock);
		Shared.Step(FlowTimer, Sky.Now(), bWake, bTidy ? &Near : nullptr);
		FlowTimer = 0.0;
	}
	View->Refresh(this, Focus);

	const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
	TotalTickMs += Ms;
	if (++Ticks > 60) { WorstTickMs = FMath::Max(WorstTickMs, Ms); }
}

// --- Carres de sol ------------------------------------------------------------

// Ou l'eau reste sur les pistes abimees : voir offroad::PoolMap. On regarde 18 m plus loin que le carre, pour qu'une flaque a cheval
// sur deux carres ait la meme hauteur des deux cotes. Mesure sur les pistes d'essai : 13 cm d'ecart avec 6 m, plus aucun avec 18.
static void FillPuddles(FGroundCell& Cell, double X0, double Y0)
{
	const World& Map = OffroadMap::World();
	constexpr int32 Size = FGroundCell::SizeM, Beyond = 18, Side = 10 * (Size + 2 * Beyond) + 1, Corners = Size + 2 * Beyond + 1;
	std::vector<float> Heights(static_cast<size_t>(Side) * Side, offroad::PoolMap::Outside);
	TArray<double> Known;
	Known.Init(TNumericLimits<double>::Max(), Corners * Corners);
	const double Low = Cell.HeightM(0, 0);   // des nombres petits, donc une hauteur precise
	const auto Corner = [&](int32 I, int32 J)
	{
		if (I >= -1 && J >= -1 && I <= Size + 1 && J <= Size + 1) { return Cell.HeightM(I, J) - Low; }
		double& Z = Known[(I + Beyond) * Corners + J + Beyond];
		if (Z == TNumericLimits<double>::Max()) { Z = static_cast<double>(static_cast<float>(AOffroadTerrain::HeightM(X0 + I, Y0 + J))) - Low; }
		return Z;
	};
	for (int32 BX = -Beyond; BX < Size + Beyond; ++BX)
	{
		for (int32 BY = -Beyond; BY < Size + Beyond; ++BY)
		{
			const double X1 = X0 + BX, Y1 = Y0 + BY;
			const offroad::TrailSpot Near = Map.NearPiste(X1 + 0.5, Y1 + 0.5);
			if (Near.Rough < 0.35 || Near.Kind == offroad::PathKind::Scree || Near.Kind == offroad::PathKind::Hike || Near.Off > Near.Half + 1.6) { continue; }
			const offroad::TrailSpot River = Map.NearRiver(X1 + 0.5, Y1 + 0.5);
			if (River.Off < River.Half + 1.0) { continue; }
			const double A = Corner(BX, BY), B = Corner(BX + 1, BY), C = Corner(BX + 1, BY + 1), D = Corner(BX, BY + 1);
			const FRoughTile* Tile = BX >= 0 && BY >= 0 && BX < Size && BY < Size ? Cell.RoughAt(BX + 0.5, BY + 0.5) : nullptr;
			for (int32 I = 0; I < 10; ++I)
			{
				for (int32 J = 0; J < 10; ++J)
				{
					const double U = 0.1 * I, V = 0.1 * J;
					const double Ground = V > U ? A + V * (D - A) + U * (C - D) : A + U * (B - A) + V * (C - B);
					const double Up = Tile ? Tile->Up[((BX % 4) * 10 + I + 1) * FRoughTile::Wide + (BY % 4) * 10 + J + 1] : Map.GrainM(X1 + U, Y1 + V);
					Heights[static_cast<size_t>((BX + Beyond) * 10 + I) * Side + (BY + Beyond) * 10 + J] = static_cast<float>(Ground + Up);
				}
			}
		}
	}
	offroad::PoolMap Pools;
	Pools.Fill(Heights, Side, Side, 12, 0.02);
	for (auto& Pair : Cell.Rough)
	{
		const int32 I0 = (Pair.Key / 8 * 4 + Beyond) * 10 - 1, J0 = (Pair.Key % 8 * 4 + Beyond) * 10 - 1;
		constexpr int32 Wide = FRoughTile::Wide;
		bool bAny = false;
		for (int32 I = 0; I < Wide && !bAny; ++I) { for (int32 J = 0; J < Wide && !bAny; ++J) { bAny = Pools.Under[static_cast<size_t>(I0 + I) * Side + J0 + J] > offroad::PoolMap::None; } }
		if (!bAny) { continue; }
		Pair.Value.Pool.SetNumUninitialized(Wide * Wide);
		for (int32 I = 0; I < Wide; ++I) { for (int32 J = 0; J < Wide; ++J) { const size_t N = static_cast<size_t>(I0 + I) * Side + J0 + J; Pair.Value.Pool[I * Wide + J] = FVector2f(Pools.Under[N], Pools.Deep[N]); } }
	}
}

FGroundCellRef AOffroadTerrain::MakeCell(const FIntPoint& At)
{
	const TSharedRef<FGroundCell, ESPMode::ThreadSafe> Cell = MakeShared<FGroundCell, ESPMode::ThreadSafe>();
	constexpr int32 Size = FGroundCell::SizeM, Wide = FGroundCell::Wide;
	const double X0 = static_cast<double>(At.X) * Size, Y0 = static_cast<double>(At.Y) * Size;
	Cell->Heights.SetNumUninitialized(Wide * Wide);
	for (int32 X = 0; X < Wide; ++X) { for (int32 Y = 0; Y < Wide; ++Y) { Cell->Heights[X * Wide + Y] = static_cast<float>(HeightM(X0 + X - 1, Y0 + Y - 1)); } }

	// Couleurs melangees sur 1 m : plus de bords en dents de scie entre deux sols.
	constexpr int32 Half = 2 * Size + 3;
	TArray<FLinearColor> Fine;
	Fine.SetNumUninitialized(Half * Half);
	for (int32 X = 0; X < Half; ++X) { for (int32 Y = 0; Y < Half; ++Y) { Fine[X * Half + Y] = OffroadMap::ColorAt(X0 + 0.5 * (X - 1), Y0 + 0.5 * (Y - 1)); } }
	const auto Byte = [](double V) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(V * 255.0), 0, 255)); };
	Cell->Colors.SetNumUninitialized((Size + 1) * (Size + 1));
	Cell->Normals.SetNumUninitialized((Size + 1) * (Size + 1));
	for (int32 X = 0; X <= Size; ++X)
	{
		for (int32 Y = 0; Y <= Size; ++Y)
		{
			FLinearColor Sum(0, 0, 0, 0);
			for (int32 DX = 0; DX <= 2; ++DX) { for (int32 DY = 0; DY <= 2; ++DY) { Sum += Fine[(2 * X + DX) * Half + 2 * Y + DY] / 9.0f; } }
			// Racine carree : plus de nuances dans les tons sombres.
			Cell->Colors[X * (Size + 1) + Y] = FColor(Byte(FMath::Sqrt(Sum.R)), Byte(FMath::Sqrt(Sum.G)), Byte(FMath::Sqrt(Sum.B)), Byte(BaseMoisture(X0 + X, Y0 + Y)));
			Cell->Normals[X * (Size + 1) + Y] = FVector3f(static_cast<float>(0.5 * (Cell->HeightM(X - 1, Y) - Cell->HeightM(X + 1, Y))), static_cast<float>(0.5 * (Cell->HeightM(X, Y - 1) - Cell->HeightM(X, Y + 1))), 1.0f);
		}
	}
	if (!OffroadStyle::IsPhoto())
	{
		Cell->Ways.SetNumUninitialized((Size + 1) * (Size + 1));
		// Ces styles n'ont pas besoin de la couleur : le rouge dit ou le chemin est en terre de foret.
		for (int32 X = 0; X <= Size; ++X)
		{
			for (int32 Y = 0; Y <= Size; ++Y)
			{
				Cell->Ways[X * (Size + 1) + Y] = OffroadMap::WayAt(X0 + X, Y0 + Y);
				Cell->Colors[X * (Size + 1) + Y].R = Byte(OffroadMap::EarthAt(X0 + X, Y0 + Y));
			}
		}
	}
	// Les pistes abimees : dix fois plus fin.
	const World& Map = OffroadMap::World();
	for (int32 TX = 0; TX < Size / 4; ++TX)
	{
		for (int32 TY = 0; TY < Size / 4; ++TY)
		{
			const double X1 = X0 + 4.0 * TX, Y1 = Y0 + 4.0 * TY;
			const offroad::TrailSpot Near = Map.NearPiste(X1 + 2.0, Y1 + 2.0);
			const bool bCanal = Map.NearBisse(X1 + 2.0, Y1 + 2.0).Off < 5.2;
			if (!bCanal && (Near.Trail < 0 || Near.Off > (Near.Kind == offroad::PathKind::Hike ? Near.Half + 3.9 : FMath::Max(Near.Half, 2.2) + 4.6))) { continue; }
			// Au bout d'une rue en beton, seul un coin de la tuile en porte.
			bool bRough = bCanal || Near.Rough > 0.0, bSlabs = Near.Kind == offroad::PathKind::Concrete;
			for (int32 K = 0; K < 9 && !bSlabs; ++K) { const offroad::TrailSpot Spot = Map.NearPiste(X1 + 2.0 * (K / 3), Y1 + 2.0 * (K % 3)); bRough |= Spot.Rough > 0.0; bSlabs = Spot.Kind == offroad::PathKind::Concrete; }
			bSlabs &= !OffroadStyle::IsPhoto();
			if (!bRough) { continue; }
			FRoughTile& Tile = Cell->Rough.Add(TX * 8 + TY);
			constexpr int32 Side = FRoughTile::Wide;
			Tile.Up.SetNumUninitialized(Side * Side);
			Tile.Way.SetNumUninitialized(Side * Side);
			if (bSlabs) { Tile.Line.SetNumUninitialized(Side * Side); }
			for (int32 I = 0; I < Side; ++I)
			{
				for (int32 J = 0; J < Side; ++J)
				{
					const double X = X1 + 0.1 * (I - 1), Y = Y1 + 0.1 * (J - 1);
					Tile.Up[I * Side + J] = static_cast<float>(Map.GrainM(X, Y));
					Tile.Way[I * Side + J] = OffroadStyle::IsPhoto() ? FVector2f::ZeroVector : OffroadMap::WayAt(X, Y, true);
					if (bSlabs) { const offroad::TrailSpot On = Map.NearPiste(X, Y); Tile.Line[I * Side + J] = FVector2f(static_cast<float>(On.S), static_cast<float>(On.Across)); }
				}
			}
		}
	}
	if (!Cell->Rough.IsEmpty())
	{
		Map.StonesIn(X0, Y0, Size, FGroundCell::AroundM, Cell->Stones);
		Map.RootsIn(X0, Y0, Size, 2.0, Cell->Roots);
		Cell->SortStones(X0, Y0);
		FillPuddles(*Cell, X0, Y0);
	}
	Cell->Drains.SetNumUninitialized(Size * Size);
	for (int32 X = 0; X < Size; ++X) { for (int32 Y = 0; Y < Size; ++Y) { Cell->Drains[X * Size + Y] = Map.CoverAt(X0 + X + 0.5, Y0 + Y + 0.5) != offroad::Cover::Grass; } }
	return Cell;
}

void FGroundCell::SortStones(double X0, double Y0)
{
	StoneFrom.Reset();
	if (Stones.empty()) { return; }
	const auto Bin = [&](const offroad::BedStone& S) { return BinOf(S.X - X0) * Bins + BinOf(S.Y - Y0); };
	std::stable_sort(Stones.begin(), Stones.end(), [&](const offroad::BedStone& A, const offroad::BedStone& B) { return Bin(A) < Bin(B); });
	StoneFrom.SetNumZeroed(Bins * Bins + 1);
	for (const offroad::BedStone& S : Stones) { ++StoneFrom[Bin(S) + 1]; }
	for (int32 I = 0; I < Bins * Bins; ++I) { StoneFrom[I + 1] += StoneFrom[I]; }
}

bool AOffroadTerrain::InValley(const FIntPoint& At)
{
	if (!valley::OnTestGround) { return false; }
	const FIntPoint First = FGroundCell::Of(MinX, MinY), Last = FGroundCell::Of(MaxX, MaxY);
	return At.X >= First.X && At.Y >= First.Y && At.X <= Last.X && At.Y <= Last.Y;
}

FGroundCellRef AOffroadTerrain::FindCell(const FIntPoint& At) const
{
	FReadScopeLock Lock(CellsLock);
	return Cells.FindRef(At);
}

void AOffroadTerrain::Keep(const FIntPoint& At, const FGroundCellRef& Cell)
{
	FWriteScopeLock Lock(CellsLock);
	Cells.Add(At, Cell);
}

FGroundCellRef AOffroadTerrain::NeedCell(const FIntPoint& At)
{
	FGroundCellRef Cell = FindCell(At);
	if (!Cell) { Cell = MakeCell(At); Keep(At, Cell); }
	return Cell;
}

void AOffroadTerrain::AskCell(const FIntPoint& At)
{
	if (Waiting.Contains(At) || Waiting.Num() >= 48 || FindCell(At)) { return; }
	Waiting.Add(At);
	TWeakObjectPtr<AOffroadTerrain> Self(this);
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Self, At]
	{
		FGroundCellRef Cell = MakeCell(At);
		AsyncTask(ENamedThreads::GameThread, [Self, At, Cell] { if (AOffroadTerrain* Ground = Self.Get()) { Ground->Finished.Enqueue({ At, Cell }); } });
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}

// Collision seulement : ce que l'on voit est dessine par AOffroadGroundView.
void AOffroadTerrain::MakeSolid(const FIntPoint& At)
{
	if (Solid.Contains(At)) { return; }
	const FGroundCellRef Cell = NeedCell(At);
	constexpr int32 Size = FGroundCell::SizeM;
	static const TArray<int32> Triangles = []
	{
		TArray<int32> All;
		for (int32 X = 0; X < Size; ++X)
		{
			for (int32 Y = 0; Y < Size; ++Y)
			{
				const int32 A = X * (Size + 1) + Y, D = A + 1, B = A + Size + 1, C = B + 1;
				All.Append({ A, D, C, A, C, B });
			}
		}
		return All;
	}();
	TArray<FVector> Vertices;
	Vertices.Reserve((Size + 1) * (Size + 1));
	for (int32 X = 0; X <= Size; ++X) { for (int32 Y = 0; Y <= Size; ++Y) { Vertices.Add(FVector(X * 100.0, Y * 100.0, Cell->HeightM(X, Y) * 100.0)); } }
	UProceduralMeshComponent* Mesh = FreeMeshes.Num() > 0 ? FreeMeshes.Pop() : nullptr;
	if (!Mesh)
	{
		Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->bUseComplexAsSimpleCollision = true;
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetVisibility(false);
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
	}
	Mesh->SetWorldLocation(FVector(At.X, At.Y, 0.0) * (Size * 100.0), false, nullptr, ETeleportType::TeleportPhysics);
	Mesh->CreateMeshSection(0, Vertices, Triangles, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
	FSolid& Made = Solid.Add(At);
	Made.Ground = Mesh;

	// Les troncs et les gros blocs arretent la jeep. On les voit dans AOffroadForest et AOffroadScree.
	const auto Stand = [this](TArray<UInstancedStaticMeshComponent*>& Free, const TCHAR* Shape, const TArray<FTransform>& Places) -> UInstancedStaticMeshComponent*
	{
		if (Places.IsEmpty()) { return nullptr; }
		UInstancedStaticMeshComponent* Solids = Free.Num() > 0 ? Free.Pop() : nullptr;
		if (!Solids)
		{
			Solids = NewObject<UInstancedStaticMeshComponent>(this);
			Solids->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Shape));
			Solids->SetCollisionProfileName(TEXT("BlockAll"));
			Solids->SetVisibility(false);
			Solids->SetupAttachment(GetRootComponent());
			Solids->RegisterComponent();
			TrunkMeshes.Add(Solids);
		}
		Solids->AddInstances(Places, false, true);
		return Solids;
	};
	TArray<FOffroadTree> Trees;
	OffroadTrees::In(At, Trees);
	TArray<FTransform> Places;
	for (const FOffroadTree& Tree : Trees) { Places.Add(FTransform(FRotator::ZeroRotator, (Tree.At + FVector(0, 0, 1.6)) * 100.0, FVector(0.26 * Tree.Size, 0.26 * Tree.Size, 3.8))); }
	Made.Trunks = Stand(FreeTrunks, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), Places);
	TArray<FOffroadStone> Stones;
	OffroadStones::Blocks(At, Stones);
	Places.Reset();
	// Un pave un peu plus petit que la pierre qu'on voit.
	for (const FOffroadStone& Stone : Stones) { Places.Add(FTransform(Stone.Turn, Stone.At * 100.0, Stone.Size * 0.80)); }
	OffroadStones::Torrent(At, Stones);
	for (const FOffroadStone& Stone : Stones) { Places.Add(FTransform(Stone.Turn, Stone.At * 100.0, Stone.Size * 0.80)); }
	OffroadStones::Logs(At, Stones);
	for (const FOffroadStone& Log : Stones) { Places.Add(FTransform(FRotator(Log.Turn.Pitch, Log.Turn.Yaw, 0.0), Log.At * 100.0, FVector(0.92 * Log.Size.X, 0.36, 0.36))); }
	Made.Blocks = Stand(FreeBlocks, TEXT("/Engine/BasicShapes/Cube.Cube"), Places);
}

void AOffroadTerrain::Prepare(double X, double Y)
{
	const FIntPoint Low = FGroundCell::Of(X - 20.0, Y - 20.0), High = FGroundCell::Of(X + 20.0, Y + 20.0);
	for (int32 I = Low.X; I <= High.X; ++I) { for (int32 J = Low.Y; J <= High.Y; ++J) { MakeSolid(FIntPoint(I, J)); } }
}

void AOffroadTerrain::Follow()
{
	TPair<FIntPoint, FGroundCellRef> Done;
	while (Finished.Dequeue(Done)) { Waiting.Remove(Done.Key); Keep(Done.Key, Done.Value); }

	constexpr double Size = FGroundCell::SizeM;
	TArray<FVector2D, TInlineAllocator<6>> Feet;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		// En vol, on ne touche rien : pas de sol solide a calculer.
		const ACharacter* Walker = Cast<ACharacter>(*It);
		if (!Walker || Walker->GetCharacterMovement()->MovementMode != MOVE_Flying) { Feet.Add(FVector2D(It->GetActorLocation()) * 0.01); }
	}
	// Tout pres, le sol doit etre la maintenant. Plus loin, un carre par image.
	int32 Budget = 1;
	for (const double Reach : { 26.0, 90.0 })
	{
		for (const FVector2D& P : Feet)
		{
			const FIntPoint Low = FGroundCell::Of(P.X - Reach, P.Y - Reach), High = FGroundCell::Of(P.X + Reach, P.Y + Reach);
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				for (int32 Y = Low.Y; Y <= High.Y; ++Y)
				{
					const FIntPoint At(X, Y);
					if (Solid.Contains(At)) { continue; }
					if (Reach < 50.0) { MakeSolid(At); }
					else if (!FindCell(At)) { AskCell(At); }
					else if (Budget > 0) { MakeSolid(At); --Budget; }
				}
			}
		}
	}

	DropTimer += GetWorld()->GetDeltaSeconds();
	if (DropTimer < 2.0) { return; }
	DropTimer = 0.0;
	const auto Away = [&](const FIntPoint& At, bool bEye)
	{
		const FVector2D Middle = (FVector2D(At.X, At.Y) + 0.5) * Size;
		double Least = bEye ? FVector2D::Distance(Middle, FVector2D(Focus) * 0.01) : 1.0e9;
		for (const FVector2D& P : Feet) { Least = FMath::Min(Least, FVector2D::Distance(Middle, P)); }
		return Least;
	};
	for (auto It = Solid.CreateIterator(); It; ++It)
	{
		if (InValley(It.Key()) || Away(It.Key(), false) < 170.0) { continue; }
		It.Value().Ground->ClearMeshSection(0);
		FreeMeshes.Add(It.Value().Ground);
		if (It.Value().Trunks) { It.Value().Trunks->ClearInstances(); FreeTrunks.Add(It.Value().Trunks); }
		if (It.Value().Blocks) { It.Value().Blocks->ClearInstances(); FreeBlocks.Add(It.Value().Blocks); }
		It.RemoveCurrent();
	}
	FWriteScopeLock Lock(CellsLock);
	for (auto It = Cells.CreateIterator(); It; ++It) { if (!InValley(It.Key()) && !Solid.Contains(It.Key()) && Away(It.Key(), true) > 330.0) { It.RemoveCurrent(); } }
}

// --- Eau ----------------------------------------------------------------------

bool AOffroadTerrain::WaterLevelM(double X, double Y, double& Level) const
{
	const offroad::WaterSpot Spot = OffroadMap::World().WaterAt(X, Y);
	if (!Spot.Found) { return false; }
	Level = Spot.LevelM + (Spot.Lake || Spot.Bisse ? 0.0 : RiverRiseM());
	return true;
}

double AOffroadTerrain::WaterDepthM(double X, double Y) const
{
	double Level = 0.0;
	// Le canal d'un bisse n'existe que dans le petit relief.
	if (const offroad::WaterSpot Spot = OffroadMap::World().WaterAt(X, Y); Spot.Bisse) { return FMath::Max(0.0, Spot.LevelM - MeshHeightM(X, Y) - GrainM(X, Y, false)); }
	return WaterLevelM(X, Y, Level) ? FMath::Max(0.0, Level - MeshHeightM(X, Y)) : 0.0;
}

double AOffroadTerrain::PuddleM(double X, double Y) const
{
	const double Now = Pools.load();
	if (Now <= 0.0 || bNoGrain) { return 0.0; }
	const FIntPoint At = FGroundCell::Of(X, Y);
	const FGroundCellRef Cell = FindCell(At);
	if (!Cell) { return 0.0; }
	double Dug = 0.0;
	{
		FScopeLock Lock(&GroundLock);
		Dug = Field.DepthAt(X, Y);
	}
	const FVector2f Pool = Cell->PoolAt(X - static_cast<double>(At.X) * FGroundCell::SizeM, Y - static_cast<double>(At.Y) * FGroundCell::SizeM, Dug);
	return FMath::Max(0.0, Pool.X - offroad::PoolDropM(Pool.Y, Now));
}

FVector2D AOffroadTerrain::CurrentMs(double X, double Y) const
{
	const offroad::WaterSpot Spot = OffroadMap::World().WaterAt(X, Y);
	if (!Spot.Found || Spot.Lake) { return FVector2D::ZeroVector; }
	if (Spot.Bisse) { return Spot.Off < Spot.HalfWidth ? FVector2D(Spot.DirX, Spot.DirY) * 0.5 : FVector2D::ZeroVector; }
	// Plus fort au milieu et en crue.
	const double Off = Spot.Off / (Spot.HalfWidth + 2.0);
	const double Speed = (0.9 + 1.1 * Water.load()) * FMath::Max(0.0, 1.0 - Off * Off);
	return FVector2D(Spot.DirX, Spot.DirY) * Speed;
}

// --- Sol vivant ---------------------------------------------------------------

double AOffroadTerrain::BaseMoisture(double X, double Y) { return OffroadMap::World().BaseMoisture(X, Y); }

double AOffroadTerrain::MoistureWhen(double X, double Y, const offroad::Wetness& Wet) const
{
	const offroad::WaterSpot Spot = OffroadMap::World().WaterAt(X, Y);
	if (Spot.Bisse) { if (Spot.Off < Spot.HalfWidth) { return 1.0; } }
	else if (Spot.Found && Spot.LevelM + (Spot.Lake ? 0.0 : 0.38 * Wet.Water) - MeshHeightM(X, Y) > 0.02) { return 1.0; }
	const double Moisture = offroad::WetMoisture(BaseMoisture(X, Y), Wet.Water);
	return Wet.Pools > 0.0 ? offroad::HeldMoisture(Moisture, OffroadMap::World().HoldsAt(X, Y), Wet.Pools) : Moisture;
}

offroad::Soil AOffroadTerrain::SoilWhen(double X, double Y, const offroad::Wetness& Wet) const
{
	using offroad::GroundKind;
	switch (GroundAt(X, Y))
	{
	case EGround::Gravel: return offroad::MakeSoil(GroundKind::Gravel, MoistureWhen(X, Y, Wet));
	case EGround::Rock: return offroad::MakeSoil(GroundKind::Rock, MoistureWhen(X, Y, Wet));
	case EGround::Sand: return offroad::MakeSoil(GroundKind::Sand, Wet.Water);
	case EGround::Snow: return offroad::MakeSoil(GroundKind::Snow, Wet.Water);
	default: return offroad::MakeSoil(GroundKind::Earth, MoistureWhen(X, Y, Wet));
	}
}

const offroad::Soil& AOffroadTerrain::SoilOf(EGround Ground)
{
	static const offroad::Soil Rock = offroad::MakeRock(), Wood = offroad::MakeSoil(offroad::GroundKind::Wood, 0.0);
	return Ground == EGround::Wood ? Wood : Rock;
}

void AOffroadTerrain::SetRaining(bool bWant)
{
	// L'hote decide du temps : un invite le lui demande.
	if (GetNetMode() == NM_Client) { if (AOffroadLink* Link = AOffroadLink::Get(GetWorld())) { Link->AskRain(bWant); } }
	Sky.SetRaining(bWant);
}

void AOffroadTerrain::SetClock(double Hour, double Pace)
{
	if (GetNetMode() == NM_Client) { if (AOffroadLink* Link = AOffroadLink::Get(GetWorld())) { Link->AskClock(Hour, Pace); } }
	Clock.Set(Hour);
	Clock.SetPace(Pace);
}

FVector AOffroadTerrain::TowardLight() const
{
	const offroad::Heaven Sun = offroad::SunAt(Clock.Hour), Best = Sun.HeightDeg > -3.0 ? Sun : offroad::MoonAt(Clock.Hour);
	return FVector(Best.Dir[0], Best.Dir[1], Best.Dir[2]);
}

FString AOffroadTerrain::HourText(double Hour)
{
	const int32 Minutes = FMath::FloorToInt32(Hour * 60.0) % 1440;
	return FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
}

void AOffroadTerrain::FollowWeather(
double InRain, const offroad::Wetness& Wet, bool bRaining)
{
	if (bRaining != Sky.IsRaining()) { Sky.SetRaining(bRaining); }
	Sky.Rain = InRain;
	Sky.Water = Wet.Water;
	Sky.Pools = Wet.Pools;
}

double AOffroadTerrain::MeshHeightM(double X, double Y) const
{
	const FIntPoint At = FGroundCell::Of(X, Y);
	const double GX = X - static_cast<double>(At.X) * FGroundCell::SizeM, GY = Y - static_cast<double>(At.Y) * FGroundCell::SizeM;
	const int32 IX = FMath::Min(static_cast<int32>(GX), FGroundCell::SizeM - 1), IY = FMath::Min(static_cast<int32>(GY), FGroundCell::SizeM - 1);
	const double U = GX - IX, V = GY - IY;
	if (const FGroundCellRef Cell = FindCell(At)) { return Cell->SurfaceM(GX, GY); }
	// Meme calcul que MakeCell quand le carre n'est pas la : le resultat ne depend pas de ce qui est charge.
	const auto Height = [&](int32 I, int32 J)
	{
		return static_cast<double>(static_cast<float>(HeightM(static_cast<double>(At.X) * FGroundCell::SizeM + IX + I, static_cast<double>(At.Y) * FGroundCell::SizeM + IY + J)));
	};
	const double A = Height(0, 0), C = Height(1, 1);
	// Memes triangles que le terrain, coupes sur la diagonale A-C.
	if (V > U) { const double D = Height(0, 1); return A + V * (D - A) + U * (C - D); }
	const double B = Height(1, 0);
	return A + U * (B - A) + V * (C - B);
}

double AOffroadTerrain::GrainM(double X, double Y, bool bStones) const
{
	if (bNoGrain) { return 0.0; }
	const FIntPoint At = FGroundCell::Of(X, Y);
	const FGroundCellRef Cell = FindCell(At);
	if (!Cell) { return OffroadMap::World().GrainM(X, Y); }
	const double GX = X - static_cast<double>(At.X) * FGroundCell::SizeM, GY = Y - static_cast<double>(At.Y) * FGroundCell::SizeM;
	const FRoughTile* Tile = Cell->RoughAt(GX, GY);
	double Up = Tile ? Tile->UpM(GX - 4.0 * static_cast<int32>(GX / 4.0), GY - 4.0 * static_cast<int32>(GY / 4.0)) : OffroadMap::World().GrainM(X, Y);
	if (bStones) { Up += Cell->TopM(X, Y, X - GX, Y - GY); }
	return Up;
}

void AOffroadTerrain::Flatten(const FVector& Location)
{
	const FIntPoint Cell(FMath::FloorToInt32(Location.X / 200.0), FMath::FloorToInt32(Location.Y / 200.0));
	TArray<int32>* Here = TuftCells.Find(Cell);
	if (!Here) { return; }
	for (int32 I = Here->Num() - 1; I >= 0; --I)
	{
		FTransform Place;
		Tufts->GetInstanceTransform((*Here)[I], Place, true);
		if (FVector::Dist2D(Place.GetLocation(), Location) > 22.0) { continue; }
		Place.SetScale3D(FVector(0.001));
		Tufts->UpdateInstanceTransform((*Here)[I], Place, true, true);
		Here->RemoveAtSwap(I);
	}
}

double AOffroadTerrain::TrackY(double X) { return valley::TrackY(X); }
double AOffroadTerrain::HeightM(double X, double Y) { return OffroadMap::World().HeightM(X, Y); }
EGround AOffroadTerrain::GroundAt(double X, double Y) { return static_cast<EGround>(OffroadMap::World().GroundAt(X, Y)); }

FVector AOffroadTerrain::OnGround(double XM, double YM, double AboveCm)
{
	return FVector(XM * 100.0, YM * 100.0, HeightM(XM, YM) * 100.0 + AboveCm);
}

void AOffroadTerrain::BuildScenery()
{
	const auto MakeInstances = [this](const TCHAR* Path, const FLinearColor& Color, bool bCollide)
	{
		UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(this);
		Instances->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Path));
		Instances->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
		Instances->SetupAttachment(GetRootComponent());
		Instances->RegisterComponent();
		OffroadShapes::SetColor(Instances, Color);
		return Instances;
	};
	UInstancedStaticMeshComponent* Trunks = MakeInstances(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FLinearColor(0.12f, 0.07f, 0.04f), true);
	Trunks->SetVisibility(false);
	UInstancedStaticMeshComponent* Leaves = OffroadTrees::AddMeshes(this, true);
	UInstancedStaticMeshComponent* Rocks = MakeInstances(TEXT("/Engine/BasicShapes/Sphere.Sphere"), FLinearColor(0.20f, 0.19f, 0.18f), true);
	Tufts = MakeInstances(TEXT("/Engine/BasicShapes/Cone.Cone"), FLinearColor(0.16f, 0.17f, 0.05f), false);

	FRandomStream Random(1973);
	for (int32 I = 0; I < 900; ++I)
	{
		const double X = Random.FRandRange(MinX + 3, MaxX - 3);
		const double Y = Random.FRandRange(MinY + 3, MaxY - 3);
		const offroad::Ground Ground = valley::GroundAt(X, Y);
		const bool bNearTrack = FMath::Abs(Y - TrackY(X)) < 7.0 || X * X + Y * Y < 24.0 * 24.0;
		// Une trouee mene a l'epave ou attend l'arbre de transmission.
		const bool bNearWreck = FVector2D::Distance(FVector2D(X, Y), FVector2D(92, -52)) < 13.0 || valley::ToWreckPath(X, Y) < 6.0;
		if (Ground != offroad::Ground::Dirt || bNearTrack || bNearWreck || X > 267.0 || FMath::Abs(X - RiverX(Y)) < valley::RiverHalfWidth + 5.0) { continue; }

		const double Size = Random.FRandRange(0.7, 1.5);
		// Les pistes vers le reste de la carte sont degagees, sans changer la place des autres arbres.
		const bool bClear = OffroadMap::World().NearPiste(X, Y).Off < 5.5;
		if (I % 5 == 0)
		{
			const FRotator Turned(Random.FRandRange(0, 360), Random.FRandRange(0, 360), 0);
			if (bClear) { continue; }
			Rocks->AddInstance(FTransform(Turned, OnGround(X, Y, 10.0),
				FVector(1.1, 0.9, 0.7) * Size), true);
		}
		else if (!bClear)
		{
			Trunks->AddInstance(FTransform(FRotator::ZeroRotator, OnGround(X, Y, 110.0 * Size), FVector(0.28 * Size, 0.28 * Size, 2.6 * Size)), true);
			Leaves->AddInstance(FTransform(FRotator(0, 137.5 * I, 0), OnGround(X, Y, -10.0), FVector(Size)), true);
		}
	}
	// Petites touffes : elles donnent la sensation de vitesse.
	for (int32 I = 0; I < 2600; ++I)
	{
		const double X = Random.FRandRange(-20, MaxX - 3);
		const double Y = Random.FRandRange(-70, 70);
		if (valley::GroundAt(X, Y) != offroad::Ground::Dirt || FMath::Abs(X - RiverX(Y)) < valley::RiverHalfWidth + 1.5) { continue; }
		const double Size = Random.FRandRange(0.12, 0.35);
		if (OffroadMap::World().NearPiste(X, Y).Off < 3.2) { continue; }
		TuftCells.FindOrAdd(FIntPoint(FMath::FloorToInt32(X * 0.5), FMath::FloorToInt32(Y * 0.5))).Add(Tufts->GetInstanceCount());
		Tufts->AddInstance(FTransform(FRotator::ZeroRotator, OnGround(X, Y, 40.0 * Size), FVector(Size, Size, Size)), true);
	}
	// Galets au bord du gue : ils montrent ou traverser.
	for (int32 I = 0; I < 14; ++I)
	{
		const double Y = FordY() + (I % 2 ? 7.2 : -7.2) + Random.FRandRange(-0.5, 0.5);
		const double X = RiverX(Y) + Random.FRandRange(-5.5, 5.5);
		Rocks->AddInstance(FTransform(FRotator(0, Random.FRandRange(0, 360), 0), OnGround(X, Y), FVector(0.7, 0.55, 0.45) * Random.FRandRange(0.6, 1.2)), true);
	}
	// Quelques rochers au milieu du jardin, a franchir ou a contourner.
	for (int32 I = 0; I < 26; ++I)
	{
		const double Angle = Random.FRandRange(0, 2 * PI);
		const double Radius = Random.FRandRange(1, 12);
		const double Size = Random.FRandRange(0.4, 0.9);
		Rocks->AddInstance(FTransform(FRotator(0, Random.FRandRange(0, 360), 0), OnGround(72 + Radius * FMath::Cos(Angle), 34 + Radius * FMath::Sin(Angle)),
			FVector(1.3, 1.0, 0.55) * Size), true);
	}
}
