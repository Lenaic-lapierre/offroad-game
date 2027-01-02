#include "OffroadCharacter.h"

#include <algorithm>

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ScopeLock.h"
#include "Net/UnrealNetwork.h"
#include "Offroad.h"
#include "OffroadAlp.h"
#include "OffroadBody.h"
#include "OffroadGameState.h"
#include "OffroadGarage.h"
#include "OffroadHUD.h"
#include "OffroadItemActor.h"
#include "OffroadJeepPawn.h"
#include "OffroadLamps.h"
#include "OffroadLink.h"
#include "OffroadSave.h"
#include "OffroadSession.h"
#include "OffroadPartShapes.h"
#include "OffroadShapes.h"
#include "OffroadShowroom.h"
#include "OffroadSoundscape.h"
#include "OffroadTerrain.h"

using namespace offroad;

AOffroadCharacter::AOffroadCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(32.0f, 88.0f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Wheel, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	bUseControllerRotationYaw = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0, 0, 72));
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(85.0f);

	Body = CreateDefaultSubobject<UOffroadBody>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetRelativeLocation(FVector(0, 0, UOffroadBody::StandingCm - 88.0));
	// Un ami reste visible meme de l'autre bout de la vallee.
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(60.0f);

	GetCharacterMovement()->MaxStepHeight = 50.0f;
	GetCharacterMovement()->SetWalkableFloorAngle(50.0f);
	GetCharacterMovement()->JumpZVelocity = 420.0f;
	// On pousse une jeep, on ne la catapulte pas.
	GetCharacterMovement()->bEnablePhysicsInteraction = false;
	// Entre amis : chaque joueur decide ou il marche. Le sol creuse et le courant sont calcules chez lui.
	GetCharacterMovement()->bIgnoreClientMovementErrorChecksAndCorrection = true;
	GetCharacterMovement()->bServerAcceptClientAuthoritativePosition = true;
}

void AOffroadCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	PlayerInputComponent->BindKey(EKeys::E, IE_Pressed, this, &AOffroadCharacter::Interact);
	PlayerInputComponent->BindKey(EKeys::G, IE_Pressed, this, &AOffroadCharacter::DropHands);
	PlayerInputComponent->BindKey(EKeys::R, IE_Pressed, this, &AOffroadCharacter::RotateOrWork);
	PlayerInputComponent->BindKey(EKeys::H, IE_Pressed, this, &AOffroadCharacter::HoistEngine);
	PlayerInputComponent->BindKey(EKeys::U, IE_Pressed, this, &AOffroadCharacter::UseLift);
	PlayerInputComponent->BindKey(EKeys::K, IE_Pressed, this, &AOffroadCharacter::UseJack);
	PlayerInputComponent->BindKey(EKeys::P, IE_Pressed, this, &AOffroadCharacter::TogglePaint);
	PlayerInputComponent->BindKey(EKeys::B, IE_Pressed, this, &AOffroadCharacter::TurnFinish);
	PlayerInputComponent->BindKey(EKeys::T, IE_Pressed, this, &AOffroadCharacter::PaintWhole);
	PlayerInputComponent->BindKey(EKeys::I, IE_Pressed, this, &AOffroadCharacter::ToggleInventory);
	PlayerInputComponent->BindKey(EKeys::F, IE_Pressed, this, &AOffroadCharacter::ToggleTorch);
	PlayerInputComponent->BindKey(EKeys::M, IE_Pressed, this, &AOffroadCharacter::ToggleRain);
	PlayerInputComponent->BindKey(EKeys::O, IE_Pressed, this, &AOffroadCharacter::TogglePanel);
	PlayerInputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AOffroadCharacter::CloseInventory);
	PlayerInputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AOffroadCharacter::SwitchContainer);
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AOffroadCharacter::MouseDown);
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AOffroadCharacter::MouseUp);
	PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ACharacter::Jump);
	PlayerInputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AOffroadCharacter::FlyFaster);
	PlayerInputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AOffroadCharacter::FlySlower);
}

// --- Voler --------------------------------------------------------------------

bool AOffroadCharacter::IsFlying() const { return bFlying || GetCharacterMovement()->MovementMode == MOVE_Flying; }

double AOffroadCharacter::FlySpeedMs() const
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	return FlyMs * (Player && Player->IsInputKeyDown(EKeys::LeftShift) ? FastFactor : 1.0);
}

void AOffroadCharacter::SetFlying(bool bOn)
{
	if (bOn == bFlying || !Terrain) { return; }
	UCharacterMovementComponent* Legs = GetCharacterMovement();
	if (bOn)
	{
		if (IsAboard())
		{
			FlyAskedUntil = GetWorld()->GetTimeSeconds() + 1.5;
			LeaveJeep();
			return;
		}
		bFlying = true;
		SetActorEnableCollision(false);
		WalkAcceleration = Legs->MaxAcceleration;
		Legs->MaxAcceleration = 1.0e6f;   // part et s'arrete net
		Legs->bCheatFlying = true;
		Legs->SetMovementMode(MOVE_Flying);
		FeetDownCm = 0.0;
		Camera->SetRelativeLocation(FVector(0, 0, 72));
		return;
	}
	const FVector Here = GetActorLocation() * 0.01;
	Terrain->Prepare(Here.X, Here.Y);
	if (Terrain->WaterDepthM(Here.X, Here.Y) > 1.2 || Terrain->MeshHeightM(Here.X, Here.Y) < offroad::World::SeaM) { Say(TEXT("C'est trop profond ici. Pose-toi plus loin")); return; }
	const FVector Down = StandingPlace();
	EndFlight();
	SetActorLocation(Down, false, nullptr, ETeleportType::ResetPhysics);
	Legs->SetMovementMode(MOVE_Walking);
}

void AOffroadCharacter::EndFlight()
{
	if (!bFlying) { return; }
	bFlying = false;
	UCharacterMovementComponent* Legs = GetCharacterMovement();
	Legs->bCheatFlying = false;
	Legs->MaxAcceleration = WalkAcceleration;
	Legs->StopMovementImmediately();
	SetActorEnableCollision(true);
}

FVector AOffroadCharacter::StandingPlace() const
{
	if (IsAboard() && Jeep) { return Jeep->DoorLocation(ShownSeat) + FVector(0, 0, 60); }
	const FVector Here = GetActorLocation();
	if (!IsFlying() || !Terrain) { return Here; }
	const FVector Ground(Here.X, Here.Y, Terrain->MeshHeightM(Here.X * 0.01, Here.Y * 0.01) * 100.0);
	// Un toit ou un pont en dessous : on se pose dessus.
	FHitResult Hit;
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(OffroadLanding), false, this);
	const bool bHit = Here.Z > Ground.Z && GetWorld()->LineTraceSingleByChannel(Hit, Here, Ground - FVector(0, 0, 50), ECC_Pawn, Query) && !Hit.bStartPenetrating;
	return FVector(Here.X, Here.Y, FMath::Max(Ground.Z, bHit ? Hit.ImpactPoint.Z : Ground.Z) + 96.0);
}

void AOffroadCharacter::Fly(const APlayerController& Player, float DeltaSeconds)
{
	const double Up = (Player.IsInputKeyDown(EKeys::SpaceBar) ? 1.0 : 0.0) - (Player.IsInputKeyDown(EKeys::LeftControl) ? 1.0 : 0.0);
	AddMovementInput(FVector::UpVector, Up);
	const double Speed = FlySpeedMs() * 100.0;
	GetCharacterMovement()->MaxFlySpeed = static_cast<float>(Speed);

	// Jamais sous le sol, ni la ou l'on sera a l'image suivante. Jamais hors de la carte.
	using offroad::World;
	const FVector Wanted = GetPendingMovementInputVector().GetClampedToMaxSize(1.0) * Speed;
	GetCharacterMovement()->Velocity = Wanted;   // tourne net aussi : sinon, a pleine vitesse, on derape dans la montagne
	const FVector Here = GetActorLocation(), Next = Here + Wanted * DeltaSeconds;
	const auto Floor = [this](const FVector& P)
	{
		double Level = World::SeaM;
		Terrain->WaterLevelM(P.X * 0.01, P.Y * 0.01, Level);
		return FMath::Max(Terrain->MeshHeightM(P.X * 0.01, P.Y * 0.01), Level) * 100.0 + 160.0;
	};
	constexpr double Border = 400.0;
	FVector Allowed;
	Allowed.X = FMath::Clamp(Here.X, (World::OuterMinX + Border) * 100.0, (World::OuterMinX + World::OuterX * World::OuterStepM - Border) * 100.0);
	Allowed.Y = FMath::Clamp(Here.Y, (World::OuterMinY + Border) * 100.0, (World::OuterMinY + World::OuterY * World::OuterStepM - Border) * 100.0);
	Allowed.Z = FMath::Clamp(Here.Z, FMath::Max(Floor(Here), Floor(Next)), 480000.0);
	if (Allowed != Here) { SetActorLocation(Allowed, false, nullptr, ETeleportType::TeleportPhysics); }
}

void AOffroadCharacter::SetBase(FMovementBaseInterfaceData* Under, const FName BoneName, bool bNotifyActor)
{
	// Unreal envoie la position par rapport a ce qu'on a sous les pieds. Seule la jeep porte le meme nom chez tous :
	// pour le reste, rien ne bouge, et la position dans le monde suffit.
	const UPrimitiveComponent* Floor = Under && Under->IsValid() ? Cast<UPrimitiveComponent>(Under->PhysicsObjectOwner) : nullptr;
	FMovementBaseInterfaceData Nothing;
	Super::SetBase(!Floor || Floor->GetOwner() == Jeep ? Under : &Nothing, BoneName, bNotifyActor);
}

void AOffroadCharacter::FindValley()
{
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	if (!Valley || !Valley->Terrain) { return; }
	Jeep = Valley->Jeep;
	Garage = Valley->Garage;
	Terrain = Valley->Terrain;
	if (IsLocallyControlled()) { Valley->Sound->SetPlayer(this); }
}

AOffroadHUD* AOffroadCharacter::GetScreen() const
{
	const APlayerController* Player = Cast<APlayerController>(GetController());
	return Player ? Cast<AOffroadHUD>(Player->GetHUD()) : nullptr;
}

void AOffroadCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Terrain) { FindValley(); }
	ApplySeat();
	RefreshHeldItem();
	UpdateBody(DeltaSeconds);
	UpdateTorch();
	if (Garage && Jeep)
	{
		Garage->SetLiftHeight(Jeep->GetLiftCm());
		Jeep->SetEngineHidden(Garage->IsMovingJeepEngine());
	}

	if (IsAboard()) { SetActorLocation(Jeep->GetActorTransform().TransformPosition(AOffroadJeepPawn::SeatPoint(ShownSeat) + FVector(0, 0, 60)), false, nullptr, ETeleportType::TeleportPhysics); }

	// Le corps d'un autre joueur : il est commande depuis son jeu.
	if (GetController() && !GetController()->IsLocalPlayerController()) { return; }
	APlayerController* Player = Cast<APlayerController>(GetController());
	const AOffroadHUD* Screen = GetScreen();
	AimedItem = nullptr;
	AimedShow = -1;
	if (!Player) { return; }
	// La porte arriere reste ouverte tant qu'on fouille le coffre.
	if (Jeep) { Jeep->GetBodywork()->KeepTailgate(Screen && Screen->IsTrunkOpen()); }
	if (bPainting && !IsPainting()) { bPainting = false; }
	if (UOffroadSession* Session = UOffroadSession::Get(GetWorld())) { for (const FString& Text : Session->TakeNews()) { Say(Text); } }
	if (const AOffroadAlp* Alps = bFlying ? nullptr : AOffroadAlp::Get(GetWorld()))
	{
		const int32 Now = Alps->Visited(GetActorLocation(), AtAlp);
		if (Now > 0 && Now != AtAlp) { Say(Alps->List()[Now].Name + TEXT(". Va au drapeau pour enregistrer")); }
		AtAlp = Now;
	}
	if (IsAboard()) { return; }
	if (!bFlying) { MakeWay(DeltaSeconds); }
	if (Screen && Screen->IsInventoryOpen()) { return; }

	float MouseX = 0.0f, MouseY = 0.0f;
	Player->GetInputMouseDelta(MouseX, MouseY);
	AddControllerYawInput(MouseX * 0.8f);
	AddControllerPitchInput(-MouseY * 0.8f);

	const auto Down = [Player](const FKey& A, const FKey& B, const FKey& C) { return Player->IsInputKeyDown(A) || Player->IsInputKeyDown(B) || Player->IsInputKeyDown(C); };
	const double Ahead = (Down(EKeys::W, EKeys::Z, EKeys::Up) ? 1.0 : 0.0) - (Down(EKeys::S, EKeys::S, EKeys::Down) ? 1.0 : 0.0);
	const double Right = (Down(EKeys::D, EKeys::D, EKeys::Right) ? 1.0 : 0.0) - (Down(EKeys::A, EKeys::Q, EKeys::Left) ? 1.0 : 0.0);
	const FRotator Heading(0, GetControlRotation().Yaw, 0);
	AddMovementInput(Heading.Vector(), Ahead);
	AddMovementInput(FRotationMatrix(Heading).GetUnitAxis(EAxis::Y), Right);
	const bool bRun = Player->IsInputKeyDown(EKeys::LeftShift) && Inventory.WalkSpeedFactor() > 0.9;
	if (bFlying) { Fly(*Player, DeltaSeconds); }
	else { GetCharacterMovement()->MaxWalkSpeed = (bRun ? 620.0 : 380.0) * Inventory.WalkSpeedFactor() * WalkOnGround(DeltaSeconds); }

	FHitResult Hit;
	const FVector Eye = Camera->GetComponentLocation();
	if (GetWorld()->SweepSingleByChannel(Hit, Eye, Eye + Camera->GetForwardVector() * 320.0, FQuat::Identity, ECC_Visibility,
		FCollisionShape::MakeSphere(9.0f), FCollisionQueryParams(SCENE_QUERY_STAT(OffroadAim), false, this)))
	{
		AimedItem = Cast<AOffroadItemActor>(Hit.GetActor());
		if (const AOffroadShowroom* Show = Cast<AOffroadShowroom>(Hit.GetActor())) { AimedShow = Show->IndexOf(Hit.GetComponent()); }
		AimedFar = Hit.Distance;
	}
}

double AOffroadCharacter::WalkOnGround(float DeltaSeconds)
{
	const double Resting = 72.0;
	if (!Terrain) { return 1.0; }
	const FVector Here = GetActorLocation();
	const double X = Here.X * 0.01, Y = Here.Y * 0.01;
	const bool bOnTerrain = GetCharacterMovement()->IsMovingOnGround() && FMath::Abs(Here.Z - 88.0 - Terrain->MeshHeightM(X, Y) * 100.0) < 25.0;
	const Soil Ground = bOnTerrain ? Terrain->SoilAt(X, Y) : AOffroadTerrain::SoilOf(EGround::Rock);
	const double Foot = FootSink(Ground);
	double Down = 0.0;
	if (bOnTerrain)
	{
		FScopeLock Lock(&Terrain->GroundLock);
		Down = FMath::Max(Foot, Terrain->Field.DepthAt(X, Y));
		if (Foot > 0.004 && FVector::Dist2D(Here, LastStep) > 62.0)
		{
			LastStep = Here;
			bLeftFoot = !bLeftFoot;
			const FVector Way = GetVelocity().GetSafeNormal2D();
			offroad::Print Mark;
			Mark.X = X - Way.Y * (bLeftFoot ? -0.11 : 0.11);
			Mark.Y = Y + Way.X * (bLeftFoot ? -0.11 : 0.11);
			Mark.DirX = Way.X;
			Mark.DirY = Way.Y;
			Mark.HalfWidthM = 0.02;
			Mark.RadiusM = 0.6;
			Mark.DepthM = FMath::Min(Foot, 0.10);
			Mark.Tread = 0.0;
			if (!Way.IsNearlyZero()) { Terrain->Shared.Press(Mark, Ground); }
		}
	}
	const double Grain = bOnTerrain ? Terrain->GrainM(X, Y) : 0.0;
	FeetDownCm = FMath::FInterpTo(FeetDownCm, (FMath::Min(Down, 0.35) - Grain) * 100.0, DeltaSeconds, 8.0);
	Camera->SetRelativeLocation(FVector(0, 0, Resting - FeetDownCm));

	const double Water = Terrain->WaterDepthM(X, Y);
	if (Water > 0.45)
	{
		const FVector2D Push = Terrain->CurrentMs(X, Y) * 100.0 * FMath::Clamp((Water - 0.45) / 0.6, 0.0, 0.9);
		AddActorWorldOffset(FVector(Push.X, Push.Y, 0.0) * DeltaSeconds, true);
	}
	return FMath::Clamp(1.0 - 3.0 * Foot - 0.6 * Water, 0.30, 1.0);
}

void AOffroadCharacter::ToggleRain()
{
	if (!Terrain) { return; }
	Terrain->SetRaining(!Terrain->IsRaining());
	Say(Terrain->IsRaining() ? TEXT("La pluie arrive") : TEXT("La pluie s'arrête"));
}

void AOffroadCharacter::RefreshHeldItem()
{
	// L'hote sait ce que porte chacun, et le dit aux autres.
	if (HasAuthority()) { Carried = Inventory.Hands ? static_cast<uint16>(Inventory.Hands->Spec - Catalogue().data() + 1) : 0; }
	const bool bHere = IsLocallyControlled();
	if (!bHere && !Body->IsBuilt()) { return; }
	const std::uint32_t Uid = bHere ? (Inventory.Hands ? Inventory.Hands->Uid : 0) : (Carried == 0 ? 0 : 0x80000000u + Carried);
	if (Uid == HeldUid) { return; }
	HeldUid = Uid;
	if (HeldMesh) { HeldMesh->DestroyComponent(); HeldMesh = nullptr; }
	const ItemSpec* Spec = !bHere && Carried > 0 && Carried <= Catalogue().size() ? &Catalogue()[Carried - 1] : bHere && Inventory.Hands ? Inventory.Hands->Spec : nullptr;
	if (!Spec) { return; }
	if (OffroadPartShapes::Draws(*Spec))
	{
		using OffroadPartShapes::EPose;
		const double Condition = bHere ? Inventory.Hands->Condition : 0.9;
		const OffroadPartShapes::FShape& Shape = OffroadPartShapes::Of(*Spec, Condition, EPose::Loose);
		// Les mains sont au milieu de la piece. Une grosse piece se tient plus loin et plus bas, pour voir ou l'on va.
		const double Big = FMath::Max(Shape.Size.X, Shape.Size.Y);
		const FTransform Turned = Shape.Rest * FTransform(FRotator(0, 90, 0), FVector(0, 0, -0.5 * Shape.Size.Z));
		HeldMesh = bHere ? OffroadPartShapes::Add(this, Camera, *Spec, Condition, EPose::Loose, Turned * FTransform(FRotator(0, 12, 0), FVector(62.0 + 0.25 * Big, 10, -30.0 - 0.16 * Big - 0.25 * Shape.Size.Z)))
			: OffroadPartShapes::Add(this, Body->GetChest(), *Spec, Condition, EPose::Loose, Turned * FTransform(FVector(20.0 + 0.5 * Shape.Size.Y, 0, 14)));
		HeldMesh->SetCastShadow(!bHere);
		return;
	}
	const FVector Size = OffroadShapes::SizeOf(*Spec);
	// Porte en travers, devant soi. Chez un ami, contre sa poitrine.
	HeldMesh = bHere
		? OffroadShapes::Add(this, Camera, OffroadShapes::EShape::Cube, FVector(75, 12, -42), FVector(Size.Y, Size.X, Size.Z), OffroadShapes::ColorOf(*Spec), FRotator(0, 12, 0))
		: OffroadShapes::Add(this, Body->GetChest(), OffroadShapes::EShape::Cube, FVector(20.0 + 0.5 * Size.Y, 0, 14), FVector(Size.Y, Size.X, Size.Z), OffroadShapes::ColorOf(*Spec));
}

// --- Contexte ---------------------------------------------------------------

bool AOffroadCharacter::NearTrunk() const
{
	return Jeep && Jeep->GetLiftCm() < 40.0 && FVector::Dist2D(Here(), Jeep->TrunkLocation()) < 210.0
		&& FVector::DotProduct(Here() - Jeep->TrunkLocation(), Jeep->GetActorForwardVector()) < 60.0;
}

bool AOffroadCharacter::AimsAtTrunk() const
{
	if (!NearTrunk()) { return false; }
	const FVector Eye = Camera->GetComponentLocation();
	const auto Facing = [&](const FVector& Target) { return FVector::DotProduct((Target - Eye).GetSafeNormal(), Camera->GetForwardVector()); };
	const double Trunk = Facing(Jeep->TrunkLocation());
	const bool bLeft = NearDoor(), bRight = NearPassengerDoor();
	return Trunk > 0.80 && ((!bLeft && !bRight) || Trunk > Facing(Jeep->GetActorTransform().TransformPosition(FVector(-14, bRight ? 68 : -68, 20))));
}

bool AOffroadCharacter::NearRoof() const
{
	return Jeep && Jeep->GetLiftCm() < 40.0 && FVector::Dist2D(Here(), Jeep->GetActorLocation()) < 260.0;
}

bool AOffroadCharacter::NearHood() const
{
	return Jeep && FVector::Dist2D(Here(), Jeep->EngineLocation()) < 190.0;
}

bool AOffroadCharacter::AimsAtHood() const
{
	if (!NearHood() || Jeep->GetLiftCm() > 1.0) { return false; }
	const FVector Eye = Camera->GetComponentLocation();
	const auto Facing = [&](const FVector& Target) { return FVector::DotProduct((Target - Eye).GetSafeNormal(), Camera->GetForwardVector()); };
	const bool bLeft = NearDoor(), bRight = NearPassengerDoor();
	const FVector Door = Jeep->GetActorTransform().TransformPosition(FVector(-14, bRight ? 68 : -68, 20));
	const double Hood = Facing(Jeep->HoodLocation());
	return Hood > 0.80 && ((!bLeft && !bRight) || Hood > Facing(Door));
}

namespace
{
	// Distance jusqu'a une boite le long du regard, ou -1.
	double FarTo(const FVector& Eye, const FVector& Way, const FVector& Center, const FVector& Half)
	{
		double In = 0.0, Out = 1.0e9;
		for (int32 I = 0; I < 3; ++I)
		{
			const double Off = Center[I] - Eye[I];
			if (FMath::Abs(Way[I]) < 1.0e-9) { if (FMath::Abs(Off) > Half[I]) { return -1.0; } continue; }
			const double A = (Off - Half[I]) / Way[I], B = (Off + Half[I]) / Way[I];
			In = FMath::Max(In, FMath::Min(A, B));
			Out = FMath::Min(Out, FMath::Max(A, B));
		}
		return In <= Out ? In : -1.0;
	}
}

AOffroadCharacter::FTouch AOffroadCharacter::Touching() const
{
	FTouch Best;
	double Nearest = 1.0e9;
	const auto Offer = [&](double Far, double Reach, const FTouch& What) { if (Far >= 0.0 && Far < Reach && Far < Nearest) { Nearest = Far; Best = What; } };
	if (AimedItem) { Offer(AimedFar, 1.0e8, { ETouch::Item }); }
	if (AimedShow >= 0 && !IsFlying()) { Offer(AimedFar, 1.0e8, { ETouch::Show, 0, static_cast<uint32>(AimedShow) }); }
	if (const AOffroadAlp* Alps = IsFlying() ? nullptr : AOffroadAlp::Get(GetWorld()))
	{
		const FVector Eyes = Camera->GetComponentLocation();
		const int32 Flag = Alps->FlagSeen(Eyes, Camera->GetForwardVector());
		if (Flag >= 0) { Offer(FVector::Dist(Eyes, Alps->List()[Flag].Flag), 260.0, { ETouch::Flag, 0, static_cast<uint32>(Flag) }); }
	}
	if (!Jeep) { return Best; }
	const FTransform Car(Jeep->GetActorQuat(), Jeep->GetActorLocation());
	const FVector Eye = Car.InverseTransformPosition(Camera->GetComponentLocation()), Way = Car.InverseTransformVector(Camera->GetForwardVector());
	const bool bLeft = NearDoor(), bRight = NearPassengerDoor();
	// La portiere et sa fenetre, du cote ou l'on se tient.
	if (bLeft || bRight) { Offer(FarTo(Eye, Way, FVector(-9, bRight ? 68 : -68, 42), FVector(55, 6, 48)), 260.0, { ETouch::Door, bRight ? PassengerSeat : DriverSeat }); }
	if (NearRoof())
	{
		// Chaque objet attache, puis le toit lui-meme : ce qu'on voit d'abord gagne.
		bool bLoad = false;
		for (const AOffroadJeepPawn::FRoofLoad& Load : Jeep->RoofLoads())
		{
			const double Far = FarTo(Eye, Way, Load.Center, Load.Half + FVector(1, 2, 6));
			if (Far >= 0.0 && Far < 330.0 && (!bLoad || Far < Nearest)) { Offer(Far, 330.0, { ETouch::Roof, 0, Load.Uid }); bLoad = Best.Uid == Load.Uid || bLoad; }
		}
		if (!bLoad) { Offer(FarTo(Eye, Way, FVector(-20, 0, 125), FVector(88, 80, 26)), 330.0, { ETouch::Roof }); }
	}
	if (Best.What != ETouch::Nothing) { return Best; }
	if (AimsAtHood()) { Best.What = ETouch::Hood; }
	else if (AimsAtTrunk()) { Best.What = ETouch::Trunk; }
	return Best;
}

int32 AOffroadCharacter::NearWheel() const
{
	int32 Best = -1;
	double BestDistance = 150.0;
	for (int32 I = 0; Jeep && I < WheelCount; ++I)
	{
		const double Distance = FVector::Dist2D(Here(), Jeep->PartLocation(WheelSlot(I)));
		if (Distance < BestDistance) { BestDistance = Distance; Best = I; }
	}
	return Best;
}

bool AOffroadCharacter::NearDoor() const
{
	return Jeep && FVector::Dist2D(Here(), Jeep->DoorLocation()) < 150.0;
}

bool AOffroadCharacter::NearPassengerDoor() const
{
	return Jeep && !NearDoor() && FVector::Dist2D(Here(), Jeep->DoorLocation(PassengerSeat)) < 150.0;
}

bool AOffroadCharacter::InWorkshop() const
{
	return Garage && Jeep && Garage->Contains(Jeep->GetActorLocation()) && Garage->Contains(Here());
}

bool AOffroadCharacter::HasNearby(const char* Id) const
{
	const auto Holds = [Id](const Grid& Box)
	{
		return std::any_of(Box.Entries().begin(), Box.Entries().end(), [Id](const Grid::Entry& E) { return E.Object.Spec->Id == Id; });
	};
	if (Holds(Inventory.Backpack) || (Inventory.Hands && Inventory.Hands->Spec->Id == Id)) { return true; }
	if (NearRoof())
	{
		FScopeLock Lock(&Jeep->SimLock);
		const auto& Roof = Jeep->Sim.Roof.Entries();
		if (Holds(Jeep->Sim.Trunk) || std::any_of(Roof.begin(), Roof.end(), [Id](const RoofRack::Entry& E) { return E.Object.Spec->Id == Id; }))
		{
			return true;
		}
	}
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It)
	{
		if (It->GetItem().Spec->Id == Id && FVector::Dist(It->GetActorLocation(), Here()) < 400.0) { return true; }
	}
	return false;
}

WorkContext AOffroadCharacter::MakeContext() const
{
	WorkContext Context;
	Context.InGarage = InWorkshop();
	Context.HasToolbox = HasNearby("boite_outils");
	Context.OnLift = Jeep && Jeep->IsOnLift();
	Context.JackedWheel = Jeep ? Jeep->GetJackedWheel() : -1;
	return Context;
}

double AOffroadCharacter::LiftLimitKg() const
{
	const bool bHoist = (Garage && Garage->Contains(Here())) || HasNearby("palan_portable");
	return bHoist ? 400.0 : offroad::LiftLimitKg(1);
}

// --- Actions ----------------------------------------------------------------

void AOffroadCharacter::Say(const FString& Text)
{
	if (Told) { Told->Add(Text); return; }
	Messages.Add({ Text, GetWorld()->GetTimeSeconds() });
	UE_LOG(LogOffroad, Display, TEXT("Message : %s"), *Text);
}

void AOffroadCharacter::Noise(Hit Kind, const FVector& Where, double Volume)
{
	if (AOffroadLink* Link = AOffroadLink::Get(GetWorld())) { Link->ShareNoise(Kind, Where, Volume); }
}

// Seul, ou au volant : l'action se fait ici, tout de suite. Sinon elle part chez celui qui a la main.
bool AOffroadCharacter::Do(FDeed Deed)
{
	AOffroadLink* Link = AOffroadLink::Get(GetWorld());
	if (Pending != 0 || !Link || !Jeep || !Garage) { return false; }
	if (Link->CanPerform(Deed)) { return Perform(Deed); }
	LastTicket = LastTicket == MAX_uint16 ? 1 : LastTicket + 1;
	Pending = LastTicket;
	Deed.Who = Number;
	Deed.Ticket = Pending;
	Deed.At = GetActorLocation();
	Deed.Yaw = GetActorRotation().Yaw;
	Deed.Bag = Inventory;
	Link->AskDeed(Deed);
	return true;
}

bool AOffroadCharacter::Perform(const FDeed& Deed)
{
	switch (Deed.Kind)
	{
	case FDeed::EKind::PickUp: return TakeFromGround(Deed.Uid);
	case FDeed::EKind::Drop: return PutDown();
	case FDeed::EKind::Roof: return WorkRoof(Deed.Uid);
	case FDeed::EKind::Work: return WorkAt(Deed);
	case FDeed::EKind::Hoist: return MoveEngine();
	case FDeed::EKind::Lift: return RunLift();
	case FDeed::EKind::Jack: return RunJack();
	case FDeed::EKind::Hood: return OpenHood(Deed.Index != 0);
	case FDeed::EKind::Move: return MoveHere(Deed.Move);
	case FDeed::EKind::Show: return TakeExhibit(static_cast<int32>(Deed.Uid));
	case FDeed::EKind::Paint: return PaintHere(Deed.Point, Deed.Index);
	default: return false;
	}
}

void AOffroadCharacter::Answer(const FDeed& Deed, FDone& Done)
{
	if (!Terrain) { FindValley(); }
	if (!Jeep || !Garage) { return; }
	Inventory = Deed.Bag;
	ActingAt = Deed.At;
	ActingYaw = Deed.Yaw;
	bActing = true;
	Told = &Done.Says;
	Done.bOk = Perform(Deed);
	Told = nullptr;
	bActing = false;
	Done.Bag = Inventory;
}

void AOffroadCharacter::Finish(const FDone& Done)
{
	if (Done.Ticket != Pending) { UE_LOG(LogOffroad, Warning, TEXT("Reponse inattendue : %d au lieu de %d"), Done.Ticket, Pending); return; }
	Pending = 0;
	Inventory = Done.Bag;
	for (const FString& Text : Done.Says) { Say(Text); }
}

bool AOffroadCharacter::PickUpItem(AOffroadItemActor* Target)
{
	if (!Target) { return false; }
	FDeed Deed;
	Deed.Kind = FDeed::EKind::PickUp;
	Deed.Uid = Target->GetItem().Uid;
	return Do(Deed);
}

bool AOffroadCharacter::TakeFromGround(uint32 Uid)
{
	AOffroadItemActor* Target = AOffroadItemActor::Find(GetWorld(), Uid);
	if (!Target) { Say(TEXT("Trop tard, quelqu'un vient de le prendre")); return false; }
	const Item Object = Target->GetItem();
	if (Inventory.Hands) { Say(TEXT("Tu as déjà un objet dans les mains")); return false; }
	if (Object.Spec->MassKg > LiftLimitKg())
	{
		Say(FString::Printf(TEXT("%.0f kg : trop lourd%s. Va chercher le palan portable, posé devant le garage, et attache-le sur le toit"), Object.Spec->MassKg,
			Object.Spec->MassKg > offroad::LiftLimitKg(2) ? TEXT(", même à deux") : TEXT(" seul")));
		return false;
	}
	if (NeedsHoist(Object)) { return LoadWithHoist(Target); }
	Inventory.Hands = Object;
	Noise(Hit::Thump, Target->GetActorLocation(), 0.35);
	Target->Destroy();
	return true;
}

bool AOffroadCharacter::NeedsHoist(const Item& Object) const
{
	// Au garage, la chaine du plafond porte tout.
	return Object.Spec->MassKg > offroad::LiftLimitKg(1) && !(Garage && Garage->Contains(Here()));
}

bool AOffroadCharacter::LoadWithHoist(AOffroadItemActor* Target)
{
	std::optional<Item> Object = Target->GetItem();
	if (!Jeep || FVector::Dist2D(Target->GetActorLocation(), Jeep->TrunkLocation()) > 600.0)
	{
		Say(TEXT("Recule la jeep jusqu'ici : le palan charge directement dans le coffre, à moins de 6 m"));
		return false;
	}
	{
		FScopeLock Lock(&Jeep->SimLock);
		if (Jeep->Sim.Trunk.PlaceAnywhere(Object) != PlaceResult::Ok) { Jeep->Sim.Roof.Place(Object); }
	}
	if (Object)
	{
		Say(FString::Printf(TEXT("Fais de la place dans le coffre : il faut %d x %d cases"), Object->Spec->GridW, Object->Spec->GridH));
		return false;
	}
	Noise(Hit::Chain, Target->GetActorLocation(), 1.0);
	Noise(Hit::Thump, Jeep->TrunkLocation(), 1.0);
	Say(TEXT("Chargé au palan. L'arrière s'affaisse : roule doucement"));
	Target->Destroy();
	Jeep->OnLoadChanged();
	return true;
}

void AOffroadCharacter::DropHands()
{
	if (!Inventory.Hands) { return; }
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Drop;
	Do(Deed);
}

bool AOffroadCharacter::PutDown()
{
	if (!Inventory.Hands) { return false; }
	const double Facing = bActing ? ActingYaw : GetActorRotation().Yaw;
	AOffroadItemActor::Drop(GetWorld(), *Inventory.Hands, Here() + FRotator(0, Facing, 0).Vector() * 110.0, Facing);
	Noise(Hit::Thump, Here(), FMath::Clamp(0.35 + Inventory.Hands->Spec->MassKg / 40.0, 0.35, 1.0));
	Inventory.Hands.reset();
	return true;
}

void AOffroadCharacter::TakeShown(int32 Index)
{
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Show;
	Deed.Uid = static_cast<uint32>(Index);
	Do(Deed);
}

bool AOffroadCharacter::TakeExhibit(int32 Index)
{
	const AOffroadShowroom* Show = AOffroadShowroom::Get(GetWorld());
	if (!Show || !Show->GetExhibits().IsValidIndex(Index)) { return false; }
	const AOffroadShowroom::FExhibit& One = Show->GetExhibits()[Index];
	if (FVector::Dist2D(Here(), Show->Where(Index)) > 500.0) { Say(TEXT("C'est trop loin")); return false; }
	if (One.bEngine)
	{
		if (Garage->IsHoistBusy()) { Say(TEXT("La chaîne du garage travaille déjà")); return false; }
		const double Now = GetWorld()->GetTimeSeconds();
		if (Garage->Stand.HasBlock() && Now > ReplaceUntil)
		{
			ReplaceUntil = Now + 6.0;
			Say(FString::Printf(TEXT("Il y a déjà un moteur sur l'établi (%s). Appuie encore une fois pour le remplacer"), *OffroadShapes::ToF(Garage->Stand.Block()->Spec->Name)));
			return false;
		}
		ReplaceUntil = -1.0;
		Garage->Stand = AOffroadShowroom::MakeEngine(*One.Spec, One.Condition);
		Noise(Hit::Thump, Garage->StandLocation(), 0.9);
		Say(TEXT("Moteur complet posé sur l'établi du garage. La chaîne [H] le met dans la jeep"));
		return true;
	}
	if (Inventory.Hands)
	{
		if (Inventory.Hands->Spec != One.Spec) { Say(TEXT("Tu as déjà un objet dans les mains")); return false; }
		Inventory.Hands.reset();
		Noise(Hit::Thump, Show->Where(Index), 0.3);
		Say(TEXT("Remis à sa place"));
		return true;
	}
	Inventory.Hands = MakeItem(One.Spec->Id, One.Condition);
	Noise(Hit::Thump, Show->Where(Index), 0.35);
	return true;
}

void AOffroadCharacter::Interact()
{
	AOffroadHUD* Screen = GetScreen();
	if (Screen && Screen->IsInventoryOpen())
	{
		// E referme ce que E a ouvert.
		if (Screen->IsTrunkOpen()) { Screen->ToggleInventory(this); }
		return;
	}
	if (Pending != 0) { return; }
	if (IsPainting())
	{
		const int32 Panel = AimedPanel();
		if (Panel >= 0) { PaintPanel(static_cast<uint8>(Panel)); }
		return;
	}
	const FTouch Touch = Touching();
	switch (Touch.What)
	{
	case ETouch::Item: PickUpItem(AimedItem); break;
	case ETouch::Show: TakeShown(static_cast<int32>(Touch.Uid)); break;
	case ETouch::Door:
		if (Inventory.Hands) { Say(TEXT("Pose d'abord ce que tu portes")); } else { EnterJeep(Touch.Seat); }
		break;
	// Le toit regarde entre deux objets, mains vides : rien.
	case ETouch::Roof: UseRoof(Touch.Uid); break;
	case ETouch::Hood: TurnHood(); break;
	case ETouch::Flag: TouchFlag(static_cast<int32>(Touch.Uid)); break;
	case ETouch::Trunk: if (Screen) { Screen->ToggleInventory(this, true); } break;
	default: break;
	}
}

void AOffroadCharacter::TurnHood()
{
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Hood;
	Deed.Index = Jeep->IsHoodOpen() ? 0 : 1;
	Do(Deed);
}

bool AOffroadCharacter::OpenHood(bool bOpen)
{
	if (InSeat(GetWorld(), DriverSeat)) { Say(TEXT("Il y a quelqu'un au volant")); return false; }
	Jeep->SetHoodOpen(bOpen);
	return true;
}

void AOffroadCharacter::UseRoof(uint32 Uid)
{
	if (!NearRoof() || (!Inventory.Hands && Uid == 0)) { return; }
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Roof;
	Deed.Uid = Uid;
	Do(Deed);
}

bool AOffroadCharacter::WorkRoof(uint32 Uid)
{
	if (!NearRoof()) { Say(TEXT("Rapproche-toi de la jeep")); return false; }
	bool bOk = false;
	if (Inventory.Hands)
	{
		PlaceResult Result;
		{
			FScopeLock Lock(&Jeep->SimLock);
			Result = Jeep->Sim.Roof.Place(Inventory.Hands);
		}
		bOk = Result == PlaceResult::Ok;
		Say(bOk ? FString(TEXT("Attaché sur le toit")) : OffroadShapes::ToF(Describe(Result)));
	}
	else
	{
		{
			FScopeLock Lock(&Jeep->SimLock);
			Inventory.Hands = Jeep->Sim.Roof.Take(Uid);
		}
		bOk = Inventory.Hands.has_value();
		if (!bOk) { Say(TEXT("Trop tard, quelqu'un vient de le prendre")); }
	}
	if (!bOk) { return false; }
	Noise(Hit::Thump, Jeep->GetActorLocation(), 0.6);
	Jeep->OnLoadChanged();
	return true;
}

void AOffroadCharacter::MoveItem(const MoveOrder& Order)
{
	if (Pending != 0) { return; }
	// Sac, poches, ceinture, mains : cela ne regarde que soi.
	if (!Order.UsesTrunk()) { MoveHere(Order); return; }
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Move;
	Deed.Move = Order;
	Do(Deed);
}

bool AOffroadCharacter::MoveHere(const MoveOrder& Order)
{
	if (Order.UsesTrunk() && !NearTrunk()) { Say(TEXT("Le coffre est trop loin")); return false; }
	double HeavyKg = 0.0;
	PlaceResult Result;
	{
		FScopeLock Lock(&Jeep->SimLock);
		for (const Grid::Entry& E : Jeep->Sim.Trunk.Entries()) { if (E.Object.Uid == Order.Uid) { HeavyKg = E.Object.Spec->MassKg; } }
		Result = Inventory.Move(Jeep->Sim.Trunk, Order, LiftLimitKg());
	}
	if (Result == PlaceResult::TooHeavy) { Say(FString::Printf(TEXT("%.0f kg : trop lourd à sortir à la main"), HeavyKg)); }
	else if (Result == PlaceResult::NothingToPlace) { Say(TEXT("Trop tard, quelqu'un vient de le prendre")); }
	else if (Result != PlaceResult::Ok) { Say(OffroadShapes::ToF(Describe(Result))); }
	if (Result == PlaceResult::Ok && Order.UsesTrunk()) { Jeep->OnLoadChanged(); if (bActing) { Jeep->GetBodywork()->OpenTailgate(); } }
	return Result == PlaceResult::Ok;
}

// --- La lampe de poche ----------------------------------------------------------

bool AOffroadCharacter::Has(const char* Id) const
{
	const std::vector<Item> All = Inventory.Everything();
	return std::any_of(All.begin(), All.end(), [Id](const Item& One) { return One.Spec->Id == Id; });
}

void AOffroadCharacter::SetTorch(bool bOn)
{
	bTorch = bOn;
	if (!HasAuthority()) { ServerTorch(bOn); }
}

void AOffroadCharacter::ServerTorch_Implementation(bool bOn) { bTorch = bOn; }

void AOffroadCharacter::ToggleTorch()
{
	if (!bTorch && !Has("lampe")) { Say(TEXT("Il te faut une lampe. Il y en a une dans le garage")); return; }
	SetTorch(!bTorch);
}

void AOffroadCharacter::UpdateTorch()
{
	if (bTorch && IsLocallyControlled() && !Has("lampe")) { SetTorch(false); }
	const bool bShow = bTorch && !IsAboard();
	if (!Torch)
	{
		if (!bShow) { return; }
		Torch = UOffroadLamps::MakeSpot(GetRootComponent(), FVector::ZeroVector, FRotator::ZeroRotator, 6.0f, 24.0f, 4500.0f, FLinearColor(1.0f, 0.90f, 0.74f), true);
		Torch->SetUsingAbsoluteRotation(true);
		Torch->SetVolumetricScatteringIntensity(2.0f);
	}
	if (Torch->IsVisible() != bShow) { Torch->SetVisibility(bShow); }
	if (!bShow) { return; }
	Torch->SetIntensity(static_cast<float>(FMath::Lerp(6.0, 46.0, Terrain ? Terrain->GetNight() : 0.0)));
	// Tenue a droite, un peu sous les yeux. Chez les autres, Unreal envoie ou il regarde.
	const FRotator Aim = GetBaseAimRotation();
	Torch->SetWorldLocationAndRotation(GetActorLocation() + FVector(0, 0, 48) + Aim.RotateVector(FVector(34, 20, 0)), Aim);
}

// --- A bord -------------------------------------------------------------------

void AOffroadCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AOffroadCharacter, Seat);
	DOREPLIFETIME(AOffroadCharacter, Number);
	DOREPLIFETIME(AOffroadCharacter, Carried);
	DOREPLIFETIME(AOffroadCharacter, bTorch);
}

AOffroadCharacter* AOffroadCharacter::InSeat(const UWorld* World, uint8 Which)
{
	for (TActorIterator<AOffroadCharacter> It(World); It; ++It) { if (It->Seat == Which) { return *It; } }
	return nullptr;
}

void AOffroadCharacter::EnterJeep(uint8 Wanted)
{
	if (HasAuthority()) { TakeSeat(Wanted); } else { ServerSeat(Wanted); }
}

void AOffroadCharacter::LeaveJeep()
{
	if (HasAuthority()) { TakeSeat(0); } else { ServerSeat(0); }
}

void AOffroadCharacter::ServerSeat_Implementation(uint8 Wanted) { TakeSeat(Wanted); }

// --- Enregistrer, au drapeau ------------------------------------------------------
// A deux, l'un ou l'autre peut le faire : c'est toujours la partie de l'hote, sur son PC.
void AOffroadCharacter::TouchFlag(int32 Flag)
{
	if (!HasAuthority()) { ServerSave(static_cast<uint8>(Flag)); return; }
	if (AOffroadSave* Save = AOffroadSave::Get(GetWorld())) { Save->Ask(Flag, this); }
}

void AOffroadCharacter::ServerSave_Implementation(uint8 Flag) { TouchFlag(Flag); }

void AOffroadCharacter::ClientTell_Implementation(const FString& Text) { Say(Text); }

void AOffroadCharacter::TakeSeat(uint8 Wanted)
{
	if (!Terrain) { FindValley(); }
	if (!Jeep || Wanted > PassengerSeat || Wanted == Seat) { return; }
	const auto Tell = [this](const TCHAR* Text) { if (IsLocallyControlled()) { Say(Text); } else { ClientTell(Text); } };
	if (Wanted != 0)
	{
		if (Jeep->GetHold() != AOffroadJeepPawn::EHold::None || Garage->IsHoistBusy()) { Tell(TEXT("Repose d'abord la jeep au sol")); return; }
		if (InSeat(GetWorld(), Wanted))
		{
			Tell(Wanted == DriverSeat ? TEXT("Quelqu'un conduit déjà. Monte de l'autre côté") : TEXT("La place du passager est prise"));
			return;
		}
		if (Wanted == DriverSeat && !Jeep->IsRemote()) { Jeep->SetHoodOpen(false); }
	}
	Seat = Wanted;
	ForceNetUpdate();
	ApplySeat();
}

void AOffroadCharacter::ApplySeat()
{
	if (Seat == ShownSeat || !Jeep) { return; }
	const uint8 Before = ShownSeat;
	ShownSeat = Seat;
	if (Before == DriverSeat && Jeep->GetDriver() == this) { Jeep->SetDriver(nullptr); }
	if (Seat == DriverSeat) { Jeep->SetDriver(this); }
	Jeep->PlayDoor(Seat != 0 ? Seat : Before);

	EndFlight();
	SetActorEnableCollision(Seat == 0);
	GetCharacterMovement()->StopMovementImmediately();
	APlayerController* Me = Cast<APlayerController>(GetController());
	const bool bHere = Me && Me->IsLocalController();
	if (Seat != 0)
	{
		GetCharacterMovement()->DisableMovement();
		if (bHere) { Jeep->SetRider(Me, Seat); }
		return;
	}
	const FRotator Facing(0, Jeep->GetActorRotation().Yaw, 0);
	SetActorLocationAndRotation(Jeep->DoorLocation(Before) + FVector(0, 0, 60), Facing, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (bHere)
	{
		Jeep->SetRider(nullptr, 0);
		Me->SetControlRotation(FRotator(-10, Facing.Yaw, 0));
		if (GetWorld()->GetTimeSeconds() < FlyAskedUntil) { SetFlying(true); }
		FlyAskedUntil = -1.0;
	}
}

void AOffroadCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Parti pendant qu'il etait a bord : sa place se libere.
	if (Jeep && Jeep->GetDriver() == this) { Jeep->SetDriver(nullptr); }
	// Un ami parti laisse par terre ce qu'il portait.
	if (Jeep && EndPlayReason == EEndPlayReason::Destroyed && HasAuthority() && !IsLocallyControlled())
	{
		if (AOffroadLink* Link = AOffroadLink::Get(GetWorld())) { Link->LeaveBehind(Number, Inventory, ShownSeat != 0 ? Jeep->DoorLocation(ShownSeat) : GetActorLocation()); }
	}
	Super::EndPlay(EndPlayReason);
}

FLinearColor AOffroadCharacter::JacketOf(uint8 InNumber)
{
	switch (InNumber)
	{
	case 2: return FLinearColor(0.05f, 0.20f, 0.50f);
	case 3: return FLinearColor(0.42f, 0.36f, 0.03f);
	case 4: return FLinearColor(0.40f, 0.03f, 0.04f);
	default: return FLinearColor(0.62f, 0.20f, 0.03f);
	}
}

bool AOffroadCharacter::IsBodyBuilt() const { return Body && Body->IsBuilt(); }
FVector AOffroadCharacter::HeadLocation() const { return Body->GetComponentLocation() + Body->GetUpVector() * 72.0; }

void AOffroadCharacter::UpdateBody(float DeltaSeconds)
{
	const bool bHere = IsLocallyControlled();
	// On ne voit pas son propre corps par ses yeux, seulement depuis la camera exterieure.
	const bool bShow = !bHere || (IsAboard() && Jeep && Jeep->IsChaseView());
	if (Body->IsVisible() != bShow) { Body->SetVisibility(bShow, true); }
	if (!bShow) { return; }
	if (!Body->IsBuilt()) { Body->Build(JacketOf(Number)); PaintedAs = Number; }
	if (PaintedAs != Number) { Body->Paint(JacketOf(Number)); PaintedAs = Number; }

	USceneComponent* Holder = IsAboard() && Jeep ? Jeep->GetRootComponent() : GetRootComponent();
	if (Body->GetAttachParent() != Holder) { Body->AttachToComponent(Holder, FAttachmentTransformRules::KeepRelativeTransform); }

	UOffroadBody::FPose Now;
	const FRotator Eyes = bHere ? GetControlRotation() : FRotator(GetBaseAimRotation().Pitch, GetActorRotation().Yaw, 0);
	Now.HeadPitch = FRotator::NormalizeAxis(Eyes.Pitch);
	if (IsAboard() && Jeep)
	{
		Body->SetRelativeLocationAndRotation(AOffroadJeepPawn::SeatPoint(ShownSeat), FRotator::ZeroRotator);
		Now.bSeated = true;
		Now.bDriving = ShownSeat == DriverSeat;
		Now.SteerDeg = Jeep->GetSteerDeg();
		Now.HeadYaw = FRotator::NormalizeAxis(Eyes.Yaw - Jeep->GetActorRotation().Yaw);
	}
	else
	{
		// Ses pieds s'enfoncent dans le meme sol que les notres.
		double Down = 0.0;
		const FVector Here = GetActorLocation() * 0.01;
		if (Terrain && FMath::Abs(Here.Z - 0.88 - Terrain->MeshHeightM(Here.X, Here.Y)) < 0.25)
		{
			FScopeLock Lock(&Terrain->GroundLock);
			Down = FMath::Clamp(Terrain->Field.DepthAt(Here.X, Here.Y) - Terrain->GrainM(Here.X, Here.Y), -0.25, 0.35) * 100.0;
		}
		BodyDownCm = FMath::FInterpTo(BodyDownCm, Down, DeltaSeconds, 8.0);
		Body->SetRelativeLocationAndRotation(FVector(0, 0, UOffroadBody::StandingCm - 88.0 - BodyDownCm), FRotator::ZeroRotator);
		Now.SpeedMs = FVector::DotProduct(GetVelocity(), GetActorForwardVector()) * 0.01;
		const double Aside = FMath::Abs(FVector::DotProduct(GetVelocity(), GetActorRightVector())) * 0.01;
		if (Aside > FMath::Abs(Now.SpeedMs)) { Now.SpeedMs = Now.SpeedMs < 0.0 ? -Aside : Aside; }
		if (IsFlying()) { Now.SpeedMs = 0.0; }   // il flotte, sans courir dans le vide
		Now.bInAir = GetCharacterMovement()->IsFalling();
		Now.bCarrying = !bHere && HeldMesh != nullptr;
	}
	Body->Pose(Now, DeltaSeconds);
}

void AOffroadCharacter::MakeWay(float DeltaSeconds)
{
	if (!Jeep || Jeep->GetHold() != AOffroadJeepPawn::EHold::None) { return; }
	const FVector In = Jeep->GetActorTransform().InverseTransformPosition(GetActorLocation());
	constexpr double Long = 168.0 + 30.0, Wide = 72.0 + 30.0;
	// Debout sur le capot ou sur le toit, on ne gene pas.
	if (FMath::Abs(In.X) > Long || FMath::Abs(In.Y) > Wide || In.Z - 88.0 > 14.0 || In.Z + 88.0 < -24.0) { return; }
	const FVector Going = Jeep->GetVelocity();
	const double Fast = Going.Size2D();
	if (Fast < 25.0) { return; }   // jeep arretee : les collisions suffisent
	// Vers l'exterieur le plus proche. De face, on glisse aussi un peu de cote.
	const double Ahead = Long - FMath::Abs(In.X), Aside = Wide - FMath::Abs(In.Y);
	const double Left = In.Y < 0.0 ? -1.0 : 1.0;
	const FVector Out = Ahead < Aside
		? Jeep->GetActorForwardVector() * FMath::Sign(In.X) * (Ahead + 4.0) + Jeep->GetActorRightVector() * Left * Fast * DeltaSeconds * 0.8
		: Jeep->GetActorRightVector() * Left * (Aside + 4.0);
	AddActorWorldOffset(FVector(Out.X, Out.Y, 2.0), true);
	GetCharacterMovement()->Velocity = FVector(Going.X, Going.Y, GetCharacterMovement()->Velocity.Z) + Jeep->GetActorRightVector() * Left * 90.0;
}

// --- Atelier ----------------------------------------------------------------

TArray<FWorkPoint> AOffroadCharacter::CollectWorkPoints() const
{
	TArray<FWorkPoint> Points;
	if (!Jeep || Garage->IsHoistBusy()) { return Points; }
	const bool bWorkshop = InWorkshop();
	const int32 Jacked = Jeep->GetJackedWheel();
	// Sur le terrain : la roue levee au cric, et ce qu'on atteint sous le capot.
	const bool bHood = Jeep->IsHoodOpen() && NearHood() && Jeep->GetLiftCm() < 1.0 && HasNearby("boite_outils");
	// Une chaine se met a la main, roue au sol, n'importe ou.
	const bool bHoldsChain = Inventory.Hands && Inventory.Hands->Spec->Kind == ItemKind::Chain;
	const auto NearCorner = [&](int32 W) { return FVector::Dist2D(Here(), Jeep->PartLocation(WheelSlot(W))) < 200.0; };
	{
		FScopeLock Lock(&Jeep->SimLock);
		for (int32 W = 0; W < WheelCount; ++W)
		{
			const Slot Where = ChainSlot(W);
			const std::optional<Item>& On = Jeep->Sim.Part(Where);
			if (!NearCorner(W) || (!On && !(bHoldsChain && Jeep->Sim.Part(WheelSlot(W))))) { continue; }
			FWorkPoint P;
			P.Index = static_cast<int32>(Where);
			P.Location = Jeep->WheelTop(W);
			P.Report.Where = Where;
			P.Report.Name = SlotName(Where);
			P.Report.Missing = true;
			P.Report.State = "Aucune";
			if (On) { for (const PartReport& Report : Jeep->Sim.Inspect()) { if (Report.Where == Where) { P.Report = Report; } } }
			Points.Add(P);
		}
	}
	if (!bWorkshop && Jacked < 0 && !bHood) { return Points; }

	const auto AddEngine = [&Points](const EngineBuild& Motor, const std::vector<PartReport>& Reports, const FVector& Base, const FTransform& Frame, bool bOnStand)
	{
		// Reports suit l'ordre : bloc, culasse, admission, echappement, turbo (si present), pistons.
		size_t Next = 0;
		const auto Put = [&](FWorkPoint::EKind Kind, int32 Index, const FVector& Offset)
		{
			FWorkPoint P;
			P.Kind = Kind;
			P.Index = Index;
			P.bOnStand = bOnStand;
			P.Location = Base + Frame.TransformVectorNoScale(Offset);
			if (Next < Reports.size()) { P.Report = Reports[Next++]; }
			Points.Add(P);
		};
		Put(FWorkPoint::EKind::Block, 0, FVector(0, 0, -10));
		if (!Motor.HasBlock()) { return; }
		const auto Spot = [&Motor](EngineSlot Where) { return OffroadPartShapes::EngineSpot(*Motor.Block()->Spec, Where); };
		Put(FWorkPoint::EKind::EnginePart, static_cast<int32>(EngineSlot::Head), Spot(EngineSlot::Head));
		Put(FWorkPoint::EKind::EnginePart, static_cast<int32>(EngineSlot::Intake), Spot(EngineSlot::Intake));
		Put(FWorkPoint::EKind::EnginePart, static_cast<int32>(EngineSlot::Exhaust), Spot(EngineSlot::Exhaust));
		if (Motor.Part(EngineSlot::Turbo))
		{
			Put(FWorkPoint::EKind::EnginePart, static_cast<int32>(EngineSlot::Turbo), Spot(EngineSlot::Turbo));
		}
		else
		{
			FWorkPoint P;
			P.Kind = FWorkPoint::EKind::EnginePart;
			P.Index = static_cast<int32>(EngineSlot::Turbo);
			P.bOnStand = bOnStand;
			P.Location = Base + Frame.TransformVectorNoScale(Spot(EngineSlot::Turbo));
			P.Report.Name = "Turbo";
			P.Report.Missing = true;
			P.Report.State = "Absent";
			P.Report.Effects = { "Emplacement libre" };
			Points.Add(P);
		}
		// Les pistons ne se voient que sur l'etabli, culasse retiree.
		if (bOnStand && !Motor.Part(EngineSlot::Head))
		{
			const int32 Count = Motor.Cylinders();
			for (int32 C = 0; C < Count; ++C)
			{
				Put(FWorkPoint::EKind::Piston, C, OffroadPartShapes::PistonSpot(*Motor.Block()->Spec, C));
			}
		}
	};

	{
		FScopeLock Lock(&Jeep->SimLock);
		const std::vector<PartReport> Reports = Jeep->Sim.Inspect();
		std::vector<PartReport> Engine;
		for (const PartReport& Report : Reports)
		{
			if (Report.Where == Slot::Engine) { Engine.push_back(Report); continue; }
			if (Report.Where >= Slot::ChainFL) { continue; }   // deja dit plus haut
			if (!bWorkshop && !(Jacked >= 0 && (Report.Where == WheelSlot(Jacked) || Report.Where == BrakeSlot(Jacked))) && !(bHood && Report.Where == Slot::Radiator)) { continue; }
			FWorkPoint P;
			P.Index = static_cast<int32>(Report.Where);
			P.Location = Jeep->PartLocation(Report.Where);
			P.Report = Report;
			Points.Add(P);
		}
		// Capot ferme, le moteur est cache. Sur le pont, on le voit par-dessous.
		if (bHood || (bWorkshop && (Jeep->IsHoodOpen() || Jeep->GetLiftCm() > 40.0))) { AddEngine(Jeep->Sim.Motor, Engine, Jeep->EngineLocation(), Jeep->GetActorTransform(), false); }
	}
	if (!bWorkshop) { return Points; }
	// Meme lecture pour le moteur de l'etabli.
	offroad::Jeep Reader;
	Reader.Motor = Garage->Stand;
	std::vector<PartReport> OnStand;
	for (const PartReport& Report : Reader.Inspect()) { if (Report.Where == Slot::Engine) { OnStand.push_back(Report); } }
	AddEngine(Garage->Stand, OnStand, Garage->StandEngineAt(), Garage->GetActorTransform(), true);
	return Points;
}

TArray<FWorkPoint> AOffroadCharacter::VisibleWorkPoints() const
{
	TArray<FWorkPoint> Points = CollectWorkPoints();
	if (!Jeep) { return Points; }
	const FVector Eye = Camera->GetComponentLocation(), Look = Camera->GetForwardVector();
	const FVector Seen = Jeep->GetActorTransform().InverseTransformPosition(Eye);
	const bool bLifted = Jeep->GetLiftCm() > 40.0;
	// Le frein est derriere la roue : on ne montre que celui des deux sur lequel on peut agir.
	bool bWheelOn[WheelCount];
	{
		FScopeLock Lock(&Jeep->SimLock);
		for (int32 W = 0; W < WheelCount; ++W) { bWheelOn[W] = Jeep->Sim.Part(WheelSlot(W)).has_value(); }
	}
	const bool bHoldsWheel = Inventory.Hands && Inventory.Hands->Spec->Kind == ItemKind::Wheel, bHoldsChain = Inventory.Hands && Inventory.Hands->Spec->Kind == ItemKind::Chain;
	Points.RemoveAll([&](const FWorkPoint& P)
	{
		const FVector To = P.Location - Eye;
		if (To.Size() > 480.0 || FVector::DotProduct(To.GetSafeNormal(), Look) < 0.55) { return true; }
		if (P.bOnStand)
		{
			// L'etabli est au fond du garage : la jeep peut etre entre les deux.
			FHitResult Hit;
			return Jeep->ActorLineTraceSingle(Hit, Eye, P.Location, ECC_Visibility, FCollisionQueryParams());
		}
		const Slot Where = static_cast<Slot>(P.Index);
		if (P.Kind == FWorkPoint::EKind::JeepSlot)
		{
			if (bHoldsChain && Where < Slot::ChainFL) { return true; }
			if (Where >= Slot::BrakeFL && Where < Slot::ChainFL && (bWheelOn[WheelOf(Where)] || bHoldsWheel)) { return true; }
			if (Where >= Slot::WheelFL && Where < Slot::BrakeFL && !bWheelOn[WheelOf(Where)] && !bHoldsWheel) { return true; }
		}
		// Le moteur et le radiateur : par le capot ouvert, depuis l'avant de la jeep.
		if (P.Kind != FWorkPoint::EKind::JeepSlot || Where == Slot::Radiator) { return !Jeep->IsHoodOpen() || Seen.X < 20.0; }
		// Roues, ressorts et amortisseurs : ceux du cote ou l'on se tient, roue montee ou non.
		if (Where >= Slot::SpringFL) { return (P.Index % 2 == 0) != (Seen.Y < 0.0); }
		// Le reste est dessous.
		return !bLifted;
	});
	return Points;
}

int32 AOffroadCharacter::FindAimedPoint(const TArray<FWorkPoint>& Points) const
{
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Look = Camera->GetForwardVector();
	int32 Best = INDEX_NONE;
	double BestCos = FMath::Cos(FMath::DegreesToRadians(9.0));
	for (int32 I = 0; I < Points.Num(); ++I)
	{
		const FVector To = Points[I].Location - Eye;
		if (To.Size() > 420.0) { continue; }
		const double Cos = FVector::DotProduct(To.GetSafeNormal(), Look);
		if (Cos > BestCos) { BestCos = Cos; Best = I; }
	}
	return Best;
}

WorkResult AOffroadCharacter::WorkOn(const FWorkPoint& Point)
{
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Work;
	Deed.Point = static_cast<uint8>(Point.Kind);
	Deed.Index = static_cast<uint8>(Point.Index);
	Deed.bOnStand = Point.bOnStand;
	LastWork = WorkResult::Blocked;
	Do(Deed);
	return LastWork;
}

bool AOffroadCharacter::WorkAt(const FDeed& Deed)
{
	for (const FWorkPoint& P : CollectWorkPoints())
	{
		if (static_cast<uint8>(P.Kind) == Deed.Point && P.Index == Deed.Index && P.bOnStand == Deed.bOnStand)
		{
			LastWork = WorkOnPoint(P);
			return LastWork == WorkResult::Ok;
		}
	}
	Say(TEXT("Cette pièce n'est plus accessible"));
	return false;
}

WorkResult AOffroadCharacter::WorkOnPoint(const FWorkPoint& Point)
{
	const bool bUnderHood = !Point.bOnStand && (Point.Kind != FWorkPoint::EKind::JeepSlot || Point.Index == static_cast<int32>(Slot::Radiator));
	if (bUnderHood && !Jeep->IsHoodOpen() && Jeep->GetLiftCm() < 40.0) { Say(TEXT("Ouvre d'abord le capot")); return WorkResult::Blocked; }
	const WorkContext Context = MakeContext();
	std::optional<Item>& Hands = Inventory.Hands;
	const bool bInstall = Hands.has_value();
	WorkResult Result = WorkResult::WrongPart;
	{
		FScopeLock Lock(&Jeep->SimLock);
		EngineBuild& Motor = Point.bOnStand ? Garage->Stand : Jeep->Sim.Motor;
		switch (Point.Kind)
		{
		case FWorkPoint::EKind::JeepSlot:
			Result = bInstall ? Jeep->Sim.Install(static_cast<Slot>(Point.Index), Hands, Context)
				: Jeep->Sim.Remove(static_cast<Slot>(Point.Index), Hands, Context);
			break;
		case FWorkPoint::EKind::EnginePart:
			Result = bInstall ? Motor.Install(static_cast<EngineSlot>(Point.Index), Hands, Context)
				: Motor.Remove(static_cast<EngineSlot>(Point.Index), Hands, Context);
			break;
		case FWorkPoint::EKind::Piston:
			Result = bInstall ? Motor.InstallPiston(Point.Index, Hands, Context, !Point.bOnStand)
				: Motor.RemovePiston(Point.Index, Hands, Context, !Point.bOnStand);
			break;
		case FWorkPoint::EKind::Block:
			if (!Point.bOnStand) { Result = WorkResult::NeedsEngineOut; break; }
			Result = bInstall ? Motor.InstallBlock(Hands, Context) : Motor.RemoveBlock(Hands, Context);
			break;
		}
	}
	if (Result == WorkResult::Ok) { Noise(Hit::Tool, Point.Location, 0.9); }
	const FString Name = OffroadShapes::ToF(Point.Report.Name);
	Say(Result == WorkResult::Ok ? (bInstall ? TEXT("Montage fini : ") : TEXT("Démontage fini : ")) + Name
		: OffroadShapes::ToF(Describe(Result)));
	Jeep->OnLoadChanged();
	return Result;
}

void AOffroadCharacter::WorkOnAimedPart()
{
	const TArray<FWorkPoint> Points = VisibleWorkPoints();
	const int32 Aimed = FindAimedPoint(Points);
	if (Aimed != INDEX_NONE) { WorkOn(Points[Aimed]); }
}

bool AOffroadCharacter::HasBlockInTrunk() const
{
	FScopeLock Lock(&Jeep->SimLock);
	const auto& Load = Jeep->Sim.Trunk.Entries();
	return std::any_of(Load.begin(), Load.end(), [](const Grid::Entry& E) { return E.Object.Spec->Kind == ItemKind::EngineBlock; });
}

void AOffroadCharacter::UnloadBlock()
{
	if (Jeep->GetLiftCm() > 1.0) { Say(TEXT("Repose d'abord la jeep au sol")); return; }
	{
		FScopeLock Lock(&Jeep->SimLock);
		std::optional<Item> Block;
		for (const Grid::Entry& E : Jeep->Sim.Trunk.Entries())
		{
			if (E.Object.Spec->Kind == ItemKind::EngineBlock) { Block = Jeep->Sim.Trunk.TakeAt(E.X, E.Y); break; }
		}
		Garage->Stand.InstallBlock(Block, MakeContext());
	}
	Jeep->OnLoadChanged();
	Garage->StartHoist(Jeep->TrunkLocation() + FVector(0, 0, 40), true, true);
	Noise(Hit::Chain, Jeep->TrunkLocation(), 1.0);
	Say(TEXT("La chaîne pose le bloc sur l'établi. Monte dessus les pistons, la culasse et l'admission"));
}

void AOffroadCharacter::DescribeHoist(FString& Action, FString& Before) const
{
	Action.Reset();
	Before.Reset();
	const EngineBuild& Stand = Garage->Stand;
	if (!Stand.HasBlock() && HasBlockInTrunk())
	{
		Action = TEXT("[H] poser le bloc du coffre sur l'établi");
		if (Jeep->GetLiftCm() > 1.0) { Before = TEXT("Avant : redescendre la jeep"); }
		return;
	}
	FScopeLock Lock(&Jeep->SimLock);
	const bool bInJeep = Jeep->Sim.Motor.HasBlock();
	if (!bInJeep && !Stand.HasBlock()) { return; }
	TArray<FString> Left;
	if (Stand.HasBlock() && !Stand.BuildMap().Runs)
	{
		if (!bInJeep) { Action = TEXT("[H] remettre le moteur"); }
		int32 Dead = 0;
		for (int32 C = 0; C < Stand.Cylinders(); ++C) { Dead += Stand.CylinderOutput(C) <= 0.0 ? 1 : 0; }
		if (Dead > 0) { Left.Add(FString::Printf(TEXT("%d piston%s"), Dead, Dead > 1 ? TEXT("s") : TEXT(""))); }
		if (!Stand.Part(EngineSlot::Head)) { Left.Add(TEXT("culasse")); }
		if (!Stand.Part(EngineSlot::Intake)) { Left.Add(TEXT("admission")); }
		Before = TEXT("Manque sur l'établi : ") + FString::Join(Left, TEXT(", "));
		return;
	}
	Action = !bInJeep ? TEXT("[H] remettre le moteur") : Stand.HasBlock() ? TEXT("[H] échanger avec le moteur de l'établi") : TEXT("[H] sortir le moteur à la chaîne");
	if (Jeep->Sim.Part(Slot::Radiator)) { Left.Add(TEXT("radiateur")); }
	if (Jeep->Sim.Part(Slot::Gearbox)) { Left.Add(TEXT("boîte de vitesses")); }
	if (Left.Num() > 0) { Before = TEXT("Avant : démonter ") + FString::Join(Left, TEXT(" et ")); }
	else if (Jeep->GetLiftCm() > 1.0) { Before = TEXT("Avant : redescendre la jeep"); }
	else if (!Jeep->IsHoodOpen()) { Before = TEXT("Avant : ouvrir le capot"); }
}

void AOffroadCharacter::HoistEngine()
{
	if (!InWorkshop() || Garage->IsHoistBusy()) { return; }
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Hoist;
	Do(Deed);
}

bool AOffroadCharacter::MoveEngine()
{
	if (!InWorkshop() || Garage->IsHoistBusy()) { return false; }
	if (InSeat(GetWorld(), DriverSeat) || InSeat(GetWorld(), PassengerSeat)) { Say(TEXT("Il y a quelqu'un dans la jeep")); return false; }
	if (!Garage->Stand.HasBlock() && HasBlockInTrunk()) { UnloadBlock(); return true; }
	if (!Jeep->IsHoodOpen() && Jeep->GetLiftCm() < 1.0) { Say(TEXT("Ouvre d'abord le capot")); return false; }
	const WorkContext Context = MakeContext();
	WorkResult Result;
	bool bOut, bExchange;
	{
		FScopeLock Lock(&Jeep->SimLock);
		bOut = Jeep->Sim.Motor.HasBlock();
		bExchange = bOut && Garage->Stand.HasBlock();
		Result = bExchange ? Jeep->Sim.ExchangeEngines(Garage->Stand, Context)
			: bOut ? Jeep->Sim.RemoveEngine(Garage->Stand, Context) : Jeep->Sim.InstallEngine(Garage->Stand, Context);
	}
	if (Result == WorkResult::Ok)
	{
		if (bExchange) { Garage->StartExchange(Jeep->EngineLocation(), OffroadPartShapes::EngineLength(*Jeep->Sim.Motor.Block()->Spec)); }
		else { Garage->StartHoist(Jeep->EngineLocation(), bOut); }
		Noise(Hit::Chain, Jeep->EngineLocation(), 1.0);
		Say(bExchange ? TEXT("La chaîne sort l'ancien moteur, puis pose le nouveau")
			: bOut ? TEXT("La chaîne soulève le moteur et le pose sur l'établi") : TEXT("La chaîne ramène le moteur dans la jeep"));
	}
	else if (Result == WorkResult::Blocked) { Say(TEXT("Démonte d'abord le radiateur et la boîte de vitesses")); }
	else if (Result == WorkResult::NothingToInstall)
	{
		FString Action, Before;
		DescribeHoist(Action, Before);
		Say(Before.IsEmpty() ? FString(TEXT("Il n'y a pas de moteur à monter")) : Before);
	}
	else { Say(OffroadShapes::ToF(Describe(Result))); }
	Jeep->OnLoadChanged();
	return Result == WorkResult::Ok;
}

void AOffroadCharacter::UseLift()
{
	if (!InWorkshop() || Garage->IsHoistBusy()) { return; }
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Lift;
	Do(Deed);
}

bool AOffroadCharacter::RunLift()
{
	if (!InWorkshop() || Garage->IsHoistBusy()) { return false; }
	if (InSeat(GetWorld(), DriverSeat) || InSeat(GetWorld(), PassengerSeat)) { Say(TEXT("Il y a quelqu'un dans la jeep")); return false; }
	if (Jeep->GetHold() == AOffroadJeepPawn::EHold::Jack) { Say(TEXT("Retire d'abord le cric")); return false; }
	if (Jeep->GetHold() == AOffroadJeepPawn::EHold::None || Jeep->GetLiftCm() < 1.0)
	{
		const FVector Offset = Jeep->GetActorLocation() - Garage->GetActorLocation();
		if (FMath::Abs(Offset.X) > 110.0 || FMath::Abs(Offset.Y) > 70.0) { Say(TEXT("Gare la jeep entre les deux colonnes du pont")); return false; }
		Jeep->SetHoodOpen(false);
		Jeep->RaiseOnLift();
	}
	else if (!Jeep->LowerToGround()) { Say(TEXT("Remonte les roues, les ressorts et les ponts avant de redescendre la jeep")); return false; }
	return true;
}

void AOffroadCharacter::UseJack()
{
	if (!Jeep || Jeep->GetHold() == AOffroadJeepPawn::EHold::Lift || (Jeep->GetHold() == AOffroadJeepPawn::EHold::None && NearWheel() < 0)) { return; }
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Jack;
	Do(Deed);
}

bool AOffroadCharacter::RunJack()
{
	if (Jeep->GetHold() == AOffroadJeepPawn::EHold::Lift) { return false; }
	if (Jeep->GetHold() == AOffroadJeepPawn::EHold::Jack)
	{
		if (!Jeep->LowerToGround()) { Say(TEXT("Remonte la roue avant de retirer le cric")); return false; }
		return true;
	}
	const int32 Wheel = NearWheel();
	if (Wheel < 0) { return false; }
	if (InSeat(GetWorld(), DriverSeat) || InSeat(GetWorld(), PassengerSeat)) { Say(TEXT("Il y a quelqu'un dans la jeep")); return false; }
	if (!HasNearby("cric")) { Say(TEXT("Il faut un cric")); return false; }
	if (Jeep->GetVelocity().Size() > 20.0) { Say(TEXT("La jeep bouge encore")); return false; }
	const FRotator Tilt = Jeep->GetActorRotation();
	if (FMath::Abs(Tilt.Pitch) > 10.0 || FMath::Abs(Tilt.Roll) > 10.0) { Say(TEXT("Trop de pente : la jeep glisserait du cric")); return false; }
	const FVector At = Jeep->PartLocation(WheelSlot(Wheel)) * 0.01;
	if (Terrain && Terrain->WaterDepthM(At.X, At.Y) > 0.2) { Say(TEXT("Pas de cric dans l'eau")); return false; }
	const Soil Ground = Terrain ? Terrain->SoilAt(At.X, At.Y) : MakeRock();
	if (Ground.BearingModulus > 0.0 && Ground.BearingModulus < 4.5e6 && !HasNearby("planche"))
	{
		Say(TEXT("Le cric s'enfonce : il faut une planche dessous"));
		return false;
	}
	Noise(Hit::Tool, Jeep->PartLocation(WheelSlot(Wheel)), 0.8);
	Jeep->RaiseOnJack(Wheel);
	return true;
}

// --- Peinture ---------------------------------------------------------------

bool AOffroadCharacter::IsPainting() const
{
	const AOffroadHUD* Screen = GetScreen();
	return bPainting && !IsAboard() && !IsFlying() && InWorkshop() && !(Screen && Screen->IsInventoryOpen());
}

void AOffroadCharacter::TogglePaint()
{
	if (IsAboard() || IsFlying()) { return; }
	const AOffroadHUD* Screen = GetScreen();
	if (Screen && Screen->IsInventoryOpen()) { return; }
	if (!bPainting && !InWorkshop()) { Say(TEXT("La jeep se repeint à l'atelier du garage")); return; }
	bPainting = !bPainting;
}

int32 AOffroadCharacter::AimedPanel() const
{
	if (!Jeep) { return -1; }
	const FTransform Car(Jeep->GetActorQuat(), Jeep->GetActorLocation());
	return Jeep->GetBodywork()->Aimed(Car.InverseTransformPosition(Camera->GetComponentLocation()), Car.InverseTransformVector(Camera->GetForwardVector()));
}

void AOffroadCharacter::PickTint(int32 Step)
{
	const int32 Count = FJeepPaint::Tints().Num();
	Brush.Tint = static_cast<uint8>((Brush.Tint + Step + Count) % Count);
}

void AOffroadCharacter::PaintPanel(uint8 Panel)
{
	FDeed Deed;
	Deed.Kind = FDeed::EKind::Paint;
	Deed.Point = Panel;
	Deed.Index = Brush.Code();
	Do(Deed);
}

bool AOffroadCharacter::PaintHere(uint8 Panel, uint8 Code)
{
	FJeepPaint::FCoat Coat;
	if (!InWorkshop() || (Panel >= FJeepPaint::Panels && Panel != FJeepPaint::WholeCar) || !FJeepPaint::FCoat::Decode(Code, Coat)) { return false; }
	FJeepPaint Paint = Jeep->GetBodywork()->GetPaint();
	Paint.Set(Panel, Coat);
	if (Paint == Jeep->GetBodywork()->GetPaint()) { return false; }
	Jeep->GetBodywork()->SetPaint(Paint);
	Noise(Hit::Tool, Jeep->GetActorLocation(), 0.4);
	return true;
}

// --- Ecran d'inventaire -----------------------------------------------------

void AOffroadCharacter::ToggleInventory() { if (AOffroadHUD* Screen = GetScreen()) { Screen->ToggleInventory(this); } }
void AOffroadCharacter::TogglePanel() { if (AOffroadHUD* Screen = GetScreen()) { Screen->TogglePanel(); } }
void AOffroadCharacter::CloseInventory()
{
	AOffroadHUD* Screen = GetScreen();
	if (Screen && Screen->IsInventoryOpen()) { Screen->ToggleInventory(this); }
	else if (bPainting) { bPainting = false; }
	else if (Screen && Screen->IsPanelOpen()) { Screen->TogglePanel(); }
}
void AOffroadCharacter::SwitchContainer() { if (AOffroadHUD* Screen = GetScreen()) { Screen->SwitchContainer(); } }
void AOffroadCharacter::MouseDown() { if (AOffroadHUD* Screen = GetScreen()) { Screen->MousePressed(); } }
void AOffroadCharacter::MouseUp() { if (AOffroadHUD* Screen = GetScreen()) { Screen->MouseReleased(); } }

void AOffroadCharacter::RotateOrWork()
{
	AOffroadHUD* Screen = GetScreen();
	if (Screen && Screen->IsInventoryOpen()) { Screen->RotateDragged(); return; }
	WorkOnAimedPart();
}
