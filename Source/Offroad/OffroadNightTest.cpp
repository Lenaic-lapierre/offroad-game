// L'essai de l'heure et des phares : le soleil et la lune, les lampes de la jeep, la lampe de poche, le volant au clavier.
// Avec -Images, la meme vallee du matin a la nuit, et la jeep phares allumes.
#include "OffroadAutoTest.h"

#include "Components/DirectionalLightComponent.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "OffroadAlp.h"
#include "OffroadCharacter.h"
#include "OffroadComfort.h"
#include "OffroadForest.h"
#include "OffroadGameState.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadJeepPawn.h"
#include "OffroadLamps.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadTerrain.h"

using namespace offroad;

namespace
{
	// Qui regarde : la vallee, le ciel, un chalet, la jeep de derriere, de devant, de cote, ou la place du conducteur.
	enum class EEye : uint8 { Valley, Sky, Chalet, Behind, Front, Aside, Driver, Torch, Dam };
	struct FMoment { const TCHAR* Name; double Hour; EEye Eye; bool bLamps; bool bBrake; double Rain; };
	const FMoment Scenes[] = {
		{ TEXT("nuit_1_matin"), 7.6, EEye::Valley, false, false, 0.0 },
		{ TEXT("nuit_2_midi"), 13.0, EEye::Valley, false, false, 0.0 },
		{ TEXT("nuit_3_coucher"), 19.4, EEye::Valley, false, false, 0.0 },
		{ TEXT("nuit_4_crepuscule"), 20.4, EEye::Valley, false, false, 0.0 },
		{ TEXT("nuit_5_pleine_nuit"), 23.5, EEye::Valley, false, false, 0.0 },
		{ TEXT("nuit_6_lune_et_etoiles"), 22.3, EEye::Sky, false, false, 0.0 },
		{ TEXT("nuit_7_chalet"), 22.0, EEye::Chalet, false, false, 0.0 },
		{ TEXT("nuit_8_phares_en_foret"), 23.5, EEye::Behind, true, false, 0.0 },
		{ TEXT("nuit_9_au_volant"), 23.5, EEye::Driver, true, false, 0.0 },
		{ TEXT("nuit_10_de_face"), 23.5, EEye::Front, true, false, 0.0 },
		{ TEXT("nuit_11_freinage"), 23.5, EEye::Behind, true, true, 0.0 },
		{ TEXT("nuit_12_sans_phares"), 23.5, EEye::Behind, false, false, 0.0 },
		{ TEXT("nuit_13_phares_sous_la_pluie"), 23.5, EEye::Behind, true, false, 1.0 },
		{ TEXT("nuit_14_lampe_de_poche"), 23.5, EEye::Torch, false, false, 0.0 },
		{ TEXT("nuit_15_phares_de_jour"), 17.7, EEye::Front, true, false, 0.0 },
		{ TEXT("nuit_16_phares_au_crepuscule"), 20.2, EEye::Aside, true, false, 0.0 },
		{ TEXT("nuit_17_moiry"), 17.7, EEye::Dam, false, false, 0.0 },
		{ TEXT("nuit_18_carrefour_de_jour"), 14.0, EEye::Behind, false, false, 0.0 } };
}

bool AOffroadAutoTest::RunNight()
{
	if (StepTime < Mark) { return false; }
	Mark = StepTime + 0.35;
	// Une touche n'agit qu'a l'image suivante : quand les images sont lentes, attendre un temps ne suffit pas.
	static uint64 Pressed = 0;
	const FOffroadSky& Sky = GetWorld()->GetGameState<AOffroadGameState>()->GetSky();
	const auto Lamps = [this] { FScopeLock Lock(&Jeep->SimLock); return Jeep->Input.Lamps; };
	const auto Toward = [](const UDirectionalLightComponent* Light) { return -Light->GetForwardVector(); };
	switch (Sub)
	{
	case 0: Mark = StepTime + 2.0; ++Sub; return false;
	case 1:
		Check(FMath::Abs(Terrain->GetHour() - AOffroadTerrain::TestHour) < 1e-6 && Terrain->GetPace() == 0.0, TEXT("pendant un essai, l'heure ne bouge pas"));
		Terrain->SetClock(9.0, 0.0);
		++Sub;
		return false;
	case 2:
		Check(Toward(Sky.Sun).Y < -0.5 && Toward(Sky.Sun).Z > 0.2 && Sky.Sun->IsVisible() && !Sky.Moon->IsVisible(), TEXT("9 h : le soleil est a l'est, la lune ne brille pas"));
		Terrain->SetClock(18.5, 0.0);
		++Sub;
		return false;
	case 3:
		Check(Toward(Sky.Sun).Y > 0.6 && Toward(Sky.Sun).Z > 0.1 && Sky.Sun->IsVisible() && Sky.Sun->LightingChannels.bChannel0, TEXT("18 h 30 : il est a l'ouest, et eclaire"));
		Terrain->SetClock(23.5, 0.0);
		++Sub;
		return false;
	case 4:
		Check(!Sky.Sun->IsVisible() && Sky.Moon->IsVisible() && Toward(Sky.Moon).Z > 0.3 && FVector::DotProduct(Terrain->TowardLight(), Toward(Sky.Moon)) > 0.999, TEXT("23 h 30 : la lune eclaire a sa place"));
		Check(!Sky.Sun->LightingChannels.bChannel0, TEXT("couche, le soleil n'eclaire plus les pentes par en dessous"));
		Terrain->SetClock(23.99, DayClock::FastPace);
		Mark = StepTime + 1.5;
		++Sub;
		return false;
	case 5:
		Check(Terrain->GetHour() < 3.0 && Terrain->GetHour() > 0.1, FString::Printf(TEXT("l'heure tourne et passe minuit (%s)"), *AOffroadTerrain::HourText(Terrain->GetHour())));
		Terrain->SetClock(23.5, 0.0);
		// A pied, sans lampe, puis avec.
		Key(EKeys::F);
		++Sub;
		return false;
	case 6:
		Check(!Player->IsTorchOn() && !Player->Messages.IsEmpty(), TEXT("sans lampe sur soi, F dit qu'il en faut une"));
		StandAt(AOffroadTerrain::OnGround(-1.4, -2.9, 95.0), AOffroadTerrain::OnGround(-2.9, -2.9));
		++Sub;
		return false;
	case 7:
		Check(PickById("lampe") || Player->Has("lampe"), TEXT("je prends la lampe"));
		++Sub;
		return false;
	case 8:
		Key(EKeys::F);
		++Sub;
		return false;
	case 9:
		Check(Player->Has("lampe") && Player->IsTorchOn(), TEXT("avec la lampe, F l'allume"));
		Player->DropHands();
		Mark = StepTime + 0.8;
		++Sub;
		return false;
	case 10:
		Check(!Player->Has("lampe") && !Player->IsTorchOn(), TEXT("posee, elle ne m'eclaire plus"));
		// Au volant.
		Player->EnterJeep();
		Mark = StepTime + 1.0;
		++Sub;
		return false;
	case 11:
		Check(!Lamps() && !Jeep->GetLamps()->IsLit(), TEXT("les phares sont eteints au depart"));
		Key(EKeys::F);
		++Sub;
		return false;
	case 12:
		Check(Lamps() && Jeep->GetLamps()->IsLit(), TEXT("au volant, F allume les phares"));
		Check(Jeep->Describe(0.0).Input.Lamps, TEXT("l'autre joueur les verra allumes"));
		// Le volant : un appui bref, au clavier.
		OffroadComfort::SetSteering(1.0f);
		Key(EKeys::D, true, false);
		Pressed = GFrameCounter;
		TurnMeters = 0.0;
		Noted = StepTime;
		Mark = StepTime;
		++Sub;
		return false;
	case 13:
		Mark = StepTime;
		if (StepTime < Noted + 0.10 || GFrameCounter < Pressed + 3) { return false; }
		Noted = StepTime - Noted;
		TurnMeters = Jeep->GetSteerDeg();
		Key(EKeys::D, false, true);
		Mark = StepTime + 1.2;
		++Sub;
		return false;
	case 14:
		Check(TurnMeters > 3.0 && TurnMeters < 14.0 + 85.0 * FMath::Max(0.0, Noted - 0.1), FString::Printf(TEXT("un appui de %.2f s donne un petit coup de volant (%.1f degres)"), Noted, TurnMeters));
		Check(FMath::Abs(Jeep->GetSteerDeg()) < 0.5, TEXT("relache, le volant revient"));
		OffroadComfort::SetSteering(0.25f);
		Key(EKeys::D, true, false);
		Pressed = GFrameCounter;
		Noted = StepTime;
		Mark = StepTime;
		++Sub;
		return false;
	case 15:
		Mark = StepTime;
		if (StepTime < Noted + 0.10 || GFrameCounter < Pressed + 3) { return false; }
		Noted = StepTime - Noted;
		Check(Jeep->GetSteerDeg() > 0.2 && Jeep->GetSteerDeg() < 25.0 * Noted + 0.5, FString::Printf(TEXT("a 25 %%, il est quatre fois plus doux (%.1f degres en %.2f s)"), Jeep->GetSteerDeg(), Noted));
		Mark = StepTime + 2.6;
		++Sub;
		return false;
	case 16:
		Check(Jeep->GetSteerDeg() > 34.0, FString::Printf(TEXT("mais il va quand meme jusqu'a la butee (%.0f degres)"), Jeep->GetSteerDeg()));
		Key(EKeys::D, false, true);
		OffroadComfort::SetSteering(1.0f);
		Key(EKeys::F);
		++Sub;
		return false;
	case 17:
		Check(!Lamps() && !Jeep->GetLamps()->IsLit(), TEXT("F les eteint"));
		Player->LeaveJeep();
		Point = 0;
		Sub = 20;
		return !FApp::CanEverRender();
	default: break;
	}

	// --- Images
	static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	while (Sub == 20 && Point < static_cast<int32>(UE_ARRAY_COUNT(Scenes)) && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
	if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Scenes))) { return true; }
	const FMoment& Now = Scenes[Point];
	APlayerController* Eyes = GetWorld()->GetFirstPlayerController();
	if (Sub == 20)
	{
		if (AHUD* Screen = Eyes->GetHUD()) { Screen->bShowHUD = false; }
		if (Jeep->GetDriver()) { Player->LeaveJeep(); Mark = StepTime + 0.8; return false; }
		Terrain->SetClock(Now.Hour, 0.0);
		Terrain->SetRaining(Now.Rain > 0.5);
		Terrain->SoakForTest(Now.Rain * 0.7);
		// La jeep attend sur la piste en foret de Zinal ; la vallee se regarde depuis les hauts de Saint-Luc.
		const FVector2D Wood(World::SouthOf(1109439), World::WestOf(2614529));
		const TrailSpot Track = OffroadMap::World().NearPiste(Wood.X, Wood.Y);
		const FVector2D Along(Track.DirX, Track.DirY), Aside(-Track.DirY, Track.DirX);
		const FVector2D Car = Wood - Aside * 0.0;
		FVector2D Stand, Goal;
		double UpM = 1.8, GoalUpM = 1.0;
		if (Now.Eye == EEye::Valley || Now.Eye == EEye::Sky)
		{
			Stand = FVector2D(World::SouthOf(1117330), World::WestOf(2613730));
			Goal = Now.Eye == EEye::Valley ? FVector2D(World::SouthOf(1109400), World::WestOf(2614500)) : Stand;
			UpM = 3.0;
		}
		else if (Now.Eye == EEye::Dam)
		{
			// Depuis la crete du barrage de Moiry vers l'aval : des bouts de sentiers sans issue y trainaient.
			Stand = FVector2D(World::SouthOf(1109583), World::WestOf(2610369));
			Goal = FVector2D(World::SouthOf(1109860), World::WestOf(2610400));
			UpM = 26.0;
		}
		else if (Now.Eye == EEye::Chalet)
		{
			const AOffroadAlp::FAlp& A = AOffroadAlp::Get(GetWorld())->List()[4];
			Stand = A.At + FVector2D(21, -9).GetRotated(A.Yaw);
			Goal = A.At + FVector2D(0, 2).GetRotated(A.Yaw);
			GoalUpM = 2.0;
		}
		else
		{
			Terrain->Prepare(Car.X, Car.Y);
			Jeep->PlaceAt(AOffroadTerrain::OnGround(Car.X, Car.Y), static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X))));
			Stand = Now.Eye == EEye::Front ? Car + Along * 11.0 + Aside * 2.6 : Now.Eye == EEye::Aside ? Car + Along * 2.0 - Aside * 6.0 : Now.Eye == EEye::Torch ? Car - Along * 9.0 + Aside * 1.0 : Car - Along * 7.5 + Aside * 1.6;
			Goal = Now.Eye == EEye::Front ? Car : Now.Eye == EEye::Aside ? Car + Along * 3.0 : Car + Along * 14.0;
			UpM = Now.Eye == EEye::Behind ? 2.5 : 1.7;
			GoalUpM = 0.7;
		}
		Terrain->Prepare(Stand.X, Stand.Y);
		Player->SetFlying(true);
		Player->SetActorLocation(AOffroadTerrain::OnGround(Stand.X, Stand.Y, UpM * 100.0) - FVector(0, 0, 72), false, nullptr, ETeleportType::ResetPhysics);
		if (Now.Eye == EEye::Sky)
		{
			const Heaven Moon = MoonAt(Now.Hour);
			Eyes->SetControlRotation(FVector(Moon.Dir[0], Moon.Dir[1], Moon.Dir[2] - 0.12).Rotation());
		}
		else { LookAt(AOffroadTerrain::OnGround(Goal.X, Goal.Y, GoalUpM * 100.0)); }
		Mark = StepTime + (Now.Rain > 0.5 ? 18.0 : 7.0);
		Noted = FPlatformTime::Seconds();
		Sub = 21;
		return false;
	}
	if (Sub == 21)
	{
		if ((!Terrain->GetView()->IsComplete() || TActorIterator<AOffroadHorizon>(GetWorld())->WaitingCount() > 0 || !TActorIterator<AOffroadForest>(GetWorld())->IsComplete() || !TActorIterator<AOffroadMeadow>(GetWorld())->IsComplete()) && FPlatformTime::Seconds() - Noted < 40.0) { return false; }
		{
			FScopeLock Lock(&Jeep->SimLock);
			Jeep->Input.Lamps = Now.bLamps;
			Jeep->Input.Ignition = Now.bBrake;
			Jeep->Input.Brake = Now.bBrake ? 1.0 : 0.0;
		}
		if (Now.Eye == EEye::Driver) { Player->SetFlying(false); Player->EnterJeep(); }
		if (Now.Eye == EEye::Torch) { Player->Inventory.Hands = MakeItem("lampe"); if (!Player->IsTorchOn()) { Player->ToggleTorch(); } }
		// Le temps que l'oeil et l'eclairage s'habituent.
		Mark = StepTime + 5.0;
		Sub = 22;
		return false;
	}
	if (Sub == 22)
	{
		Shot(Now.Name);
		Mark = StepTime + 0.7;
		Sub = 23;
		return false;
	}
	if (Player->IsTorchOn()) { Player->ToggleTorch(); }
	++Point;
	Sub = 20;
	return false;
}
