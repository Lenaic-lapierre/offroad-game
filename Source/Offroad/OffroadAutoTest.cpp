#include "OffroadAutoTest.h"

#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "HAL/PlatformMisc.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadScree.h"
#include "OffroadGarage.h"
#include "OffroadHUD.h"
#include "OffroadItemActor.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadShapes.h"
#include "OffroadSoundscape.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "OffroadAlp.h"
#include "OffroadComfort.h"
#include "OffroadPanel.h"
#include "OffroadSave.h"
#include "OffroadSession.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Text/STextBlock.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadTerrain.h"
#include "UnrealClient.h"

using namespace offroad;

AOffroadAutoTest::AOffroadAutoTest() { PrimaryActorTick.bCanEverTick = true; }

void AOffroadAutoTest::Begin(AOffroadCharacter* InPlayer, AOffroadJeepPawn* InJeep, AOffroadGarage* InGarage, const FString& Part)
{
	Player = InPlayer;
	Jeep = InJeep;
	Garage = InGarage;
	Terrain = AOffroadTerrain::Get(GetWorld());
	std::optional<Item> Shaft = MakeItem("arbre_arriere");
	FScopeLock Lock(&Jeep->SimLock);
	if (Part == TEXT("quete")) { LastStep = 4; }
	else if (Part == TEXT("boue")) { Step = LastStep = 5; }
	else if (Part == TEXT("garage")) { Step = LastStep = 6; Jeep->Sim.Roof.Place(Shaft); }
	else if (Part == TEXT("commandes")) { Step = LastStep = 12; }
	else if (Part == TEXT("sol")) { Step = LastStep = 13; }
	else if (Part == TEXT("gue")) { Step = LastStep = 14; }
	else if (Part == TEXT("paysage")) { Step = LastStep = 15; }
	else if (Part == TEXT("son")) { Step = LastStep = 16; }
	else if (Part == TEXT("bloc")) { Step = LastStep = 17; }
	else if (Part == TEXT("reglages")) { Step = LastStep = 18; }
	else if (Part == TEXT("relais")) { Step = LastStep = 19; }
	else if (Part == TEXT("inviter")) { Step = LastStep = 20; }
	else if (Part == TEXT("planche")) { Step = LastStep = 21; }
	else if (Part == TEXT("voyage")) { Step = LastStep = 22; }
	else if (Part == TEXT("vol")) { Step = LastStep = 23; }
	else if (Part == TEXT("style")) { Step = LastStep = 25; }
	else if (Part == TEXT("depart")) { Step = LastStep = 26; }
	else if (Part == TEXT("piste")) { Step = LastStep = 27; }
	else if (Part == TEXT("sentiers")) { Step = LastStep = 28; }
	else if (Part == TEXT("effets")) { Step = LastStep = 29; }
	else if (Part == TEXT("tonneaux")) { Step = LastStep = 30; }
	else if (Part == TEXT("flaques")) { Step = LastStep = 31; }
	else if (Part == TEXT("beton")) { Step = LastStep = 32; }
	else if (Part == TEXT("bisses")) { Step = LastStep = 33; }
	else if (Part == TEXT("nuit")) { Step = LastStep = 35; }
	else if (Part == TEXT("brume")) { Step = LastStep = 36; }
	else if (Part == TEXT("torrents")) { Step = LastStep = 37; }
	else if (Part == TEXT("voiture")) { Step = LastStep = 38; }
	else if (Part == TEXT("peinture")) { Step = LastStep = 39; }
	else if (Part == TEXT("pieces")) { Step = LastStep = 40; }
	else if (Part == TEXT("portraits")) { Step = LastStep = 34; }
	else if (Part == TEXT("partie") || Part == TEXT("reprise") || Part == TEXT("ancienne")) { Step = LastStep = 24; }
	else if (Part == TEXT("virage")) { Step = LastStep = 11; }
	if (LastStep == 24 && Step == 24) { StepTime = 0.0; }
	if (Part == TEXT("montee")) { Step = 7; Jeep->Sim.Install(Slot::RearShaft, Shaft, WorkContext{ true, true, true, -1 }); }
	UE_LOG(LogOffroad, Display, TEXT("ESSAI : debut (%s)"), Part.IsEmpty() ? TEXT("tout") : *Part);
}

void AOffroadAutoTest::Check(bool bOk, const FString& What)
{
	Failures += bOk ? 0 : 1;
	UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s : %s"), bOk ? TEXT("ok") : TEXT("ECHEC"), *What);
}

void AOffroadAutoTest::Shot(const TCHAR* Name)
{
	FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s.png"), Name), true, false);
}

FVector2D AOffroadAutoTest::FindSlope(const FVector2D& Near, double LeastDeg, double MostDeg)
{
	for (double Far = 10.0; Far < 900.0; Far += 6.0)
	{
		for (int32 I = 0; I < 24; ++I)
		{
			const FVector2D At = Near + FVector2D(Far, 0).GetRotated(15.0 * I);
			if (static_cast<offroad::Ground>(AOffroadTerrain::GroundAt(At.X, At.Y)) != offroad::Ground::Dirt || OffroadMap::World().ForestAt(At.X, At.Y) > 0.02) { continue; }
			const offroad::WaterSpot Water = OffroadMap::World().WaterAt(At.X, At.Y);
			if (Water.Found && (Water.Lake || Water.Off < Water.HalfWidth + 6.0)) { continue; }
			// Mesuree sur la longueur de la jeep, et sans bosse au milieu.
			const auto H = [&](double DX, double DY) { return AOffroadTerrain::HeightM(At.X + DX, At.Y + DY); };
			const FVector2D Rise((H(2.5, 0) - H(-2.5, 0)) / 5.0, (H(0, 2.5) - H(0, -2.5)) / 5.0);
			const double Deg = FMath::RadiansToDegrees(FMath::Atan(Rise.Size())), Bump = H(0, 0) - 0.25 * (H(2.5, 0) + H(-2.5, 0) + H(0, 2.5) + H(0, -2.5));
			if (Deg > LeastDeg && Deg < MostDeg && FMath::Abs(Bump) < 0.12) { return At; }
		}
	}
	return Near;
}

void AOffroadAutoTest::LookAt(const FVector& Target)
{
	Player->GetController()->SetControlRotation((Target - Player->GetCamera()->GetComponentLocation()).Rotation());
}

void AOffroadAutoTest::StandAt(const FVector& Location, const FVector& LookTarget)
{
	Player->SetActorLocation(FVector(Location.X, Location.Y, AOffroadTerrain::HeightM(Location.X * 0.01, Location.Y * 0.01) * 100.0 + 92.0), false, nullptr, ETeleportType::ResetPhysics);
	Player->GetController()->SetControlRotation((LookTarget - Player->GetActorLocation() - FVector(0, 0, 72)).Rotation());
}

// Prend une piece neuve en main et la monte sur le moteur de l'etabli.
bool AOffroadAutoTest::MountOnStand(const char* Id, int32 Kind, int32 Index)
{
	Player->Inventory.Hands = MakeItem(Id);
	for (const FWorkPoint& P : Player->CollectWorkPoints())
	{
		if (P.bOnStand && P.Kind == static_cast<FWorkPoint::EKind>(Kind) && P.Index == Index) { return Player->WorkOn(P) == WorkResult::Ok; }
	}
	return false;
}

void AOffroadAutoTest::ClickOn(const TSharedRef<SWidget>& Widget, const FVector2f& Where)
{
	FSlateApplication& App = FSlateApplication::Get();
	const FGeometry& Place = Widget->GetCachedGeometry();
	const FVector2D Screen(Place.LocalToAbsolute(Place.GetLocalSize() * Where));
	const FPointerEvent Move(FSlateApplication::CursorPointerIndex, Screen, Screen, TSet<FKey>(), EKeys::Invalid, 0, FModifierKeysState());
	const FPointerEvent Press(FSlateApplication::CursorPointerIndex, Screen, Screen, TSet<FKey>{ EKeys::LeftMouseButton }, EKeys::LeftMouseButton, 0, FModifierKeysState());
	const FPointerEvent Release(FSlateApplication::CursorPointerIndex, Screen, Screen, TSet<FKey>(), EKeys::LeftMouseButton, 0, FModifierKeysState());
	// Comme la vraie souris : si autre chose cache le bouton, le clic se perd. Sans image, rien n'est dessine : pas de clic.
	if (!App.LocateWindowUnderMouse(Screen, App.GetInteractiveTopLevelWindows()).IsValid()) { return; }
	App.ProcessMouseMoveEvent(Move);
	App.ProcessMouseButtonDownEvent(nullptr, Press);
	App.ProcessMouseButtonUpEvent(Release);
}

bool AOffroadAutoTest::ClickText(const TCHAR* Text)
{
	const AOffroadHUD* Screen = Cast<AOffroadHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
	if (!Screen || !Screen->GetPanel()) { return false; }
	TArray<TSharedRef<SWidget>> Queue{ Screen->GetPanel().ToSharedRef() };
	while (Queue.Num() > 0)
	{
		const TSharedRef<SWidget> Widget = Queue.Pop();
		if (Widget->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() == Text)
		{
			ClickOn(Widget, FVector2f(0.5f, 0.5f));
			return true;
		}
		FChildren* Inner = Widget->GetChildren();
		for (int32 I = 0; Inner && I < Inner->Num(); ++I) { Queue.Add(Inner->GetChildAt(I)); }
	}
	return false;
}

void AOffroadAutoTest::Type(const TCHAR* Text)
{
	FSlateApplication& App = FSlateApplication::Get();
	for (const TCHAR* C = Text; *C; ++C) { App.ProcessKeyCharEvent(FCharacterEvent(*C, FModifierKeysState(), 0, false)); }
}

// Quatre roues motrices, comme la jeep de depart. Sur le terrain d'essai, l'arbre arriere manque d'abord.
void AOffroadAutoTest::FullDrive()
{
	std::optional<Item> Shaft = MakeItem("arbre_arriere");
	{
		FScopeLock Lock(&Jeep->SimLock);
		Jeep->Sim.Install(Slot::RearShaft, Shaft, WorkContext{ true, true, true, -1 });
	}
	Jeep->ToggleForTest(true, false);
}

// Suit une piste de la carte. Rend la distance deja parcourue le long du trace.
double AOffroadAutoTest::Follow(int32 Piste, double SpeedMs)
{
	const offroad::Trail& Way = OffroadMap::World().Pistes[Piste];
	const FVector2D Here = FVector2D(Jeep->GetActorLocation()) * 0.01;
	int32 Near = 0;
	double Least = 1.0e18;
	for (int32 I = 0; I < static_cast<int32>(Way.size()); ++I)
	{
		const double D = FVector2D::DistSquared(Here, FVector2D(Way[I].X, Way[I].Y));
		if (D < Least) { Least = D; Near = I; }
	}
	const offroad::TrailPoint& Next = Way[FMath::Min(Near + 3, static_cast<int32>(Way.size()) - 1)];
	Jeep->AutoDriveTo(FVector2D(Next.X, Next.Y), SpeedMs, 0.5);
	return Way[Near].S;
}

void AOffroadAutoTest::CountSeen(int32& Left, int32& Right, int32& Under, int32& Engine, int32& Springs) const
{
	for (const FWorkPoint& P : Player->VisibleWorkPoints())
	{
		if (P.bOnStand) { continue; }
		if (P.Kind != FWorkPoint::EKind::JeepSlot || P.Index == static_cast<int32>(Slot::Radiator)) { ++Engine; }
		else if (P.Index >= static_cast<int32>(Slot::SpringFL)) { ++(P.Index % 2 == 0 ? Left : Right); Springs += P.Index < static_cast<int32>(Slot::WheelFL) ? 1 : 0; }
		else { ++Under; }
	}
}

// Travaille sur un emplacement de la jeep, comme si le joueur le visait.
bool AOffroadAutoTest::WorkSlot(int32 SlotIndex)
{
	for (const FWorkPoint& P : Player->CollectWorkPoints())
	{
		if (P.Kind == FWorkPoint::EKind::JeepSlot && P.Index == SlotIndex) { return Player->WorkOn(P) == WorkResult::Ok; }
	}
	return false;
}

bool AOffroadAutoTest::PickById(const char* Id)
{
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It)
	{
		if (It->GetItem().Spec->Id == Id && FVector::Dist(It->GetActorLocation(), Player->GetActorLocation()) < 900.0) { return Player->PickUpItem(*It); }
	}
	return false;
}

void AOffroadAutoTest::Key(const FKey& Which, bool bDown, bool bUp)
{
	APlayerController* Keys = GetWorld()->GetFirstPlayerController();
	if (bDown) { Keys->InputKey(FInputKeyEventArgs::CreateSimulated(Which, IE_Pressed, 1.0f)); }
	if (bUp) { Keys->InputKey(FInputKeyEventArgs::CreateSimulated(Which, IE_Released, 0.0f)); }
}

double AOffroadAutoTest::TrackBehind(double BackCm) const
{
	double Sum = 0.0;
	FScopeLock Lock(&Terrain->GroundLock);
	for (const double Side : { -72.5, 72.5 })
	{
		double Most = 0.0;
		for (double Off = -20.0; Off <= 20.0; Off += 4.0)
		{
			const FVector P = Jeep->GetActorTransform().TransformPosition(FVector(-BackCm, Side + Off, 0)) * 0.01;
			Most = FMath::Max(Most, Terrain->Field.DepthAt(P.X, P.Y));
		}
		Sum += 0.5 * Most;
	}
	return Sum;
}

void AOffroadAutoTest::Stop()
{
	Jeep->AutoStop();
}

bool AOffroadAutoTest::DriveTo(const FVector2D& TargetM, double SpeedMs, double Tolerance)
{
	return Jeep->AutoDriveTo(TargetM, SpeedMs, Tolerance);
}

void AOffroadAutoTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StepTime += DeltaSeconds;
	WorstTilt = FMath::Max(WorstTilt, FMath::Abs(static_cast<double>(Jeep->GetActorRotation().Roll)));
	if (RunStep(DeltaSeconds))
	{
		const FVector P = Jeep->GetActorLocation() * 0.01;
		UE_LOG(LogOffroad, Display, TEXT("ESSAI : etape %d finie en %.1f s, jeep en (%.0f, %.0f)"), Step, StepTime, P.X, P.Y);
		if (Step == LastStep) { Step = 99; }
		else { ++Step; }
		StepTime = 0.0;
		Point = 0;
		Sub = 0;
	}
}

bool AOffroadAutoTest::RunStep(float DeltaSeconds)
{
	AOffroadHUD* Screen = Player->GetController() ? Cast<AOffroadHUD>(Cast<APlayerController>(Player->GetController())->GetHUD()) : nullptr;
	const FVector2D JeepM = FVector2D(Jeep->GetActorLocation()) * 0.01;

	switch (Step)
	{
	case 0:   // La jeep se pose sur ses ressorts.
		if (StepTime < 5.0) { return false; }
		{
			double Load = 0.0;
			for (int32 I = 0; I < WheelCount; ++I) { Load += Jeep->GetWheel(I).LoadN; }
			const double Weight = Jeep->Sim.ComputeMass().MassKg * 9.8;
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : charge des roues %.0f N pour un poids de %.0f N, vitesse %.3f m/s, tangage %.2f"),
				Load, Weight, Jeep->GetVelocity().Size() * 0.01, Jeep->GetActorRotation().Pitch);
			Check(FMath::Abs(Load - Weight) < Weight * 0.03, TEXT("les roues portent le poids de la jeep"));
			Check(Jeep->GetVelocity().Size() < 3.0, TEXT("la jeep ne bouge pas a l'arret"));
		}
		Shot(TEXT("01_garage"));
		return true;

	case 1:   // Atelier : regarder l'emplacement vide de l'arbre.
		if (Sub == 0) { StandAt(Jeep->GetActorTransform().TransformPosition(FVector(-60, -190, 0)), Jeep->PartLocation(Slot::RearShaft)); Sub = 1; }
		if (StepTime < 1.5) { return false; }
		if (Sub == 1) { LookAt(Jeep->PartLocation(Slot::RearShaft)); Sub = 2; return false; }
		if (StepTime < 2.0) { return false; }
		{
			// Jeep au sol, capot ferme, a gauche : rien du dessous, rien du moteur, rien du cote droit.
			int32 Left = 0, Right = 0, Under = 0, Engine = 0, Springs = 0;
			CountSeen(Left, Right, Under, Engine, Springs);
			Check(Left > 0 && Right == 0 && Under == 0 && Engine == 0 && Springs > 0, FString::Printf(TEXT("a gauche de la jeep posee, on lit les roues et la suspension de gauche, rien d'autre (%d a gauche, %d a droite, %d dessous, %d au moteur)"), Left, Right, Under, Engine));
		}
		Shot(TEXT("02_atelier"));
		return true;

	case 2:   // En traction, sur la piste, puis vers l'epave.
		if (Sub == 0)
		{
			if (StepTime < 0.6) { return false; }
			StandAt(Jeep->DoorLocation(), Jeep->GetActorLocation());
			Player->EnterJeep();
			Check(Jeep->GetRider() != nullptr, TEXT("monter dans la jeep"));
			Sub = 1;
		}
		{
			const FVector2D Route[] = { { 14, 0 }, { 30, AOffroadTerrain::TrackY(30) }, { 45, AOffroadTerrain::TrackY(45) }, { 58, AOffroadTerrain::TrackY(58) },
				{ 66, -6 }, { 74, -22 }, { 82, -38 }, { 88, -48 } };
			if (Point == 3 && Sub == 1) { Shot(TEXT("03_conduite_interieur")); Sub = 2; }
			if (Point < UE_ARRAY_COUNT(Route)) { Point += DriveTo(Route[Point], 6.0, 3.0) ? 1 : 0; }
			if (StepTime > 90.0) { Check(false, FString::Printf(TEXT("rejoindre l'epave en traction (arret en %.0f, %.0f)"), JeepM.X, JeepM.Y)); Stop(); return true; }
			if (Point < UE_ARRAY_COUNT(Route)) { return false; }
			Stop();
			if (Jeep->SpeedMs() > 0.2) { return false; }
			Check(true, TEXT("l'epave est atteignable en simple traction"));
			return true;
		}

	case 3:   // Prendre l'arbre : ni dans le sac, ni dans le coffre, mais sur le toit.
		Stop();
		if (Sub == 0)
		{
			Player->LeaveJeep();
			Check(!Player->IsAboard(), TEXT("descendre de la jeep"));
			AOffroadItemActor* Shaft = nullptr;
			for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { if (It->GetItem().Spec->Id == "arbre_arriere") { Shaft = *It; } }
			Check(Shaft && Player->PickUpItem(Shaft), TEXT("ramasser l'arbre"));
			StandAt(Jeep->GetActorTransform().TransformPosition(FVector(-270, 0, 0)), Jeep->TrunkLocation());
			Sub = 1;
			return false;
		}
		if (StepTime < 1.0 || !Screen) { return false; }
		if (Sub == 1) { Screen->ToggleInventory(Player, true); Check(Screen->IsShowingTrunk(), TEXT("le coffre s'ouvre")); Screen->PressAt(Screen->HandsCell()); Screen->RotateDragged(); Sub = 2; return false; }
		if (Sub == 2) { Screen->ReleaseAt(Screen->GridCell(5, 2)); Check(Player->Inventory.Hands.has_value() && Jeep->Sim.Trunk.Entries().empty(), TEXT("l'arbre est refuse par le coffre et revient dans les mains")); Shot(TEXT("04_inventaire")); Sub = 3; Mark = StepTime; return false; }
		if (StepTime < Mark + 0.5) { return false; }
		if (Sub == 3)
		{
			Screen->ToggleInventory(Player);
			StandAt(Jeep->GetActorTransform().TransformPosition(FVector(-40, 190, 0)), Jeep->GetActorLocation() + FVector(0, 0, 90));
			Player->UseRoof();
			Check(!Player->Inventory.Hands && Jeep->Sim.Roof.Entries().size() == 1, TEXT("l'arbre est attache sur le toit"));
			Sub = 4;
			Mark = StepTime;
			return false;
		}
		if (Sub == 4) { StandAt(Jeep->GetActorTransform().TransformPosition(FVector(430, 420, 0)), Jeep->GetActorLocation() + FVector(0, 0, 40)); Sub = 5; Mark = StepTime; return false; }
		if (Sub == 5) { Shot(TEXT("05_arbre_sur_le_toit")); Sub = 6; Mark = StepTime; return false; }
		return true;

	case 4:   // Changer une roue sur place, au cric.
		Stop();
		if (Sub == 0)
		{
			Player->LeaveJeep();
			std::optional<Item> Jack = MakeItem("cric");
			{ FScopeLock Lock(&Jeep->SimLock); Jeep->Sim.Trunk.PlaceAnywhere(Jack); }
			const FVector Wheel = Jeep->PartLocation(Slot::WheelFL);
			StandAt(Wheel - Jeep->GetActorRightVector() * 110.0 + Jeep->GetActorForwardVector() * 20.0, Wheel);
			Player->UseJack();
			Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::Jack, TEXT("poser le cric sur le terrain"));
			Sub = 1;
			return false;
		}
		if (StepTime < 3.0) { return false; }
		if (Sub == 1)
		{
			Check(!WorkSlot(static_cast<int32>(Slot::WheelRR)), TEXT("seule la roue levee est accessible"));
			Check(WorkSlot(static_cast<int32>(Slot::WheelFL)) && Player->Inventory.Hands, TEXT("demonter la roue levee"));
			Check(!Jeep->LowerToGround(), TEXT("impossible de reposer la jeep sans la roue"));
			Player->DropHands();
			StandAt(Jeep->GetActorTransform().TransformPosition(FVector(330, -330, 0)), Jeep->PartLocation(Slot::WheelFL));
			Sub = 2;
			Mark = StepTime;
			return false;
		}
		if (Sub == 2) { if (StepTime < Mark + 0.6) { return false; } Shot(TEXT("05b_cric")); Sub = 3; return false; }
		if (Sub == 3)
		{
			Check(PickById("roue_origine") && WorkSlot(static_cast<int32>(Slot::WheelFL)), TEXT("remonter la roue"));
			Player->UseJack();
			Sub = 4;
			Mark = StepTime;
			return false;
		}
		if (StepTime < Mark + 4.0) { return false; }
		Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::None && Jeep->GetVelocity().Size() < 5.0, TEXT("la jeep repose sur ses quatre roues"));
		return true;

	case 5:   // Sans l'arbre monte, la boue doit arreter la jeep.
		if (Sub == 0)
		{
			Player->EnterJeep();
			Jeep->PlaceAt(AOffroadTerrain::OnGround(100, AOffroadTerrain::TrackY(100)), 0);
			Jeep->ToggleForTest(true, true);
			Sub = 1;
		}
		if (StepTime < 2.0) { Stop(); return false; }
		DriveTo(FVector2D(JeepM.X + 8.0, AOffroadTerrain::TrackY(JeepM.X + 8.0)), 4.0, 0.5);
		if (Sub == 1 && StepTime > 14.0) { Jeep->SetChaseCamera(true); Sub = 2; }
		if (Sub == 2 && StepTime > 16.0) { Shot(TEXT("06_bloque_dans_la_boue")); Sub = 3; }
		if (StepTime < 20.0) { return false; }
		Check(JeepM.X > 110.0 && JeepM.X < 158.0, FString::Printf(TEXT("en traction, la boue arrete la jeep (x = %.0f m)"), JeepM.X));
		return true;

	case 6:   // Retour au garage (teleporte), montage de l'arbre.
		if (Sub == 0)
		{
			Stop();
			Jeep->PlaceAt(Garage->GetActorLocation(), 0);
			Jeep->SetChaseCamera(false);
			Sub = 1;
			return false;
		}
		Stop();
		if (StepTime < 2.0) { return false; }
		if (Sub == 1)
		{
			Player->LeaveJeep();
			StandAt(Jeep->GetActorTransform().TransformPosition(FVector(-60, -190, 0)), Jeep->PartLocation(Slot::RearShaft));
			Player->UseRoof(Jeep->RoofLoads().IsEmpty() ? 0 : Jeep->RoofLoads().Last().Uid);
			Check(Player->Inventory.Hands && Player->Inventory.Hands->Spec->Id == "arbre_arriere", TEXT("reprendre l'arbre sur le toit"));
			Sub = 2;
			Mark = StepTime;
			return false;
		}
		if (StepTime < Mark + 0.7) { return false; }
		if (Sub == 2)
		{
			Check(!WorkSlot(static_cast<int32>(Slot::RearShaft)) && Player->Inventory.Hands, TEXT("au sol, impossible de monter l'arbre par-dessous"));
			Player->UseLift();
			Sub = 3;
			Mark = StepTime;
			return false;
		}
		if (Sub == 3)
		{
			if (StepTime < Mark + 5.0) { return false; }
			Check(Jeep->IsOnLift(), TEXT("le pont leve la jeep"));
			StandAt(Jeep->GetActorTransform().TransformPosition(FVector(30, -40, 0)), Jeep->PartLocation(Slot::RearShaft));
			Sub = 4;
			Mark = StepTime;
			return false;
		}
		if (Sub == 4)
		{
			LookAt(Jeep->PartLocation(Slot::RearShaft));
			if (StepTime < Mark + 0.6) { return false; }
			const TArray<FWorkPoint> Points = Player->VisibleWorkPoints();
			const int32 Aimed = Player->FindAimedPoint(Points);
			Check(Aimed != INDEX_NONE && Points[Aimed].Report.Where == Slot::RearShaft && Points[Aimed].Report.Missing, TEXT("jeep levee, l'atelier signale l'arbre manquant"));
			Sub = 5; Shot(TEXT("07a_sous_la_jeep")); return false; }
		if (Sub == 5)
		{
			Player->WorkOnAimedPart();
			Check(!Player->Inventory.Hands && Jeep->Sim.Part(Slot::RearShaft).has_value(), TEXT("monter l'arbre sous la jeep levee"));
			StandAt(Garage->GetActorLocation() + FVector(760, -330, 0), Garage->GetActorLocation() + FVector(0, 0, 170));
			Sub = 6;
			Mark = StepTime;
			return false;
		}
		if (Sub == 6) { if (StepTime < Mark + 0.8) { return false; } Shot(TEXT("07b_pont")); Sub = 7; return false; }
		if (Sub == 7)
		{
			// Demonter tout ce qui retient le moteur.
			StandAt(Garage->GetActorLocation() + FVector(330, -200, 0), Jeep->GetActorLocation());
			bool bOk = true;
			for (const Slot Where : { Slot::RearShaft, Slot::FrontShaft, Slot::TransferCase, Slot::Gearbox, Slot::Radiator })
			{
				bOk = WorkSlot(static_cast<int32>(Where)) && bOk;
				Player->DropHands();
			}
			Check(bOk, TEXT("demonter arbres, boites et radiateur"));
			Player->HoistEngine();
			Check(Jeep->Sim.Motor.HasBlock(), TEXT("la chaine refuse tant que la jeep est sur le pont"));
			Player->UseLift();
			Sub = 8;
			Mark = StepTime;
			return false;
		}
		if (Sub == 8)
		{
			if (StepTime < Mark + 6.0) { return false; }
			Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::None, TEXT("la jeep est redescendue"));
			Player->HoistEngine();
			Check(!Garage->Stand.HasBlock(), TEXT("capot ferme, la chaine refuse"));
			Jeep->SetHoodOpen(true);
			Player->HoistEngine();
			Check(Garage->Stand.HasBlock() && !Jeep->Sim.Motor.HasBlock(), TEXT("la chaine sort le moteur"));
			StandAt(Garage->GetActorLocation() + FVector(620, -160, 0), Garage->GetActorLocation() + FVector(100, 130, 150));
			Sub = 9;
			Mark = StepTime;
			return false;
		}
		if (Sub == 9) { if (StepTime < Mark + 3.4) { return false; } Shot(TEXT("07c_chaine")); Sub = 10; return false; }
		if (Sub == 10)
		{
			if (StepTime < Mark + 8.0) { return false; }
			StandAt(Garage->StandLocation() + FVector(-20, -170, 0), Garage->StandLocation());
			bool bOk = true;
			for (const EngineSlot Where : { EngineSlot::Intake, EngineSlot::Exhaust, EngineSlot::Head })
			{
				for (const FWorkPoint& P : Player->CollectWorkPoints())
				{
					if (P.bOnStand && P.Kind == FWorkPoint::EKind::EnginePart && P.Index == static_cast<int32>(Where)) { bOk = Player->WorkOn(P) == WorkResult::Ok && bOk; Player->DropHands(); break; }
				}
			}
			int32 Pistons = 0;
			for (const FWorkPoint& P : Player->CollectWorkPoints()) { Pistons += P.bOnStand && P.Kind == FWorkPoint::EKind::Piston ? 1 : 0; }
			Check(bOk && Pistons == 4, TEXT("sur l'etabli, culasse retiree, les 4 pistons sont accessibles"));
			Sub = 11;
			Mark = StepTime;
			return false;
		}
		if (Sub == 11) { LookAt(Garage->StandLocation() + FVector(8, 0, 40)); if (StepTime < Mark + 0.8) { return false; } Shot(TEXT("07d_etabli")); Sub = 12; return false; }
		if (Sub == 12)
		{
			// Remonter l'ensemble, dans l'ordre inverse.
			bool bOk = true;
			const std::pair<EngineSlot, const char*> Parts[] = { { EngineSlot::Head, "culasse_4" }, { EngineSlot::Exhaust, "echappement_origine" }, { EngineSlot::Intake, "admission_origine" } };
			for (const auto& [Where, Id] : Parts)
			{
				bOk = PickById(Id) && bOk;
				for (const FWorkPoint& P : Player->CollectWorkPoints())
				{
					if (P.bOnStand && P.Kind == FWorkPoint::EKind::EnginePart && P.Index == static_cast<int32>(Where)) { bOk = Player->WorkOn(P) == WorkResult::Ok && bOk; break; }
				}
			}
			Player->HoistEngine();
			Check(bOk && Jeep->Sim.Motor.BuildMap().Runs, TEXT("remonter le moteur et le remettre dans la jeep"));
			Sub = 13;
			Mark = StepTime;
			return false;
		}
		if (Sub == 13) { if (StepTime < Mark + 8.0) { return false; } Player->UseLift(); Sub = 14; Mark = StepTime; return false; }
		if (Sub == 14)
		{
			if (StepTime < Mark + 5.0) { return false; }
			StandAt(Garage->GetActorLocation() + FVector(330, -200, 0), Jeep->GetActorLocation());
			bool bOk = true;
			const std::pair<Slot, const char*> Parts[] = { { Slot::Gearbox, "boite_origine" }, { Slot::TransferCase, "transfert_origine" },
				{ Slot::FrontShaft, "arbre_avant" }, { Slot::RearShaft, "arbre_arriere" }, { Slot::Radiator, "radiateur_origine" } };
			for (const auto& [Where, Id] : Parts) { bOk = PickById(Id) && WorkSlot(static_cast<int32>(Where)) && bOk; }
			Check(bOk, TEXT("tout remonter"));
			Player->UseLift();
			Sub = 15;
			Mark = StepTime;
			return false;
		}
		return StepTime > Mark + 7.0;

	case 7:   // Avec l'arbre : boue, sable, montee finale.
		if (Sub == 0)
		{
			Player->EnterJeep();
			Jeep->PlaceAt(AOffroadTerrain::OnGround(70, AOffroadTerrain::TrackY(70)), 0);
			Jeep->ToggleForTest(true, true);
			WorstTilt = 0.0;
			Sub = 1;
		}
		if (StepTime < 2.0) { Stop(); return false; }
		DriveTo(FVector2D(JeepM.X + 8.0, AOffroadTerrain::TrackY(JeepM.X + 8.0)), 4.5, 0.5);
		if (Sub == 1 && JeepM.X > 100.0 && Mark != 7.0) { Mark = 7.0; Check(true, FString::Printf(TEXT("en 4x4, les rochers passent (%.0f s)"), StepTime)); }
		if (Sub == 1 && JeepM.X > 161.0) { Check(true, FString::Printf(TEXT("en 4x4, la boue passe (%.0f s)"), StepTime)); Jeep->SetChaseCamera(true); Sub = 2; }
		if (Sub == 2 && JeepM.X > 185.0) { Shot(TEXT("08_sable")); Sub = 3; }
		if (Sub == 3 && JeepM.X > 201.0) { Check(true, FString::Printf(TEXT("en 4x4, le sable passe (%.0f s)"), StepTime)); Sub = 4; }
		if (Sub == 4 && JeepM.X > 241.0) { Shot(TEXT("09_montee")); Sub = 5; }
		// Dans la montee, sans blocage, une roue en l'air suffit a tout arreter.
		if (JeepM.X > 205.0 && FMath::Abs(Jeep->SpeedMs()) > 0.4) { TurnMeters = StepTime; }
		if (JeepM.X > 205.0 && !Jeep->Input.LockFront && StepTime > TurnMeters + 5.0)
		{
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : differentiels libres, arret dans la montee (x = %.0f m), on les bloque"), JeepM.X);
			FScopeLock Lock(&Jeep->SimLock);
			Jeep->Input.LockFront = Jeep->Input.LockRear = true;
		}
		if (JeepM.X > 277.0)
		{
			Check(true, FString::Printf(TEXT("le point de vue est atteint (%.0f s, devers maximal %.0f degres)"), StepTime, WorstTilt));
			return true;
		}
		if (StepTime > 150.0) { Check(false, FString::Printf(TEXT("atteindre le point de vue (arret en x = %.0f m)"), JeepM.X)); return true; }
		return false;

	case 8:   // Au point de vue : le bloc est trop lourd sans palan.
		Stop();
		if (StepTime < 3.0) { return false; }
		if (Sub == 0)
		{
			Shot(TEXT("10_point_de_vue"));
			Sub = 1;
			return false;
		}
		if (StepTime < 3.6) { return false; }
		{
			Player->LeaveJeep();
			AOffroadItemActor* Block = nullptr;
			for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { if (It->GetItem().Spec->Id == "bloc_6") { Block = *It; } }
			Player->SetActorLocation(Block->GetActorLocation() + FVector(-150, 0, 100));
			Check(!Player->PickUpItem(Block), TEXT("un bloc de 165 kg ne se porte pas a la main"));
			std::optional<Item> Hoist = MakeItem("palan_portable");
			{ FScopeLock Lock(&Jeep->SimLock); Jeep->Sim.Roof.Place(Hoist); }
			Player->SetActorLocation(Jeep->GetActorTransform().TransformPosition(FVector(-20, -230, 60)));
			Check(Player->PickUpItem(Block), TEXT("avec le palan portable, on peut le lever"));
			Check(!Player->Inventory.Hands && Jeep->Sim.Trunk.MassKg() > 160.0, TEXT("le palan le charge directement dans le coffre"));
			Mark = Jeep->GetActorRotation().Pitch;
			Jeep->OnLoadChanged();
		}
		return true;

	case 9:   // Le poids du bloc doit ecraser l'arriere.
		Stop();
		if (StepTime < 3.0) { return false; }
		{
			const double Now = Jeep->GetActorRotation().Pitch;
			Check(Now > Mark + 0.3, FString::Printf(TEXT("le bloc dans le coffre fait cabrer la jeep (%.1f -> %.1f degres)"), Mark, Now));
			const FVector JeepAt = Jeep->GetActorLocation();
			StandAt(JeepAt + Jeep->GetActorTransform().TransformVectorNoScale(FVector(-60, -560, 0)), JeepAt);
		}
		return true;

	case 10:
		if (StepTime < 1.0) { return false; }
		if (Sub == 0) { Shot(TEXT("11_bloc_dans_le_coffre")); Sub = 1; Mark = StepTime; return false; }
		if (StepTime < Mark + 1.0) { return false; }
		return true;

	case 11:   // Rayon de virage sur la terre, volant a fond.
	{
		struct FTurn { const TCHAR* Name; double Gas; double Speed; bool bRear; double MaxRadius; };
		static const FTurn Turns[] = {
			{ TEXT("traction, touche avancer enfoncee"), 1.0, 0.0, false, 9.0 },
			{ TEXT("4x4, touche avancer enfoncee"), 1.0, 0.0, true, 11.0 },
			{ TEXT("traction, 10 km/h"), 0.0, 2.8, false, 5.5 },
			{ TEXT("traction, 20 km/h"), 0.0, 5.5, false, 8.0 },
			{ TEXT("traction, 30 km/h"), 0.0, 8.3, false, 14.0 } };
		const FTurn& T = Turns[Point];
		if (Sub == 0)
		{
			if (!Jeep->GetRider()) { Player->EnterJeep(); }
			if (T.bRear) { std::optional<Item> Shaft = MakeItem("arbre_arriere"); FScopeLock Lock(&Jeep->SimLock); Jeep->Sim.Install(Slot::RearShaft, Shaft, WorkContext{ true, true, true, -1 }); }
			Jeep->PlaceAt(AOffroadTerrain::OnGround(290, 45), 90);
			Jeep->ToggleForTest(T.bRear, false);
			Jeep->bAutoDrive = true;
			Jeep->bAutoKeyboard = T.Gas > 0.0;
			Jeep->AutoThrottle = Jeep->AutoSteer = Jeep->AutoBrake = 0.0;
			TurnYaw = TurnMeters = 0.0;
			WorstTilt = 0.0;
			Mark = StepTime;
			Sub = 1;
		}
		const double Time = StepTime - Mark;
		if (Time < 1.5) { return false; }
		Jeep->AutoThrottle = T.Gas > 0.0 ? T.Gas : FMath::Clamp(0.3 + 0.6 * (T.Speed - Jeep->SpeedMs()), 0.0, 1.0);
		// Prendre un peu de vitesse tout droit, puis braquer a fond.
		Jeep->AutoSteer = Time < 3.0 ? 0.0 : 1.0;
		if (Time > 4.5)
		{
			TurnYaw += FMath::Abs(Jeep->GetPhysicsAngularVelocityZ()) * DeltaSeconds;
			TurnMeters += Jeep->GetVelocity().Size2D() * 0.01 * DeltaSeconds;
		}
		if (Time < 8.0) { return false; }
		const double Radius = TurnMeters / FMath::Max(0.01, TurnYaw);
		Check(Radius < T.MaxRadius, FString::Printf(TEXT("virage, %s : rayon %.1f m a %.0f km/h (maximum %.1f m), roulis %.1f degres"), T.Name, Radius, TurnMeters / 3.5 * 3.6, T.MaxRadius, WorstTilt));
		Sub = 0;
		return ++Point >= UE_ARRAY_COUNT(Turns);
	}

	case 12:   // Les vraies touches : capot, inventaire, portiere, boite manuelle.
	{
		if (StepTime < Mark) { return false; }
		Mark = StepTime + 0.35;
		const auto At = [this](double X, double Y) { return Jeep->GetActorTransform().TransformPosition(FVector(X, Y, 0)); };
		const FKey DownKey = AOffroadJeepPawn::ShiftDownKey();
		// Le bout de l'objet attache, vu du cote gauche.
		const auto OnRoof = [this](int32 Which) { const auto Load = Jeep->RoofLoads()[Which]; return Jeep->GetActorTransform().TransformPosition(Load.Center - FVector(0, Load.Half.Y, 0)); };
		switch (Sub++)
		{
		case 0: Mark = StepTime + 2.5; return false;
		case 1: StandAt(At(235, -70), Jeep->HoodLocation()); return false;
		case 2: Check(!Jeep->IsHoodOpen(), TEXT("le capot reste ferme quand on s'approche")); Key(EKeys::E); return false;
		case 3: Check(Jeep->IsHoodOpen() && !Jeep->GetRider(), TEXT("E ouvre le capot")); Mark = StepTime + 1.2; return false;
		case 4:
		{
			int32 Left = 0, Right = 0, Under = 0, Engine = 0, Springs = 0;
			CountSeen(Left, Right, Under, Engine, Springs);
			Check(Engine >= 5 && Under == 0, FString::Printf(TEXT("capot ouvert, le moteur se lit (%d pieces, %d dessous)"), Engine, Under));
			Shot(TEXT("12_capot"));
			Key(EKeys::E);
			return false;
		}
		case 5:
		{
			int32 Left = 0, Right = 0, Under = 0, Engine = 0, Springs = 0;
			CountSeen(Left, Right, Under, Engine, Springs);
			Check(Engine == 0, TEXT("capot ferme, plus rien du moteur"));
		}
			Check(!Jeep->IsHoodOpen(), TEXT("E referme le capot")); Key(EKeys::I); return false;
		case 6: Check(Screen && Screen->IsInventoryOpen(), TEXT("I ouvre l'inventaire")); Key(EKeys::Escape); return false;
		case 7: Check(Screen && !Screen->IsInventoryOpen(), TEXT("Echap ferme l'inventaire")); Key(EKeys::Escape); return false;
		case 8: Check(Screen && !Screen->IsInventoryOpen(), TEXT("Echap ne le rouvre pas")); StandAt(At(-270, 0), Jeep->TrunkLocation()); return false;
		case 9: Key(EKeys::I); return false;
		case 10: Check(Screen && Screen->IsInventoryOpen() && !Screen->IsShowingTrunk(), TEXT("derriere la jeep, I ouvre seulement le sac")); Key(EKeys::Tab); return false;
		case 11: Check(Screen && !Screen->IsShowingTrunk(), TEXT("et Tab n'y montre pas le coffre")); Key(EKeys::Escape); return false;
		case 12: Check(Screen && !Screen->IsInventoryOpen() && Player->AimsAtTrunk(), TEXT("le coffre est vise")); Key(EKeys::E); return false;
		case 13: Check(Screen && Screen->IsTrunkOpen() && Screen->IsShowingTrunk() && !Jeep->GetRider(), TEXT("E en regardant le coffre l'ouvre")); Key(EKeys::Tab); return false;
		case 14: Check(Screen && Screen->IsInventoryOpen() && !Screen->IsShowingTrunk(), TEXT("Tab passe du coffre au sac")); Key(EKeys::E); return false;
		case 15: Check(Screen && !Screen->IsInventoryOpen(), TEXT("E referme le coffre")); Key(EKeys::E); return false;
		case 16: Check(Screen && Screen->IsShowingTrunk(), TEXT("E le rouvre")); Key(EKeys::Escape); StandAt(At(-270, 0), At(-1200, 0)); return false;
		case 17: Check(Screen && !Screen->IsInventoryOpen(), TEXT("Echap ferme le coffre")); Key(EKeys::E); return false;
		case 18: Check(Screen && !Screen->IsInventoryOpen(), TEXT("dos au coffre, E ne l'ouvre pas")); StandAt(Jeep->DoorLocation() - Jeep->GetActorRightVector() * 20.0, At(-14, -68)); return false;
		case 19: Key(EKeys::E); return false;
		case 20: Check(Jeep->GetRider() != nullptr, TEXT("E devant la portiere fait monter")); Jeep->SetLook(0, -6); return false;
		case 21: Key(EKeys::E); return false;
		case 22: Check(Jeep->GetRider() && Jeep->Input.Gear == 2, TEXT("E en regardant la route passe la 2e, sans descendre")); Key(DownKey); return false;
		case 23: Check(Jeep->Input.Gear == 1, FString::Printf(TEXT("%s retrograde en 1re"), *DownKey.ToString())); Key(DownKey); return false;
		case 24: Check(Jeep->Input.Gear == -1, TEXT("encore une fois : marche arriere")); Key(EKeys::W, true, false); Mark = StepTime + 0.6; return false;
		case 25: Check(Jeep->SpeedMs() < -0.4, FString::Printf(TEXT("en marche arriere, avancer fait reculer (%.1f m/s)"), Jeep->SpeedMs())); Key(EKeys::W, false, true); Key(EKeys::S, true, false); Mark = StepTime + 2.0; return false;
		case 26: Check(FMath::Abs(Jeep->SpeedMs()) < 0.2 && Jeep->Input.Gear == -1, TEXT("S freine et ne change pas de rapport")); Key(EKeys::S, false, true); Key(EKeys::E); return false;
		case 27: Check(Jeep->Input.Gear == 1, TEXT("E repasse la 1re")); Jeep->SetLook(-48, -47); return false;
		case 28: Check(Jeep->LooksAtHandle(), TEXT("la poignee est visible depuis le siege")); Shot(TEXT("13_poignee")); return false;
		case 29: Key(EKeys::E); return false;
		case 30:
			Check(!Jeep->GetRider() && !Player->IsAboard() && Jeep->Input.Gear == 1, TEXT("E en regardant la poignee fait descendre"));
			{
				FScopeLock Lock(&Jeep->SimLock);
				for (const char* Id : { "planche", "buche", "palan_portable" }) { std::optional<Item> One = MakeItem(Id); Jeep->Sim.Roof.Place(One); }
			}
			Jeep->OnLoadChanged();
			Jeep->PlaceAt(AOffroadTerrain::OnGround(20.0, AOffroadTerrain::TrackY(20.0)), 0.0f);   // dehors, loin des colonnes du pont
			Mark = StepTime + 1.2;
			return false;
		case 31: StandAt(At(-10, -185), At(900, -185)); return false;
		case 32: Key(EKeys::E); return false;
		case 33: Check(!Jeep->GetRider(), TEXT("devant la portiere sans la regarder, E ne fait pas monter")); LookAt(OnRoof(1)); return false;
		case 34: Shot(TEXT("27_viser_le_toit")); Key(EKeys::E); return false;
		case 35:
			Check(Player->Inventory.Hands && Player->Inventory.Hands->Spec->Id == "buche" && Jeep->RoofLoads().Num() == 2, TEXT("E prend l'objet regarde sur le toit, pas le dernier pose"));
			LookAt(OnRoof(0));
			return false;
		case 36: Key(EKeys::E); return false;
		case 37: Check(!Player->Inventory.Hands && Jeep->RoofLoads().Num() == 3 && !Jeep->GetRider(), TEXT("les mains pleines, E en regardant le toit y attache l'objet")); LookAt(Jeep->GetActorTransform().TransformPosition(FVector(-75, -72, 120))); return false;
		case 38: Check(Player->Touching().What == AOffroadCharacter::ETouch::Roof && Player->Touching().Uid == 0, TEXT("la, on regarde le toit mais aucun objet")); Key(EKeys::E); return false;
		case 39: Check(!Player->Inventory.Hands && Jeep->RoofLoads().Num() == 3 && !Jeep->GetRider(), TEXT("mains vides, regarder le toit sans viser un objet ne prend rien")); LookAt(OnRoof(0)); return false;
		case 40: Key(EKeys::E); return false;
		case 41: Check(Player->Inventory.Hands && Player->Inventory.Hands->Spec->Id == "planche", TEXT("et le premier objet se prend aussi")); LookAt(At(-14, -68)); return false;
		case 42: Key(EKeys::E); return false;
		case 43:
		{
			Check(!Jeep->GetRider() && Player->Inventory.Hands, TEXT("on ne monte pas les mains pleines"));
			// Le frein a main qui reste serre, dans une pente.
			Player->Inventory.Hands.reset();
			const FVector2D Slope = FindSlope(FVector2D(Jeep->GetActorLocation()) * 0.01, 9.0, 13.0);
			Terrain->Prepare(Slope.X, Slope.Y);
			Player->EnterJeep();
			// Le nez vers le bas.
			const FVector2D Rise(AOffroadTerrain::HeightM(Slope.X + 2, Slope.Y) - AOffroadTerrain::HeightM(Slope.X - 2, Slope.Y), AOffroadTerrain::HeightM(Slope.X, Slope.Y + 2) - AOffroadTerrain::HeightM(Slope.X, Slope.Y - 2));
			Jeep->PlaceAt(AOffroadTerrain::OnGround(Slope.X, Slope.Y), FMath::RadiansToDegrees(FMath::Atan2(-Rise.Y, -Rise.X)));
			Mark = StepTime + 2.0;
			return false;
		}
		case 44: Key(EKeys::S, true, false); Mark = StepTime + 1.5; return false;
		case 45: Key(EKeys::SpaceBar, true, false); return false;
		case 46: Check(Jeep->Input.Parked && Jeep->Input.Handbrake, TEXT("S et Espace serrent le frein a main")); Key(EKeys::SpaceBar, false, true); Key(EKeys::S, false, true); Mark = StepTime + 0.5; return false;
		case 47: Spot = FVector2D(Jeep->GetActorLocation()); Mark = StepTime + 3.0; return false;
		case 48:
			Check(FMath::Abs(Jeep->GetActorRotation().Pitch) > 6.0, TEXT("l'essai se fait bien dans une pente"));
			Check(Jeep->Input.Parked && FVector2D::Distance(Spot, FVector2D(Jeep->GetActorLocation())) < 4.0, FString::Printf(TEXT("touches lachees dans une pente de %.0f degres, la jeep reste sur place (%.1f cm en 3 s)"), FMath::Abs(Jeep->GetActorRotation().Pitch), FVector2D::Distance(Spot, FVector2D(Jeep->GetActorLocation()))));
			Player->LeaveJeep();
			return false;
		case 49: Player->EnterJeep(); return false;
		case 50: Check(Jeep->Input.Parked, TEXT("on descend, on remonte : il est toujours serre")); Key(EKeys::S, true, false); Key(EKeys::SpaceBar, true, false); return false;
		case 51: Key(EKeys::SpaceBar, false, true); Key(EKeys::S, false, true); Mark = StepTime + 3.0; return false;
		// Serre de nouveau, puis Espace tout seul.
		case 53: Key(EKeys::S, true, false); Mark = StepTime + 2.0; return false;
		case 54: Key(EKeys::SpaceBar, true, false); return false;
		case 55: Check(Jeep->Input.Parked, TEXT("serre de nouveau")); Key(EKeys::S, false, true); Mark = StepTime + 0.3; return false;
		case 56: Check(Jeep->Input.Parked, TEXT("garder Espace enfonce ne le desserre pas")); Key(EKeys::SpaceBar, false, true); Mark = StepTime + 0.3; return false;
		case 57: Key(EKeys::SpaceBar, true, false); return false;
		case 58: Check(!Jeep->Input.Parked, TEXT("Espace seul le desserre")); Key(EKeys::SpaceBar, false, true); Mark = StepTime + 0.3; return false;
		case 59: Key(EKeys::SpaceBar, true, false); return false;
		case 60: Check(!Jeep->Input.Parked && Jeep->Input.Handbrake, TEXT("desserre, Espace freine seulement tant qu'on appuie")); Key(EKeys::SpaceBar, false, true); return false;
		default: Check(!Jeep->Input.Handbrake, TEXT("Espace relache, le frein a main l'est aussi")); return true;
		case 52: Check(!Jeep->Input.Parked && FVector2D::Distance(Spot, FVector2D(Jeep->GetActorLocation())) > 30.0, FString::Printf(TEXT("le meme geste le desserre, et elle roule dans la pente (%.0f cm)"), FVector2D::Distance(Spot, FVector2D(Jeep->GetActorLocation())))); return false;
		}
	}

	case 13:   // Le sol garde les traces, et change avec l'eau.
	{
		struct FGround { const TCHAR* Name; double X, Y, Water, Least, Most; const TCHAR* Picture; };
		static const FGround Grounds[] = {
			{ TEXT("terre seche"), 285, 38, 0.0, 0.003, 0.035, TEXT("14_traces_seches") },
			{ TEXT("terre apres une longue pluie"), 299, 38, 1.0, 0.025, 0.14, TEXT("15_traces_mouillees") },
			{ TEXT("boue"), 119, 40, 0.0, 0.07, 0.40, TEXT("16_traces_boue") } };
		if (Point < UE_ARRAY_COUNT(Grounds))
		{
			const FGround& G = Grounds[Point];
			if (Sub == 0)
			{
				if (!Jeep->GetRider()) { Player->EnterJeep(); }
				std::optional<Item> Shaft = MakeItem("arbre_arriere");
				if (!Jeep->Sim.Part(Slot::RearShaft)) { FScopeLock Lock(&Jeep->SimLock); Jeep->Sim.Install(Slot::RearShaft, Shaft, WorkContext{ true, true, true, -1 }); }
				Terrain->SoakForTest(G.Water);
				Jeep->PlaceAt(AOffroadTerrain::OnGround(G.X, G.Y), 90);
				Jeep->ToggleForTest(true, true);
				Jeep->SetChaseCamera(true);
				Jeep->SetLook(0, -14);
				Mark = StepTime;
				Sub = 1;
			}
			const double Time = StepTime - Mark;
			if (Time < 1.5) { Stop(); return false; }
			if (Sub == 1)
			{
				DriveTo(FVector2D(G.X, JeepM.Y + 8.0), 3.5, 0.5);
				if (JeepM.Y < G.Y + 13.0 && Time < 16.0) { return false; }
				Sub = 2;
			}
			Stop();
			if (Sub == 2)
			{
				if (Jeep->SpeedMs() > 0.2) { return false; }
				const double Depth = TrackBehind(450.0);
				Check(Depth > G.Least && Depth < G.Most, FString::Printf(TEXT("%s : traces de %.1f cm derriere la jeep"), G.Name, Depth * 100.0));
				if (Point == 0) { Noted = Depth; Spot = FVector2D(Jeep->GetActorTransform().TransformPosition(FVector(-450, -72.5, 0))) * 0.01; }
				Jeep->SetLook(160, -22);   // camera devant, tournee vers les traces
				Sub = 3;
				TurnMeters = StepTime;
				return false;
			}
			if (StepTime < TurnMeters + 1.5) { return false; }
			if (Sub == 3) { Shot(G.Picture); Sub = 4; TurnMeters = StepTime; return false; }
			if (Sub == 4)
			{
				// Le meme endroit, a pied, de tout pres.
				Player->LeaveJeep();
				StandAt(Jeep->GetActorTransform().TransformPosition(FVector(-430, -190, 0)), Jeep->GetActorTransform().TransformPosition(FVector(-330, -72, -80)));
				Sub = 5;
				TurnMeters = StepTime;
				return false;
			}
			if (Sub == 5) { Shot(*(FString(G.Picture) + TEXT("_pres"))); Sub = 6; TurnMeters = StepTime - 1.0; return false; }
			Sub = 0;
			++Point;
			return false;
		}
		Stop();
		if (Sub == 0) { Terrain->SoakForTest(0.0); Mark = StepTime; Sub = 1; return false; }
		if (StepTime < Mark + 28.0) { return false; }
		{
			// La premiere trace est loin et a plus de 25 s : elle doit etre simplifiee, mais toujours la.
			FScopeLock Lock(&Terrain->GroundLock);
			const auto* Tile = Terrain->Field.FindTile(FMath::FloorToInt32(Spot.X / GroundField::TileM), FMath::FloorToInt32(Spot.Y / GroundField::TileM));
			double Most = 0.0;
			for (double Off = -0.2; Off <= 0.2; Off += 0.04) { Most = FMath::Max(Most, Terrain->Field.DepthAt(Spot.X + Off, Spot.Y)); }
			Check(Tile && !Tile->Fine, TEXT("une vieille trace est simplifiee"));
			Check(Most > Noted * 0.5, FString::Printf(TEXT("mais elle reste : %.1f cm au lieu de %.1f"), Most * 100.0, Noted * 100.0));
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : sol : %d tuiles, %d detaillees, %.1f Mo ; calcul moyen %.2f ms par image, pire %.1f ms"),
				static_cast<int32>(Terrain->Field.AllTiles().size()), Terrain->GetView()->DetailedTiles(), Terrain->Field.MemoryBytes() / 1048576.0,
				Terrain->TotalTickMs / FMath::Max(1, Terrain->Ticks), Terrain->WorstTickMs);
			Check(Terrain->TotalTickMs / FMath::Max(1, Terrain->Ticks) < 4.0, TEXT("le sol reste assez leger pour jouer"));
		}
		return true;
	}

	case 14:   // La riviere : gue, crue, eau profonde.
	{
		const double FordX = AOffroadTerrain::RiverX(AOffroadTerrain::FordY());
		const auto Track = [](double X) { return FVector2D(X, AOffroadTerrain::TrackY(X)); };
		if (Sub == 0 || Sub == 2)
		{
			// D'abord par temps sec en traction, puis en crue avec le 4x4.
			if (!Jeep->GetRider()) { Player->EnterJeep(); }
			Terrain->SoakForTest(Sub == 0 ? 0.0 : 1.0);
			Terrain->SetRaining(Sub == 2);
			if (Sub == 2) { std::optional<Item> Shaft = MakeItem("arbre_arriere"); FScopeLock Lock(&Jeep->SimLock); Jeep->Sim.Install(Slot::RearShaft, Shaft, WorkContext{ true, true, true, -1 }); }
			const double X = FordX - 15.0;
			Jeep->PlaceAt(AOffroadTerrain::OnGround(X, Track(X).Y), 45);
			Jeep->ToggleForTest(Sub == 2, true);
			Jeep->SetChaseCamera(true);
			Jeep->SetLook(35, -8);
			Noted = 0.0;
			Mark = StepTime;
			++Sub;
		}
		if (Sub == 1 || Sub == 3)
		{
			if (StepTime < Mark + 1.5) { Stop(); return false; }
			Noted = FMath::Max(Noted, Jeep->GetWaterM());
			DriveTo(Track(JeepM.X + 5.0), Sub == 1 ? 2.5 : 1.6, 0.5);
			if (Point == Sub - 1 && JeepM.X > FordX - 1.0) { Shot(Sub == 1 ? TEXT("17_gue") : TEXT("18_gue_en_crue")); Point = Sub; }
			const bool bOver = JeepM.X > FordX + 11.0;
			if (!bOver && StepTime < Mark + 45.0) { return false; }
			Check(bOver && !Jeep->Sim.IsDrowned(), FString::Printf(TEXT("%s, eau jusqu'a %.0f cm (x = %.0f)"),
				Sub == 1 ? TEXT("le gue passe en traction par temps sec") : TEXT("le gue passe en 4x4 pendant la crue, doucement"), Noted * 100.0, JeepM.X));
			Point = 2;
			++Sub;
			return false;
		}
		if (Sub == 4)
		{
			const double Y = AOffroadTerrain::FordY() + 28.0;
			Terrain->SoakForTest(0.6);
			Jeep->PlaceAt(AOffroadTerrain::OnGround(AOffroadTerrain::RiverX(Y), Y), 0);
			Spot = FVector2D(AOffroadTerrain::RiverX(Y), Y);
			Mark = StepTime;
			Sub = 5;
			return false;
		}
		if (Sub == 5)
		{
			Jeep->bAutoDrive = true;
			Jeep->AutoThrottle = 1.0;
			Jeep->AutoSteer = Jeep->AutoBrake = 0.0;
			if (StepTime < Mark + 6.0) { return false; }
			const double Drift = JeepM.Y - Spot.Y;
			Check(Jeep->Sim.IsDrowned(), FString::Printf(TEXT("hors du gue, %.0f cm d'eau noient le moteur"), Jeep->GetWaterM() * 100.0));
			Check(Drift > 0.5, FString::Printf(TEXT("et le courant emporte la jeep (%.1f m en 6 s)"), Drift));
			Shot(TEXT("19_eau_profonde"));
			Mark = StepTime;
			Sub = 6;
			return false;
		}
		if (Sub == 6) { if (StepTime < Mark + 0.5) { return false; } Key(EKeys::J); Mark = StepTime; Sub = 7; return false; }
		Stop();
		if (StepTime < Mark + 25.0 && Jeep->Sim.IsDrowned()) { return false; }
		if (StepTime < Mark + 3.0) { return false; }
		Check(Terrain->WaterDepthM(JeepM.X, JeepM.Y) < 0.01 && !Jeep->Sim.IsDrowned(), TEXT("J ramene sur la berge, et le moteur redemarre une fois sec"));
		return true;
	}

	case 15:   // Le point de vue, par beau temps puis sous la pluie.
	{
		const FVector2D Bench = AOffroadHorizon::BenchM();
		const auto Watch = [&](const FVector2D& From, double Yaw, double Pitch)
		{
			const FVector Eye(From.X * 100.0, From.Y * 100.0, 0.0);
			StandAt(Eye, Eye);
			Player->GetController()->SetControlRotation(FRotator(Pitch, Yaw, 0));
		};
		struct FView { double X, Y, Yaw, Pitch; const TCHAR* Picture; };
		static const FView Views[] = {
			{ Bench.X - 3.5, Bench.Y + 1.0, AOffroadHorizon::BenchYaw, -6, TEXT("20_point_de_vue") },
			{ 305.0, -3.0, 45, -14, TEXT("21_en_face") },
			{ 296.0, 6.0, 176, -5, TEXT("22_vallee_vue_d_en_haut") },
			{ 14.0, 5.0, 20, 2, TEXT("23_depuis_le_garage") } };
		constexpr int32 Count = UE_ARRAY_COUNT(Views);
		if (Sub == 0)
		{
			// La vallee de depart se raccorde sans marche au reste du monde.
			double Gap = 0.0;
			const auto Edge = [&](double X, double Y, double DX, double DY) { Gap = FMath::Max(Gap, FMath::Abs(AOffroadTerrain::HeightM(X + DX, Y + DY) - AOffroadTerrain::HeightM(X - DX, Y - DY))); };
			for (double Y = AOffroadTerrain::MinY; Y <= AOffroadTerrain::MaxY; Y += 1.0) { Edge(AOffroadTerrain::MinX, Y, 0.05, 0.0); Edge(AOffroadTerrain::MaxX, Y, 0.05, 0.0); }
			for (double X = AOffroadTerrain::MinX; X <= AOffroadTerrain::MaxX; X += 1.0) { Edge(X, AOffroadTerrain::MinY, 0.0, 0.05); Edge(X, AOffroadTerrain::MaxY, 0.0, 0.05); }
			Check(Gap < 0.25, FString::Printf(TEXT("la vallee de depart se raccorde au reste (marche de %.0f cm)"), Gap * 100.0));

			// Depuis le banc, jusqu'ou voit-on vers le sud ?
			const double EyeZ = AOffroadTerrain::HeightM(Bench.X, Bench.Y) + 1.25;
			int32 Open = 0, Rays = 0;
			double Summit = -90.0, Furthest = 0.0;
			for (double Yaw = -20.0; Yaw <= 40.0; Yaw += 3.0)
			{
				const FVector2D Way(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
				double Highest = -90.0, Seen = 0.0;
				for (double D = 2.0; D < 20000.0; D += FMath::Max(1.0, D * 0.01))
				{
					const FVector2D P = Bench + Way * D;
					const double Angle = FMath::RadiansToDegrees(FMath::Atan2(AOffroadTerrain::HeightM(P.X, P.Y) - EyeZ, D));
					if (Angle > Highest) { Highest = Angle; Seen = D; }
				}
				Open += Seen > 2000.0;
				++Rays;
				Furthest = FMath::Max(Furthest, Seen);
				Summit = FMath::Max(Summit, Highest);
			}
			Check(Open * 2 > Rays && Furthest > 5000.0, FString::Printf(TEXT("la vue est ouverte au sud : plus de 2 km dans %d directions sur %d, jusqu'a %.1f km"), Open, Rays, Furthest * 0.001));
			Check(Summit > 4.0 && Summit < 35.0, FString::Printf(TEXT("les sommets montent a %.0f degres au-dessus de l'horizon"), Summit));
			Sub = 1;
			Mark = StepTime;
			Watch(FVector2D(Views[0].X, Views[0].Y), Views[0].Yaw, Views[0].Pitch);
			return false;
		}
		if (Sub == 1 || Sub == 3)
		{
			const double Settle = Point % Count == 0 ? 4.0 : 1.5;
			if (StepTime < Mark + Settle) { return false; }
			const FView& V = Views[Point % Count];
			Shot(Sub == 1 ? V.Picture : *(FString(V.Picture) + TEXT("_pluie")));
			Mark = StepTime;
			++Sub;
			return false;
		}
		if (Sub == 2 || Sub == 4)
		{
			if (StepTime < Mark + 0.6) { return false; }
			++Point;
			Mark = StepTime;
			if (Point == Count) { Terrain->SetRaining(true); Terrain->SoakForTest(0.7); Mark = StepTime + 16.0; }
			// Sous la pluie, deux vues suffisent.
			if (Point == Count + 2) { Sub = 5; return false; }
			const FView& V = Views[Point % Count];
			Watch(FVector2D(V.X, V.Y), V.Yaw, V.Pitch);
			Sub = Point < Count ? 1 : 3;
			return false;
		}
		if (Sub == 5)
		{
			Check(Terrain->GetRain() > 0.9, FString::Printf(TEXT("il pleut (%.2f)"), Terrain->GetRain()));
			Terrain->SetRaining(false);
			Terrain->SoakForTest(0.0);
			return true;
		}
		return false;
	}

	case 16:   // Le son, sans rien faire entendre : volumes, declenchements, cout.
	{
		AOffroadSoundscape* Sound = AOffroadSoundscape::Get(GetWorld());
		const double Time = StepTime - Mark;
		const auto Next = [&] { Sound->TakeLoudnessDb(); Mark = StepTime; ++Sub; return false; };
		const auto Steps = [&] { return Sound->PlayedCount(Hit::StepGravel) + Sound->PlayedCount(Hit::StepEarth); };
		switch (Sub)
		{
		case 0:
			if (Point == 0) { Sound->ResetLevels(); Point = 1; }
			if (Time < 3.0) { return false; }
			Point = 0;
			Check(Sound->HasRecordings(), TEXT("les enregistrements sont charges"));
			Check(Sound->GetFeed().Frames > 48000, FString::Printf(TEXT("le son est calcule (%.1f s)"), Sound->GetFeed().Frames / 48000.0));
			StandAt(FVector(1900, 0, 0), FVector(3000, 0, 0));
			return Next();
		case 1:
			if (Time < 0.6) { Sound->TakeLoudnessDb(); return false; }
			if (Time < 2.6) { return false; }
			Noted = Sound->TakeLoudnessDb();
			Check(Noted > -60.0 && Noted < -25.0, FString::Printf(TEXT("dans la nature, au calme : %.0f dB"), Noted));
			// Vent et oiseaux changent au hasard d'une seconde a l'autre : sans eux, les comparaisons suivantes sont justes.
			Sound->SetLevel(Fader::Wind, 0.0f);
			Sound->SetLevel(Fader::Birds, 0.0f);
			TurnMeters = Steps();
			return Next();
		case 2:
			Player->AddMovementInput(FVector(-1, 0, 0), 1.0f);
			if (Time < 3.0) { return false; }
			Check(Steps() - TurnMeters >= 5 && Steps() - TurnMeters <= 10, FString::Printf(TEXT("marcher 3 s fait %.0f bruits de pas"), Steps() - TurnMeters));
			Player->EnterJeep();
			return Next();
		case 3:
			if (Time < 0.4) { Check(Point > 0 || Jeep->Sim.EngineRpm() < 1.0, TEXT("en montant, le moteur est encore coupe")); Point = 1; Mark -= 0.4; return false; }
			if (Time < 3.2) { Sound->TakeLoudnessDb(); return false; }
			if (Time < 4.7) { return false; }
			Spot.X = Sound->TakeLoudnessDb();
			Check(Sound->PlayedCount(Hit::EngineStart) == 1 && Jeep->Sim.EngineRpm() > 500.0, TEXT("le demarreur tourne, puis le moteur"));
			Check(Spot.X > -36.0, FString::Printf(TEXT("au ralenti : %.0f dB"), Spot.X));
			Jeep->PlaceAt(AOffroadTerrain::OnGround(60.0, AOffroadTerrain::TrackY(60.0)), 0);
			return Next();
		case 4:
			DriveTo(FVector2D(JeepM.X + 8.0, AOffroadTerrain::TrackY(JeepM.X + 8.0)), 9.0, 1.0);
			if (Time < 1.5) { Sound->TakeLoudnessDb(); return false; }
			if (Time < 4.0) { return false; }
			Spot.Y = Sound->TakeLoudnessDb();
			Check(Spot.Y > Spot.X + 3.0, FString::Printf(TEXT("en roulant a %.0f km/h : %.0f dB"), Jeep->SpeedMs() * 3.6, Spot.Y));
			Stop();
			Jeep->bAutoDrive = false;
			Player->LeaveJeep();
			return Next();
		case 5:
			if (Time < 2.5) { Sound->TakeLoudnessDb(); return false; }
			if (Time < 4.0) { return false; }
			Check(Jeep->Sim.EngineRpm() < 1.0 && Sound->PlayedCount(Hit::EngineStop) == 1, FString::Printf(TEXT("descendre coupe le moteur (%.0f dB)"), Sound->TakeLoudnessDb()));
			StandAt(FVector((AOffroadTerrain::RiverX(20.0) - 5.5) * 100.0, 2000.0, 0), FVector(5000, 2000, 0));
			return Next();
		case 6:
		{
			if (Time < 1.0) { Sound->TakeLoudnessDb(); return false; }
			if (Time < 3.0) { return false; }
			Spot.Y = Sound->TakeLoudnessDb();
			StandAt(FVector(1900, 0, 0), FVector(3000, 0, 0));
			return Next();
		}
		case 7:
		{
			if (Time < 1.0) { Sound->TakeLoudnessDb(); return false; }
			if (Time < 3.0) { return false; }
			Noted = Sound->TakeLoudnessDb();
			Check(Spot.Y > Noted + 8.0, FString::Printf(TEXT("au bord de la riviere : %.0f dB, loin d'elle : %.0f dB"), Spot.Y, Noted));
			Terrain->SetRaining(true);
			return Next();
		}
		default:
		{
			if (Terrain->GetRain() < 0.9 && Time < 40.0) { Sound->TakeLoudnessDb(); Point = 2; TurnMeters = StepTime; return false; }
			if (StepTime < TurnMeters + 2.0) { return false; }
			const double Rain = Sound->TakeLoudnessDb();
			const FOffroadSoundFeed& Feed = Sound->GetFeed();
			Sound->ResetLevels();
			Check(Rain > Noted + 10.0, FString::Printf(TEXT("sous la pluie : %.0f dB"), Rain));
			Check(Feed.Peak < 0.96, FString::Printf(TEXT("jamais de saturation (crete %.2f)"), Feed.Peak.load()));
			const double Share = Feed.WorkS / (Feed.Frames / 48000.0) * 100.0;
			Check(Share < 15.0, FString::Printf(TEXT("le son prend %.1f %% d'un coeur"), Share));
			return true;
		}
		}
	}

	case 17:   // Changer de moteur : le bloc va du coffre a l'etabli, puis les deux moteurs s'echangent.
	{
		if (StepTime < Mark) { return false; }
		const auto Seat = [](EngineSlot Where) { return static_cast<int32>(Where); };
		constexpr int32 PartKind = static_cast<int32>(FWorkPoint::EKind::EnginePart), PistonKind = static_cast<int32>(FWorkPoint::EKind::Piston);
		FString Action, Before;
		switch (Sub++)
		{
		case 0: Mark = StepTime + 2.0; return false;
		case 1:
		{
			std::optional<Item> Block = MakeItem("bloc_6");
			{ FScopeLock Lock(&Jeep->SimLock); Jeep->Sim.Trunk.PlaceAnywhere(Block); }
			StandAt(Garage->GetActorLocation() + FVector(330, -200, 0), Jeep->GetActorLocation());
			Player->DescribeHoist(Action, Before);
			Check(Action.Contains(TEXT("coffre")) && Before.IsEmpty(), TEXT("l'ecran propose de sortir le bloc du coffre"));
			Player->HoistEngine();
			Check(Garage->Stand.Cylinders() == 6 && Jeep->Sim.Trunk.Entries().empty() && Jeep->Sim.Motor.Cylinders() == 4, TEXT("la chaine pose le bloc sur l'etabli, sans toucher au moteur de la jeep"));
			Check(Garage->IsHoistBusy() && !Garage->IsMovingJeepEngine(), TEXT("le moteur de la jeep reste visible"));
			Mark = StepTime + 7.5;
			return false;
		}
		case 2:
		{
			Player->DescribeHoist(Action, Before);
			Check(Before.Contains(TEXT("6 pistons, culasse, admission")), TEXT("l'ecran dit ce qui manque : ") + Before);
			Jeep->SetHoodOpen(true);
			Player->HoistEngine();
			Check(Jeep->Sim.Motor.Cylinders() == 4 && !Garage->IsHoistBusy(), TEXT("pas d'echange avec un moteur incomplet"));
			StandAt(Garage->StandLocation() + FVector(-20, -170, 0), Garage->StandLocation());
			bool bOk = true;
			for (int32 C = 0; C < 6; ++C) { bOk = MountOnStand("piston_98_forge", PistonKind, C) && bOk; }
			bOk = MountOnStand("culasse_6", PartKind, Seat(EngineSlot::Head)) && bOk;
			bOk = MountOnStand("admission_origine", PartKind, Seat(EngineSlot::Intake)) && bOk;
			bOk = MountOnStand("echappement_origine", PartKind, Seat(EngineSlot::Exhaust)) && bOk;
			Check(bOk && Garage->Stand.BuildMap().Runs, TEXT("le 6 cylindres est complet sur l'etabli"));
			Player->DescribeHoist(Action, Before);
			Check(Before.Contains(TEXT("radiateur et boîte de vitesses")), TEXT("l'ecran dit quoi demonter : ") + Before);
			Player->HoistEngine();
			Check(Jeep->Sim.Motor.Cylinders() == 4, TEXT("la chaine attend que le radiateur et la boite soient demontes"));
			{
				FScopeLock Lock(&Jeep->SimLock);
				for (const Slot Where : { Slot::RearShaft, Slot::FrontShaft, Slot::TransferCase, Slot::Gearbox, Slot::Radiator }) { std::optional<Item> Out; Jeep->Sim.Remove(Where, Out, WorkContext{ true, true, true, -1 }); }
			}
			Player->DescribeHoist(Action, Before);
			Check(Action.Contains(TEXT("échanger")) && Before.IsEmpty(), TEXT("l'ecran propose l'echange"));
			Player->HoistEngine();
			Check(Jeep->Sim.Motor.Cylinders() == 6 && Jeep->Sim.Motor.BuildMap().Runs && Garage->Stand.Cylinders() == 4, TEXT("H echange les deux moteurs"));
			StandAt(Garage->GetActorLocation() + FVector(620, -160, 0), Garage->GetActorLocation() + FVector(100, 130, 150));
			Mark = StepTime + 3.4;
			return false;
		}
		case 3: Shot(TEXT("20_echange_ancien")); Mark = StepTime + 6.6; return false;
		case 4: Shot(TEXT("21_echange_nouveau")); Mark = StepTime + 4.6; return false;
		default: Check(!Garage->IsHoistBusy(), TEXT("l'echange est fini")); return true;
		}
	}

	case 19:   // La jeep change de main, comme entre deux joueurs : elle doit continuer sans a-coup.
	{
		// D'abord en roulant sur la terre, puis plantee dans la boue trempee.
		const bool bMud = Point == 1;
		const double Lane = AOffroadTerrain::TrackY(bMud ? 118.0 : 52.0) - (bMud ? 0.0 : 6.0);
		const FVector2D Ahead(bMud ? 200.0 : 120.0, Lane);
		const auto Above = [this] { const FVector P = Jeep->GetActorLocation() * 0.01; return P.Z - Terrain->MeshHeightM(P.X, P.Y); };
		if (Sub == 0)
		{
			if (bMud) { Terrain->SoakForTest(0.45); }
			Jeep->PlaceAt(AOffroadTerrain::OnGround(bMud ? 118.0 : 52.0, Lane), 0.0f);
			Mark = StepTime;
			Sub = 1;
			return false;
		}
		const FVector Here = Jeep->GetActorLocation() * 0.01;
		if (Sub == 1)
		{
			Jeep->AutoDriveTo(Ahead, 4.0, 2.0);
			if (StepTime < Mark + (bMud ? 9.0 : 4.0)) { return false; }
			Handed = Jeep->Describe(StepTime);
			HandedState.clear();
			Jeep->WriteState(HandedState);
			Jeep->FollowOther();
			Mark = StepTime;
			Sub = 2;
			return false;
		}
		if (Sub == 2)
		{
			// Montree seulement : elle ne doit plus bouger d'elle-meme.
			Jeep->Show(Handed);
			if (StepTime < Mark + 0.5) { return false; }
			Check(FMath::Abs(Here.X - Handed.Place[0]) < 0.002 && FMath::Abs(Here.Z - Handed.Place[2]) < 0.002, TEXT("une jeep calculee ailleurs reste ou on la montre"));
			Check(Jeep->ReadState(HandedState), TEXT("l'etat recu est lisible"));
			Jeep->TakeOver(Handed);
			Mark = StepTime;
			TurnYaw = Above();
			Noted = TurnMeters = 0.0;
			Sub = 3;
			return false;
		}
		Noted = FMath::Max(Noted, FMath::Abs(Above() - TurnYaw));
		TurnMeters = FMath::Max(TurnMeters, Jeep->GetVelocity().Size() * 0.01);
		Jeep->AutoDriveTo(Ahead, 4.0, 2.0);
		if (StepTime < Mark + 2.0) { return false; }
		const double Went = Here.X - Handed.Place[0], Before = FVector(Handed.Speed[0], Handed.Speed[1], 0).Size();
		UE_LOG(LogOffroad, Display, TEXT("ESSAI : reprise a %.1f m/s, roue enfoncee de %.0f cm : %.1f m en 2 s, au plus %.1f m/s, hauteur a %.0f cm pres"), Before, Handed.Sink[0] * 100.0, Went, TurnMeters, Noted * 100.0);
		Check(Noted < 0.15 && TurnMeters < Before + 2.0 && Went >= Before, bMud ? TEXT("la jeep plantee reprend sans a-coup") : TEXT("la jeep lancee reprend sans a-coup"));
		Sub = 0;
		return ++Point > 1;
	}

	case 18:   // Le panneau de reglages, a la vraie souris.
	{
		if (StepTime < Mark) { return false; }
		Mark = StepTime + 0.4;
		AOffroadSoundscape* Sound = AOffroadSoundscape::Get(GetWorld());
		AOffroadHUD* View = Cast<AOffroadHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
		const FString File = AOffroadSoundscape::LevelsFile();
		switch (Sub++)
		{
		case 0: Mark = StepTime + 2.5; return false;
		case 1:
			Check(File.Contains(TEXT("essai-reglages")), TEXT("l'essai n'ecrit pas dans les reglages du joueur"));
			Sound->ResetLevels();
			Key(EKeys::O);
			Mark = StepTime + 1.0;
			return false;
		case 2:
		{
			Check(View->IsPanelOpen() && GetWorld()->GetFirstPlayerController()->ShouldShowMouseCursor(), TEXT("O ouvre le panneau et montre la souris"));
			if (!View->GetPanel()) { return true; }
			ClickOn(View->GetPanel()->SliderOf(Fader::Engine).ToSharedRef(), FVector2f(0.75f, 0.5f));
			return false;
		}
		case 3:
			Noted = Sound->GetLevels().Of(Fader::Engine);
			Check(Noted > 1.8 && Noted < 2.7 && Sound->GetLevels().Of(Fader::Birds) == 1.0f, FString::Printf(TEXT("cliquer sur le curseur du moteur le regle, et lui seul (%.0f %%)"), Noted * 100.0));
			Shot(TEXT("22_reglages"));
			Spot = FVector2D(Player->GetActorLocation());
			Key(EKeys::W, true, false);
			Mark = StepTime + 1.0;
			return false;
		case 4:
		{
			Key(EKeys::W, false, true);
			Check(FVector2D::Distance(Spot, FVector2D(Player->GetActorLocation())) > 100.0, TEXT("on marche pendant que le panneau est ouvert"));
			FString Text;
			SoundLevels Written;
			const bool bRead = FFileHelper::LoadFileToString(Text, *File) && Written.Read(TCHAR_TO_UTF8(*Text)) == FaderCount;
			Check(bRead && Noted != 1.0 && FMath::Abs(Written.Of(Fader::Engine) - Noted) < 0.006, TEXT("le reglage est enregistre tout seul dans le fichier"));
			Sound->Preview(Fader::WheelMud);
			Mark = StepTime + 1.5;
			return false;
		}
		case 5:
			Check(Sound->ActivityOf(Fader::WheelMud) > 0.1f && Sound->GetPreview() == Fader::WheelMud, TEXT("ecouter la boue seule allume son voyant"));
			Sound->Preview(Fader::WheelMud);
			Check(Sound->GetPreview() == Fader::Count, TEXT("un deuxieme clic arrete l'ecoute"));
			Check(ClickText(TEXT("Faire pleuvoir")) && Terrain->IsRaining(), TEXT("le bouton lance la pluie"));
			Check(ClickText(TEXT("Nuit")) && Terrain->GetNight() == 1.0, TEXT("le bouton fait tomber la nuit"));
			ClickOn(View->GetPanel()->GetHourSlider().ToSharedRef(), FVector2f(0.5f, 0.5f));
			Check(FMath::Abs(Terrain->GetHour() - 12.0) < 0.4, FString::Printf(TEXT("le curseur choisit l'heure (%s)"), *AOffroadTerrain::HourText(Terrain->GetHour())));
			Check(ClickText(TEXT("Temps : arrêté")) && Terrain->GetPace() == 1.0 && FMath::Abs(Terrain->GetHour() - 12.0) < 0.5, TEXT("le bouton relance le temps"));
			ClickOn(View->GetPanel()->GetSteeringSlider().ToSharedRef(), FVector2f(0.25f, 0.5f));
			Check(FMath::Abs(OffroadComfort::Steering() - 0.5f) < 0.11f, FString::Printf(TEXT("le curseur du volant le rend plus doux (%.0f %%)"), OffroadComfort::Steering() * 100.0f));
			{
				FString Comfort;
				Check(FFileHelper::LoadFileToString(Comfort, *(OffroadComfort::Folder() / TEXT("confort.txt"))) && Comfort.Contains(FString::Printf(TEXT("volant=%.2f"), OffroadComfort::Steering())), TEXT("et ce reglage est enregistre"));
			}
			OffroadComfort::SetSteering(1.0f);
			OffroadComfort::Save();
			return false;
		case 6: Check(ClickText(TEXT("Zinal")) && FVector2D::Distance(FVector2D(Jeep->GetActorLocation()) * 0.01, FVector2D(OffroadMap::Places()[1].X, OffroadMap::Places()[1].Y)) < 3.0, TEXT("le bouton envoie la jeep a Zinal")); return false;
		case 7:
			Check(FVector::Dist2D(Player->GetActorLocation(), Jeep->GetActorLocation()) < 500.0, TEXT("le joueur arrive a cote"));
			Check(ClickText(TEXT("Jeep au garage")) && FMath::Abs(Jeep->GetActorLocation().X) < 300.0, TEXT("le bouton ramene la jeep au garage"));
			return false;
		case 8: Check(ClickText(TEXT("Tout à 100 %")) && Sound->GetLevels().Of(Fader::Engine) == 1.0f, TEXT("tout revient a 100 %")); Mark = StepTime + 1.0; return false;
		case 9:
			Check(ClickText(TEXT("Voler")) && Player->IsFlying(), TEXT("le bouton fait voler"));
			Key(EKeys::SpaceBar, true, false);
			Mark = StepTime + 1.0;
			return false;
		case 10:
			Key(EKeys::SpaceBar, false, true);
			Check(Player->GetActorLocation().Z - AOffroadTerrain::HeightM(Player->GetActorLocation().X * 0.01, Player->GetActorLocation().Y * 0.01) * 100.0 > 1500.0, TEXT("Espace fait monter, panneau ouvert"));
			Shot(TEXT("28_vol"));
			Mark = StepTime + 1.0;
			return false;
		case 11: Check(ClickText(TEXT("Se poser")) && !Player->IsFlying(), TEXT("le meme bouton repose")); Player->EnterJeep(); Mark = StepTime + 0.6; return false;
		case 12: Check(View->IsPanelOpen(), TEXT("le panneau reste ouvert au volant")); Shot(TEXT("23_reglages_au_volant")); Key(EKeys::Escape); return false;
		case 13: Check(!View->IsPanelOpen() && !GetWorld()->GetFirstPlayerController()->ShouldShowMouseCursor(), TEXT("Echap le ferme et cache la souris")); Key(EKeys::O); return false;
		default:
			Check(View->IsPanelOpen(), TEXT("O le rouvre depuis la jeep"));
			Key(EKeys::O);
			IFileManager::Get().Delete(*File);
			return true;
		}
	}

	case 20:   // Ouvrir sa partie et rejoindre, depuis le panneau. Si personne ne repond, on garde sa partie.
	{
		if (StepTime < Mark) { return false; }
		Mark = StepTime + 0.5;
		using EState = UOffroadSession::EState;
		UOffroadSession* Session = UOffroadSession::Get(GetWorld());
		AOffroadHUD* View = Cast<AOffroadHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
		FSlateApplication& App = FSlateApplication::Get();
		const auto Told = [this](const TCHAR* What) { return Player->Messages.ContainsByPredicate([What](const AOffroadCharacter::FMessage& M) { return M.Text.Contains(What); }); };
		const auto Enter = [&App](const FKey& Which) { const FKeyEvent Event(Which, FModifierKeysState(), 0, false, 0, 0); App.ProcessKeyDownEvent(Event); App.ProcessKeyUpEvent(Event); };
		switch (Sub++)
		{
		case 0:
			Check(UOffroadSession::IsAddress(TEXT("192.168.1.20:7778")) && !UOffroadSession::IsAddress(TEXT("")) && !UOffroadSession::IsAddress(TEXT("a?listen")) && !UOffroadSession::IsAddress(TEXT("/Game/x")),
				TEXT("seule une adresse est acceptee"));
			Mark = StepTime + 2.0;
			return false;
		case 1: Key(EKeys::O); Mark = StepTime + 1.0; return false;
		case 2: Shot(TEXT("24_jouer_a_deux")); Check(Session->GetState() == EState::Alone && ClickText(TEXT("Ouvrir ma partie")), TEXT("le bouton pour ouvrir la partie est la")); Mark = StepTime + 1.0; return false;
		case 3:
			Check(Session->GetState() == EState::Open && Told(TEXT("ouverte")), TEXT("la partie est ouverte, sans recharger"));
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : %d adresse(s) a donner"), Session->LocalAddresses().Num());
			Shot(TEXT("25_partie_ouverte"));
			Spot = FVector2D(Player->GetActorLocation());
			Key(EKeys::W, true, false);
			Mark = StepTime + 1.0;
			return false;
		case 4:
			Key(EKeys::W, false, true);
			Check(FVector2D::Distance(Spot, FVector2D(Player->GetActorLocation())) > 100.0, TEXT("on joue toujours"));
			Check(ClickText(TEXT("Fermer ma partie")) && GetNetMode() == NM_Standalone, TEXT("la partie se referme"));
			return false;
		case 5:
			ClickOn(View->GetPanel()->GetAddressBox().ToSharedRef(), FVector2f(0.5f, 0.5f));
			return false;
		case 6:
			Check(View->GetPanel()->GetAddressBox()->HasKeyboardFocus() || View->GetPanel()->GetAddressBox()->HasFocusedDescendants(), TEXT("un clic dans le champ permet d'ecrire"));
			Enter(EKeys::O);   // ecrire un o ne ferme pas le panneau
			Type(TEXT("o?"));
			return false;
		case 7:
			Check(View->IsPanelOpen() && View->GetPanel()->GetAddressBox()->GetText().ToString() == TEXT("o?"), TEXT("ce qu'on tape va dans le champ"));
			Enter(EKeys::Enter);
			return false;
		case 8:
			Check(Session->GetState() == EState::Alone && Told(TEXT("adresse")), TEXT("une adresse impossible est refusee"));
			ClickOn(View->GetPanel()->GetAddressBox().ToSharedRef(), FVector2f(0.5f, 0.5f));
			return false;
		case 9: Type(TEXT("127.0.0.1:7999")); return false;
		case 10:
			Check(ClickText(TEXT("Rejoindre")) && Session->GetLastAddress() == TEXT("127.0.0.1:7999"), TEXT("le bouton Rejoindre lit l'adresse"));
			Spot = FVector2D(Player->GetActorLocation());
			Mark = StepTime + 1.0;
			return false;
		case 11:
			Check(Session->GetState() == EState::Joining, TEXT("la connexion est en cours"));
			Shot(TEXT("26_connexion"));
			Check(ClickText(TEXT("Annuler")), TEXT("on peut renoncer"));
			Mark = StepTime + 1.0;
			return false;
		case 12:
			Check(Session->GetState() == EState::Alone && GetNetMode() == NM_Standalone, TEXT("on reste dans sa partie"));
			Key(EKeys::W, true, false);
			Mark = StepTime + 1.0;
			return false;
		case 13:
			Key(EKeys::W, false, true);
			Check(FVector2D::Distance(Spot, FVector2D(Player->GetActorLocation())) > 100.0, TEXT("le clavier revient au jeu"));
			Session->Join(TEXT("127.0.0.1:7999"));
			TurnYaw = StepTime;
			return false;
		case 14:
			// Personne ne repond : on attend le refus.
			if (Session->GetState() == EState::Joining && StepTime < TurnYaw + UOffroadSession::JoinPatienceS + 4.0) { --Sub; Mark = 0.0; return false; }
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : abandon apres %.1f s"), StepTime - TurnYaw);
			Mark = StepTime + 1.5;
			return false;
		default:
			// Cet essai vit dans le monde : s'il avait ete recharge, on ne serait plus la.
			Check(Session->GetState() == EState::Alone && Player->IsLocallyControlled() && (Told(TEXT("Personne")) || Told(TEXT("impossible"))), TEXT("sans reponse, on garde sa partie et on est prevenu"));
			return true;
		}
	}

	case 21:   // Plante dans le sable en traction, avec et sans planches, posees plus ou moins bien.
	{
		struct FTry { const TCHAR* Name; bool bPlanks; double Ahead, Aside, Yaw; bool bOne; double LeastM; };
		static const FTry Tries[] = {
			{ TEXT("sans planche"), false, 0, 0, 0, false, 0.0 },
			{ TEXT("sous les roues"), true, 45, 0, 0, false, 1.5 },
			{ TEXT("juste devant les roues"), true, 105, 0, 0, false, 1.5 },
			{ TEXT("a moitie a cote"), true, 45, 14, 0, false, 1.5 },
			{ TEXT("de travers"), true, 14, 0, 90, false, 0.3 },
			// Pour information : une seule roue accroche, la jeep pivote et glisse a cote de la planche.
			{ TEXT("une seule planche"), true, 45, 0, 0, true, 0.0 } };
		const FTry& T = Tries[Point];
		// Pied au plancher, en premiere, comme quelqu'un qui veut sortir de la.
		const auto Floor = [this] { Jeep->AutoOff(); Key(EKeys::W, true, false); };
		// Hors de la piste, ou le sable est le plus mou.
		const double Lane = AOffroadTerrain::TrackY(180.0) + (Point < 3 ? -8.5 - 3.4 * Point : -1.7 + 3.4 * Point);
		if (Sub == 0)
		{
			if (!Jeep->GetRider()) { Player->EnterJeep(); }
			Jeep->ToggleForTest(false, false);
			Jeep->PlaceAt(AOffroadTerrain::OnGround(177.0, Lane), 0.0f);
			Sub = 1;
			Mark = StepTime;
			return false;
		}
		if (Sub == 1) { Stop(); if (StepTime > Mark + 1.5) { Sub = 2; Mark = StepTime; Floor(); } return false; }
		if (Sub == 2 || Sub == 4)
		{
			if (Sub == 4) { for (int32 I = 0; I < 2; ++I) { TurnMeters += Jeep->GetWheel(I).Ground == EGround::Wood ? 0.5 : 0.0; } TurnYaw += 1.0; }
			if (Sub == 2 && StepTime < Mark + 7.0) { Spot.Y = JeepM.X; }
			if (StepTime < Mark + (Sub == 2 ? 9.0 : 6.0)) { return false; }
			if (Sub == 2) { Noted = JeepM.X; Check(JeepM.X - Spot.Y < 0.4, FString::Printf(TEXT("plantee avant de poser quoi que ce soit (%.2f m en 2 s)"), JeepM.X - Spot.Y)); }
			else
			{
				const double Went = JeepM.X - Noted;
				UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s : %.2f m en 6 s, une roue avant sur le bois %.0f %% du temps, planté à x = %.1f"), T.Name, Went, 100.0 * TurnMeters / FMath::Max(1.0, TurnYaw), Noted);
				for (int32 I = 0; I < WheelCount; ++I)
				{
					const AOffroadJeepPawn::FWheelView W = Jeep->GetWheel(I);
					UE_LOG(LogOffroad, Display, TEXT("ESSAI :   roue %d : %.0f N, enfoncee %.0f cm, glisse %.1f m/s, sol %d"), I, W.LoadN, W.SinkM * 100.0, W.SlipMs, static_cast<int32>(W.Ground));
				}
				if (T.bOne) {}
				else if (T.bPlanks) { Check(Went > T.LeastM, FString::Printf(TEXT("la planche aide, %s"), T.Name)); }
				else { Check(Went < 1.5, TEXT("sans planche, la jeep patine dans le sable")); }
			}
			Key(EKeys::W, false, true);
			Stop();
			++Sub;
			Mark = StepTime;
			return false;
		}
		if (Sub == 3)
		{
			Stop();
			if (StepTime < Mark + 1.0) { return false; }
			Noted = JeepM.X;
			for (int32 I = 0; T.bPlanks && I < (T.bOne ? 1 : 2); ++I)
			{
				FVector Hub = Jeep->PartLocation(WheelSlot(I));
				Hub += FRotator(0, Jeep->GetActorRotation().Yaw, 0).RotateVector(FVector(T.Ahead, T.Aside, 0));
				AOffroadItemActor::Drop(GetWorld(), MakeItem("planche"), Hub, Jeep->GetActorRotation().Yaw + T.Yaw);
			}
			TurnMeters = TurnYaw = 0.0;
			Floor();
			Sub = 4;
			Mark = StepTime;
			return false;
		}
		TArray<AOffroadItemActor*> Old;
		for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { if (It->GetItem().Spec->Id == "planche" && It->GetActorLocation().X > 17000.0) { Old.Add(*It); } }
		for (AOffroadItemActor* One : Old) { One->Destroy(); }
		Sub = 0;
		return ++Point >= UE_ARRAY_COUNT(Tries);
	}

	case 22:   // Un tour de la grande carte : le sol, le lointain et les forets suivent partout.
	{
		TActorIterator<AOffroadHorizon> Horizon(GetWorld());
		TActorIterator<AOffroadForest> Forest(GetWorld());
		const TConstArrayView<OffroadMap::FPlace> Places = OffroadMap::Places();
		const bool bDraw = FApp::CanEverRender();
		// En plus des lieux, des vues larges : depuis ou, et vers quoi.
		struct FView { double East, North, ToEast, ToNorth, UpM, Pitch; const TCHAR* Name; };
		static const FView Views[] = {
			{ 2616314, 1117356, 2617000, 1091700, 2.0, -1, TEXT("cervin_depuis_le_touno") },
			{ 2621330, 1107440, 2612000, 1118000, 2.0, -8, TEXT("vissoie_depuis_le_bishorn") },
			{ 2610230, 1109900, 2610200, 1109480, 14.0, 6, TEXT("barrage_d_en_bas") },
			{ 2610100, 1109100, 2610230, 1109480, 90.0, -12, TEXT("barrage_d_en_haut") },
			{ 2613730, 1117330, 2614500, 1109400, 2.0, -6, TEXT("zinal_depuis_l_hotel") },
			{ 2614529, 1109439, 2617500, 1102000, 2.0, 6, TEXT("sommets_depuis_zinal") },
			{ 2616629, 1100970, 2619460, 1101508, 2.0, 12, TEXT("rothorn_depuis_mountet") },
			{ 2619460, 1101508, 2617000, 1091700, 6.0, -6, TEXT("cervin_depuis_le_rothorn") },
			{ 2610760, 1119850, 2610500, 1121500, 40.0, -10, TEXT("mer_au_nord") },
			// Les memes endroits que Tools/check-world.sh, a comparer aux photos.
			{ 2613560, 1115700, 2613640, 1115850, 45.0, -20, TEXT("pierrier_nava_d_en_haut") },
			{ 2613610, 1115790, 2613640, 1115850, 2.0, 4, TEXT("pierrier_nava") },
			{ 2611150, 1107290, 2611700, 1107330, 25.0, -4, TEXT("pierrier_moiry") },
			{ 2611330, 1107330, 2611700, 1107360, 2.0, 2, TEXT("dans_le_pierrier_de_moiry") },
			{ 2617500, 1105750, 2617750, 1106350, 30.0, -2, TEXT("pierrier_arpitettaz") },
			{ 2613100, 1118720, 2612850, 1119150, 130.0, -24, TEXT("foret_st_luc") },
			{ 2613190, 1118830, 2613020, 1118990, 2.0, 3, TEXT("clairiere_st_luc") } };
		const int32 Total = Places.Num() + (bDraw ? static_cast<int32>(UE_ARRAY_COUNT(Views)) : 0);
		// -OffroadViews=0,12,14 : seulement celles-la.
		static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
		while (Sub == 0 && Point < Total && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point))) { ++Point; }
		if (Sub == 0 && Point >= Total) { return true; }
		const bool bPlace = Point < Places.Num();
		if (Sub == 0)
		{
			if (bPlace)
			{
				const OffroadMap::FPlace& P = Places[Point];
				AOffroadLink::Get(GetWorld())->PlaceJeep(P.X, P.Y);
				const FVector Side = Jeep->GetActorTransform().TransformPosition(FVector(-520, 230, 0));
				Terrain->Prepare(Side.X * 0.01, Side.Y * 0.01);
				StandAt(Side, Jeep->GetActorLocation() + Jeep->GetActorForwardVector() * 1500.0);
			}
			else
			{
				const FView& V = Views[Point - Places.Num()];
				double X = World::SouthOf(V.North), Y = World::WestOf(V.East);
				// Un sommet : le point le plus haut a moins de 120 m.
				if (FCString::Strstr(V.Name, TEXT("cervin")))
				{
					const double X0 = X, Y0 = Y;
					double Top = -1.0e9;
					for (double A = -120.0; A <= 120.0; A += 4.0) { for (double B = -120.0; B <= 120.0; B += 4.0) { const double H = AOffroadTerrain::HeightM(X0 + A, Y0 + B); if (H > Top) { Top = H; X = X0 + A; Y = Y0 + B; } } }
				}
				const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(World::WestOf(V.ToEast) - Y, World::SouthOf(V.ToNorth) - X));
				Terrain->Prepare(X, Y);
				Player->GetCharacterMovement()->SetMovementMode(V.UpM > 3.0 ? MOVE_Flying : MOVE_Walking);
				Player->SetActorLocation(AOffroadTerrain::OnGround(X, Y, V.UpM * 100.0), false, nullptr, ETeleportType::ResetPhysics);
				Player->GetController()->SetControlRotation(FRotator(V.Pitch, Yaw, 0));
			}
			Mark = StepTime;
			Noted = FPlatformTime::Seconds();
			Sub = 1;
			return false;
		}
		if (Sub == 1)
		{
			// Le calcul se fait en arriere-plan, en temps reel.
			const AOffroadScree* Scree = *TActorIterator<AOffroadScree>(GetWorld());
			const bool bCalm = Terrain->GetView()->IsComplete() && Horizon->WaitingCount() == 0 && (!bDraw || (Forest->IsComplete() && Scree->IsComplete()));
			const double Waited = FPlatformTime::Seconds() - Noted;
			if (StepTime < Mark + (bDraw ? 7.0 : 3.0) || (!bCalm && Waited < 25.0)) { return false; }
			if (bPlace)
			{
				const FVector J = Jeep->GetActorLocation() * 0.01, W = Player->GetActorLocation() * 0.01;
				const double JeepUp = J.Z - Terrain->MeshHeightM(J.X, J.Y), PlayerUp = W.Z - Terrain->MeshHeightM(W.X, W.Y);
				Check(JeepUp > 0.2 && JeepUp < 2.2 && PlayerUp > 0.5 && PlayerUp < 2.5, FString::Printf(TEXT("%s : la jeep et le joueur sont sur le sol (%.2f et %.2f m)"), Places[Point].Name, JeepUp, PlayerUp));
				Check(bCalm, FString::Printf(TEXT("%s : tout est affiche (%.1f s, %d carres au loin, %d arbres, %d pierres)"), Places[Point].Name, Waited, Horizon->ShownCount(), Forest->TreeCount(), Scree->StoneCount()));
			}
			if (bDraw) { Shot(*FString::Printf(TEXT("voyage_%02d_%s"), Point, bPlace ? TEXT("lieu") : Views[Point - Places.Num()].Name)); }
			Mark = StepTime;
			Sub = 2;
			return false;
		}
		if (Sub == 2)
		{
			if (StepTime < Mark + (bDraw ? 0.6 : 0.1)) { return false; }
			Sub = 0;
			if (++Point < Total) { return false; }
			if (bDraw) { return true; }
			// Puis on suit la vraie piste, de Vissoie vers Mission.
			AOffroadLink::Get(GetWorld())->PlaceJeep(OffroadMap::World().Pistes[6][2].X, OffroadMap::World().Pistes[6][2].Y);
			Terrain->WorstTickMs = 0.0;
			Player->EnterJeep();
			FullDrive();
			Mark = StepTime;
			Spot = FVector2D::ZeroVector;
			Noted = -1.0;
			Sub = 3;
			return false;
		}
		// La piste numero 6 : Vissoie - Mission.
		const double Along = Follow(6, 7.0);
		if (Noted < 0.0) { Noted = Along; }
		Spot.Y = FMath::Min(Spot.Y, Jeep->GetActorLocation().Z * 0.01 - Terrain->MeshHeightM(JeepM.X, JeepM.Y));
		if (StepTime < Mark + 40.0) { return false; }
		Stop();
		Check(Along - Noted > 150.0, FString::Printf(TEXT("la jeep suit la piste de Mission (%.0f m en 40 s)"), Along - Noted));
		Check(Spot.Y > -0.3, FString::Printf(TEXT("elle ne passe jamais sous le sol (%.2f m)"), Spot.Y));
		UE_LOG(LogOffroad, Display, TEXT("ESSAI : pire image du sol en roulant %.1f ms, %d carres de sol, %d solides"), Terrain->WorstTickMs, Terrain->CellCount(), Terrain->SolidCount());
		return true;
	}

	case 23: return RunFlight(DeltaSeconds);
	case 24: return RunSave();
	case 25: return RunStyle();
	case 26: return RunStart();
	case 27: return RunTrack(DeltaSeconds, 0);
	case 28: return RunTrack(DeltaSeconds, 1);
	case 29: return RunSpray(DeltaSeconds);
	case 30: return RunRolls(DeltaSeconds);
	case 31: return RunPools(DeltaSeconds);
	case 32: return RunTrack(DeltaSeconds, 2);
	case 33: return RunBisses(DeltaSeconds);
	case 35: return RunNight();
	case 36: return RunMist();
	case 37: return RunStreams();
	case 38: return RunBodywork(DeltaSeconds);
	case 39: return RunPaint();
	case 40: return RunParts();
	case 34: return RunPortraits();

	case 99:
		if (StepTime < 1.0) { return false; }
		UE_LOG(LogOffroad, Display, TEXT("ESSAI : fin, %d echec(s)"), Failures);
		FPlatformMisc::RequestExit(false);
		return true;

	default:
		return false;
	}
}
