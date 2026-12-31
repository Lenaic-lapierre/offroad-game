// L'essai des bisses et des vrais sentiers : leur forme, l'eau dans le canal, et la jeep qui roule a cote. Avec -Images, une photo de chaque cas.
#include "OffroadAutoTest.h"

#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadTerrain.h"

using namespace offroad;

namespace
{
	const Bisse* BisseOf(const char* Name)
	{
		for (const Bisse& One : OffroadMap::World().Bisses) { if (One.Name.find(Name) != std::string::npos) { return &One; } }
		return nullptr;
	}
	// Un point a cote du canal, Down metres vers la vallee.
	FVector2D BesideOf(const Bisse& One, int32 I, double Down)
	{
		const TrailPoint& A = One.Way[FMath::Max(0, I - 1)];
		const TrailPoint& B = One.Way[FMath::Min(I + 1, static_cast<int32>(One.Way.size()) - 1)];
		const FVector2D Along = FVector2D(B.X - A.X, B.Y - A.Y).GetSafeNormal();
		return FVector2D(One.Way[I].X, One.Way[I].Y) + FVector2D(-Along.Y, Along.X) * One.Way[I].Rock * Down;
	}
	// Le sentier d'essai : le plus long chemin de 2 m, en foret et pas trop raide, a moins de 6 km du garage.
	const Trail* WoodTrail()
	{
		static const Trail* Best = []
		{
			const World& Map = OffroadMap::World();
			const Trail* Found = nullptr;
			double Most = 0.0;
			for (const Trail& Way : Map.Paths)
			{
				if (Way.size() < 40 || Way[0].Half < 0.8f || Way[0].Half > 1.0f || std::hypot(Way[0].X, Way[0].Y) > 6000.0) { continue; }
				double Woods = 0.0, Steep = 0.0;
				bool bDry = true;
				for (const TrailPoint& P : Way) { Woods += Map.ForestAt(P.X, P.Y) > 0.4 ? 1.0 : 0.0; Steep = FMath::Max(Steep, static_cast<double>(P.Steep)); bDry &= Map.NearRiver(P.X, P.Y).Off > 9.0 && Map.NearRoad(P.X, P.Y).Off > 9.0; }
				if (!bDry || Steep > 0.22 || Woods < 0.7 * Way.size() || Woods < Most) { continue; }
				Most = Woods;
				Found = &Way;
			}
			return Found;
		}();
		return Best;
	}
	struct FLook { const TCHAR* Name; const char* Which; double Share, Down, UpM, AheadM, AheadDown, GoalUpM; bool bJeep; };   // Which vide : le sentier d'essai
	const FLook Looks[] = {
		{ TEXT("bisse_1_debout"), "cher-Roux", 0.27, 2.4, 1.7, 9.0, 1.2, 0.2, false }, { TEXT("bisse_2_accroupi"), "cher-Roux", 0.30, 2.3, 0.8, 4.0, 0.4, 0.0, false },
		{ TEXT("bisse_3_jeep"), "St-Jean", 0.45, 3.0, 1.6, 9.0, 2.45, 0.5, true }, { TEXT("bisse_4_d_en_haut"), "cher-Roux", 0.30, 3.0, 11.0, 16.0, 0.0, 0.0, false },
		{ TEXT("bisse_5_sans_chemin"), "Cuimey", 0.70, 2.5, 1.7, 8.0, 0.3, 0.0, false }, { TEXT("bisse_6_foret"), "", 0.35, 0.0, 1.7, 10.0, 0.0, 0.3, false },
		{ TEXT("bisse_7_foret_jeep"), "", 0.55, 0.0, 1.8, 8.0, 0.0, 0.6, true }, { TEXT("bisse_8_sentiers_de_haut"), "St-Luc", 0.5, 40.0, 220.0, 260.0, 0.0, 0.0, false } };
}

bool AOffroadAutoTest::RunBisses(float DeltaSeconds)
{
	if (StepTime < Mark) { return false; }
	const World& Map = OffroadMap::World();
	const Bisse* Canal = BisseOf("cher-Roux");
	const Trail* Woods = WoodTrail();
	if (!Canal || !Woods) { Check(false, TEXT("les bisses et les sentiers sont sur la carte")); return true; }
	static int32 At = 0, First = 0;
	static double Off = 0.0, Roll = 0.0, Started = 0.0;
	if (Sub < 10)
	{
		if (FApp::CanEverRender()) { Sub = 10; Point = 0; return false; }
		if (Point == 0 && Sub == 0)
		{
			double PathKm = 0.0, BisseKm = 0.0;
			int32 Named = 0;
			TSet<FString> Names;
			for (const Trail& Way : Map.Paths) { PathKm += 0.001 * Way.back().S; }
			for (const Bisse& One : Map.Bisses) { BisseKm += 0.001 * One.Way.back().S; if (!One.Name.empty()) { Names.Add(UTF8_TO_TCHAR(One.Name.c_str())); } }
			Named = Names.Num();
			Check(PathKm > 800.0 && BisseKm > 35.0 && Named == 9, FString::Printf(TEXT("%.0f km de vrais sentiers et %.0f km de bisses, dont %d ont leur nom"), PathKm, BisseKm, Named));

			// Le profil du schema : montagne, eau, bosse, sentier.
			int32 Seen = 0, Hill = 0, Bump = 0, Flat = 0, Wet = 0, Dry = 0, Falls = 0;
			for (const Bisse& One : Map.Bisses)
			{
				if (One.Name.empty()) { continue; }
				for (int32 I = 4; I + 4 < static_cast<int32>(One.Way.size()); I += 7)
				{
					if (!One.Path[I] || One.Way[I].Mud < 0.5f || One.Way[I - 1].Mud < 0.5f || One.Way[I + 1].Mud < 0.5f) { continue; }
					const auto H = [&](double Down) { const FVector2D P = BesideOf(One, I, Down); return Map.HeightM(P.X, P.Y) + Map.GrainM(P.X, P.Y) - One.Way[I].Z; };
					const FVector2D Mid = BesideOf(One, I, 0.0), Path = BesideOf(One, I, 2.45);
					++Seen;
					Hill += H(-3.5) > 0.2 ? 1 : 0;
					Bump += H(1.02) > 0.18 && H(1.02) > H(2.45) + 0.12 ? 1 : 0;
					Flat += FMath::Abs(H(2.45)) < 0.30 ? 1 : 0;
					Falls += H(6.0) < H(2.45) ? 1 : 0;
					const WaterSpot Water = Map.WaterAt(Mid.X, Mid.Y);
					Wet += Water.Bisse && Water.LevelM - One.Way[I].Z - H(0.0) > 0.15 ? 1 : 0;
					Dry += !Map.WaterAt(Path.X, Path.Y).Found ? 1 : 0;
				}
			}
			const double N = 0.01 * FMath::Max(1, Seen);
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : profil des bisses, %d coupes : montagne d'un cote %.0f %%, eau %.0f %%, bosse %.0f %%, sentier plat %.0f %% et sec %.0f %%, vallee de l'autre cote %.0f %%"), Seen, Hill / N, Wet / N, Bump / N, Flat / N, Dry / N, Falls / N);
			Check(Seen > 300 && Hill > 85 * N && Wet > 95 * N && Bump > 90 * N && Flat > 90 * N && Dry > 97 * N && Falls > 80 * N, TEXT("un bisse a la forme voulue : montagne, eau, bosse, sentier, vallee"));
			bool bDown = true;
			for (const Bisse& One : Map.Bisses) { float Last = 1.0e9f; for (const TrailPoint& P : One.Way) { if (P.Mud > 0.5f) { bDown &= P.Z <= Last + 0.02f; Last = P.Z; } } }
			Check(bDown, TEXT("l'eau des bisses ne remonte jamais"));
		}
		// Deux trajets : le long du bisse, puis sur un sentier de foret.
		if (Point >= 2) { return true; }
		const bool bBisse = Point == 0;
		const int32 Count = bBisse ? static_cast<int32>(Canal->Way.size()) : static_cast<int32>(Woods->size());
		const auto Aim = [&](int32 I) { I = FMath::Clamp(I, 0, Count - 1); return bBisse ? BesideOf(*Canal, I, 2.45) : FVector2D((*Woods)[I].X, (*Woods)[I].Y); };
		if (Sub == 0)
		{
			First = At = bBisse ? static_cast<int32>(0.27 * Count) : 6;
			const FVector2D P = Aim(At);
			Terrain->Prepare(P.X, P.Y);
			AOffroadLink::Get(GetWorld())->PlaceJeep(P.X, P.Y);
			const FVector2D To = Aim(At + 3) - P;
			Jeep->PlaceAt(AOffroadTerrain::OnGround(P.X, P.Y), FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)));
			if (Point == 0) { Player->EnterJeep(); FullDrive(); }
			Off = Roll = 0.0;
			Mark = StepTime + 2.5;
			Started = StepTime + 2.5;
			Sub = 1;
			return false;
		}
		const FVector2D Here = FVector2D(Jeep->GetActorLocation()) * 0.01;
		const double Gap = bBisse ? 2.5 : 4.0;
		while (At + 1 < Count && FVector2D::DistSquared(Aim(At + 1), Here) < FVector2D::DistSquared(Aim(At), Here)) { ++At; }
		const int32 Last = FMath::Min(Count - 3, First + static_cast<int32>(140.0 / Gap));
		const FVector2D Way = (Aim(At + 1) - Aim(At - 1)).GetSafeNormal();
		Off = FMath::Max(Off, FMath::Abs(FVector2D::CrossProduct(Way, Here - Aim(At))));
		Roll = FMath::Max(Roll, FMath::Abs(FRotator::NormalizeAxis(Jeep->GetActorRotation().Roll)));
		Jeep->AutoDriveTo(Aim(At + static_cast<int32>(FMath::CeilToInt(5.0 / Gap))), 2.6, 0.5);
		if (At < Last && StepTime < Started + 110.0) { return false; }
		Stop();
		Check(At >= Last && Roll < 32.0, FString::Printf(TEXT("%s : la jeep passe, %.0f m en %.0f s, au plus %.1f m du milieu et %.0f deg de devers"), bBisse ? TEXT("le long du bisse") : TEXT("le sentier de foret"), (At - First) * Gap, StepTime - Started, Off, Roll));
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
		const Bisse* One = *V.Which ? BisseOf(V.Which) : nullptr;
		FVector2D Stand, Goal;
		if (One)
		{
			int32 I = static_cast<int32>(V.Share * One->Way.size());
			const bool bPath = FString(V.Name) != TEXT("bisse_5_sans_chemin");
			while (I + 12 < static_cast<int32>(One->Way.size()) && (One->Way[I].Mud < 0.5f || One->Path[I] != bPath)) { ++I; }
			Stand = BesideOf(*One, I, V.Down);
			Goal = BesideOf(*One, FMath::Min(I + static_cast<int32>(V.AheadM / 2.5), static_cast<int32>(One->Way.size()) - 1), V.AheadDown);
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s, E %.0f N %.0f"), V.Name, World::GarageEast - Stand.Y, World::GarageNorth - Stand.X);
		}
		else
		{
			const int32 I = static_cast<int32>(V.Share * Woods->size()), J = FMath::Min(I + static_cast<int32>(V.AheadM / 4.0), static_cast<int32>(Woods->size()) - 1);
			Stand = FVector2D((*Woods)[I].X, (*Woods)[I].Y);
			Goal = FVector2D((*Woods)[J].X, (*Woods)[J].Y);
		}
		Terrain->Prepare(Stand.X, Stand.Y);
		if (V.bJeep) { AOffroadLink::Get(GetWorld())->PlaceJeep(Goal.X, Goal.Y); }
		Player->SetFlying(true);
		Player->SetActorLocation(AOffroadTerrain::OnGround(Stand.X, Stand.Y, V.UpM * 100.0) - FVector(0, 0, 72), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(AOffroadTerrain::OnGround(Goal.X, Goal.Y, V.GoalUpM * 100.0));
		Mark = StepTime + 6.0;
		Noted = FPlatformTime::Seconds();
		Sub = 11;
		return false;
	}
	if (Sub == 11)
	{
		if ((!Terrain->GetView()->IsComplete() || TActorIterator<AOffroadHorizon>(GetWorld())->WaitingCount() > 0 || !TActorIterator<AOffroadForest>(GetWorld())->IsComplete() || !TActorIterator<AOffroadMeadow>(GetWorld())->IsComplete()) && FPlatformTime::Seconds() - Noted < 25.0) { return false; }
		Shot(V.Name);
		Mark = StepTime + 0.6;
		Sub = 12;
		return false;
	}
	++Point;
	Sub = 10;
	return false;
}
