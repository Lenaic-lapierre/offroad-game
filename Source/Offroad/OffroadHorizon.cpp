#include "OffroadHorizon.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Offroad.h"
#include "OffroadGroundView.h"
#include "OffroadMap.h"
#include "OffroadStyle.h"
#include "OffroadShapes.h"
#include "OffroadTerrain.h"
#include "ProceduralMeshComponent.h"
#include "Tasks/Task.h"

using offroad::World;

AOffroadHorizon::AOffroadHorizon()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void AOffroadHorizon::BeginPlay()
{
	Super::BeginPlay();
	const double Start = FPlatformTime::Seconds();
	if (offroad::valley::OnTestGround) { BuildLookout(); }
	if (!OffroadMap::World().IsLoaded()) { return; }
	UMaterialInterface* Base = OffroadStyle::IsPhoto() ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Lointain.M_Lointain")) : OffroadStyle::Material(TEXT("Lointain"));
	if (!Base)
	{
		UE_LOG(LogOffroad, Error, TEXT("Materiau M_Lointain absent : lancer Tools/make-materials.sh"));
		Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	Look = UMaterialInstanceDynamic::Create(Base, this);
	if (!OffroadStyle::IsPhoto()) { OffroadStyle::SetMaps(Look); }
	else if (FApp::CanEverRender())
	{
		const auto Put = [this](const TCHAR* Name, UTexture2D* Picture) { if (Picture) { Pictures.Add(Picture); Look->SetTextureParameterValue(Name, Picture); } };
		Put(TEXT("Couleurs"), OffroadMap::MakeColors(this));
		Put(TEXT("Normales"), OffroadMap::MakeNormals(this));
		Put(TEXT("PourtourCouleurs"), OffroadMap::MakeOuterColors(this));
		Put(TEXT("PourtourNormales"), OffroadMap::MakeOuterNormals(this));
	}
	const double Pictured = FPlatformTime::Seconds();

	constexpr double RootM = LeafM * (1 << Top);
	const double EndX = World::OuterMinX + (World::OuterX - 1) * World::OuterStepM, EndY = World::OuterMinY + (World::OuterY - 1) * World::OuterStepM;
	for (int32 X = FMath::FloorToInt32(World::OuterMinX / RootM); X * RootM < EndX; ++X)
	{
		for (int32 Y = FMath::FloorToInt32(World::OuterMinY / RootM); Y * RootM < EndY; ++Y) { Roots.Add({ Top, X, Y }); }
	}
	TArray<FShapeRef> Shapes;
	Shapes.SetNum(Roots.Num());
	ParallelFor(Roots.Num(), [&](int32 I) { Shapes[I] = MakeShape(Roots[I]); });
	for (int32 I = 0; I < Roots.Num(); ++I) { Accept(Roots[I], Shapes[I]); }
	Settle(FVector(9.0, 1.2, 1.7));
	UE_LOG(LogOffroad, Display, TEXT("Lointain construit en %.0f ms, dont %.0f ms d'images : %d carres"), (FPlatformTime::Seconds() - Start) * 1000.0, (Pictured - Start) * 1000.0, Nodes.Num());
}

void AOffroadHorizon::SetWeather(double Rain, double Water)
{
	if (!Look) { return; }
	Look->SetScalarParameterValue(TEXT("Eau"), Water);
	Look->SetScalarParameterValue(TEXT("Pluie"), Rain);
}

// --- Les carres ---------------------------------------------------------------

AOffroadHorizon::FShapeRef AOffroadHorizon::MakeShape(const FKey& Key)
{
	const FShapeRef Shape = MakeShared<FShape, ESPMode::ThreadSafe>();
	const World& Map = OffroadMap::World();
	constexpr int32 Side = Quads + 1, Ring = Quads + 3;
	const double Size = Key.SizeM(), Step = Size / Quads, X0 = Key.X * Size, Y0 = Key.Y * Size;
	TArray<double> H;
	H.SetNumUninitialized(Ring * Ring);
	Shape->Low = 1.0e9;
	Shape->High = -1.0e9;
	for (int32 I = 0; I < Ring; ++I)
	{
		for (int32 J = 0; J < Ring; ++J)
		{
			double& V = H[I * Ring + J] = Map.PreparedM(X0 + (I - 1) * Step, Y0 + (J - 1) * Step);
			Shape->Low = FMath::Min(Shape->Low, V);
			Shape->High = FMath::Max(Shape->High, V);
		}
	}
	Shape->Vertices.Reserve(Side * Side + 4 * Side);
	Shape->Normals.Reserve(Side * Side + 4 * Side);
	for (int32 I = 0; I < Side; ++I)
	{
		for (int32 J = 0; J < Side; ++J)
		{
			const double* At = &H[(I + 1) * Ring + J + 1];
			Shape->Vertices.Add(FVector(I * Step, J * Step, *At) * 100.0);
			Shape->Normals.Add(FVector((At[-Ring] - At[Ring]) / (2.0 * Step), (At[-1] - At[1]) / (2.0 * Step), 1.0).GetSafeNormal());
		}
	}
	// Un rideau sous chaque bord cache les fentes avec les voisins plus ou moins fins.
	const double Drop = 150.0 + Step * 60.0;
	for (int32 Edge = 0; Edge < 4; ++Edge)
	{
		for (int32 I = 0; I < Side; ++I)
		{
			const int32 From = Edge == 0 ? I : Edge == 1 ? Quads * Side + I : Edge == 2 ? I * Side : I * Side + Quads;
			Shape->Vertices.Add(FVector(Shape->Vertices[From]) - FVector(0, 0, Drop));
			Shape->Normals.Add(FVector(Shape->Normals[From]));
		}
	}
	return Shape;
}

static const TArray<int32>& NodeTriangles(int32 Quads)
{
	static const TArray<int32> All = [Quads]
	{
		TArray<int32> T;
		const int32 Side = Quads + 1;
		for (int32 X = 0; X < Quads; ++X)
		{
			for (int32 Y = 0; Y < Quads; ++Y)
			{
				const int32 A = X * Side + Y, D = A + 1, B = A + Side, C = B + 1;
				T.Append({ A, D, C, A, C, B });
			}
		}
		for (int32 Edge = 0; Edge < 4; ++Edge)
		{
			for (int32 I = 0; I < Quads; ++I)
			{
				const auto Up = [&](int32 K) { return Edge == 0 ? K : Edge == 1 ? Quads * Side + K : Edge == 2 ? K * Side : K * Side + Quads; };
				const int32 A = Up(I), B = Up(I + 1), C = Side * Side + Edge * Side + I, D = C + 1;
				if (Edge == 0 || Edge == 3) { T.Append({ A, D, B, A, C, D }); }
				else { T.Append({ A, B, D, A, D, C }); }
			}
		}
		return T;
	}();
	return All;
}

void AOffroadHorizon::Accept(const FKey& Key, const FShapeRef& Shape)
{
	FNode& Node = Nodes.FindOrAdd(Key);
	if (Node.bReady) { return; }
	Node.Mesh = Free.Num() > 0 ? Free.Pop() : nullptr;
	if (!Node.Mesh)
	{
		Node.Mesh = NewObject<UProceduralMeshComponent>(this);
		Node.Mesh->SetupAttachment(GetRootComponent());
		Node.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Node.Mesh->SetVisibility(false);
		Node.Mesh->RegisterComponent();
		Meshes.Add(Node.Mesh);
	}
	Node.Mesh->SetCastShadow(Key.Level <= (OffroadStyle::IsReal() ? 6 : 3));
	Node.Mesh->SetWorldLocation(FVector(Key.X, Key.Y, 0.0) * (Key.SizeM() * 100.0));
	Node.Mesh->CreateMeshSection(0, Shape->Vertices, NodeTriangles(Quads), Shape->Normals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	Node.Mesh->SetMaterial(0, Look);
	Node.Low = Shape->Low;
	Node.High = Shape->High;
	Node.Used = Frame;
	Node.bReady = true;
}

void AOffroadHorizon::Select(const FKey& Key, const FVector& Eye, const AOffroadTerrain* Ground, TArray<FKey>& Missing)
{
	FNode& Node = Nodes.FindChecked(Key);
	Node.Used = Frame;
	const double Size = Key.SizeM(), DX = FMath::Max3(Key.X * Size - Eye.X, Eye.X - (Key.X + 1) * Size, 0.0), DY = FMath::Max3(Key.Y * Size - Eye.Y, Eye.Y - (Key.Y + 1) * Size, 0.0);
	const double DZ = FMath::Max3(Node.Low - Eye.Z, Eye.Z - Node.High, 0.0);
	// La mer autour est plate : pas besoin de la detailler.
	if (Key.Level > 0 && FVector(DX, DY, DZ).Size() < Sharp * Size && Node.High > World::SeaM)
	{
		bool bAll = true;
		for (int32 I = 0; I < 4; ++I)
		{
			const FKey Child{ Key.Level - 1, Key.X * 2 + I / 2, Key.Y * 2 + I % 2 };
			FNode* Known = Nodes.Find(Child);
			if (Known) { Known->Used = Frame; }
			if (!Known) { Missing.Add(Child); }
			bAll &= Known && Known->bReady;
		}
		if (bAll)
		{
			for (int32 I = 0; I < 4; ++I) { Select({ Key.Level - 1, Key.X * 2 + I / 2, Key.Y * 2 + I % 2 }, Eye, Ground, Missing); }
			return;
		}
	}
	// Tout pres, le sol detaille le remplace.
	if (Key.Level == 0 && Ground && Ground->GetView() && Ground->GetView()->Covers(FIntPoint(Key.X, Key.Y))) { return; }
	Node.Seen = Frame;
	++Counting;
	if (!Node.bVisible) { Node.bVisible = true; Node.Mesh->SetVisibility(true); }
}

void AOffroadHorizon::Update(const FVector& Eye, TArray<FKey>& Missing)
{
	++Frame;
	Counting = 0;
	const AOffroadTerrain* Ground = AOffroadTerrain::Get(GetWorld());
	for (const FKey& Root : Roots) { Select(Root, Eye, Ground, Missing); }
	LastShown = Counting;
	for (auto It = Nodes.CreateIterator(); It; ++It)
	{
		FNode& Node = It.Value();
		if (Node.bVisible && Node.Seen != Frame) { Node.bVisible = false; Node.Mesh->SetVisibility(false); }
		if (Node.bReady && It.Key().Level < Top && Frame - Node.Used > 400)
		{
			Node.Mesh->ClearMeshSection(0);
			Free.Add(Node.Mesh);
			It.RemoveCurrent();
		}
	}
}

void AOffroadHorizon::Settle(const FVector& EyeM)
{
	if (Roots.IsEmpty()) { return; }
	for (int32 Round = 0; Round <= Top; ++Round)
	{
		TArray<FKey> Missing;
		Update(EyeM, Missing);
		if (Missing.IsEmpty()) { break; }
		TArray<FShapeRef> Shapes;
		Shapes.SetNum(Missing.Num());
		ParallelFor(Missing.Num(), [&](int32 I) { Shapes[I] = MakeShape(Missing[I]); });
		for (int32 I = 0; I < Missing.Num(); ++I) { Accept(Missing[I], Shapes[I]); }
	}
}

void AOffroadHorizon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (!Local || !Local->PlayerCameraManager || Roots.IsEmpty()) { return; }
	const double Start = FPlatformTime::Seconds(), Budget = FMath::Clamp(0.10 * DeltaSeconds, 0.0015, 0.010);
	int32 Take = 0;
	while (Take < Finished.Num() && (Take < 2 || FPlatformTime::Seconds() - Start < Budget)) { Accept(Finished[Take].Key, Finished[Take].Value); ++Take; }
	Finished.RemoveAt(0, Take);

	TArray<FKey> Missing;
	Update(Local->PlayerCameraManager->GetCameraLocation() * 0.01, Missing);
	// Les gros carres d'abord : ils remplissent l'image le plus vite.
	Missing.Sort([](const FKey& A, const FKey& B) { return A.Level > B.Level; });
	for (const FKey& Key : Missing)
	{
		if (Waiting >= 24) { break; }
		Nodes.Add(Key).Used = Frame;
		++Waiting;
		TWeakObjectPtr<AOffroadHorizon> Self(this);
		UE::Tasks::Launch(UE_SOURCE_LOCATION, [Self, Key]
		{
			FShapeRef Shape = MakeShape(Key);
			AsyncTask(ENamedThreads::GameThread, [Self, Key, Shape] { if (AOffroadHorizon* Far = Self.Get()) { --Far->Waiting; Far->Finished.Add({ Key, Shape }); } });
		}, UE::Tasks::ETaskPriority::BackgroundNormal);
	}
}

// --- Le point de vue ----------------------------------------------------------

// Un banc, un cairn et une barriere basse : on comprend qu'on est arrive.
void AOffroadHorizon::BuildLookout()
{
	using OffroadShapes::EShape;
	const FLinearColor Wood(0.17f, 0.105f, 0.06f), Bark(0.10f, 0.062f, 0.037f), Stone(0.23f, 0.22f, 0.205f);
	const auto Solid = [](UStaticMeshComponent* Mesh) { Mesh->SetCollisionProfileName(TEXT("BlockAll")); };

	const FVector2D Bench = BenchM();
	const FRotator Facing(0, BenchYaw, 0);
	const FVector Base = AOffroadTerrain::OnGround(Bench.X, Bench.Y);
	const auto At = [&](double F, double R, double U) { return Base + Facing.RotateVector(FVector(F, R, U)); };
	Solid(OffroadShapes::Add(this, GetRootComponent(), EShape::Cube, At(0, 0, 44), FVector(36, 190, 7), Wood, Facing));
	OffroadShapes::Add(this, GetRootComponent(), EShape::Cube, At(-21, 0, 76), FVector(5, 190, 22), Wood, Facing + FRotator(8, 0, 0));
	for (const double Side : { -68.0, 68.0 })
	{
		OffroadShapes::Add(this, GetRootComponent(), EShape::Cylinder, At(0, Side, 14), FVector(26, 26, 56), Bark, Facing);
		OffroadShapes::Add(this, GetRootComponent(), EShape::Cube, At(-18, Side, 58), FVector(6, 9, 66), Bark, Facing + FRotator(8, 0, 0));
	}

	FRandomStream Random(77);
	const FVector Cairn = AOffroadTerrain::OnGround(301.0, -7.5);
	double Up = 0.0;
	for (int32 I = 0; I < 8; ++I)
	{
		const double Wide = 92.0 - 10.0 * I, Tall = 30.0 - 2.0 * I;
		Solid(OffroadShapes::Add(this, GetRootComponent(), EShape::Sphere, Cairn + FVector(Random.FRandRange(-4, 4), Random.FRandRange(-4, 4), Up + Tall * 0.35),
			FVector(Wide, Wide * Random.FRandRange(0.75, 1.0), Tall), Stone * Random.FRandRange(0.8f, 1.2f), FRotator(Random.FRandRange(-6, 6), Random.FRandRange(0, 360), 0)));
		Up += Tall * 0.72;
	}

	// Le long de la falaise. On peut la contourner et descendre a cote.
	constexpr double EdgeX = 306.3;
	for (int32 I = -7; I <= 7; ++I)
	{
		const double Y = 4.0 * I;
		const FVector Post = AOffroadTerrain::OnGround(EdgeX - 0.5, Y), Next = AOffroadTerrain::OnGround(EdgeX - 0.5, Y + 4.0);
		Solid(OffroadShapes::Add(this, GetRootComponent(), EShape::Cylinder, Post + FVector(0, 0, 22), FVector(15, 15, 76), Bark));
		if (I == 7) { break; }
		const FVector Rail = Next - Post;
		Solid(OffroadShapes::Add(this, GetRootComponent(), EShape::Cylinder, (Post + Next) * 0.5 + FVector(0, 0, 47), FVector(10, 10, Rail.Size() + 18), Wood,
			FRotationMatrix::MakeFromZ(Rail).Rotator()));
	}
}
