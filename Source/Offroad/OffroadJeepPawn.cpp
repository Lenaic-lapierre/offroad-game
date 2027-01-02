#include "OffroadJeepPawn.h"
#include "OffroadHUD.h"

#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadBodywork.h"
#include "OffroadCharacter.h"
#include "OffroadItemActor.h"
#include "OffroadShapes.h"
#include "OffroadStyle.h"
#include "OffroadSim/Water.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "OffroadComfort.h"
#include "OffroadLamps.h"
#include "OffroadPartShapes.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

using namespace offroad;

namespace
{
	const FLinearColor Metal(0.22f, 0.22f, 0.23f);

	FVector WheelMount(int32 Index)
	{
		const SlotPoint P = SlotPosition(WheelSlot(Index));
		return FVector(P.Forward * 100.0, P.Right * 100.0, 0.0);
	}
}

AOffroadJeepPawn::AOffroadJeepPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bAsyncPhysicsTickEnabled = true;
	// Chaque jeu a deja sa jeep, et AOffroadLink les garde identiques. Sinon Unreal en envoie une deuxieme, au meme endroit.
	bReplicates = false;

	Chassis = CreateDefaultSubobject<UBoxComponent>(TEXT("Chassis"));
	Chassis->SetBoxExtent(FVector(168, 72, 24));
	Chassis->SetCollisionProfileName(TEXT("PhysicsActor"));
	Chassis->SetCollisionResponseToChannel(ECC_Wheel, ECR_Ignore);
	Chassis->SetSimulatePhysics(true);
	Chassis->SetLinearDamping(0.0f);
	Chassis->SetAngularDamping(0.05f);
	SetRootComponent(Chassis);

	CabCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("Cab"));
	CabCollision->SetupAttachment(Chassis);
	CabCollision->SetRelativeLocation(FVector(-20, 0, 66));
	CabCollision->SetBoxExtent(FVector(72, 68, 42));
	CabCollision->SetCollisionProfileName(TEXT("PhysicsActor"));
	CabCollision->SetCollisionResponseToChannel(ECC_Wheel, ECR_Ignore);
	// On doit pouvoir viser les pieces a travers la caisse.
	Chassis->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	CabCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	Chassis->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	CabCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	for (UBoxComponent* Like : { Chassis.Get(), CabCollision.Get() })
	{
		UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(Like == Chassis ? TEXT("SkinLow") : TEXT("SkinHigh"));
		Box->SetupAttachment(Chassis);
		Box->SetRelativeLocation(Like == Chassis ? FVector::ZeroVector : Like->GetRelativeLocation());
		Box->SetBoxExtent(Like->GetUnscaledBoxExtent());
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionObjectType(ECC_WorldDynamic);
		Box->SetCollisionResponseToAllChannels(ECR_Ignore);
		Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Box->BodyInstance.bAutoWeld = false;
		Skin.Add(Box);
	}

	InsideCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("Inside"));
	InsideCamera->SetupAttachment(Chassis);
	InsideCamera->SetRelativeLocation(FVector(-12, -34, 78));
	InsideCamera->SetFieldOfView(85.0f);

	ChaseArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("ChaseArm"));
	ChaseArm->SetupAttachment(Chassis);
	ChaseArm->SetRelativeLocation(FVector(0, 0, 70));
	ChaseArm->TargetArmLength = 620.0f;
	ChaseArm->bEnableCameraLag = true;
	ChaseArm->CameraLagSpeed = 6.0f;
	ChaseArm->SetUsingAbsoluteRotation(true);
	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("Chase"));
	ChaseCamera->SetupAttachment(ChaseArm);
	ChaseCamera->SetAutoActivate(false);
}

void AOffroadJeepPawn::BeginPlay()
{
	Super::BeginPlay();
	Input.Ignition = false;   // garee, contact coupe
	Sim = offroad::valley::OnTestGround ? Jeep::MakeFrontDrive() : Jeep::MakeStarter();
	Input.Handbrake = true;

	UPhysicalMaterial* Slippery = NewObject<UPhysicalMaterial>(this);
	Slippery->Friction = 0.35f;
	Slippery->Restitution = 0.05f;
	Chassis->SetPhysMaterialOverride(Slippery);
	CabCollision->SetPhysMaterialOverride(Slippery);

	Lamps = NewObject<UOffroadLamps>(this);
	Lamps->SetupAttachment(Chassis);
	Lamps->RegisterComponent();
	Lamps->Build();
	BuildBody();
	OnLoadChanged();
}

void AOffroadJeepPawn::BuildBody()
{
	using OffroadShapes::EShape;
	const auto Cube = [this](const FVector& Center, const FVector& Size, const FLinearColor& Color)
	{
		return OffroadShapes::Add(this, Chassis, EShape::Cube, Center, Size, Color);
	};
	HoodPivot = NewObject<USceneComponent>(this);
	HoodPivot->SetupAttachment(Chassis);
	HoodPivot->SetRelativeLocation(FVector(46, 0, 39));
	HoodPivot->RegisterComponent();
	EngineRoot = NewObject<USceneComponent>(this);
	EngineRoot->SetupAttachment(Chassis);
	EngineRoot->RegisterComponent();
	PartMeshes.SetNum(SlotCount);
	JackMesh = Cube(FVector::ZeroVector, FVector(18, 14, 40), FLinearColor(0.55f, 0.05f, 0.03f));
	JackMesh->SetVisibility(false);
	Bodywork = NewObject<UOffroadBodywork>(this);
	Bodywork->SetupAttachment(Chassis);
	Bodywork->RegisterComponent();
	Bodywork->Build(HoodPivot, Lamps);
	// Volant : il tourne avec les roues, le passager voit ce que fait le conducteur.
	SteeringWheel = NewObject<USceneComponent>(this);
	SteeringWheel->SetupAttachment(Chassis);
	SteeringWheel->SetRelativeLocationAndRotation(FVector(20, -34, 50), FRotator(-62, 0, 0));
	SteeringWheel->RegisterComponent();
	Bodywork->AddSteeringWheel(SteeringWheel);

	// Le silencieux et le tuyau, qui sort sous le pare-chocs arriere.
	PipeMeshes.Add(OffroadShapes::Add(this, Chassis, EShape::Cylinder, FVector(-52, 36, -28), FVector(17, 17, 50), FLinearColor(0.16f, 0.10f, 0.07f), FRotator(90, 0, 0)));
	PipeMeshes.Add(OffroadShapes::Add(this, Chassis, EShape::Cylinder, FVector(-130, 40, -26), FVector(6.5, 6.5, 108), FLinearColor(0.16f, 0.10f, 0.07f), FRotator(90, 0, 0)));

	for (int32 Index = 0; Index < WheelCount; ++Index)
	{
		USceneComponent* Pivot = NewObject<USceneComponent>(this);
		Pivot->SetupAttachment(Chassis);
		Pivot->RegisterComponent();
		USceneComponent* Spinner = NewObject<USceneComponent>(this);
		Spinner->SetupAttachment(Pivot);
		Spinner->RegisterComponent();
		WheelPivots.Add(Pivot);
		WheelSpinners.Add(Spinner);
	}
	RefreshParts();
}

// Redessine seulement ce qui a change : une piece montee, demontee, ou qui s'use.
void AOffroadJeepPawn::RefreshParts()
{
	using namespace OffroadPartShapes;
	std::array<std::optional<Item>, SlotCount> Now;
	EngineBuild Motor;
	{
		FScopeLock Lock(&SimLock);
		for (int32 I = 1; I < SlotCount; ++I) { Now[I] = Sim.Part(static_cast<Slot>(I)); }
		for (int32 W = 0; W < WheelCount; ++W) { if (!Sim.IsChained(W)) { Now[static_cast<int32>(ChainSlot(W))].reset(); } }
		Motor = Sim.Motor;
	}
	const uint32 Look = OffroadPartShapes::EngineLook(Motor);
	if (Look != EngineLook)
	{
		EngineLook = Look;
		for (UStaticMeshComponent* Old : EngineParts) { Old->DestroyComponent(); }
		EngineParts.Reset();
		OffroadPartShapes::AddEngine(this, EngineRoot, Motor, EngineParts);
		// Un long moteur recule : ses poulies restent derriere le radiateur.
		const double Long = Motor.HasBlock() ? EngineLength(*Motor.Block()->Spec) : 54.0;
		EngineRoot->SetRelativeLocation(FVector(FMath::Min(104.0, 133.0 - 0.5 * Long), 0, 9));
		const bool bPipe = Motor.Part(EngineSlot::Exhaust).has_value();
		const int32 Grade = bPipe ? Motor.Part(EngineSlot::Exhaust)->Spec->Grade : 0;
		for (UStaticMeshComponent* Mesh : PipeMeshes)
		{
			Mesh->SetVisibility(bPipe);
			OffroadShapes::SetColor(Mesh, Grade == 0 ? FLinearColor(0.16f, 0.10f, 0.07f) : Grade == 1 ? FLinearColor(0.45f, 0.45f, 0.46f) : FLinearColor(0.36f, 0.32f, 0.34f));
		}
	}
	for (int32 I = 1; I < SlotCount; ++I)
	{
		const Slot Where = static_cast<Slot>(I);
		const int32 Wheel = WheelOf(Where);
		const std::optional<Item>& Part = Now[I];
		const ItemSpec* Tyre = Wheel >= 0 && Now[static_cast<int32>(WheelSlot(Wheel))] ? Now[static_cast<int32>(WheelSlot(Wheel))]->Spec : nullptr;
		const bool bWheel = Part && Part->Spec->Kind == ItemKind::Wheel, bChain = Part && Part->Spec->Kind == ItemKind::Chain;
		const uint32 Form = !Part ? 0 : HashCombine(GetTypeHash(Part->Spec), (bWheel && Part->Condition < 0.70 ? 2u : 1u) + (bChain ? GetTypeHash(Tyre) : 0u)) | 1u;
		TObjectPtr<UStaticMeshComponent>& Mesh = PartMeshes[I];
		if (Form != PartForms[I])
		{
			PartForms[I] = Form;
			if (Mesh) { Mesh->DestroyComponent(); Mesh = nullptr; }
			if (!Part) { continue; }
			const bool bLeft = Wheel >= 0 && Wheel % 2 == 0;
			USceneComponent* Parent = Chassis;
			FTransform Place;
			if (Where == Slot::Radiator) { Place = FTransform(FVector(150, 0, 5)); }
			else if (Where == Slot::Gearbox) { Place = FTransform(FVector(38, 0, -17)); }
			else if (Where == Slot::TransferCase) { Place = FTransform(FVector(-4, 0, -25)); }
			else if (bWheel) { Parent = WheelSpinners[Wheel]; }
			else if (bChain) { Parent = WheelSpinners[Wheel]; Place = FTransform(FQuat::Identity, FVector::ZeroVector, Tyre ? ChainScale(*Tyre) : FVector::OneVector); }
			else if (Part->Spec->Kind == ItemKind::Brake) { Parent = WheelPivots[Wheel]; Place = FTransform(FVector(0, bLeft ? 3.5 : -3.5, 0)); }
			Mesh = OffroadPartShapes::Add(this, Parent, *Part->Spec, Part->Condition, EPose::Mounted, Place, bLeft);
		}
		else if (Mesh) { SetWear(Mesh, Part->Condition); }
	}
}

// Ponts, arbres, ressorts et amortisseurs suivent les roues. A appeler sous SimLock.
void AOffroadJeepPawn::PoseParts()
{
	double Down[2], Lean[2];
	for (int32 Axle = 0; Axle < 2; ++Axle)
	{
		const double L = Wheels[Axle * 2].StrutM * 100.0, R = Wheels[Axle * 2 + 1].StrutM * 100.0, X = Axle == 0 ? 120.0 : -120.0;
		Down[Axle] = -0.5 * (L + R);
		Lean[Axle] = FMath::Atan2(R - L, 145.0);
		if (UStaticMeshComponent* Mesh = PartMesh(Axle == 0 ? Slot::FrontAxle : Slot::RearAxle)) { Mesh->SetRelativeLocationAndRotation(FVector(X, 0, Down[Axle]), FRotator(0, 0, FMath::RadiansToDegrees(Lean[Axle]))); }
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const int32 W = Axle * 2 + Side;
			const double Y = Side == 0 ? -47.0 : 47.0, Seat = Down[Axle] - Y * FMath::Tan(Lean[Axle]);
			if (UStaticMeshComponent* Mesh = PartMesh(SpringSlot(W)))
			{
				const double Free = FMath::Max(20.0, Sim.Part(SpringSlot(W)) ? 36.0 + 100.0 * Sim.Part(SpringSlot(W))->Spec->LiftM : 36.0);
				Mesh->SetRelativeLocation(FVector(X, Y, Seat + 4.5));
				Mesh->SetRelativeScale3D(FVector(1, 1, FMath::Clamp((-14.0 - Seat - 4.5) / Free, 0.25, 1.3)));
			}
			if (UStaticMeshComponent* Mesh = PartMesh(DamperSlot(W)))
			{
				Mesh->SetRelativeLocation(FVector(X + (Axle == 0 ? -11.0 : 11.0), Y * 0.93, Seat - 1.0));
				Mesh->SetRelativeScale3D(FVector(1, 1, FMath::Clamp((-4.0 - Seat) / 48.0, 0.4, 1.3)));
			}
		}
	}
	for (const bool bFront : { true, false })
	{
		UStaticMeshComponent* Mesh = PartMesh(bFront ? Slot::FrontShaft : Slot::RearShaft);
		const std::optional<Item>& Shaft = Sim.Part(bFront ? Slot::FrontShaft : Slot::RearShaft);
		if (!Mesh || !Shaft) { continue; }
		const FVector A(bFront ? 9.0 : -17.0, bFront ? -10.0 : 4.0, bFront ? -28.0 : -22.0), B(bFront ? 97.0 : -97.0, bFront ? -10.0 : 0.0, Down[bFront ? 0 : 1]);
		const FVector Way = bFront ? B - A : A - B;
		Mesh->SetRelativeLocationAndRotation((A + B) * 0.5, Way.Rotation());
		Mesh->SetRelativeScale3D(FVector(Way.Size() / Shaft->Spec->LengthCm, 1, 1));
	}
}

// --- Poids ------------------------------------------------------------------

void AOffroadJeepPawn::OnLoadChanged()
{
	MassProperties Mass;
	{
		FScopeLock Lock(&SimLock);
		Mass = Sim.ComputeMass();
	}
	FBodyInstance* Body = Chassis->GetBodyInstance();
	if (!Body || !Body->IsValidBodyInstance()) { return; }

	Body->SetMassOverride(Mass.MassKg, true);
	Body->UpdateMassProperties();
	{
		// Unreal ajoute la masse des boites de collision et melange les axes d'inertie.
		// Les vraies valeurs sont imposees dans AsyncPhysicsTickActor.
		FScopeLock Lock(&SimLock);
		Physical = Mass;
	}
	Chassis->WakeRigidBody();
	UE_LOG(LogOffroad, Display, TEXT("Poids : %.0f kg, centre avant %.2f droite %.3f haut %.2f m, inertie %.0f %.0f %.0f kg.m2"),
		Mass.MassKg, Mass.ForwardM, Mass.RightM, Mass.UpM, Mass.RollInertia, Mass.PitchInertia, Mass.YawInertia);
	RefreshLoadVisuals();

}

TArray<AOffroadJeepPawn::FRoofLoad> AOffroadJeepPawn::RoofLoads() const
{
	TArray<FRoofLoad> All;
	FScopeLock Lock(&SimLock);
	for (const RoofRack::Entry& E : Sim.Roof.Entries())
	{
		const FVector Size = OffroadShapes::SizeOf(*E.Object.Spec);
		All.Add({ E.Object.Uid, E.Object.Spec, FVector(55.0 - E.OffsetCm - 0.5 * E.Object.Spec->WidthCm, 0, 116.0 + 0.5 * Size.Z), FVector(Size.Y, Size.X, Size.Z) * 0.5 });
	}
	return All;
}

void AOffroadJeepPawn::LookForPlanks()
{
	bool bNear = false;
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It && !bNear; ++It) { bNear = It->CarriesWheels() && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 500.0; }
	bPlankNear = bNear;
}

void AOffroadJeepPawn::RefreshLoadVisuals()
{
	for (UStaticMeshComponent* Mesh : LoadMeshes) { Mesh->DestroyComponent(); }
	LoadMeshes.Reset();

	FScopeLock Lock(&SimLock);
	// Une vraie piece, couchee dans la place qu'elle occupe. Tourne d'un quart de tour si elle y tient mieux.
	const auto Draw = [this](const Item& Object, const FVector& Bottom, double RoomX, double RoomY, double MostZ)
	{
		const OffroadPartShapes::FShape& Shape = OffroadPartShapes::Of(*Object.Spec, Object.Condition, OffroadPartShapes::EPose::Loose);
		const bool bTurn = (Shape.Size.X > Shape.Size.Y) != (RoomX > RoomY);
		const double X = bTurn ? Shape.Size.Y : Shape.Size.X, Y = bTurn ? Shape.Size.X : Shape.Size.Y;
		const double Scale = FMath::Min(1.0, FMath::Min3(RoomX / X, RoomY / Y, MostZ / Shape.Size.Z));
		LoadMeshes.Add(OffroadPartShapes::Add(this, Chassis, *Object.Spec, Object.Condition, OffroadPartShapes::EPose::Loose, Shape.Rest * FTransform(FRotator(0, bTurn ? 90 : 0, 0), Bottom, FVector(Scale))));
	};
	for (const Grid::Entry& E : Sim.Trunk.Entries())
	{
		const double Deep = 70.0 / Sim.Trunk.Height(), Wide = 110.0 / Sim.Trunk.Width();
		if (OffroadPartShapes::Draws(*E.Object.Spec))
		{
			Draw(E.Object, FVector(-104.0 - Deep * (E.Y + 0.5 * E.Height()), Wide * (E.X + 0.5 * E.Width()) - 55.0, 14.0), 1.15 * Deep * E.Height(), 1.15 * Wide * E.Width(), 62.0);
			continue;
		}
		const double Tall = FMath::Clamp(OffroadShapes::SizeOf(*E.Object.Spec).Z, 6.0, 40.0);
		LoadMeshes.Add(OffroadShapes::Add(this, Chassis, OffroadShapes::EShape::Cube,
			FVector(-104.0 - Deep * (E.Y + 0.5 * E.Height()), Wide * (E.X + 0.5 * E.Width()) - 55.0, 14.0 + 0.5 * Tall),
			FVector(Deep * E.Height() - 1.0, Wide * E.Width() - 1.0, Tall), OffroadShapes::ColorOf(*E.Object.Spec)));
	}
	for (const FRoofLoad& Load : RoofLoads())
	{
		const FVector Size = Load.Half * 2.0;
		if (OffroadPartShapes::Draws(*Load.Spec))
		{
			double Condition = 1.0;
			for (const RoofRack::Entry& E : Sim.Roof.Entries()) { if (E.Object.Uid == Load.Uid) { Condition = E.Object.Condition; } }
			Item Object;
			Object.Spec = Load.Spec;
			Object.Condition = Condition;
			Draw(Object, Load.Center - FVector(0, 0, Load.Half.Z), 1.3 * Size.X, 1.3 * Size.Y, 90.0);
			continue;
		}
		const bool bRound = Load.Spec->Id != "planche";
		LoadMeshes.Add(OffroadShapes::Add(this, Chassis, bRound ? OffroadShapes::EShape::Cylinder : OffroadShapes::EShape::Cube, Load.Center,
			bRound ? FVector(Size.X, Size.Z, Size.Y) : Size, OffroadShapes::ColorOf(*Load.Spec),
			bRound ? FRotator(0, 0, 90) : FRotator::ZeroRotator));
	}
}

// --- Physique, 120 fois par seconde -----------------------------------------

// Entre les cinq rayons, le sol de 1 m est presque droit : on y ajoute les ornieres, les trous et les pierres.
void AOffroadJeepPawn::FeelGrain(int32 I, const FVector& Mount, const FQuat& Turn, const FVector& Up, double Radius, double Rest, double DeltaTime, const FHitResult (&Rays)[5], const bool (&bOnSoil)[5], double& Best, FHitResult& BestHit, bool& bHit)
{
	constexpr double Offsets[] = { -0.85, -0.45, 0.0, 0.45, 0.85 };
	const FVector Fore = Turn.GetForwardVector(), Side = Turn.GetRightVector();
	const double Half = 30.0 * Sim.WheelWidth(I);
	const auto Grain = [&](const FVector& P) { return 50.0 * (Terrain->GrainM((P.X + Side.X * Half) * 0.01, (P.Y + Side.Y * Half) * 0.01) + Terrain->GrainM((P.X - Side.X * Half) * 0.01, (P.Y - Side.Y * Half) * 0.01)); };
	double Smooth = 1.0e9, Felt = 1.0e9;
	FVector Touch = FVector::ZeroVector, Normal = FVector::UpVector;
	const FHitResult* Near = nullptr;
	for (int32 K = 0; K < 4; ++K)
	{
		if (!bOnSoil[K] || !bOnSoil[K + 1]) { continue; }
		for (int32 J = 0; J < 3; ++J)
		{
			if (J == 0 && K > 0 && bOnSoil[K - 1]) { continue; }   // deja vu avec les deux rayons d'avant
			const double T = 0.5 * J, Along = FMath::Lerp(Offsets[K], Offsets[K + 1], T) * Radius, Drop = FMath::Sqrt(Radius * Radius - Along * Along);
			const double Down = FMath::Lerp(static_cast<double>(Rays[K].Distance), static_cast<double>(Rays[K + 1].Distance), T);
			const FVector P = Mount + Fore * Along - Up * Down;
			const double G = Grain(P);
			Smooth = FMath::Min(Smooth, Down - Drop);
			if (Down - Drop - G < Felt) { Felt = Down - Drop - G; Touch = P + FVector(0, 0, G); Near = &Rays[T < 0.5 ? K : K + 1]; }
		}
	}
	if (!Near) { return; }
	// Le pneu s'ecrase un peu sur ce qui depasse : le choc s'etale sur quelques centiemes de seconde.
	const double Most = 240.0 * DeltaTime;
	GrainLift[I] += FMath::Clamp((Smooth - Felt - GrainLift[I]) * (1.0 - FMath::Exp(-DeltaTime / 0.014)), -Most, Most);
	const double Strut = Smooth - GrainLift[I];
	if (Strut > Rest || (bHit && Strut >= Best)) { return; }
	const auto Lean = [&](const FVector& Way) { return FMath::Clamp((Grain(Touch - Way * 13.0) - Grain(Touch + Way * 13.0)) / 26.0, -0.7, 0.7); };
	const FVector FlatFore = Fore.GetSafeNormal2D(), FlatSide(-FlatFore.Y, FlatFore.X, 0.0);
	Normal = (FVector(Near->ImpactNormal) + FlatFore * Lean(FlatFore) + FlatSide * Lean(FlatSide)).GetSafeNormal();
	Best = Strut;
	BestHit = *Near;
	BestHit.ImpactPoint = Touch;
	BestHit.ImpactNormal = Normal;
	bHit = true;
}

void AOffroadJeepPawn::AsyncPhysicsTickActor(float DeltaTime, float SimTime)
{
	FBodyInstanceAsyncPhysicsTickHandle Body = Chassis->GetBodyInstanceAsyncPhysicsTickHandle();
	if (!Body) { return; }

	if (bHeld || bRemote) { return; }   // sur le pont ou au cric : plus de conduite. Calculee ailleurs : rien a faire
	if (Body->ObjectState() == Chaos::EObjectStateType::Kinematic) { return; }   // pas encore relachee

	FScopeLock Lock(&SimLock);
	{
		// 1 kg.m2 = 10 000 kg.cm2
		const Chaos::TVec3<Chaos::FRealSingle> Inertia(Physical.RollInertia * 1.0e4, Physical.PitchInertia * 1.0e4, Physical.YawInertia * 1.0e4);
		Body->SetM(Physical.MassKg);
		Body->SetInvM(1.0 / Physical.MassKg);
		Body->SetI(Inertia);
		Body->SetInvI(Chaos::TVec3<Chaos::FRealSingle>(1.0f / Inertia.X, 1.0f / Inertia.Y, 1.0f / Inertia.Z));
		Body->SetRotationOfMass(Chaos::FRotation3::FromIdentity());
		Body->SetCenterOfMass(FVector(Physical.ForwardM * 100.0, Physical.RightM * 100.0, Physical.UpM * 100.0 - MountHeightCm));
	}

	const FVector Origin(Body->X());
	const FQuat Rotation(Body->R());
	const FVector Velocity(Body->V());
	const FVector Spin(Body->W());
	const FVector Center = Origin + Rotation.RotateVector(FVector(Body->CenterOfMass()));
	const FVector Up = Rotation.GetUpVector();
	const auto VelocityAt = [&](const FVector& Point) { return Velocity + FVector::CrossProduct(Spin, Point - Center); };

	// Les newtons deviennent des kg.cm/s2 : facteur 100.
	FVector Force = FVector::ZeroVector;
	FVector Torque = FVector::ZeroVector;
	const auto Push = [&](const FVector& Newtons, const FVector& Point)
	{
		Force += Newtons * 100.0;
		Torque += FVector::CrossProduct(Point - Center, Newtons * 100.0);
	};

	UWorld* World = GetWorld();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OffroadWheel), false, this);
	const auto GroundOf = [](const FHitResult& Hit)
	{
		const AActor* Actor = Hit.GetActor();
		if (Actor && Actor->IsA<AOffroadTerrain>()) { return AOffroadTerrain::GroundAt(Hit.ImpactPoint.X * 0.01, Hit.ImpactPoint.Y * 0.01); }
		if (Actor && Actor->IsA<AOffroadItemActor>()) { return EGround::Wood; }
		return EGround::Rock;
	};

	// 1. Mesurer le sol sous chaque roue.
	std::array<WheelContact, WheelCount> Contacts;
	FVector Points[WheelCount], Normals[WheelCount], Ahead[WheelCount], Sides[WheelCount];
	EGround Grounds[WheelCount];
	Soil Soils[WheelCount];
	const bool bLiving = Terrain != nullptr;
	const bool bGrain = bLiving && !valley::OnTestGround;   // le terrain d'essai n'a pas de petit relief
	for (int32 I = 0; I < WheelCount; ++I)
	{
		const FVector Mount = Origin + Rotation.RotateVector(WheelMount(I));
		const FQuat WheelRotation = Rotation * FQuat(FVector::UpVector, I < 2 ? FMath::DegreesToRadians(SteerDeg) : 0.0);
		const FVector WheelForward = WheelRotation.GetForwardVector();
		const double Radius = Sim.WheelRadius(I) * 100.0;
		const double Rest = Sim.RestStrutLength(I) * 100.0;

		// Cinq rayons repartis sur la roue : elle monte progressivement sur un rocher.
		double Best = Rest;
		FHitResult BestHit;
		bool bHit = false;
		constexpr double Offsets[] = { -0.85, -0.45, 0.0, 0.45, 0.85 };
		FHitResult Rays[5];
		bool bOnSoil[5] = {};
		const double Further = bGrain ? 45.0 : 0.0;   // le petit relief peut remonter le sol jusqu'a la roue
		for (const int32 K : { 2, 1, 3, 0, 4 })
		{
			const double Along = Offsets[K] * Radius;
			const double Drop = FMath::Sqrt(Radius * Radius - Along * Along);
			const FVector Start = Mount + WheelForward * Along;
			FHitResult& Hit = Rays[K];
			if (World->LineTraceSingleByChannel(Hit, Start, Start - Up * (Rest + Drop + Further), ECC_Wheel, Query))
			{
				if (bGrain && Hit.GetActor() == Terrain) { bOnSoil[K] = true; continue; }
				const double Strut = Hit.Distance - Drop;
				if (Strut > Rest) { continue; }
				if (Strut < Best || !bHit)
				{
					Best = FMath::Min(Best, Strut);
					BestHit = Hit;
					bHit = true;
				}
			}
		}
		if (bGrain) { FeelGrain(I, Mount, WheelRotation, Up, Radius, Rest, DeltaTime, Rays, bOnSoil, Best, BestHit, bHit); }
		bool bOnItem = bHit && Cast<AOffroadItemActor>(BestHit.GetActor()) != nullptr;
		if (bPlankNear && !bOnItem)
		{
			// Une planche porte la roue des que le pneu la touche : par le bord aussi, et par l'avant quand la roue est enterree.
			const FVector WheelRight = WheelRotation.GetRightVector();
			const double Edge = 45.0 * Sim.WheelWidth(I);
			double Sunk = Sim.WheelSink(I);
			if (bHit && bLiving && BestHit.GetActor() == Terrain)
			{
				// Deja sur la planche, la roue n'est plus enterree. Le trou, lui, est toujours dessous.
				const FVector2D Way = FVector2D(WheelForward).GetSafeNormal();
				FScopeLock Ground(&Terrain->GroundLock);
				Sunk = FMath::Max(Sunk, Terrain->Field.SupportDepth(BestHit.ImpactPoint.X * 0.01, BestHit.ImpactPoint.Y * 0.01, Way.X, Way.Y, Radius * 0.01));
			}
			Sunk *= 100.0;
			double Lowest = bHit ? Best + Sunk : Rest;
			for (const double Aside : { 0.0, -Edge, Edge })
			{
				for (const double Offset : { 0.0, -0.45, 0.45, -0.85, 0.85 })
				{
					const double Along = Offset * Radius;
					const double Drop = FMath::Sqrt(Radius * Radius - Along * Along);
					const FVector Start = Mount + WheelForward * Along + WheelRight * Aside;
					FHitResult Hit;
					if (!World->LineTraceSingleByChannel(Hit, Start, Start - Up * (Rest + Drop), ECC_Wheel, Query) || !Cast<AOffroadItemActor>(Hit.GetActor())) { continue; }
					const double Strut = Hit.Distance - Drop;
					if (Strut >= Lowest) { continue; }
					Lowest = Best = Strut;
					BestHit = Hit;
					bHit = bOnItem = true;
				}
			}
		}
		// La planche s'appuie d'abord au fond du trou, sous la roue : la roue y monte en roulant, comme sur une rampe.
		// Sans cela, le ressort se comprime d'un coup et la jeep saute.
		const bool bNewItem = bOnItem != bWasOnItem[I];
		if (bOnItem)
		{
			PlankGive[I] = bNewItem ? FMath::Max(0.0, Wheels[I].StrutM * 100.0 - Best) : FMath::Max(0.0, PlankGive[I] - DeltaTime * (2.0 + 0.3 * Velocity.Size()));
			Best = FMath::Min(Best + PlankGive[I], Rest);
			Sim.LiftWheel(I);
		}
		bWasOnItem[I] = bOnItem;
		const double Strut = FMath::Max(Best, 18.0) * 0.01;

		WheelContact& C = Contacts[I];
		C.Grounded = bHit;
		C.StrutLengthM = Strut;
		const double RawSpeed = bNewItem ? 0.0 : (LastStrut[I] - Strut) / DeltaTime;
		C.StrutSpeed = FMath::Clamp(RawSpeed, -4.0, 4.0);
		LastStrut[I] = Strut;
		if (!bHit) { continue; }

		Grounds[I] = GroundOf(BestHit);
		const AActor* Under = BestHit.GetActor();
		const bool bOnTerrain = bLiving && Under == Terrain;
		const double GX = BestHit.ImpactPoint.X * 0.01, GY = BestHit.ImpactPoint.Y * 0.01;
		Soils[I] = bOnTerrain ? Terrain->SoilAt(GX, GY) : AOffroadTerrain::SoilOf(Grounds[I]);
		C.Ground = &Soils[I];
		Points[I] = BestHit.ImpactPoint;
		Normals[I] = BestHit.ImpactNormal;
		Ahead[I] = FVector::VectorPlaneProject(WheelForward, Normals[I]).GetSafeNormal();
		Sides[I] = FVector::CrossProduct(Normals[I], Ahead[I]);
		const FVector PointVelocity = VelocityAt(Points[I]);
		C.ForwardSpeed = FVector::DotProduct(PointVelocity, Ahead[I]) * 0.01;
		C.SideSpeed = FVector::DotProduct(PointVelocity, Sides[I]) * 0.01;
		if (bOnTerrain && Soils[I].BearingModulus > 0.0)
		{
			const FVector2D Way = FVector2D(Ahead[I]).GetSafeNormal();
			FScopeLock Ground(&Terrain->GroundLock);
			ReadGround(Terrain->Field, GX, GY, Way.X, Way.Y, Sim.WheelRadius(I), Sim.WheelWidth(I), Sim.WheelSink(I), C);
		}

		ImpactPause[I] -= DeltaTime;
		if (RawSpeed > 1.4 && ClunkPause <= 0.0 && SimTime > 2.0f)
		{
			++Clunks;
			ClunkPause = 0.24;
			Emit(Hit::Clunk, FMath::Clamp((RawSpeed - 0.8) / 4.0, 0.08, 1.0));
		}
		if (RawSpeed > 2.5 && ImpactPause[I] <= 0.0 && SimTime > 2.0f)
		{
			ImpactPause[I] = 0.35;
			const bool bWasFlat = Sim.Part(WheelSlot(I)) && Sim.Part(WheelSlot(I))->Punctured;
			Sim.OnWheelImpact(I, FMath::Min(RawSpeed, 8.0), *C.Ground);
			if (!bWasFlat && Sim.Part(WheelSlot(I)) && Sim.Part(WheelSlot(I))->Punctured)
			{
				PushMessage(FString::Printf(TEXT("Crevaison : %s"), *OffroadShapes::ToF(SlotName(WheelSlot(I))).ToLower()));
			}
		}
	}

	// 2. Calculer et appliquer les forces des roues.
	const double Forward = FVector::DotProduct(Velocity, Rotation.GetForwardVector()) * 0.01;
	const std::array<WheelForce, WheelCount> Forces = Sim.Step(DeltaTime, Input, Contacts, Forward);
	TellWear(DeltaTime);
	for (int32 I = 0; I < WheelCount; ++I)
	{
		FWheelView& View = Wheels[I];
		View.StrutM = Contacts[I].StrutLengthM + Forces[I].SinkM;
		View.Spin = Sim.WheelSpin(I);
		View.SinkM = Forces[I].SinkM;
		View.SlipMs = Forces[I].Slip;
		View.LoadN = Forces[I].UpN;
		View.bGrounded = Contacts[I].Grounded;
		if (Contacts[I].Grounded)
		{
			View.Ground = Grounds[I];
			View.Moisture = bLiving ? Terrain->MoistureAt(Points[I].X * 0.01, Points[I].Y * 0.01) : 0.0;
			View.bSoft = Soils[I].BearingModulus > 0.0;
			Push(Normals[I] * Forces[I].UpN + Ahead[I] * Forces[I].ForwardN + Sides[I] * Forces[I].SideN, Points[I]);

			// Laisser la trace dans le sol.
			const double Depth = View.bSoft ? Forces[I].SinkM : Soils[I].PrintM;
			if (bLiving && Depth > 0.001 && Grounds[I] != EGround::Wood)
			{
				const double Way = Contacts[I].ForwardSpeed >= 0.0 ? 1.0 : -1.0;
				const FVector2D Along = FVector2D(Ahead[I]).GetSafeNormal() * Way;
				Print Mark;
				Mark.X = Points[I].X * 0.01;
				Mark.Y = Points[I].Y * 0.01;
				Mark.DirX = Along.X;
				Mark.DirY = Along.Y;
				Mark.HalfWidthM = 0.5 * Sim.WheelWidth(I);
				Mark.RadiusM = Sim.WheelRadius(I);
				Mark.DepthM = Depth;
				Mark.TrailM = FMath::Min(0.5, FMath::Abs(Contacts[I].ForwardSpeed) * DeltaTime);
				Mark.AlongM = Rolled[I] += Mark.TrailM;
				Mark.Tread = 1.0 - FMath::Clamp(FMath::Abs(Forces[I].Slip) / 1.5, 0.0, 0.85);
				Mark.ThrownBack = FMath::Clamp(Forces[I].Slip * Way / 4.0, -0.8, 0.8);
				FScopeLock Ground(&Terrain->GroundLock);
				Terrain->Shared.Press(Mark, Soils[I]);
			}
		}
	}

	// 2 bis. L'eau porte, freine et pousse.
	if (bLiving)
	{
		const FVector Right = Rotation.GetRightVector(), Fore = Rotation.GetForwardVector();
		double Under = 0.0;
		const auto InWater = [&](const FVector& Point, auto&& Do)
		{
			double Level = 0.0;
			if (!Terrain->WaterLevelM(Point.X * 0.01, Point.Y * 0.01, Level)) { return; }
			const double Depth = Level - Point.Z * 0.01;
			if (Depth <= 0.0) { return; }
			const FVector2D Current = Terrain->CurrentMs(Point.X * 0.01, Point.Y * 0.01);
			const FVector Moving = VelocityAt(Point) * 0.01 - FVector(Current.X, Current.Y, 0.0);
			const WaterForce F = Do(Depth, FVector::DotProduct(Moving, Fore), FVector::DotProduct(Moving, Right), Moving.Z);
			Push(FVector(0, 0, F.UpN) + Fore * F.ForwardN + Right * F.RightN, Point + FVector(0, 0, FMath::Min(Depth, 0.6) * 50.0));
		};
		for (int32 I = 0; I < HullColumns; ++I)
		{
			const HullPoint Column = HullColumn(I);
			InWater(Origin + Rotation.RotateVector(FVector(Column.Forward * 100.0, Column.Right * 100.0, -21.0)), [&](double Depth, double VF, double VR, double VU)
			{
				Under += FMath::Min(Depth, 0.6) / HullColumns;
				return HullWaterForce(Depth, Leak, VF, VR, VU);
			});
		}
		for (int32 I = 0; I < WheelCount; ++I)
		{
			const double Radius = Sim.WheelRadius(I);
			const FVector Low = Origin + Rotation.RotateVector(WheelMount(I) - FVector(0, 0, (Wheels[I].StrutM + Radius) * 100.0));
			Wheels[I].WaterM = 0.0;
			InWater(Low, [&](double Depth, double VF, double VR, double)
			{
				Wheels[I].WaterM = Depth;
				return WheelWaterForce(Depth, Radius, Sim.WheelWidth(I), VF, VR);
			});
			// Une flaque : la roue pousse l'eau, la jeep ralentit un peu.
			const double Puddle = Wheels[I].WaterM <= 0.0 && Wheels[I].bGrounded ? Terrain->PuddleM(Points[I].X * 0.01, Points[I].Y * 0.01) : 0.0;
			if (Puddle > 0.004)
			{
				Wheels[I].WaterM = Puddle;
				const FVector Moving = VelocityAt(Points[I]) * 0.01;
				const WaterForce F = WheelWaterForce(Puddle, Radius, Sim.WheelWidth(I), FVector::DotProduct(Moving, Fore), FVector::DotProduct(Moving, Right));
				Push(FVector(0, 0, F.UpN) + Fore * F.ForwardN + Right * F.RightN, Points[I]);
			}
		}
		// La caisse se remplit en une vingtaine de secondes et se vide un peu plus vite.
		Leak = FMath::Clamp(Leak + DeltaTime * (Under > 0.02 ? 0.05 * FMath::Min(1.0, Under / 0.3) : -0.08), 0.0, 1.0);

		const FVector Intake = Origin + Rotation.RotateVector(FVector(IntakeForwardM * 100.0, IntakeRightM * 100.0, IntakeUpM * 100.0 - MountHeightCm));
		const FVector Nose = Origin + Rotation.RotateVector(FVector(164.0, 0.0, 5.0));
		double Level = -1000.0;
		const bool bWet = Terrain->WaterLevelM(Intake.X * 0.01, Intake.Y * 0.01, Level);
		const double Front = bWet ? FMath::Max(0.0, Level - Terrain->MeshHeightM(Nose.X * 0.01, Nose.Y * 0.01)) : 0.0;
		Sim.UpdateWater(DeltaTime, bWet ? Level + BowWave(Forward, Front) - Intake.Z * 0.01 : -1.0, bWet ? FMath::Clamp((Level - Nose.Z * 0.01) / 0.3, 0.0, 1.0) : 0.0);
		if (Sim.IsDrowned() != bWasDrowned)
		{
			bWasDrowned = Sim.IsDrowned();
			if (bWasDrowned) { Emit(Hit::EngineDies, 1.0); }
			PushMessage(bWasDrowned ? TEXT("Moteur noyé : l'eau a atteint la prise d'air") : TEXT("Le moteur redémarre"));
		}
	}
	Push(Velocity * -0.01 * 0.9 * FMath::Abs(Forward), Center);   // resistance de l'air

	// 3. Les arbres de transmission passent bas : ils peuvent frotter.
	ScrapePause -= DeltaTime;
	ClunkPause -= DeltaTime;
	RubPause -= DeltaTime;
	for (const Slot Where : { Slot::RearShaft, Slot::FrontShaft })
	{
		if (!Sim.Part(Where)) { continue; }
		const double Side = Where == Slot::RearShaft ? -1.0 : 1.0;
		for (const double Along : { 30.0, 60.0, 90.0 })
		{
			const FVector Top = Origin + Rotation.RotateVector(FVector(Side * Along, 0, -10));
			constexpr double Reach = 31.0;   // jusqu'au dessous de l'arbre
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Top, Top - Up * (Reach + (bGrain ? 25.0 : 0.0)), ECC_Wheel, Query)) { continue; }
			// Le dessous touche la bosse entre les ornieres. Un sol mou cede et se rabote.
			const bool bOnTerrain = bLiving && Hit.GetActor() == Terrain;
			const double SX = Hit.ImpactPoint.X * 0.01, SY = Hit.ImpactPoint.Y * 0.01;
			const Soil Bump = bOnTerrain ? Terrain->SoilAt(SX, SY) : AOffroadTerrain::SoilOf(GroundOf(Hit));
			double Into = (Reach - Hit.Distance) * 0.01;
			if (bOnTerrain)
			{
				FScopeLock Ground(&Terrain->GroundLock);
				Into -= FMath::Max(0.0, Terrain->Field.DepthAt(SX, SY));
			}
			if (bGrain && bOnTerrain) { Into += Terrain->GrainM(SX, SY); }
			if (Into <= 0.0) { continue; }
			double Load = FMath::Min(Into * 120000.0, 9000.0);
			if (Bump.BearingModulus > 0.0)
			{
				Load = FMath::Min(Load, 0.03 * Bump.BearingModulus * FMath::Pow(Into, Bump.BearingExponent));
				Print Groove;
				Groove.X = SX;
				Groove.Y = SY;
				Groove.HalfWidthM = 0.05;
				Groove.RadiusM = 0.15;
				Groove.DepthM = Into * 0.6;
				Groove.Tread = 0.0;
				const FVector2D Way = FVector2D(Rotation.GetForwardVector()).GetSafeNormal();
				Groove.DirX = Way.X;
				Groove.DirY = Way.Y;
				FScopeLock Ground(&Terrain->GroundLock);
				Terrain->Shared.Press(Groove, Bump);
			}
			const FVector Slide = FVector::VectorPlaneProject(VelocityAt(Hit.ImpactPoint), Hit.ImpactNormal) * 0.01;
			const double SlideSpeed = Slide.Size();
			Push(FVector(Hit.ImpactNormal) * Load - Slide.GetSafeNormal() * Load * 0.45 * FMath::Min(1.0, SlideSpeed / 0.1), Hit.ImpactPoint);
			Sim.OnScrape(Where, Load, SlideSpeed * DeltaTime, Bump);
			if (Load > 500.0 && SlideSpeed > 0.25 && RubPause <= 0.0)
			{
				RubPause = 0.30;
				Emit(Hit::Scrape, FMath::Clamp(Load / 7000.0 + 0.12 * SlideSpeed, 0.1, 0.9));
			}
			if (Load > 800.0 && SlideSpeed > 0.3 && ScrapePause <= 0.0)
			{
				ScrapePause = 4.0;
				PushMessage(FString::Printf(TEXT("%s frotte au sol"), *OffroadShapes::ToF(SlotName(Where))));
			}
		}
	}

	Body->AddForce(Force);
	Body->AddTorque(Torque);
}

// Ce que le conducteur doit savoir, une fois, quand cela arrive. Dans le fil de la physique, sous SimLock.
void AOffroadJeepPawn::TellWear(double DeltaTime)
{
	HotPause -= DeltaTime;
	LinkPause -= DeltaTime;
	bool bHot = false;
	double Rattle = 0.0;
	for (int32 W = 0; W < WheelCount; ++W)
	{
		const bool bChained = Sim.IsChained(W);
		if (bWasChained[W] && !bChained && Sim.Part(ChainSlot(W)))
		{
			PushMessage(FString::Printf(TEXT("%s cassée : ralentis sur sol dur"), *OffroadShapes::ToF(SlotName(ChainSlot(W)))));
			Emit(Hit::Chain, 0.9);
		}
		bWasChained[W] = bChained;
		bHot |= Sim.BrakeFade(W) < 0.85;
		if (bChained && Wheels[W].bGrounded && !Wheels[W].bSoft) { Rattle = FMath::Max(Rattle, FMath::Abs(Sim.WheelSpin(W)) * 0.37); }
	}
	// Les maillons claquent sur le sol dur.
	if (Rattle > 0.8 && LinkPause <= 0.0)
	{
		LinkPause = FMath::Clamp(1.6 / Rattle, 0.28, 1.2);
		Emit(Hit::Chain, FMath::Clamp(0.05 + 0.012 * Rattle, 0.05, 0.22));
	}
	if (bHot && HotPause <= 0.0)
	{
		HotPause = 25.0;
		PushMessage(TEXT("Freins trop chauds, ils perdent leur force : rétrograde et laisse-les refroidir"));
	}
}

// --- Conduite et affichage --------------------------------------------------

void AOffroadJeepPawn::SetRider(APlayerController* Who, uint8 Seat)
{
	if (RiderKeys)
	{
		if (Rider.IsValid()) { Rider->PopInputComponent(RiderKeys); }
		RiderKeys->DestroyComponent();
		RiderKeys = nullptr;
	}
	if (Rider.IsValid()) { RemoveTickPrerequisiteActor(Rider.Get()); }
	if (Rider.IsValid() && !Who) { Rider->SetViewTarget(Rider->GetPawn()); }
	Rider = Who;
	RiderSeat = Who ? Seat : 0;
	if (!Who) { return; }
	LookYaw = 0.0;
	LookPitch = -6.0;
	InsideCamera->SetRelativeLocation(FVector(-12, Seat == 2 ? 34 : -34, 78));
	RiderKeys = NewObject<UInputComponent>(this, UInputSettings::GetDefaultInputComponentClass());
	RiderKeys->RegisterComponent();
	// Les touches du personnage a pied se taisent tant qu'il est a bord.
	RiderKeys->bBlockInput = true;
	BindRiderKeys(*RiderKeys);
	Who->PushInputComponent(RiderKeys);
	AddTickPrerequisiteActor(Who);   // les touches d'abord, la jeep ensuite : pas d'image de retard
	Who->SetViewTarget(this);
}

void AOffroadJeepPawn::BindRiderKeys(UInputComponent& Keys)
{
	Keys.BindKey(EKeys::E, IE_Pressed, this, &AOffroadJeepPawn::PressE);
	Keys.BindKey(EKeys::C, IE_Pressed, this, &AOffroadJeepPawn::ToggleCamera);
	Keys.BindKey(EKeys::M, IE_Pressed, this, &AOffroadJeepPawn::ToggleRain);
	Keys.BindKey(EKeys::O, IE_Pressed, this, &AOffroadJeepPawn::TogglePanel);
	Keys.BindKey(EKeys::Escape, IE_Pressed, this, &AOffroadJeepPawn::ClosePanel);
	if (RiderSeat != 1) { return; }
	Keys.BindKey(EKeys::A, IE_Pressed, this, &AOffroadJeepPawn::PressA);
	Keys.BindKey(EKeys::Q, IE_Pressed, this, &AOffroadJeepPawn::PressQ);
	Keys.BindKey(EKeys::Gamepad_RightShoulder, IE_Pressed, this, &AOffroadJeepPawn::ShiftUp);
	Keys.BindKey(EKeys::Gamepad_LeftShoulder, IE_Pressed, this, &AOffroadJeepPawn::ShiftDown);
	Keys.BindKey(EKeys::X, IE_Pressed, this, &AOffroadJeepPawn::ToggleFourWheel);
	Keys.BindKey(EKeys::L, IE_Pressed, this, &AOffroadJeepPawn::ToggleLowRange);
	Keys.BindKey(EKeys::F, IE_Pressed, this, &AOffroadJeepPawn::ToggleLamps);
	Keys.BindKey(EKeys::B, IE_Pressed, this, &AOffroadJeepPawn::ToggleLocks);
	Keys.BindKey(EKeys::P, IE_Pressed, this, &AOffroadJeepPawn::TogglePressure);
	Keys.BindKey(EKeys::J, IE_Pressed, this, &AOffroadJeepPawn::Recover);
}

void AOffroadJeepPawn::ReadLook()
{
	APlayerController* Eyes = Rider.Get();
	if (!Eyes) { return; }
	if (!bAutoDrive)
	{
		float MouseX = 0.0f, MouseY = 0.0f;
		Eyes->GetInputMouseDelta(MouseX, MouseY);
		LookYaw = FMath::Clamp(LookYaw + MouseX * 1.6, -150.0, 150.0);
		LookPitch = FMath::Clamp(LookPitch + MouseY * 1.6, -60.0, 45.0);
	}
	// Les autres joueurs voient sa tete tourner.
	Eyes->SetControlRotation(FRotator(LookPitch, GetActorRotation().Yaw + LookYaw, 0));
}

void AOffroadJeepPawn::ReadDriver(float DeltaSeconds)
{
	double Gas = 0.0, Back = 0.0, Steer = 0.0;
	bool bHandbrake = true;
	if (bAutoDrive)
	{
		if (!Driver) { FScopeLock Lock(&SimLock); Input.Ignition = true; }
		Gas = AutoThrottle;
		Back = AutoBrake;
		Steer = AutoSteer;
		bHandbrake = AutoThrottle <= 0.0 && SpeedMs() < 0.3;
	}
	else if (const APlayerController* Player = IsDrivenHere() ? Rider.Get() : nullptr)
	{
		// ZQSD ou WASD selon le clavier, et les fleches.
		const auto Down = [Player](const FKey& A, const FKey& B, const FKey& C) { return Player->IsInputKeyDown(A) || Player->IsInputKeyDown(B) || Player->IsInputKeyDown(C); };
		const FKey LeftKey = ShiftDownKey() == EKeys::A ? EKeys::Q : EKeys::A;
		Gas = Down(EKeys::W, EKeys::Z, EKeys::Up) ? 1.0 : 0.0;
		Back = Down(EKeys::S, EKeys::S, EKeys::Down) ? 1.0 : 0.0;
		Steer = (Down(EKeys::D, EKeys::D, EKeys::Right) ? 1.0 : 0.0) - (Down(LeftKey, LeftKey, EKeys::Left) ? 1.0 : 0.0);
		Gas = FMath::Max<double>(Gas, Player->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis));
		Back = FMath::Max<double>(Back, Player->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis));
		if (FMath::Abs(Player->GetInputAnalogKeyState(EKeys::Gamepad_LeftX)) > 0.12f) { Steer = Player->GetInputAnalogKeyState(EKeys::Gamepad_LeftX); }
		bHandbrake = Player->IsInputKeyDown(EKeys::SpaceBar);
		// S et Espace ensemble : le frein a main reste serre. Ensuite, Espace suffit pour le desserrer, avec ou sans S.
		// Un appui sur Espace ne fait qu'une chose : il faut relacher la touche avant de resserrer.
		if (!bHandbrake) { bParkGesture = false; }
		else if (!bParkGesture && (Input.Parked || Back > 0.5))
		{
			FScopeLock Lock(&SimLock);
			Input.Parked = !Input.Parked;
			bParkGesture = true;
		}
	}

	const double Speed = SpeedMs();
	FScopeLock Lock(&SimLock);

	GearPause -= DeltaSeconds;
	if (bAutoDrive && !bAutoManual)
	{
		// Pilote des essais : il passe les rapports lui-meme.
		if (Back > 0.1 && Speed < 0.4 && Gas < 0.1) { Input.Gear = -1; }
		else if (Gas > 0.1 && Input.Gear < 1 && Speed > -0.6) { Input.Gear = 1; GearPause = 0.5; }
		else if (Input.Gear >= 1 && GearPause <= 0.0)
		{
			const double Geared = Sim.RpmInGear(Input, Input.Gear);
			if (Geared > 3500.0 && Input.Gear < Sim.GearCount()) { ++Input.Gear; GearPause = 0.8; }
			else if (Geared < 1500.0 && Input.Gear > 1) { --Input.Gear; GearPause = 0.5; }
		}
		if (Input.Gear < 0) { Swap(Gas, Back); }
	}

	// Le pilote des essais garde son volant a lui, pour que les mesures restent comparables. Celui du joueur est plus doux, et se regle.
	double MaxSteer = FMath::GetMappedRangeValueClamped(FVector2D(5.0, 22.0), FVector2D(38.0, 12.0), FMath::Abs(Speed));
	if (bAutoDrive) { SteerDeg = FMath::FInterpTo(SteerDeg, Steer * MaxSteer, DeltaSeconds, 8.0); }
	else
	{
		const double Sense = OffroadComfort::Steering();
		MaxSteer = MostSteerDeg(Speed, Sense);
		SteerDeg = TurnWheel(SteerDeg, Steer, Speed, Sense, DeltaSeconds);
	}

	// Une touche ne se dose pas. Volant braque, le pied se releve quand les roues avant
	// patinent : une roue qui patine ne dirige plus. En ligne droite, rien n'est corrige.
	double WantedGas = Gas;
	if (!bAutoDrive || bAutoKeyboard)
	{
		const double Turned = FMath::Clamp(FMath::Abs(SteerDeg) / MaxSteer, 0.0, 1.0);
		const double Slip = FMath::Max(FMath::Abs(Wheels[0].SlipMs), FMath::Abs(Wheels[1].SlipMs));
		WantedGas *= 1.0 - Turned * FMath::GetMappedRangeValueClamped(FVector2D(0.25, 1.2), FVector2D(0.0, 0.9), Slip);
	}
	Pedal = FMath::FInterpConstantTo(Pedal, WantedGas, DeltaSeconds, WantedGas > Pedal ? 3.0 : 8.0);
	// Embrayage enfonce le temps de passer un rapport.
	Input.Throttle = !bAutoDrive && GearPause > 0.0 ? 0.0 : Pedal;
	Input.Brake = Back;
	Input.Handbrake = bHandbrake || Input.Parked;
}

void AOffroadJeepPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ReadLook();
	if (!bRemote)
	{
		LookForPlanks();
		ReadDriver(DeltaSeconds);
		UpdateHold(DeltaSeconds);
	}
	UpdateIgnition(DeltaSeconds);
	bool bOn, bBrake, bReverse;
	{
		FScopeLock Lock(&SimLock);
		bOn = Input.Lamps;
		bBrake = Input.Ignition && Input.Brake > 0.05;
		bReverse = Input.Ignition && Input.Gear < 0;
	}
	Lamps->Show(bOn, bBrake, bReverse, Terrain ? Terrain->GetNight() : 0.0);
	BendGrass();
	HoodAngle = FMath::FInterpTo(HoodAngle, bHoodOpen ? 62.0 : 0.0, DeltaSeconds, 4.0);
	HoodPivot->SetRelativeRotation(FRotator(HoodAngle, 0, 0));
	Bodywork->Animate(DeltaSeconds);
	RefreshParts();
	EngineRoot->SetVisibility(!bEngineHidden, true);

	FScopeLock Lock(&SimLock);
	for (int32 I = 0; I < WheelCount; ++I)
	{
		WheelPivots[I]->SetRelativeLocation(WheelMount(I) - FVector(0, 0, Wheels[I].StrutM * 100.0));
		WheelPivots[I]->SetRelativeRotation(FRotator(0, I < 2 ? SteerDeg : 0.0, 0));
		WheelSpinners[I]->AddLocalRotation(FRotator(FMath::Fmod(-FMath::RadiansToDegrees(Wheels[I].Spin) * DeltaSeconds, 360.0), 0, 0));
	}
	PoseParts();
	SteeringWheel->SetRelativeRotation((FQuat(FRotator(-62, 0, 0)) * FQuat(FVector::UpVector, FMath::DegreesToRadians(SteerDeg * 7.0))).Rotator());
	MoveHead(DeltaSeconds);
}

// La tete est posee sur un cou souple : elle encaisse les bosses, part en avant au freinage et resiste au roulis.
// Tout vient du mouvement vu a l'ecran, donc un passager ou un ami le ressent aussi.
void AOffroadJeepPawn::MoveHead(float DeltaSeconds)
{
	const FTransform Body = GetActorTransform();
	const FVector Seat = Body.TransformPosition(FVector(-12, RiderSeat == 2 ? 34 : -34, 78)) * 0.01;
	const double Dt = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.001, 0.1), Much = OffroadComfort::HeadMotion();
	const FVector Moving = (Seat - LastSeat) / Dt;
	const bool bJump = FVector::DistSquared(Seat, LastSeat) > 25.0 || Hold != EHold::None;
	LastSeat = Seat;
	if (bJump) { SeatSpeed = HeadAt = HeadSpeed = Shove = FVector::ZeroVector; Sway = FVector2D::ZeroVector; }
	else
	{
		const FVector Before = SeatSpeed;
		SeatSpeed += (Moving - SeatSpeed) * (1.0 - FMath::Exp(-Dt / 0.030));
		Shove += (Body.InverseTransformVectorNoScale((SeatSpeed - Before) / Dt) - Shove) * (1.0 - FMath::Exp(-Dt / 0.020));
		// Un ressort a 2,1 battements par seconde, un peu amorti.
		constexpr double Stiff = 174.0, Damp = 13.0;
		for (int32 Part = 0; Part < 4; ++Part)
		{
			const double H = Dt / 4.0;
			HeadSpeed += (-Shove.BoundToCube(25.0) - HeadAt * Stiff - HeadSpeed * Damp) * H;
			HeadAt += HeadSpeed * H;
		}
		HeadAt = FVector(FMath::Clamp(HeadAt.X, -0.09, 0.09), FMath::Clamp(HeadAt.Y, -0.07, 0.07), FMath::Clamp(HeadAt.Z, -0.08, 0.06));
		// Le regard reste en partie a l'horizontale : seuls les mouvements rapides de la caisse passent.
		const FRotator Now = Body.Rotator();
		const FVector2D Lean(FRotator::NormalizeAxis(Now.Pitch), FRotator::NormalizeAxis(Now.Roll));
		Sway += (Lean - Sway) * (1.0 - FMath::Exp(-Dt / 0.35));
	}
	const FVector At = HeadAt * (100.0 * Much);
	const FRotator Real = Body.Rotator();
	InsideCamera->SetRelativeLocation(FVector(-12, RiderSeat == 2 ? 34 : -34, 78) + At);
	InsideCamera->SetRelativeRotation(FRotator(LookPitch + Much * 22.0 * HeadAt.Z + Much * 14.0 * HeadAt.X, LookYaw, Much * (-0.25 * FRotator::NormalizeAxis(Real.Roll) + 30.0 * HeadAt.Y)));
	// De dehors, l'image suit un peu les mouvements de la caisse.
	const double Pitch = FMath::Clamp(Sway.X, -20.0, 20.0), Roll = FMath::Clamp(Sway.Y, -20.0, 20.0);
	ChaseArm->SetWorldRotation(FRotator(-14.0 + LookPitch * 0.5 + Much * 0.35 * Pitch, Real.Yaw + LookYaw, Much * 0.25 * Roll));
	ChaseArm->SocketOffset = FVector(0.0, At.Y * 0.6, At.Z * 1.2);
}

// --- Pont elevateur et cric -------------------------------------------------

void AOffroadJeepPawn::BeginHold(EHold Kind)
{
	Hold = Kind;
	HoldAmount = 0.0;
	HoldTarget = 1.0;
	HoldBase = GetActorTransform();
	bHeld = true;
	Chassis->SetSimulatePhysics(false);
}

void AOffroadJeepPawn::RaiseOnLift()
{
	if (Hold == EHold::None) { BeginHold(EHold::Lift); }
	else if (Hold == EHold::Lift) { HoldTarget = 1.0; }
}

void AOffroadJeepPawn::RaiseOnJack(int32 Wheel)
{
	if (Hold != EHold::None) { return; }
	JackedWheel = Wheel;
	BeginHold(EHold::Jack);
	JackMesh->SetVisibility(true);
}

bool AOffroadJeepPawn::LowerToGround()
{
	{
		FScopeLock Lock(&SimLock);
		for (int32 I = 0; I < WheelCount; ++I)
		{
			if (!Sim.Part(WheelSlot(I)) || !Sim.Part(SpringSlot(I))) { return false; }
		}
		if (!Sim.Part(Slot::FrontAxle) || !Sim.Part(Slot::RearAxle)) { return false; }
	}
	HoldTarget = 0.0;
	return true;
}

bool AOffroadJeepPawn::IsJackShown() const { return JackMesh->IsVisible(); }

// Le cric, entre le sol et le coin qu'il souleve.
void AOffroadJeepPawn::ShowJack()
{
	const FVector Corner = WheelMount(JackedWheel);
	const FVector Under = GetActorTransform().TransformPosition(FVector(Corner.X * 0.72, Corner.Y * 0.80, -22.0));
	FHitResult Hit;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(OffroadJack), false, this);
	const FVector Ground = GetWorld()->LineTraceSingleByChannel(Hit, Under, Under - FVector(0, 0, 150), ECC_Wheel, Query) ? FVector(Hit.ImpactPoint) : Under - FVector(0, 0, 40);
	JackMesh->SetWorldLocationAndRotation((Under + Ground) * 0.5, FRotator(0, GetActorRotation().Yaw, 0));
	JackMesh->SetWorldScale3D(FVector(0.18, 0.14, FMath::Max(0.1, (Under.Z - Ground.Z) * 0.01)));
}

void AOffroadJeepPawn::UpdateHold(float DeltaSeconds)
{
	if (Hold == EHold::None) { return; }
	const double Seconds = Hold == EHold::Lift ? 4.0 : 2.0;
	HoldAmount = FMath::FInterpConstantTo(HoldAmount, HoldTarget, DeltaSeconds, 1.0 / Seconds);
	const double Ease = HoldAmount * HoldAmount * (3.0 - 2.0 * HoldAmount);

	FVector Place = HoldBase.GetLocation();
	FRotator Turn = HoldBase.Rotator();
	if (Hold == EHold::Lift)
	{
		Place.Z += Ease * LiftHeightCm;
		Turn.Pitch *= 1.0 - Ease;
		Turn.Roll *= 1.0 - Ease;
	}
	else
	{
		// Le cric souleve un seul coin.
		Place.Z += Ease * 7.0;
		Turn.Pitch += Ease * (JackedWheel < 2 ? 2.2 : -2.2);
		Turn.Roll += Ease * (JackedWheel % 2 == 0 ? 5.5 : -5.5);
	}
	SetActorLocationAndRotation(Place, Turn, false, nullptr, ETeleportType::TeleportPhysics);

	// Les roues pendent, ou restent posees si elles touchent encore.
	FCollisionQueryParams Query(SCENE_QUERY_STAT(OffroadHold), false, this);
	{
		FScopeLock Lock(&SimLock);
		for (int32 I = 0; I < WheelCount; ++I)
		{
			const FVector Mount = GetActorTransform().TransformPosition(WheelMount(I));
			const double Radius = Sim.WheelRadius(I) * 100.0, Rest = Sim.RestStrutLength(I) * 100.0;
			FHitResult Hit;
			const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Mount, Mount - GetActorUpVector() * (Rest + Radius), ECC_Wheel, Query);
			double Down = bHit ? Hit.Distance - Radius : Rest;
			if (bHit && Terrain && Hit.GetActor() == Terrain)
			{
				FScopeLock Ground(&Terrain->GroundLock);
				Down += FMath::Max(0.0, Terrain->Field.DepthAt(Hit.ImpactPoint.X * 0.01, Hit.ImpactPoint.Y * 0.01)) * 100.0;
			}
			Wheels[I].StrutM = FMath::Clamp(Down, 18.0, Rest) * 0.01;
			Wheels[I].Spin = Wheels[I].SlipMs = Wheels[I].SinkM = 0.0;
		}
	}
	if (Hold == EHold::Jack) { ShowJack(); }

	if (HoldTarget <= 0.0 && HoldAmount <= 0.0)
	{
		Hold = EHold::None;
		JackedWheel = -1;
		JackMesh->SetVisibility(false);
		Chassis->SetSimulatePhysics(true);
		OnLoadChanged();
		{
			FScopeLock Lock(&SimLock);
			for (int32 I = 0; I < WheelCount; ++I) { LastStrut[I] = Wheels[I].StrutM; }
		}
		bHeld = false;
	}
}

double AOffroadJeepPawn::SpeedMs() const
{
	return FVector::DotProduct(GetVelocity(), GetActorForwardVector()) * 0.01;
}

double AOffroadJeepPawn::GetPhysicsAngularVelocityZ() const
{
	return bRemote ? RemoteTurn : Chassis->GetPhysicsAngularVelocityInRadians().Z;
}

FVector AOffroadJeepPawn::PartLocation(Slot Where) const
{
	const SlotPoint P = SlotPosition(Where);
	return GetActorTransform().TransformPosition(FVector(P.Forward * 100.0, P.Right * 100.0, P.Up * 100.0 - MountHeightCm));
}

AOffroadJeepPawn::FWheelView AOffroadJeepPawn::GetWheel(int32 Index) const
{
	FScopeLock Lock(&SimLock);
	return Wheels[Index];
}

FTransform AOffroadJeepPawn::PoseAt(const FVector& Ground, float YawDeg)
{
	const double X = Ground.X * 0.01, Y = Ground.Y * 0.01;
	FRotator Turned(0, YawDeg, 0);
	double Above = MountHeightCm + 2.0;
	if (Terrain)
	{
		Terrain->Prepare(X, Y);
		if (offroad::valley::Outside(X, Y) > 0.0)
		{
			// Sur un flanc de montagne, on la pose dans le sens de la pente.
			const auto H = [this, X, Y](double DX, double DY) { return Terrain->MeshHeightM(X + DX, Y + DY); };
			const FVector Up = FVector((H(-1.6, 0) - H(1.6, 0)) / 3.2, (H(0, -1.6) - H(0, 1.6)) / 3.2, 1.0).GetSafeNormal();
			Turned = FRotationMatrix::MakeFromZX(Up, Turned.Vector()).Rotator();
			Above += 14.0;
			// Au-dessus des pierres : posee a l'interieur d'un bloc, elle serait projetee en l'air et creverait.
			double Top = 0.0;
			const FVector2D Fore = FVector2D(Turned.Vector()).GetSafeNormal(), Side(-Fore.Y, Fore.X);
			for (int32 I = -6; I <= 6; ++I) { for (int32 K = -3; K <= 3; ++K) { const FVector2D P = FVector2D(X, Y) + Fore * (0.27 * I) + Side * (0.29 * K); Top = FMath::Max(Top, Terrain->GrainM(P.X, P.Y)); } }
			Above += 100.0 * FMath::Min(Top, 0.6);
		}
	}
	return FTransform(Turned, Ground + FVector(0, 0, Above));
}

void AOffroadJeepPawn::PlaceAt(const FVector& Ground, float YawDeg)
{
	const FTransform Pose = PoseAt(Ground, YawDeg);
	SetActorLocationAndRotation(Pose.GetLocation(), Pose.GetRotation(), false, nullptr, ETeleportType::ResetPhysics);
	Chassis->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Chassis->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	++Jumps;
}

// --- A plusieurs ----------------------------------------------------------------

void AOffroadJeepPawn::FollowOther()
{
	RemoteVelocity = GetVelocity();
	bRemote = true;
	Chassis->SetSimulatePhysics(false);
}

JeepMove AOffroadJeepPawn::Describe(double TimeS) const
{
	JeepMove M;
	M.TimeS = TimeS;
	const FVector Here = GetActorLocation() * 0.01, Going = GetVelocity() * 0.01;
	const FVector Turning = bRemote ? FVector(0, 0, RemoteTurn) : Chassis->GetPhysicsAngularVelocityInRadians();
	const FQuat Q = GetActorQuat();
	for (int32 I = 0; I < 3; ++I) { M.Place[I] = Here[I]; M.Speed[I] = Going[I]; M.Spin[I] = Turning[I]; }
	M.Turn[0] = Q.X; M.Turn[1] = Q.Y; M.Turn[2] = Q.Z; M.Turn[3] = Q.W;
	M.HoodOpen = bHoodOpen;
	M.Jumps = Jumps;
	// Deux bits pour pont ou cric, un bit une fois leve, puis la roue.
	M.Held = static_cast<std::uint8_t>(static_cast<int32>(GetHold()) | (IsRaised() ? 4 : 0) | (FMath::Max(0, JackedWheel) << 4));
	M.LiftM = GetLiftCm() * 0.01;
	FScopeLock Lock(&SimLock);
	for (int32 I = 0; I < WheelCount; ++I)
	{
		M.Strut[I] = Wheels[I].StrutM;
		M.Sink[I] = Wheels[I].SinkM;
		M.WheelSpin[I] = Wheels[I].Spin;
		M.Slip[I] = Wheels[I].SlipMs;
		M.Grounded[I] = Wheels[I].bGrounded;
	}
	M.SteerDeg = SteerDeg;
	M.Rpm = Sim.EngineRpm();
	M.BoostBar = Sim.BoostBar();
	M.Drowned = Sim.IsDrowned();
	M.Input = Input;
	return M;
}

void AOffroadJeepPawn::Show(const JeepMove& M)
{
	const FQuat Q(M.Turn[0], M.Turn[1], M.Turn[2], M.Turn[3]);
	SetActorLocationAndRotation(FVector(M.Place[0], M.Place[1], M.Place[2]) * 100.0, Q, false, nullptr, ETeleportType::TeleportPhysics);
	RemoteVelocity = FVector(M.Speed[0], M.Speed[1], M.Speed[2]) * 100.0;
	RemoteTurn = M.Spin[2];
	bHoodOpen = M.HoodOpen;
	Jumps = M.Jumps;
	RemoteHold = static_cast<EHold>(FMath::Min(M.Held & 3, 2));
	bRemoteRaised = (M.Held & 4) != 0;
	JackedWheel = RemoteHold == EHold::Jack ? (M.Held >> 4) & 3 : -1;
	if (JackMesh->IsVisible() != (RemoteHold == EHold::Jack)) { JackMesh->SetVisibility(RemoteHold == EHold::Jack); }
	if (RemoteHold == EHold::Jack) { ShowJack(); }
	RemoteLiftCm = M.LiftM * 100.0;
	FScopeLock Lock(&SimLock);
	SteerDeg = M.SteerDeg;
	Input = M.Input;
	StateIO::Follow(Sim, M);
	const double Share = Physical.MassKg * 9.81 / WheelCount;
	for (int32 I = 0; I < WheelCount; ++I)
	{
		FWheelView& W = Wheels[I];
		W.StrutM = M.Strut[I];
		W.SinkM = M.Sink[I];
		W.Spin = M.WheelSpin[I];
		W.SlipMs = M.Slip[I];
		W.bGrounded = M.Grounded[I];
		W.LoadN = M.Grounded[I] ? Share : 0.0;
		if (!Terrain) { continue; }
		// Le sol et l'eau sont les memes ici : inutile de les envoyer.
		const FVector Low = GetActorTransform().TransformPosition(WheelMount(I) - FVector(0, 0, (W.StrutM + Sim.WheelRadius(I)) * 100.0)) * 0.01;
		W.Ground = AOffroadTerrain::GroundAt(Low.X, Low.Y);
		W.Moisture = Terrain->MoistureAt(Low.X, Low.Y);
		W.bSoft = Terrain->SoilAt(Low.X, Low.Y).BearingModulus > 0.0;
		double Level = 0.0;
		W.WaterM = Terrain->WaterLevelM(Low.X, Low.Y, Level) ? FMath::Max(0.0, Level - Low.Z) : 0.0;
		if (W.WaterM <= 0.0 && W.bGrounded) { W.WaterM = Terrain->PuddleM(Low.X, Low.Y); }
	}
}

void AOffroadJeepPawn::TakeOver(const JeepMove& M)
{
	Show(M);
	{
		FScopeLock Lock(&SimLock);
		for (int32 I = 0; I < WheelCount; ++I) { LastStrut[I] = FMath::Max(0.18, M.Strut[I] - M.Sink[I]); }
		bWasDrowned = Sim.IsDrowned();
		CrankS = -1.0;
		Pedal = 0.0;
	}
	Chassis->SetSimulatePhysics(true);
	OnLoadChanged();
	Chassis->SetPhysicsLinearVelocity(RemoteVelocity);
	Chassis->SetPhysicsAngularVelocityInRadians(FVector(M.Spin[0], M.Spin[1], M.Spin[2]));
	bRemote = false;
	if (Driver) { bHoodOpen = false; }
	if (Driver && Driver->IsLocallyControlled()) { StartEngine(); }
	else if (!bAutoDrive) { StopEngine(); }
}

void AOffroadJeepPawn::WriteState(Bytes& Out) const
{
	FScopeLock Lock(&SimLock);
	ByteWriter W(Out);
	W.F64(Leak);
	for (const double Along : Rolled) { W.F64(FMath::Fmod(Along, 40.96)); }
	Bytes Rest;
	StateIO::Write(Sim, Rest);
	Out.insert(Out.end(), Rest.begin(), Rest.end());
}

bool AOffroadJeepPawn::ReadState(const Bytes& In)
{
	constexpr size_t Own = 8 * (1 + WheelCount);
	if (In.size() < Own) { return false; }
	bool bChanged = false, bTrunk = false;
	{
		FScopeLock Lock(&SimLock);
		const uint64 Before = StateIO::Layout(Sim);
		const auto Inside = [this] { TArray<uint32> Uids; for (const Grid::Entry& E : Sim.Trunk.Entries()) { Uids.Add(E.Object.Uid); } Uids.Sort(); return Uids; };
		const TArray<uint32> Loaded = Inside();
		if (!StateIO::Read(Sim, Bytes(In.begin() + Own, In.end()))) { return false; }
		ByteReader R(In.data(), Own);
		Leak = R.F64();
		for (double& Along : Rolled) { Along = R.F64(); }
		bChanged = StateIO::Layout(Sim) != Before;
		bTrunk = Inside() != Loaded;
	}
	// Un ami s'est servi dans le coffre : on voit la porte arriere s'ouvrir.
	if (bTrunk) { Bodywork->OpenTailgate(); }
	// Une piece ou un objet a bouge : le poids et l'aspect changent.
	if (bChanged) { OnLoadChanged(); }
	return true;
}

void AOffroadJeepPawn::WriteSave(Bytes& Out) const
{
	JeepMove M = Describe(0.0);
	const bool bUp = !bRemote && Hold != EHold::None && HoldTarget > 0.5;
	if (!bRemote && Hold != EHold::None)
	{
		// La place au sol, d'ou on la relevera.
		const FVector Low = HoldBase.GetLocation() * 0.01;
		const FQuat Q = HoldBase.GetRotation();
		for (int32 I = 0; I < 3; ++I) { M.Place[I] = Low[I]; }
		M.Turn[0] = Q.X; M.Turn[1] = Q.Y; M.Turn[2] = Q.Z; M.Turn[3] = Q.W;
	}
	for (int32 I = 0; I < 3; ++I) { M.Speed[I] = M.Spin[I] = 0.0; }
	M.Held = 0;
	M.LiftM = 0.0;
	Bytes Move, State;
	M.Write(Move);
	WriteState(State);
	ByteWriter W(Out);
	W.Whole(bUp ? static_cast<int64>(Hold) : 0, 1);
	W.Whole(FMath::Max(0, JackedWheel), 1);
	W.Whole(static_cast<int64>(Move.size()), 2);
	Out.insert(Out.end(), Move.begin(), Move.end());
	Out.insert(Out.end(), State.begin(), State.end());
}

bool AOffroadJeepPawn::ReadSave(const Bytes& In, TFunctionRef<TOptional<FVector2D>(const FVector&)> Elsewhere)
{
	ByteReader R(In.data(), In.size());
	const EHold Kind = static_cast<EHold>(FMath::Clamp<int64>(R.Whole(1, false), 0, 2));
	const int32 Wheel = static_cast<int32>(FMath::Clamp<int64>(R.Whole(1, false), 0, WheelCount - 1));
	const size_t Size = static_cast<size_t>(R.Whole(2, false));
	JeepMove M;
	if (!R.Good() || In.size() < 4 + Size || !M.Read(Bytes(In.begin() + 4, In.begin() + 4 + Size))) { return false; }
	if (!ReadState(Bytes(In.begin() + 4 + Size, In.end()))) { return false; }
	// Avant de la confier a la physique : la deplacer juste apres ne marche pas, elle reviendrait a son ancienne place.
	if (const TOptional<FVector2D> To = Elsewhere(FVector(M.Place[0], M.Place[1], M.Place[2]) * 100.0))
	{
		const FTransform Pose = PoseAt(AOffroadTerrain::OnGround(To->X, To->Y), static_cast<float>(FQuat(M.Turn[0], M.Turn[1], M.Turn[2], M.Turn[3]).Rotator().Yaw));
		const FQuat Q = Pose.GetRotation();
		const double Place[] = { Pose.GetLocation().X * 0.01, Pose.GetLocation().Y * 0.01, Pose.GetLocation().Z * 0.01 }, Turn[] = { Q.X, Q.Y, Q.Z, Q.W };
		for (int32 I = 0; I < 3; ++I) { M.Place[I] = Place[I]; M.Speed[I] = M.Spin[I] = 0.0; }
		for (int32 I = 0; I < 4; ++I) { M.Turn[I] = Turn[I]; }
	}
	if (Terrain) { Terrain->Prepare(M.Place[0], M.Place[1]); }
	TakeOver(M);
	if (Kind == EHold::Lift) { RaiseOnLift(); } else if (Kind == EHold::Jack) { RaiseOnJack(Wheel); }
	if (Kind != EHold::None) { HoldAmount = 1.0; UpdateHold(0.0f); }
	return true;
}

void AOffroadJeepPawn::AutoOff()
{
	bAutoDrive = false;
	if (!bRemote && !Driver) { StopEngine(); }
}

void AOffroadJeepPawn::AutoStop()
{
	AutoThrottle = 0.0;
	AutoSteer = 0.0;
	AutoBrake = SpeedMs() > 0.3 ? 1.0 : 0.0;
}

bool AOffroadJeepPawn::AutoDriveTo(const FVector2D& TargetM, double WantedMs, double Tolerance)
{
	const FVector2D To = TargetM - FVector2D(GetActorLocation()) * 0.01;
	if (To.Size() < Tolerance) { return true; }
	const double Heading = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X));
	const double Error = FMath::FindDeltaAngleDegrees(static_cast<double>(GetActorRotation().Yaw), Heading);
	const double Wanted = WantedMs * FMath::GetMappedRangeValueClamped(FVector2D(10, 60), FVector2D(1.0, 0.45), FMath::Abs(Error));
	double Slip = 0.0;
	for (int32 I = 0; I < WheelCount; ++I) { Slip = FMath::Max(Slip, GetWheel(I).SlipMs); }
	double Gas = FMath::Clamp(0.35 + 0.5 * (Wanted - SpeedMs()), 0.0, 1.0);
	if (Slip > 0.6) { Gas = FMath::Max(0.0, Gas - 0.5 * (Slip / 0.6 - 1.0)); }
	bAutoDrive = true;
	AutoThrottle = Gas;
	AutoBrake = SpeedMs() > Wanted + 1.5 ? 0.35 : 0.0;
	AutoSteer = FMath::Clamp(Error / 25.0, -1.0, 1.0);
	return false;
}

void AOffroadJeepPawn::PushMessage(const FString& Text)
{
	Messages.Add(Text);
}

TArray<FString> AOffroadJeepPawn::TakeMessages()
{
	FScopeLock Lock(&SimLock);
	return MoveTemp(Messages);
}

void AOffroadJeepPawn::ToggleFourWheel()
{
	FScopeLock Lock(&SimLock);
	Input.RearEngaged = !Input.RearEngaged;
	if (Input.RearEngaged && !Sim.RearDriven(Input))
	{
		PushMessage(TEXT("Le levier 4x4 bouge, mais rien ne se passe à l'arrière"));
	}
}

void AOffroadJeepPawn::ToggleLowRange()
{
	if (FMath::Abs(SpeedMs()) > 2.0) { FScopeLock Lock(&SimLock); PushMessage(TEXT("Ralentis pour changer de gamme")); return; }
	FScopeLock Lock(&SimLock);
	Input.LowRange = !Input.LowRange;
}

void AOffroadJeepPawn::ToggleLocks()
{
	FScopeLock Lock(&SimLock);
	Input.LockFront = Input.LockRear = !Input.LockFront;
}

void AOffroadJeepPawn::TogglePressure()
{
	FScopeLock Lock(&SimLock);
	Sim.TyrePressureBar = Sim.TyrePressureBar > 1.0 ? 0.6 : 1.8;
}

void AOffroadJeepPawn::ToggleCamera()
{
	SetChaseCamera(!bChaseView);
}

void AOffroadJeepPawn::SetChaseCamera(bool bChase)
{
	bChaseView = bChase;
	InsideCamera->SetActive(!bChase);
	ChaseCamera->SetActive(bChase);
}

void AOffroadJeepPawn::Recover()
{
	if (Hold != EHold::None) { return; }
	FVector Here = GetActorLocation();
	if (Terrain && Terrain->WaterDepthM(Here.X * 0.01, Here.Y * 0.01) > 0.25)
	{
		if (offroad::valley::Outside(Here.X * 0.01, Here.Y * 0.01) > 0.0)
		{
			// Riviere, lac ou mer : la rive la plus proche, si possible assez plate.
			const double HX = Here.X * 0.01, HY = Here.Y * 0.01;
			for (const double Steepest : { 0.35, 0.8, 9.0 })
			{
				for (double Far = 4.0; Far < 400.0; Far *= 1.12)
				{
					for (int32 I = 0; I < 24; ++I)
					{
						const double A = I * PI / 12.0, PX = HX + Far * FMath::Cos(A), PY = HY + Far * FMath::Sin(A), H = AOffroadTerrain::HeightM(PX, PY);
						if (Terrain->WaterDepthM(PX, PY) > 0.0 || FMath::Max(FMath::Abs(AOffroadTerrain::HeightM(PX + 2.5, PY) - H), FMath::Abs(AOffroadTerrain::HeightM(PX, PY + 2.5) - H)) > Steepest * 2.5) { continue; }
						PlaceAt(AOffroadTerrain::OnGround(PX, PY), GetActorRotation().Yaw);
						return;
					}
				}
			}
			return;
		}
		// Dans le torrent du terrain d'essai : on ressort sur la berge la plus proche, face au gue.
		const double Y = AOffroadTerrain::FordY(), River = AOffroadTerrain::RiverX(Y);
		const double Side = Here.X * 0.01 < River ? -1.0 : 1.0;
		const double X = River + Side * 15.0;
		PlaceAt(AOffroadTerrain::OnGround(X, AOffroadTerrain::TrackY(X)), GetActorRotation().Yaw);
		return;
	}
	PlaceAt(AOffroadTerrain::OnGround(Here.X * 0.01, Here.Y * 0.01), GetActorRotation().Yaw);
}

// --- Contact et bruits ---------------------------------------------------------

void AOffroadJeepPawn::Emit(Hit Kind, double Volume)
{
	FScopeLock Lock(&SoundLock);
	if (Sounds.Num() < 24) { Sounds.Add({ Kind, Volume }); }
	if (bEcho && Echo.Num() < 24) { Echo.Add({ Kind, Volume }); }
}

void AOffroadJeepPawn::Hear(Hit Kind, double Volume)
{
	FScopeLock Lock(&SoundLock);
	if (Sounds.Num() < 24) { Sounds.Add({ Kind, Volume }); }
}

TArray<AOffroadJeepPawn::FSoundEvent> AOffroadJeepPawn::TakeSounds()
{
	FScopeLock Lock(&SoundLock);
	return MoveTemp(Sounds);
}

TArray<AOffroadJeepPawn::FSoundEvent> AOffroadJeepPawn::TakeEcho()
{
	FScopeLock Lock(&SoundLock);
	return MoveTemp(Echo);
}

void AOffroadJeepPawn::SetEcho(bool bOn)
{
	FScopeLock Lock(&SoundLock);
	bEcho = bOn;
	Echo.Reset();
}

void AOffroadJeepPawn::SetDriver(AOffroadCharacter* InDriver)
{
	if (Driver == InDriver) { return; }
	Driver = InDriver;
	// Le moteur obeit a la machine qui calcule la jeep. Ailleurs, on ne fait que l'entendre.
	if (bRemote) { return; }
	if (Driver) { bHoodOpen = false; }
	if (!Driver) { StopEngine(); }
	else if (Driver->IsLocallyControlled()) { StartEngine(); }
}

bool AOffroadJeepPawn::CanChangeHand() const
{
	return Hold == EHold::None && !(Driver && Driver->IsLocallyControlled());
}

void AOffroadJeepPawn::PlayDoor(uint8 Seat)
{
	Bodywork->OpenDoor(Seat);
	// Chaque jeu voit la portiere s'ouvrir : ce bruit n'a pas besoin de voyager.
	Hear(Hit::DoorOpen, 0.7);
	Later.Add({ 0.55, { Hit::Door, 0.9 }, false });
}

void AOffroadJeepPawn::StartEngine()
{
	FScopeLock Lock(&SimLock);
	Later.RemoveAll([](const FLater& L) { return L.bEngine; });
	// Le conducteur d'avant a pu la laisser en marche arriere.
	Input.Gear = 1;
	if (Input.Ignition) { return; }
	CrankS = 1.25;
	if (Sim.Motor.BuildMap().Runs && !Sim.IsDrowned()) { Later.Add({ 1.0, { Hit::EngineStart, 1.0 }, true }); }
}

void AOffroadJeepPawn::StopEngine()
{
	FScopeLock Lock(&SimLock);
	Later.RemoveAll([](const FLater& L) { return L.bEngine; });
	CrankS = -1.0;
	if (Input.Ignition && Sim.EngineRpm() > 100.0) { Emit(Hit::EngineStop, 1.0); }
	Input.Ignition = false;
}

void AOffroadJeepPawn::UpdateIgnition(float DeltaSeconds)
{
	for (int32 I = Later.Num() - 1; I >= 0; --I)
	{
		if ((Later[I].InS -= DeltaSeconds) > 0.0) { continue; }
		if (Later[I].bEngine) { Emit(Later[I].Sound.Kind, Later[I].Sound.Volume); }
		else { Hear(Later[I].Sound.Kind, Later[I].Sound.Volume); }
		Later.RemoveAt(I);
	}
	if (bRemote) { return; }
	FScopeLock Lock(&SimLock);
	if (CrankS > 0.0 && (CrankS -= DeltaSeconds) <= 0.0) { Input.Ignition = true; }
	// Un moteur noye toussote quelques secondes avant de repartir.
	const bool bTrying = Sim.IsDrowned() && Input.Ignition && Sim.DryingLeftS() < 3.0;
	if (bTrying && !bWetCranking) { Emit(Hit::WetStart, 1.0); }
	bWetCranking = bTrying;
}

// --- Sol et eau ---------------------------------------------------------------

void AOffroadJeepPawn::TogglePanel()
{
	const APlayerController* Seat = Rider.Get();
	if (AOffroadHUD* Screen = Seat ? Cast<AOffroadHUD>(Seat->GetHUD()) : nullptr) { Screen->TogglePanel(); }
}

void AOffroadJeepPawn::ClosePanel()
{
	const APlayerController* Seat = Rider.Get();
	const AOffroadHUD* Screen = Seat ? Cast<AOffroadHUD>(Seat->GetHUD()) : nullptr;
	if (Screen && Screen->IsPanelOpen()) { TogglePanel(); }
}

double AOffroadJeepPawn::GetNight() const { return Terrain ? Terrain->GetNight() : 0.0; }
FString AOffroadJeepPawn::GetHourText() const { return Terrain ? AOffroadTerrain::HourText(Terrain->GetHour()) : FString(); }

void AOffroadJeepPawn::ToggleLamps()
{
	FScopeLock Lock(&SimLock);
	Input.Lamps = !Input.Lamps;
}

void AOffroadJeepPawn::ToggleRain()
{
	if (!Terrain) { return; }
	Terrain->SetRaining(!Terrain->IsRaining());
	FScopeLock Lock(&SimLock);
	PushMessage(Terrain->IsRaining() ? TEXT("La pluie arrive") : TEXT("La pluie s'arrête"));
}

FString AOffroadJeepPawn::GroundName(double& SinkM) const
{
	FScopeLock Lock(&SimLock);
	int32 Deep = 0;
	for (int32 I = 1; I < WheelCount; ++I) { if (Wheels[I].SinkM > Wheels[Deep].SinkM) { Deep = I; } }
	SinkM = Wheels[Deep].SinkM;
	const EGround Ground = Wheels[Deep].Ground;
	const GroundKind Kind = Ground == EGround::Gravel ? GroundKind::Gravel : Ground == EGround::Rock ? GroundKind::Rock
		: Ground == EGround::Sand ? GroundKind::Sand : Ground == EGround::Snow ? GroundKind::Snow : Ground == EGround::Wood ? GroundKind::Wood : GroundKind::Earth;
	return OffroadShapes::ToF(MakeSoil(Kind, Wheels[Deep].Moisture).Name);
}

double AOffroadJeepPawn::GetWaterM() const
{
	FScopeLock Lock(&SimLock);
	double Most = 0.0;
	for (const FWheelView& W : Wheels) { Most = FMath::Max(Most, W.WaterM); }
	return Most;
}

void AOffroadJeepPawn::BendGrass()
{
	if (!Terrain || bHeld) { return; }
	for (int32 I = 0; I < WheelCount; ++I)
	{
		const FWheelView W = GetWheel(I);
		if (W.bGrounded && (W.SinkM > 0.004 || W.LoadN > 0.0)) { Terrain->Flatten(WheelPivots[I]->GetComponentLocation() - GetActorUpVector() * 30.0); }
	}
}

FVector AOffroadJeepPawn::WheelLow(int32 Index) const { FScopeLock Lock(&SimLock); return WheelPivots[Index]->GetComponentLocation() - GetActorUpVector() * (Sim.WheelRadius(Index) * 100.0 - 3.0); }

FVector AOffroadJeepPawn::WheelTop(int32 Index) const { return WheelPivots[Index]->GetComponentLocation() + GetActorUpVector() * 30.0 + GetActorRightVector() * (Index % 2 == 0 ? -12.0 : 12.0); }

EngineSmoke AOffroadJeepPawn::ReadSmoke() const
{
	FScopeLock Lock(&SimLock);
	return EngineSmoke::Of(Sim, Input);
}

// --- Boite manuelle et portiere ----------------------------------------------

void AOffroadJeepPawn::ShiftUp()
{
	const double Speed = SpeedMs();
	FScopeLock Lock(&SimLock);
	if (Input.Gear < 1)
	{
		if (Speed < -1.5) { PushMessage(TEXT("Arrête-toi pour passer la première")); return; }
		Input.Gear = 1;
	}
	else if (Input.Gear < Sim.GearCount()) { ++Input.Gear; }
	else { return; }
	GearPause = 0.2;
}

void AOffroadJeepPawn::ShiftDown()
{
	const double Speed = SpeedMs();
	FScopeLock Lock(&SimLock);
	if (Input.Gear < 0) { return; }
	if (Input.Gear <= 1)
	{
		if (Speed > 1.5) { PushMessage(TEXT("Arrête-toi pour passer la marche arrière")); return; }
		Input.Gear = -1;
	}
	else
	{
		if (Sim.RpmInGear(Input, Input.Gear - 1) > Sim.Motor.BuildMap().MaxRpm * 1.05) { PushMessage(TEXT("Trop vite pour rétrograder")); return; }
		--Input.Gear;
	}
	GearPause = 0.2;
}

bool AOffroadJeepPawn::IsLugging() const
{
	FScopeLock Lock(&SimLock);
	return Input.Gear > 1 && Pedal > 0.5 && Sim.RpmInGear(Input, Input.Gear) < 1500.0;
}

bool AOffroadJeepPawn::IsOverRevving() const
{
	FScopeLock Lock(&SimLock);
	return Input.Gear < Sim.GearCount() && Sim.EngineRpm() > Sim.Motor.BuildMap().MaxRpm * 0.88;
}

FKey AOffroadJeepPawn::ShiftDownKey()
{
#if PLATFORM_WINDOWS
	// 0x10 : la touche physique a gauche de "avancer".
	if (::MapVirtualKeyExW(0x10, MAPVK_VSC_TO_VK, ::GetKeyboardLayout(0)) == 'A') { return EKeys::A; }
#endif
	return EKeys::Q;
}

bool AOffroadJeepPawn::LooksAtHandle() const
{
	if (bChaseView)
	{
		// De l'exterieur : la camera doit etre du cote de la portiere.
		const FVector Side = (ChaseCamera->GetComponentLocation() - HandleLocation()).GetSafeNormal2D();
		return FVector::DotProduct(Side, GetActorRightVector() * (RiderSeat == 2 ? 1.0 : -1.0)) > 0.75;
	}
	const FVector To = (HandleLocation() - InsideCamera->GetComponentLocation()).GetSafeNormal();
	return FVector::DotProduct(To, InsideCamera->GetForwardVector()) > FMath::Cos(FMath::DegreesToRadians(12.0));
}

void AOffroadJeepPawn::PressE()
{
	if (LooksAtHandle()) { Exit(); }
	else if (IsDrivenHere()) { ShiftUp(); }
}

void AOffroadJeepPawn::PressA() { if (ShiftDownKey() == EKeys::A) { ShiftDown(); } }
void AOffroadJeepPawn::PressQ() { if (ShiftDownKey() == EKeys::Q) { ShiftDown(); } }

void AOffroadJeepPawn::Exit()
{
	AOffroadCharacter* Who = Rider.IsValid() ? Cast<AOffroadCharacter>(Rider->GetPawn()) : nullptr;
	if (!Who) { return; }
	if (FMath::Abs(SpeedMs()) < 1.5) { Who->LeaveJeep(); return; }
	FScopeLock Lock(&SimLock);
	PushMessage(TEXT("Arrête-toi avant de descendre"));
}
