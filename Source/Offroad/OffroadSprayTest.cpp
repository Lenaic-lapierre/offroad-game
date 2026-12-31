// L'essai de la poussiere et des fumees : ce qui sort des roues et du moteur selon le sol, la pluie et les pannes. Avec -Images, une photo de chaque cas.
#include "OffroadAutoTest.h"

#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadCharacter.h"
#include "OffroadComfort.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadSpray.h"
#include "OffroadTerrain.h"
#include "RenderTimer.h"
#include "RHI.h"

using namespace offroad;
using EPuff = AOffroadSpray::EPuff;
using EBit = AOffroadSpray::EBit;

namespace
{
	enum class EEye : uint8 { Beside, Behind, Front, Chase, Seat };
	enum class ECase : uint8 { Dry, Wet, Woods, Off, Spin, Mud, Idle, Floor, Oil, Head, Hot };
	constexpr int32 Forest = -2;
	struct FCaseSeen { const TCHAR* Name; ECase Case; EEye Eye; int32 Piste; double FromM, RunM, SpeedMs; };
	const FCaseSeen Scenes[] = {
		{ TEXT("effets_01_piste"), ECase::Dry, EEye::Beside, 6, 300, 45, 10.0 },
		{ TEXT("effets_02_foret"), ECase::Woods, EEye::Chase, Forest, 40, 24, 6.0 },
		{ TEXT("effets_03_patine"), ECase::Spin, EEye::Beside, 6, 300, 0, 0.0 },
		{ TEXT("effets_04_ralenti"), ECase::Idle, EEye::Behind, 6, 300, 0, 0.0 },
		{ TEXT("effets_05_noire"), ECase::Floor, EEye::Behind, 6, 300, 0, 0.0 },
		{ TEXT("effets_06_bleue"), ECase::Oil, EEye::Behind, 6, 300, 0, 0.0 },
		{ TEXT("effets_07_blanche"), ECase::Head, EEye::Behind, 6, 300, 0, 0.0 },
		{ TEXT("effets_08_capot"), ECase::Hot, EEye::Front, 6, 300, 0, 0.0 },
		{ TEXT("effets_09_poursuite"), ECase::Dry, EEye::Chase, 6, 300, 60, 10.0 },
		{ TEXT("effets_10_volant"), ECase::Dry, EEye::Seat, 6, 300, 60, 10.0 },
		{ TEXT("effets_11_sans"), ECase::Off, EEye::Chase, 6, 300, 40, 10.0 },
		{ TEXT("effets_12_pluie"), ECase::Wet, EEye::Chase, 6, 300, 60, 10.0 },
		{ TEXT("effets_13_boue"), ECase::Mud, EEye::Chase, Forest, 60, 0, 0.0 } };

	TrailPoint PointOf(const Trail& Way, double S)
	{
		for (size_t I = 0; I + 1 < Way.size(); ++I) { if (Way[I + 1].S > S) { return Way[I]; } }
		return Way.back();
	}
}

bool AOffroadAutoTest::RunSpray(float DeltaSeconds)
{
	if (StepTime < Mark) { return false; }
	const World& Map = OffroadMap::World();
	const bool bDraw = FApp::CanEverRender();
	const AOffroadSpray* Air = *TActorIterator<AOffroadSpray>(GetWorld());
	static int32 Puffs[static_cast<int32>(EPuff::Count)], Bits[static_cast<int32>(EBit::Count)];
	// -OffroadViews=5,6 : seulement ces cas.
	static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	static bool bFirst = true;
	static TArray<double> Frames;
	static double CardMs = 0.0, GameMs = 0.0;
	while (Sub == 0 && Point < static_cast<int32>(UE_ARRAY_COUNT(Scenes)) && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
	if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Scenes))) { return true; }
	const FCaseSeen& Now = Scenes[Point];
	const int32 Which = Now.Piste == Forest ? Map.PathOf(PathKind::Forest) : Now.Piste;
	const Trail& Way = Map.Pistes[Which];
	const bool bStill = Now.SpeedMs <= 0.0;
	const double ToM = Now.FromM + Now.RunM;
	const auto NewPuffs = [&](EPuff Kind) { return Air->Thrown(Kind) - Puffs[static_cast<int32>(Kind)]; };
	const auto NewBits = [&](EBit Kind) { return Air->Thrown(Kind) - Bits[static_cast<int32>(Kind)]; };

	if (Sub == 0)
	{
		if (AHUD* Screen = GetWorld()->GetFirstPlayerController()->GetHUD()) { Screen->bShowHUD = false; }
		const TrailPoint From = PointOf(Way, Now.FromM), Near = PointOf(Way, ToM - (bStill ? 0.0 : 3.0)), Next = PointOf(Way, ToM + 4.0);
		Terrain->Prepare(From.X, From.Y);
		if (bFirst) { FullDrive(); bFirst = false; }
		Jeep->AutoStop();
		AOffroadLink::Get(GetWorld())->PlaceJeep(From.X, From.Y);
		// Patiner : l'avant seul tire.
		Jeep->ToggleForTest(Now.Case != ECase::Spin && Now.Case != ECase::Mud, false);
		const bool bWet = Now.Case == ECase::Wet || Now.Case == ECase::Mud;
		Terrain->SoakForTest(bWet ? 0.9 : 0.0);
		Terrain->SetRaining(Now.Case == ECase::Wet);
		OffroadComfort::SetSpray(Now.Case == ECase::Off ? 0.0f : 1.0f);
		{
			FScopeLock Lock(&Jeep->SimLock);
			Jeep->Sim.HeatForTest(Now.Case == ECase::Hot ? 131.0 : 85.0);
			Jeep->Sim.Motor.SetPistonCondition(1, Now.Case == ECase::Oil ? 0.14 : 0.9);
			Jeep->Sim.Motor.SetCondition(EngineSlot::Head, Now.Case == ECase::Head ? 0.12 : 0.9);
		}
		if (Now.Eye == EEye::Chase || Now.Eye == EEye::Seat)
		{
			if (!Jeep->GetRider()) { Player->SetFlying(false); Player->EnterJeep(); }
			Jeep->SetChaseCamera(Now.Eye == EEye::Chase);
		}
		else
		{
			if (Jeep->GetRider()) { Player->LeaveJeep(); }
			const FVector2D Along = FVector2D(Next.X - Near.X, Next.Y - Near.Y).GetSafeNormal(), Side(-Along.Y, Along.X);
			const FVector2D Stand = FVector2D(Near.X, Near.Y) + (Now.Eye == EEye::Beside ? Along * -1.0 + Side * -6.5 : Now.Eye == EEye::Behind ? Along * -5.2 + Side * 2.4 : Along * 4.6 + Side * 2.4);
			Player->SetFlying(true);
			Player->SetActorLocation(AOffroadTerrain::OnGround(Stand.X, Stand.Y, 100.0), false, nullptr, ETeleportType::ResetPhysics);
		}
		Noted = FPlatformTime::Seconds();
		Mark = StepTime + (Now.Case == ECase::Wet ? 16.0 : bDraw ? 5.0 : 2.0);
		Sub = 1;
		return false;
	}
	// Le moteur tourne deja pendant l'attente : la jeep est immobile.
	const FVector Rear = Jeep->GetActorTransform().TransformPosition(FVector(Now.Eye == EEye::Front ? 90 : -190, 0, Now.Eye == EEye::Front ? 60 : 0));
	if (Now.Eye <= EEye::Front) { LookAt(Rear); }
	if (Sub == 1)
	{
		if (bDraw && FPlatformTime::Seconds() - Noted < 30.0)
		{
			TActorIterator<AOffroadForest> Woods(GetWorld());
			TActorIterator<AOffroadMeadow> Meadow(GetWorld());
			if (!Terrain->GetView()->IsComplete() || !Woods->IsComplete() || (Meadow && !Meadow->IsComplete())) { return false; }
		}
		for (int32 K = 0; K < static_cast<int32>(EPuff::Count); ++K) { Puffs[K] = Air->Thrown(static_cast<EPuff>(K)); }
		for (int32 K = 0; K < static_cast<int32>(EBit::Count); ++K) { Bits[K] = Air->Thrown(static_cast<EBit>(K)); }
		Noted = StepTime;
		Sub = 2;
		return false;
	}
	if (Sub == 2)
	{
		const FVector2D Here = FVector2D(Jeep->GetActorLocation()) * 0.01;
		const double Gone = StepTime - Noted;
		bool bDone = false;
		if (!bStill)
		{
			const TrailSpot Under = Map.NearPiste(Here.X, Here.Y);
			const double Done = Under.Trail == Which ? Under.S : Now.FromM;
			const TrailPoint Aim = PointOf(Way, Done + 5.0 + 0.35 * Jeep->SpeedMs());
			Jeep->AutoDriveTo(FVector2D(Aim.X, Aim.Y), Now.SpeedMs, 0.5);
			if (Gone > 30.0) { Check(false, FString::Printf(TEXT("%s : la jeep arrive au bout (%.0f m sur %.0f)"), Now.Name, Done, ToM)); }
			bDone = Done >= ToM || Gone > 30.0;
			if (Jeep->SpeedMs() > 6.0) { Frames.Add(FApp::GetDeltaTime() * 1000.0); CardMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()); GameMs += FPlatformTime::ToMilliseconds(GGameThreadTime); }
		}
		else
		{
			Jeep->bAutoDrive = true;
			Jeep->AutoSteer = 0.0;
			Jeep->AutoThrottle = Now.Case == ECase::Spin || Now.Case == ECase::Mud || Now.Case == ECase::Floor ? 1.0 : 0.0;
			Jeep->AutoBrake = Now.Case == ECase::Floor ? 1.0 : 0.0;
			bDone = Gone > (Now.Case == ECase::Spin || Now.Case == ECase::Mud ? 1.8 : 3.0);
		}
		if (!bDone) { return false; }
		if (Frames.Num() > 10)
		{
			double Whole = 0.0;
			for (const double One : Frames) { Whole += One; }
			Frames.Sort();
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s : %.0f images par seconde, 1 %% les plus lentes %.0f (carte %.1f ms, jeu %.1f ms), %d bouffees a la fin"), Now.Name, 1000.0 * Frames.Num() / Whole, 1000.0 / Frames[Frames.Num() * 99 / 100], CardMs / Frames.Num(), GameMs / Frames.Num(), Air->PuffsOf(EPuff::Dust) + Air->PuffsOf(EPuff::Exhaust));
		}
		Frames.Reset();
		CardMs = GameMs = 0.0;
		Shot(Now.Name);
		const int32 Dust = NewPuffs(EPuff::Dust), Mist = NewPuffs(EPuff::Mist), Pipe = NewPuffs(EPuff::Exhaust), Steam = NewPuffs(EPuff::Steam), Stones = NewBits(EBit::Stone), Clods = NewBits(EBit::Earth), Mud = NewBits(EBit::Mud);
		const FLinearColor Smoke = Air->LastColor(EPuff::Exhaust), Tint = Air->LastColor(EPuff::Dust);
		UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s : %.0f km/h, %.1f s, poussiere %d (%d en l'air), brume %d, fumee %d, vapeur %d, gravillons %d, mottes %d, boue %d"), Now.Name, Jeep->SpeedMs() * 3.6, Gone, Dust, Air->PuffsOf(EPuff::Dust), Mist, Pipe, Steam, Stones, Clods, Mud);
		switch (Now.Case)
		{
		case ECase::Dry:
			// Il y a une vraie flaque sur ce bout de piste : quelques paquets de boue sont normaux.
			Check(Dust > 40 && Stones > 10 && Mud < Stones / 4, TEXT("piste seche : de la poussiere et des gravillons"));
			break;
		case ECase::Woods: Check(Dust > 5 && Tint.GetLuminance() < 0.6f * 0.39f && Mud < Dust / 10, TEXT("sentier de foret : une poussiere plus sombre")); break;
		case ECase::Wet: Check(Dust == 0 && Mist > 5, TEXT("sous la pluie : plus de poussiere, une brume d'eau")); break;
		case ECase::Off: Check(Dust == 0 && Pipe == 0, TEXT("reglage a zero : ni poussiere ni fumee")); break;
		case ECase::Spin: Check(Stones > 10 && Dust > 5, TEXT("roues qui patinent sur le gravier : gravillons et poussiere")); break;
		case ECase::Mud: Check(Mud > 5 && Dust == 0, TEXT("roues qui patinent en foret mouillee : de la boue")); break;
		case ECase::Idle: Check(Dust == 0 && Pipe == 0 && Steam == 0 && Stones == 0, TEXT("a l'arret, moteur chaud et en bon etat : rien")); break;
		case ECase::Floor: Check(Pipe > 5 && Smoke.GetLuminance() < 0.08f, TEXT("a fond contre le frein : fumee noire")); break;
		case ECase::Oil: Check(Pipe > 5 && Smoke.B > 1.4f * Smoke.R, TEXT("piston use : fumee bleue")); break;
		case ECase::Head: Check(Pipe > 5 && Smoke.R > 0.6f, TEXT("culasse usee : fumee blanche")); break;
		case ECase::Hot: Check(Steam > 10, TEXT("moteur brulant : vapeur au capot")); break;
		}
		Sub = 3;
		Mark = StepTime + 0.4;
		return false;
	}
	Stop();
	++Point;
	Sub = 0;
	Mark = StepTime + (bDraw ? 1.0 : 3.5);
	return false;
}
