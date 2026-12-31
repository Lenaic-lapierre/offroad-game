// L'essai de la vie sur les pistes : ce que la jeep et la tete du conducteur ressentent, sur une piste lisse puis sur une piste abimee.
#include "OffroadAutoTest.h"

#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Offroad.h"

#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/ScopeLock.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"

using namespace offroad;

namespace
{
	// Un passage : quelle piste, d'ou a ou, a quelle vitesse, avec ou sans le petit relief.
	struct FPass { const TCHAR* Name; int32 Piste; double FromM, ToM, SpeedMs; bool bSmooth; bool bTwo = false; };   // bTwo : l'avant seul tire, comme au debut du jeu
	constexpr int32 OnForest = -2, OnScree = -3;
	int32 TrailOf(int32 Piste) { return Piste == OnForest ? OffroadMap::World().PathOf(PathKind::Forest) : Piste == OnScree ? OffroadMap::World().PathOf(PathKind::Scree) : Piste; }
	const FPass Passes[] = {
		{ TEXT("lisse, 25 km/h"), 6, 300, 500, 7.0, true },
		{ TEXT("abimee, 25 km/h"), 6, 300, 600, 7.0, false },
		{ TEXT("abimee, 40 km/h"), 6, 900, 1250, 11.0, false },
		{ TEXT("abimee, 25 km/h, la fin"), 6, 1900, 2150, 7.0, false },
		{ TEXT("pre lisse, 20 km/h"), -1, 0, 45, 5.5, true },
		{ TEXT("pre, 20 km/h"), -1, 0, 45, 5.5, false } };
	const FPass OnPaths[] = {
		{ TEXT("foret lisse, 15 km/h"), OnForest, 40, 90, 4.2, true },
		{ TEXT("foret, 15 km/h"), OnForest, 40, 200, 4.2, false },
		{ TEXT("foret, la montee"), OnForest, 570, 660, 4.2, false },
		{ TEXT("pierrier lisse, 5 km/h"), OnScree, 40, 55, 1.4, true },
		{ TEXT("pierrier, 5 km/h"), OnScree, 40, 85, 1.4, false },
		{ TEXT("pierrier, la remontee"), OnScree, 262, 300, 1.4, false },
		{ TEXT("pierrier, la remontee, gamme courte sans blocages"), OnScree, 262, 300, 1.4, false },
		{ TEXT("foret, la montee, sans l'arriere"), OnForest, 570, 660, 4.2, false, true },
		{ TEXT("pierrier, sans l'arriere"), OnScree, 40, 75, 1.4, false, true },
		{ TEXT("pierrier, la remontee, sans l'arriere"), OnScree, 262, 290, 1.4, false, true } };

	const FPass OnSlabs[] = {
		{ TEXT("beton lisse, 25 km/h"), 10, 740, 860, 7.0, true },
		{ TEXT("beton use, 25 km/h"), 10, 740, 1000, 7.0, false },
		{ TEXT("beton use, 40 km/h"), 10, 1000, 1220, 11.0, false },
		{ TEXT("beton au village, 40 km/h"), 10, 3440, 3700, 11.0, false } };

	TrailPoint PointAt(const Trail& Way, double S)
	{
		for (size_t I = 0; I + 1 < Way.size(); ++I) { if (Way[I + 1].S > S) { return Way[I]; } }
		return Way.back();
	}
}

// Un bout de pre ou l'on peut rouler tout droit : depart et direction.
bool AOffroadAutoTest::FindMeadow(const FVector2D& Near, double LongM, FVector2D& From, FVector2D& Way)
{
	const World& Map = OffroadMap::World();
	for (double Far = 25.0; Far < 1500.0; Far += 12.0)
	{
		for (int32 I = 0; I < 16; ++I)
		{
			From = Near + FVector2D(Far, 0).GetRotated(22.5 * I);
			for (int32 K = 0; K < 8; ++K)
			{
				Way = FVector2D(1, 0).GetRotated(45.0 * K);
				const FVector2D Side(-Way.Y, Way.X);
				bool bGood = true;
				for (double S = -4.0; bGood && S <= LongM + 10.0; S += 3.0)
				{
					const FVector2D P = From + Way * S;
					const auto H = [&](const FVector2D& D) { return Map.HeightM(P.X + D.X, P.Y + D.Y); };
					bGood = Map.CoverAt(P.X, P.Y) == Cover::Grass && Map.ForestAt(P.X, P.Y) < 0.02 && Map.NearPiste(P.X, P.Y).Off > 9.0 && !Map.WaterAt(P.X, P.Y).Found && Map.NearRiver(P.X, P.Y).Off > 16.0
						&& FMath::Abs(H(Way * 3.0) - H(Way * -3.0)) / 6.0 < 0.24 && FMath::Abs(H(Side * 2.0) - H(Side * -2.0)) / 4.0 < 0.22;
				}
				if (bGood) { return true; }
			}
		}
	}
	return false;
}

bool AOffroadAutoTest::RunTrack(float DeltaSeconds, int32 Kind)
{
	const bool bPaths = Kind == 1, bSlabs = Kind == 2;
	const TConstArrayView<FPass> List = bSlabs ? TConstArrayView<FPass>(OnSlabs) : bPaths ? TConstArrayView<FPass>(OnPaths) : TConstArrayView<FPass>(Passes);
	const World& Map = OffroadMap::World();
	if (StepTime < Mark) { return false; }
	if (Sub < 10)
	{
		if (FApp::CanEverRender()) { Sub = 10; return false; }
		if (bSlabs && Point == 0 && Sub == 0)
		{
			// Plus on est loin d'un village, plus il manque de beton. Et chaque village a sa rue.
			const auto Gone = [&](double From, double To)
			{
				int32 Holes = 0, Count = 0;
				const Trail& Road = Map.Pistes[10];
				for (size_t I = 0; I + 1 < Road.size(); ++I)
				{
					if (Road[I].S < From || Road[I].S > To) { continue; }
					const FVector2D A(Road[I].X, Road[I].Y), Along = (FVector2D(Road[I + 1].X, Road[I + 1].Y) - A).GetSafeNormal(), Side(-Along.Y, Along.X);
					for (double U = 0.0; U < 2.0; U += 0.2) { for (double V = -1.7; V <= 1.7; V += 0.2) { const FVector2D P = A + Along * U + Side * V; ++Count; Holes += Map.GroundAt(P.X, P.Y) != offroad::Ground::Rock ? 1 : 0; } }
				}
				return 100.0 * Holes / FMath::Max(1, Count);
			};
			const double Town = Gone(3400, 3700), Middle = Gone(250, 500), Lost = Gone(750, 1100);
			Check(Town < 1.0 && Middle > Town + 2.0 && Lost > Middle + 3.0 && Lost < 30.0, FString::Printf(TEXT("les trous dans le beton : %.1f %% au village, %.1f %% plus loin, %.1f %% loin de tout"), Town, Middle, Lost));
			int32 Streets = 0;
			for (const TCHAR* Name : { TEXT("Vissoie"), TEXT("Zinal"), TEXT("St-Luc"), TEXT("Grimentz") })
			{
				for (const OffroadMap::FPlace& P : OffroadMap::Places())
				{
					if (FString(P.Name) != Name) { continue; }
					bool bStreet = false;
					for (double X = -120.0; X <= 120.0 && !bStreet; X += 6.0) { for (double Y = -120.0; Y <= 120.0 && !bStreet; Y += 6.0) { const TrailSpot Road = Map.NearPiste(P.X + X, P.Y + Y); bStreet = Road.Kind == PathKind::Concrete && Road.Off < Road.Half; } }
					Check(bStreet, FString::Printf(TEXT("une rue en beton a %s"), Name));
					Streets += bStreet ? 1 : 0;
				}
			}
			Check(Streets == 4, TEXT("quatre villages avec leur rue en beton"));
		}
		if (Point >= List.Num()) { return true; }
		const FPass& Now = List[Point];
		const bool bScree = Now.Piste == OnScree;
		const bool bField = Now.Piste == -1;
		const int32 Which = TrailOf(Now.Piste);
		const Trail& Way = Map.Pistes[bField ? 6 : Which];
		if (Sub == 0)
		{
			TrailPoint From = PointAt(Way, Now.FromM);
			if (bField)
			{
				if (!FindMeadow(FVector2D(PointAt(Way, 1400.0).X, PointAt(Way, 1400.0).Y), Now.ToM, FieldFrom, FieldWay)) { Check(false, TEXT("trouver un pre ou rouler")); return true; }
				From.X = static_cast<float>(FieldFrom.X); From.Y = static_cast<float>(FieldFrom.Y);
			}
			Terrain->bNoGrain = Now.bSmooth;
			Terrain->Prepare(From.X, From.Y);
			AOffroadLink::Get(GetWorld())->PlaceJeep(From.X, From.Y);
			if (bField) { Jeep->PlaceAt(AOffroadTerrain::OnGround(From.X, From.Y), FMath::RadiansToDegrees(FMath::Atan2(FieldWay.Y, FieldWay.X))); }
			if (Point == 0) { Player->EnterJeep(); FullDrive(); }
			// Dans les pierres, comme un joueur : la gamme courte et les blocages.
			Jeep->ToggleForTest(!Now.bTwo, bScree);
			Jeep->Input.LockFront = Jeep->Input.LockRear = bScree && Point < 6;
			Mark = StepTime + 2.0;
			Sub = 1;
			return false;
		}
		if (Sub == 1)
		{
			Ride = FTrackLog();
			FScopeLock Lock(&Jeep->SimLock);
			for (int32 I = 0; I < SlotCount; ++I) { if (static_cast<Slot>(I) != Slot::Engine) { Ride.Before[I] = Jeep->Sim.Part(static_cast<Slot>(I)) ? Jeep->Sim.Part(static_cast<Slot>(I))->Condition : 0.0; } }
			Ride.Start = StepTime;
			Ride.Clunks = Jeep->Clunks;
			Ride.Last = Jeep->GetActorRotation();
			Sub = 2;
			return false;
		}
		// En route.
		const FVector2D Here = FVector2D(Jeep->GetActorLocation()) * 0.01;
		const TrailSpot Under = Map.NearPiste(Here.X, Here.Y);
		const double Done = bField ? FVector2D::DotProduct(Here - FieldFrom, FieldWay) : Under.Trail == Which ? Under.S : Now.FromM;
		// Il vise un point pas trop loin, et ralentit avant les virages, comme quelqu'un qui regarde la route.
		const TrailPoint Aim = PointAt(Way, Done + 5.0 + 0.35 * Jeep->SpeedMs()), Far = PointAt(Way, Done + 18.0), Now0 = PointAt(Way, Done), Now1 = PointAt(Way, Done + 5.0), Far1 = PointAt(Way, Done + 23.0);
		const double Bend = FMath::Abs(FMath::FindDeltaAngleDegrees(FMath::RadiansToDegrees(FMath::Atan2(Now1.Y - Now0.Y, Now1.X - Now0.X)), FMath::RadiansToDegrees(FMath::Atan2(Far1.Y - Far.Y, Far1.X - Far.X))));
		if (bField) { const FVector2D Goal = FieldFrom + FieldWay * (Done + 9.0); Jeep->AutoDriveTo(Goal, Now.SpeedMs, 0.5); }
		else { Jeep->AutoDriveTo(FVector2D(Aim.X, Aim.Y), FMath::Min(Now.SpeedMs, FMath::GetMappedRangeValueClamped(FVector2D(15.0, 70.0), FVector2D(12.0, 3.5), Bend)), 0.5); }
		Ride.Off = FMath::Max(Ride.Off, Under.Off);
		Ride.Grade = FMath::Max(Ride.Grade, FMath::Abs(static_cast<double>(Far.Z - Now0.Z)) / 18.0);
		const FRotator Turn = Jeep->GetActorRotation();
		if (StepTime > Ride.Start + (bField ? 1.5 : 3.0))
		{
			const double Dt = FMath::Max(0.001, static_cast<double>(DeltaSeconds));
			++Ride.Count;
			Ride.RollRate += FMath::Square(FRotator::NormalizeAxis(Turn.Roll - Ride.Last.Roll) / Dt);
			Ride.PitchRate += FMath::Square(FRotator::NormalizeAxis(Turn.Pitch - Ride.Last.Pitch) / Dt);
			Ride.Roll = FMath::Max(Ride.Roll, FMath::Abs(static_cast<double>(FRotator::NormalizeAxis(Turn.Roll))));
			const FVector Head = Jeep->GetHeadAt();
			Ride.Head += Head.SizeSquared();
			Ride.HeadMost = FMath::Max(Ride.HeadMost, Head.Size());
			Ride.Speed += Jeep->SpeedMs();
			for (int32 I = 0; I < WheelCount; ++I)
			{
				const AOffroadJeepPawn::FWheelView W = Jeep->GetWheel(I);
				const double Strut = W.StrutM;
				Ride.Strut += Strut; Ride.StrutSquare += Strut * Strut;
				Ride.Low = FMath::Min(Ride.Low, Strut);
				Ride.Hung += W.bGrounded ? 0 : 1;
			}
		}
		Ride.Last = Turn;
		if (Done < Now.ToM && StepTime < Ride.Start + (Now.bTwo ? 45.0 : 110.0)) { return false; }
		Stop();
		const double N = FMath::Max(1, Ride.Count), Mean = Ride.Strut / (4.0 * N), Work = FMath::Sqrt(FMath::Max(0.0, Ride.StrutSquare / (4.0 * N) - Mean * Mean));
		double Worst = 0.0;
		FString Hurt;
		bool bFlat = false;
		{
			FScopeLock Lock(&Jeep->SimLock);
			for (int32 I = 0; I < SlotCount; ++I)
			{
				const Slot Where = static_cast<Slot>(I);
				if (Where == Slot::Engine || !Jeep->Sim.Part(Where)) { continue; }
				const double Lost = Ride.Before[I] - Jeep->Sim.Part(Where)->Condition;
				if (Lost > Worst) { Worst = Lost; Hurt = UTF8_TO_TCHAR(SlotName(Where)); }
				bFlat |= Jeep->Sim.Part(Where)->Punctured;
			}
		}
		const double RollRate = FMath::Sqrt(Ride.RollRate / N), PitchRate = FMath::Sqrt(Ride.PitchRate / N);
		UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s : %.0f km/h, roulis %.0f deg/s et tangage %.0f deg/s, devers max %.0f deg, suspension %.1f cm (au plus court %.0f cm), roue en l'air %.1f %%, tete %.1f cm (max %.1f), usure %.1f %% %s, au plus %.1f m du milieu, pente %.0f %%, %.0f bruits de choc par minute"),
			Now.Name, 3.6 * Ride.Speed / N, RollRate, PitchRate, Ride.Roll, 100.0 * Work, 100.0 * Ride.Low, 100.0 * Ride.Hung / (4.0 * N), 100.0 * FMath::Sqrt(Ride.Head / N), 100.0 * Ride.HeadMost, 100.0 * Worst, *Hurt, bField ? 0.0 : Ride.Off, 100.0 * Ride.Grade, 60.0 * (Jeep->Clunks - Ride.Clunks) / FMath::Max(1.0, StepTime - Ride.Start));
		// A deux roues motrices, on note seulement jusqu'ou elle va.
		if (Now.bTwo) { UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s : %.0f m sur %.0f en %.0f s"), Now.Name, Done - Now.FromM, Now.ToM - Now.FromM, StepTime - Ride.Start); }
		else Check(Done >= Now.ToM, FString::Printf(TEXT("%s : la jeep arrive au bout (%.0f m sur %.0f, %.0f s)"), Now.Name, Done, Now.ToM, StepTime - Ride.Start));
		// Le pierrier a le droit d'user un peu : il est la pour etre tres dur.
		Check(!bFlat && Worst < (bScree ? 0.10 : 0.02), FString::Printf(TEXT("%s : une conduite normale n'use rien (%.1f %% au pire)"), Now.Name, 100.0 * Worst));
		const double Life = FMath::Sqrt(RollRate * RollRate + PitchRate * PitchRate);
		if (Now.bSmooth) { SmoothRoll = Life; }
		else if (bSlabs && Point == 3) { Check(Life < 0.7 * WornRoll && Ride.Roll < 14.0, FString::Printf(TEXT("%s : bien plus calme que loin de tout (%.1f contre %.1f deg/s)"), Now.Name, Life, WornRoll)); }
		else if (!Now.bTwo) { WornRoll = Life; Check(Life > 1.6 * SmoothRoll && Ride.Roll < (bScree ? 35.0 : 28.0), FString::Printf(TEXT("%s : bien plus vivante que la piste lisse (%.1f contre %.1f deg/s), sans se coucher"), Now.Name, Life, SmoothRoll)); }
		++Point;
		Sub = 0;
		Mark = StepTime + 1.5;
		return false;
	}

	// Images : la piste a hauteur d'yeux, le sol de tout pres, la jeep dans un creux, vue d'en haut, puis le chemin de Grimentz de loin.
	struct FView { const TCHAR* Name; double S, Aside, UpM, AheadM, DownM; bool bJeep; int32 Piste = 6; };
	static const FView Views[] = {
		{ TEXT("piste_1_debout"), 340, 0.4, 1.7, 14, 0.0, false }, { TEXT("piste_2_accroupi"), 344, -0.9, 0.75, 3.4, 0.1, false }, { TEXT("piste_3_jeep"), 1010, 1.8, 1.4, 8, 0.6, true },
		{ TEXT("piste_4_d_en_haut"), 1010, 5.0, 7.0, 9, 0.0, true }, { TEXT("piste_5_plus_loin"), 2050, -0.5, 1.7, 16, 0.0, false }, { TEXT("piste_7_motif"), 1968, 0.0, 16.0, 26, 0.0, false }, { TEXT("piste_8_motif_bas"), 1500, 0.3, 5.0, 14, 0.0, false }, { TEXT("piste_6_grimentz"), 0, 0, 0, 0, 0, false } };
	static const FView PathViews[] = {
		{ TEXT("sentier_1_foret_debout"), 90, 0.2, 1.7, 14, 0.0, false, OnForest }, { TEXT("sentier_2_foret_accroupi"), 330, -0.6, 0.75, 3.4, 0.1, false, OnForest },
		{ TEXT("sentier_3_foret_jeep"), 595, 1.2, 1.5, 8, 0.6, true, OnForest }, { TEXT("sentier_4_foret_montee"), 700, 0.0, 2.2, 18, 0.0, false, OnForest },
		{ TEXT("sentier_5_pierrier_debout"), 60, 0.3, 1.7, 14, 0.0, false, OnScree }, { TEXT("sentier_6_pierrier_accroupi"), 120, -0.6, 0.8, 3.4, 0.1, false, OnScree },
		{ TEXT("sentier_7_pierrier_jeep"), 100, 2.4, 1.6, 8, 0.6, true, OnScree }, { TEXT("sentier_8_pierrier_d_en_haut"), 150, 0.0, 16.0, 40, 0.0, false, OnScree } };
	static const FView SlabViews[] = {
		{ TEXT("beton_1_village_debout"), 3560, 0.3, 1.7, 14, 0.0, false, 10 }, { TEXT("beton_2_use_debout"), 880, 0.3, 1.7, 14, 0.0, false, 10 }, { TEXT("beton_3_use_accroupi"), 960, -0.6, 0.75, 3.4, 0.1, false, 10 },
		{ TEXT("beton_4_jeep"), 1040, 2.0, 1.5, 8, 0.6, true, 10 }, { TEXT("beton_5_d_en_haut"), 820, 0.0, 14.0, 24, 0.0, false, 10 }, { TEXT("beton_6_bout_de_rue"), 232, 0.2, 1.8, 12, 0.0, false, 6 },
		{ TEXT("beton_7_vissoie"), 160, 0.3, 1.7, 16, 0.0, false, 1 }, { TEXT("beton_8_de_loin"), 700, 0.0, 60.0, 180, 0.0, false, 10 } };
	const TConstArrayView<FView> Seen = bSlabs ? TConstArrayView<FView>(SlabViews) : bPaths ?
 TConstArrayView<FView>(PathViews) : TConstArrayView<FView>(Views);
	static const TArray<FString> Only = [] { FString Which; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), Which, false)) { Which.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	while (Sub == 10 && Point < Seen.Num() && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
	if (Point >= Seen.Num())
	{
		if (bPaths || bSlabs || !OffroadStyle::IsReal()) { return true; }
		// Les petits cailloux de la piste sont la, et descendent avec le sol quand une roue le creuse.
		const AOffroadMeadow* Meadow = *TActorIterator<AOffroadMeadow>(GetWorld());
		static double Before = 0.0;
		static int32 Many = 0;
		const TrailPoint A = PointAt(Map.Pistes[6], 344.0);
		const FVector2D Bed(A.X, A.Y);
		if (Sub == 10)
		{
			Player->SetActorLocation(AOffroadTerrain::OnGround(Bed.X + 3.0, Bed.Y, 150.0), false, nullptr, ETeleportType::ResetPhysics);
			Mark = StepTime + 4.0;
			Sub = 14;
			return false;
		}
		if (Sub == 14)
		{
			if (!Meadow->IsComplete()) { return false; }
			Many = Meadow->FineNear(Bed, 1.6, Before);
			Check(Many > 250, FString::Printf(TEXT("la piste d'essai a de vrais petits cailloux : %d sur 8 m2"), Many));
			{
				FScopeLock Lock(&Terrain->GroundLock);
				Print Mark6;
				Mark6.HalfWidthM = 0.35;
				Mark6.DepthM = 0.12;
				Mark6.TrailM = 0.05;
				for (double Along = -1.8; Along <= 1.8; Along += 0.05)
				{
					for (double Aside = -1.8; Aside <= 1.8; Aside += 0.5) { Mark6.X = Bed.X + Along; Mark6.Y = Bed.Y + Aside; Terrain->Shared.Press(Mark6, MakeDirt()); }
				}
			}
			Mark = StepTime + 4.0;
			Sub = 15;
			return false;
		}
		double After = 0.0;
		const int32 Still = Meadow->FineNear(Bed, 1.6, After);
		Check(Still > Many / 2 && Before - After > 0.02, FString::Printf(TEXT("quand le sol se creuse, ils descendent avec lui (%.1f cm, %d cailloux)"), 100.0 * (Before - After), Still));
		return true;
	}
	const FView& V = Seen[Point];
	if (Sub == 10)
	{
		if (AHUD* Screen = GetWorld()->GetFirstPlayerController()->GetHUD()) { Screen->bShowHUD = false; }
		FVector Eye, Goal;
		if (V.S > 0.0)
		{
			const Trail& Way = Map.Pistes[TrailOf(V.Piste)];
			const TrailPoint A = PointAt(Way, V.S), B = PointAt(Way, V.S + V.AheadM), C = PointAt(Way, V.S + 4.0);
			const FVector2D Along = FVector2D(C.X - A.X, C.Y - A.Y).GetSafeNormal(), Side(-Along.Y, Along.X);
			Eye = AOffroadTerrain::OnGround(A.X + Side.X * V.Aside, A.Y + Side.Y * V.Aside, V.UpM * 100.0);
			const FVector2D Then = V.AheadM < 4.0 ? FVector2D(A.X, A.Y) + Along * V.AheadM : FVector2D(B.X, B.Y);
			Goal = AOffroadTerrain::OnGround(Then.X, Then.Y, V.DownM * 100.0);
			Terrain->Prepare(A.X, A.Y);
			if (V.bJeep) { AOffroadLink::Get(GetWorld())->PlaceJeep(Then.X, Then.Y); }
		}
		else
		{
			// Le lointain et le sol proche doivent montrer les pistes au meme endroit.
			const Trail& Way = Map.Pistes[16];
			const TrailPoint A = PointAt(Way, 2600.0), B = PointAt(Way, 2715.0);
			Eye = AOffroadTerrain::OnGround(A.X, A.Y, 5500.0);
			Goal = AOffroadTerrain::OnGround(B.X, B.Y, 0.0);
			Terrain->Prepare(A.X, A.Y);
		}
		Player->SetFlying(true);
		Player->SetActorLocation(Eye - FVector(0, 0, 72), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(Goal);
		Mark = StepTime + 6.0;
		Noted = FPlatformTime::Seconds();
		Sub = 11;
		return false;
	}
	if (Sub == 11)
	{
		TActorIterator<AOffroadHorizon> Horizon(GetWorld());
		if ((!Terrain->GetView()->IsComplete() || Horizon->WaitingCount() > 0 || !TActorIterator<AOffroadForest>(GetWorld())->IsComplete() || !TActorIterator<AOffroadMeadow>(GetWorld())->IsComplete()) && FPlatformTime::Seconds() - Noted < 25.0) { return false; }
		Shot(V.Name);
		Mark = StepTime + 0.6;
		Sub = 12;
		return false;
	}
	++Point;
	Sub = 10;
	return false;
}
