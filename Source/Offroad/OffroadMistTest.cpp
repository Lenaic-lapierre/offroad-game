// L'essai de la brume : quand elle vient, ou elle se pose. Avec -Images, les grands paysages du matin au soir, et apres la pluie.
#include "OffroadAutoTest.h"

#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadTerrain.h"
#include "OffroadWeatherView.h"

using namespace offroad;

bool AOffroadAutoTest::RunMist()
{
	if (StepTime < Mark) { return false; }
	const AOffroadWeatherView* Weather = *TActorIterator<AOffroadWeatherView>(GetWorld());
	switch (Sub)
	{
	case 0: Terrain->SetClock(6.5, 0.0); Mark = StepTime + 2.0; ++Sub; return false;
	case 1:
		Check(Weather->GetMist().Valley > 0.9, TEXT("a 6 h 30, le fond des vallees est dans la brume"));
		Terrain->SetClock(13.0, 0.0);
		Mark = StepTime + 0.5;
		++Sub;
		return false;
	case 2:
		Check(Weather->GetMist().Valley < 0.01, TEXT("a 13 h, elle est partie"));
		Terrain->SoakForTest(0.7);
		Mark = StepTime + 0.5;
		++Sub;
		return false;
	case 3:
		Check(Weather->GetMist().Woods > 0.8, TEXT("apres la pluie, la foret fume"));
		Terrain->SoakForTest(0.0);
		Point = 0;
		Sub = 20;
		return !FApp::CanEverRender();
	default: break;
	}

	// --- Images. Des coordonnees suisses : d'ou l'on regarde, a quelle hauteur, et vers ou.
	struct FScene { const TCHAR* Name; double Hour, East, North, UpM, ToEast, ToNorth, ToUpM, Water; };
	static const FScene Scenes[] = {
		{ TEXT("brume_1_aube_saint_luc"), 7.6, 2613730, 1117330, 3, 2614500, 1109400, 0, 0 },
		{ TEXT("brume_2_mer_de_brouillard"), 7.5, 2613100, 1121600, 4, 2609500, 1127500, 0, 0 },
		{ TEXT("brume_3_lac_de_moiry"), 8.0, 2610420, 1109480, 6, 2611000, 1106800, 0, 0 },
		{ TEXT("brume_4_sur_la_piste"), 7.8, 2614529, 1109439, 1.7, 2614800, 1109000, 1, 0 },
		{ TEXT("brume_5_vissoie"), 7.4, 2611900, 1118300, 6, 2611000, 1113500, 0, 0 },
		{ TEXT("brume_6_midi"), 13.0, 2613730, 1117330, 3, 2614500, 1109400, 0, 0 },
		{ TEXT("brume_7_soir"), 20.0, 2613730, 1117330, 3, 2610000, 1112000, 0, 0 },
		{ TEXT("brume_8_nuit"), 23.5, 2613730, 1117330, 3, 2614500, 1109400, 0, 0 },
		{ TEXT("brume_9_apres_la_pluie"), 15.5, 2613730, 1117330, 3, 2611000, 1113000, 0, 0.6 },
		{ TEXT("brume_10_foret_mouillee"), 16.5, 2614529, 1109439, 1.7, 2614800, 1109000, 1, 0.6 } };
	static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	while (Sub == 20 && Point < static_cast<int32>(UE_ARRAY_COUNT(Scenes)) && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
	if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Scenes))) { return true; }
	const FScene& Now = Scenes[Point];
	if (Sub == 20)
	{
		if (AHUD* Screen = GetWorld()->GetFirstPlayerController()->GetHUD()) { Screen->bShowHUD = false; }
		Terrain->SetClock(Now.Hour, 0.0);
		Terrain->SoakForTest(Now.Water);
		const FVector2D Stand(World::SouthOf(Now.North), World::WestOf(Now.East)), Goal(World::SouthOf(Now.ToNorth), World::WestOf(Now.ToEast));
		Terrain->Prepare(Stand.X, Stand.Y);
		Player->SetFlying(true);
		Player->SetActorLocation(AOffroadTerrain::OnGround(Stand.X, Stand.Y, Now.UpM * 100.0) - FVector(0, 0, 72), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(AOffroadTerrain::OnGround(Goal.X, Goal.Y, Now.ToUpM * 100.0));
		Mark = StepTime + 7.0;
		Noted = FPlatformTime::Seconds();
		Sub = 21;
		return false;
	}
	if (Sub == 21)
	{
		if ((!Terrain->GetView()->IsComplete() || TActorIterator<AOffroadHorizon>(GetWorld())->WaitingCount() > 0 || !TActorIterator<AOffroadForest>(GetWorld())->IsComplete() || !TActorIterator<AOffroadMeadow>(GetWorld())->IsComplete())
			&& FPlatformTime::Seconds() - Noted < 60.0) { return false; }
		Mark = StepTime + 4.0;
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
	++Point;
	Sub = 20;
	return false;
}
