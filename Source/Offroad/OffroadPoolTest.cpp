// L'essai des flaques et des passages etroits : ou l'eau reste, comment elle part, et ce que la jeep en fait. Avec -Images, une photo de chaque cas.
#include "OffroadAutoTest.h"

#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Offroad.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadSpray.h"
#include "OffroadTerrain.h"

using namespace offroad;

namespace
{
	int32 TrailIn(bool bForest) { return bForest ? OffroadMap::World().PathOf(PathKind::Forest) : 6; }

	TrailPoint PointOn(const Trail& Way, double S)
	{
		for (size_t I = 0; I + 1 < Way.size(); ++I) { if (Way[I + 1].S > S) { return Way[I]; } }
		return Way.back();
	}

	// Un bout de chemin a rouler : a sec, dans l'eau, ou un passage plus etroit que la jeep.
	struct FRun { const TCHAR* Name; bool bForest; double FromM, ToM, SpeedMs, Water, Pools; bool bNarrow; };
	const FRun Runs[] = {
		{ TEXT("piste, creux a sec"), false, 262, 345, 7.0, 0.0, 0.0, false },
		{ TEXT("piste, creux pleins"), false, 262, 345, 7.0, 0.0, 1.0, false },
		{ TEXT("foret, creux pleins et terre trempee"), true, 120, 205, 4.2, 1.0, 1.0, false },
		{ TEXT("piste, passage etroit"), false, 1165, 1240, 5.0, 0.0, 0.0, true },
		{ TEXT("piste, passage etroit mouille"), false, 2150, 2250, 5.0, 1.0, 1.0, true },
		{ TEXT("foret, passages etroits"), true, 290, 460, 4.2, 0.0, 0.45, true } };

	enum class ESee : uint8 { Pool, Low, Jeep, Ahead, Above };
	struct FLook { const TCHAR* Name; bool bForest; double FromM, ToM; ESee How; double Rain, Water, Pools; };   // la plus grande flaque entre FromM et ToM, ou la vue depuis FromM
	const FLook Looks[] = {
		{ TEXT("flaques_01_piste_pluie"), false, 270, 330, ESee::Pool, 1.0, 1.0, 1.0 },
		{ TEXT("flaques_02_piste_apres"), false, 270, 330, ESee::Pool, 0.0, 0.15, 0.65 },
		{ TEXT("flaques_03_piste_sec"), false, 270, 330, ESee::Pool, 0.0, 0.0, 0.0 },
		{ TEXT("flaques_04_accroupi"), false, 270, 330, ESee::Low, 0.0, 0.10, 0.80 },
		{ TEXT("flaques_05_foret"), true, 120, 205, ESee::Pool, 0.0, 0.40, 0.90 },
		{ TEXT("flaques_06_foret_bas"), true, 120, 205, ESee::Low, 0.0, 0.10, 0.70 },
		{ TEXT("flaques_07_jeep"), false, 560, 610, ESee::Jeep, 0.0, 0.10, 0.90 },
		{ TEXT("flaques_08_etroit_piste"), false, 1186, 1200, ESee::Ahead, 0.0, 0.0, 0.45 },
		{ TEXT("flaques_09_etroit_foret"), true, 422, 435, ESee::Ahead, 0.0, 0.0, 0.45 },
		{ TEXT("flaques_10_largeur"), false, 1150, 1205, ESee::Above, 0.0, 0.30, 0.80 },
		{ TEXT("flaques_11_debut"), false, 340, 356, ESee::Ahead, 0.0, 0.0, 0.45 } };
}

// Cherche la plus grande flaque d'un bout de chemin. Rend sa position en metres, et combien du chemin est sous l'eau.
double AOffroadAutoTest::LookForPools(bool bForest, double FromM, double ToM, FVector2D& Best)
{
	const World& Map = OffroadMap::World();
	const int32 Which = TrailIn(bForest);
	const Trail& Way = Map.Pistes[Which];
	int32 Wet = 0, All = 0;
	double Most = 0.0;
	for (size_t I = 0; I + 1 < Way.size(); ++I)
	{
		const TrailPoint& A = Way[I];
		const TrailPoint& B = Way[I + 1];
		if (A.S < FromM || A.S > ToM) { continue; }
		Terrain->Prepare(A.X, A.Y);
		const FVector2D Along = FVector2D(B.X - A.X, B.Y - A.Y).GetSafeNormal(), Side(-Along.Y, Along.X);
		for (double U = 0.0; U < B.S - A.S; U += 0.2)
		{
			for (double V = -A.Half; V <= A.Half; V += 0.2)
			{
				const FVector2D P = FVector2D(A.X, A.Y) + Along * U + Side * V;
				const double Deep = Terrain->PuddleM(P.X, P.Y);
				++All;
				Wet += Deep > 0.005;
				if (Deep <= 0.02 || Deep <= Most) { continue; }
				// Au milieu d'une vraie flaque, pas dans un trou d'epingle.
				int32 Around = 0;
				for (int32 K = 0; K < 8; ++K) { const FVector2D Q = P + FVector2D(0.6, 0).GetRotated(45.0 * K); Around += Terrain->PuddleM(Q.X, Q.Y) > 0.01; }
				if (Around >= 5) { Most = Deep; Best = P; }
			}
		}
	}
	return static_cast<double>(Wet) / FMath::Max(1, All);
}

bool AOffroadAutoTest::RunPools(float DeltaSeconds)
{
	if (StepTime < Mark) { return false; }
	const World& Map = OffroadMap::World();
	static double Roll = 0.0, Off = 0.0, Wade = 0.0, Deepest = 0.0, Dry = 0.0;
	static int32 Drops = 0;
	const AOffroadSpray* Air = *TActorIterator<AOffroadSpray>(GetWorld());
	if (Sub < 10)
	{
		if (FApp::CanEverRender()) { Sub = 10; Point = 0; return false; }
		if (Point == 0 && Sub == 0)
		{
			// Combien d'eau, et comment elle part.
			for (const bool bForest : { false, true })
			{
				const double From = bForest ? 100.0 : 250.0, To = bForest ? 260.0 : 410.0;
				FVector2D Where = FVector2D::ZeroVector;
				Terrain->SoakForTest(1.0, 1.0);
				const double Start = FPlatformTime::Seconds(), Full = LookForPools(bForest, From, To, Where), Took = FPlatformTime::Seconds() - Start;
				const double Deep = Terrain->PuddleM(Where.X, Where.Y);
				Terrain->SoakForTest(0.0, 0.5);
				FVector2D Other;
				const double Half = LookForPools(bForest, From, To, Other), Left = Terrain->PuddleM(Where.X, Where.Y), Rut = Terrain->MoistureAt(Where.X, Where.Y);
				// Le milieu du chemin, la ou rien ne retient l'eau.
				double Bare = 1.0;
				for (const TrailPoint& P : Map.Pistes[TrailIn(bForest)]) { if (P.S > From && P.S < To && P.Mud < 0.05 && Map.HoldsAt(P.X, P.Y) <= 0.0) { Bare = FMath::Min(Bare, Terrain->MoistureAt(P.X, P.Y)); } }
				Terrain->SoakForTest(0.0, 0.0);
				const double None = LookForPools(bForest, From, To, Other);
				UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s : creux pleins, %.1f %% du chemin sous l'eau (au plus %.0f cm) ; a moitie seche, %.1f %% (%.0f cm) ; a sec, %.1f %%. Humidite dans le creux %.2f, a cote %.2f. Calcul de ce sol : %.0f ms"),
					bForest ? TEXT("foret") : TEXT("piste"), 100.0 * Full, 100.0 * Deep, 100.0 * Half, 100.0 * Left, 100.0 * None, Rut, Bare, 1000.0 * Took);
				Check(Full > 0.02 && Full < 0.20 && Deep > 0.06, bForest ? TEXT("foret : des flaques apres la pluie, sans noyer le chemin") : TEXT("piste : des flaques apres la pluie, sans noyer le chemin"));
				Check(Half > 0.2 * Full && Half < Full && Left > 0.02, TEXT("quand la terre a seche, les plus grandes flaques sont encore la"));
				Check(None <= 0.0, TEXT("au bout du compte, tout est sec"));
				Check(Rut > Bare + 0.12, TEXT("ornieres et creux restent plus humides que le reste du chemin"));
			}
			// Une flaque a cheval sur deux carres de 32 m doit avoir la meme hauteur des deux cotes.
			Terrain->SoakForTest(1.0, 1.0);
			double Gap = 0.0;
			int32 Seams = 0;
			for (const TrailPoint& P : Map.Pistes[6])
			{
				if (P.S < 250.0 || P.S > 900.0) { continue; }
				const double EX = 32.0 * FMath::RoundToDouble(P.X / 32.0), EY = 32.0 * FMath::RoundToDouble(P.Y / 32.0);
				if (FMath::Min(FMath::Abs(P.X - EX), FMath::Abs(P.Y - EY)) > 3.0) { continue; }
				Terrain->Prepare(P.X, P.Y);
				for (double V = -3.0; V <= 3.0; V += 0.1)
				{
					if (FMath::Abs(P.X - EX) < 3.0) { const double A = Terrain->PuddleM(EX - 0.0005, P.Y + V), B = Terrain->PuddleM(EX + 0.0005, P.Y + V); Seams += A > 0.01 || B > 0.01; Gap = FMath::Max(Gap, FMath::Abs(A - B)); }
					if (FMath::Abs(P.Y - EY) < 3.0) { const double A = Terrain->PuddleM(P.X + V, EY - 0.0005), B = Terrain->PuddleM(P.X + V, EY + 0.0005); Seams += A > 0.01 || B > 0.01; Gap = FMath::Max(Gap, FMath::Abs(A - B)); }
				}
			}
			Check(Gap < 0.015, FString::Printf(TEXT("l'eau a la meme hauteur des deux cotes d'un carre de sol (%.1f cm au pire, %d points mouilles)"), 100.0 * Gap, Seams));
		}
		if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Runs))) { return true; }
		const FRun& Now = Runs[Point];
		const int32 Which = TrailIn(Now.bForest);
		const Trail& Way = Map.Pistes[Which];
		if (Sub == 0)
		{
			const TrailPoint From = PointOn(Way, Now.FromM);
			Terrain->SetRaining(false);
			Terrain->SoakForTest(Now.Water, Now.Pools);
			Terrain->Prepare(From.X, From.Y);
			AOffroadLink::Get(GetWorld())->PlaceJeep(From.X, From.Y);
			if (Point == 0) { Player->EnterJeep(); FullDrive(); }
			Mark = StepTime + 1.5;
			Sub = 1;
			return false;
		}
		if (Sub == 1)
		{
			Roll = Off = Wade = Deepest = 0.0;
			Drops = Air->Thrown(AOffroadSpray::EPuff::Mist);
			TurnMeters = 0.0;
			Noted = StepTime;
			Sub = 2;
		}
		const FVector2D Here = FVector2D(Jeep->GetActorLocation()) * 0.01;
		const TrailSpot Under = Map.NearPiste(Here.X, Here.Y);
		const double Done = Under.Trail == Which ? Under.S : Now.FromM;
		const TrailPoint Aim = PointOn(Way, Done + 6.5 + 0.35 * Jeep->SpeedMs());
		Jeep->AutoDriveTo(FVector2D(Aim.X, Aim.Y), Now.SpeedMs, 0.5);
		Roll = FMath::Max(Roll, FMath::Abs(static_cast<double>(FRotator::NormalizeAxis(Jeep->GetActorRotation().Roll))));
		Off = FMath::Max(Off, Under.Off);
		TurnMeters += Jeep->SpeedMs() * DeltaSeconds;
		for (int32 I = 0; I < WheelCount; ++I) { const double W = Jeep->GetWheel(I).WaterM; Wade += W > 0.01 ? 0.25 * DeltaSeconds : 0.0; Deepest = FMath::Max(Deepest, W); }
		const double Time = StepTime - Noted;
		if (Done < Now.ToM && Time < 70.0) { return false; }
		Stop();
		Drops = Air->Thrown(AOffroadSpray::EPuff::Mist) - Drops;
		double Least = 9.0;
		for (const TrailPoint& P : Way) { if (P.S > Now.FromM && P.S < Now.ToM) { Least = FMath::Min(Least, 2.0 * P.Half); } }
		UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s : %.0f m en %.0f s (%.0f km/h), chemin large de %.1f m au plus etroit, devers max %.0f deg, au plus %.1f m du milieu, roues dans l'eau %.1f s (%.0f cm), %d bouffees d'eau"),
			Now.Name, Done - Now.FromM, Time, 3.6 * TurnMeters / FMath::Max(0.1, Time), Least, Roll, Off, Wade, 100.0 * Deepest, Drops);
		Check(Done >= Now.ToM && Roll < 32.0, FString::Printf(TEXT("%s : la jeep passe, sans se coucher"), Now.Name));
		if (Now.bNarrow) { Check(Least < 1.65, FString::Printf(TEXT("%s : par endroits, plus etroit que la jeep"), Now.Name)); }
		if (Now.Pools <= 0.0) { Dry = Time; Check(Wade <= 0.0, FString::Printf(TEXT("%s : aucune eau"), Now.Name)); }
		else if (!Now.bNarrow) { Check(Wade > 0.5 && Deepest > 0.03 && Drops > 0, FString::Printf(TEXT("%s : les roues eclaboussent"), Now.Name)); }
		if (Point == 1) { Check(Time < Dry + 5.0, FString::Printf(TEXT("les flaques ralentissent a peine (%.1f s contre %.1f)"), Time, Dry)); }
		++Point;
		Sub = 0;
		Mark = StepTime + 1.0;
		return false;
	}

	// Images.
	static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	while (Sub == 10 && Point < static_cast<int32>(UE_ARRAY_COUNT(Looks)) && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
	if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Looks))) { return true; }
	const FLook& V = Looks[Point];
	if (Sub == 10)
	{
		if (AHUD* Screen = GetWorld()->GetFirstPlayerController()->GetHUD()) { Screen->bShowHUD = false; }
		const Trail& Way = Map.Pistes[TrailIn(V.bForest)];
		const TrailPoint A = PointOn(Way, V.FromM), B = PointOn(Way, V.ToM);
		FVector2D Goal(B.X, B.Y), Stand(A.X, A.Y);
		double UpM = 1.7;
		if (V.How != ESee::Ahead && V.How != ESee::Above)
		{
			Terrain->SoakForTest(1.0, 1.0);
			LookForPools(V.bForest, V.FromM, V.ToM, Goal);
			const TrailSpot At = Map.NearPiste(Goal.X, Goal.Y);
			const FVector2D Along(At.DirX, At.DirY), Side(-Along.Y, Along.X);
			UpM = V.How == ESee::Low ? 0.75 : V.How == ESee::Jeep ? 1.3 : 1.7;
			Stand = Goal - Along * (V.How == ESee::Low ? 2.4 : V.How == ESee::Jeep ? 5.5 : 5.0) + Side * (V.How == ESee::Jeep ? 2.6 : -At.Across);
			if (V.How == ESee::Jeep) { AOffroadLink::Get(GetWorld())->PlaceJeep(Goal.X, Goal.Y); }
		}
		else if (V.How == ESee::Above) { UpM = 11.0; }
		Terrain->SetRaining(V.Rain > 0.0);
		Terrain->SoakForTest(V.Water, V.Pools);
		Terrain->Prepare(Stand.X, Stand.Y);
		Player->SetFlying(true);
		Player->SetActorLocation(AOffroadTerrain::OnGround(Stand.X, Stand.Y, UpM * 100.0) - FVector(0, 0, 72), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(AOffroadTerrain::OnGround(Goal.X, Goal.Y, V.How == ESee::Ahead ? 40.0 : 0.0));
		Mark = StepTime + (V.Rain > 0.0 ? 16.0 : 6.0);
		Noted = FPlatformTime::Seconds();
		Sub = 11;
		return false;
	}
	if (Sub == 11)
	{
		if ((!Terrain->GetView()->IsComplete() || TActorIterator<AOffroadHorizon>(GetWorld())->WaitingCount() > 0 || !TActorIterator<AOffroadForest>(GetWorld())->IsComplete() || !TActorIterator<AOffroadMeadow>(GetWorld())->IsComplete()) && FPlatformTime::Seconds() - Noted < 25.0) { return false; }
		Terrain->SoakForTest(V.Water, V.Pools);
		Shot(V.Name);
		Mark = StepTime + 0.6;
		Sub = 12;
		return false;
	}
	++Point;
	Sub = 10;
	return false;
}
