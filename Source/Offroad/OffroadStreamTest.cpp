// L'essai des torrents : le lit en marches, les gues libres, les blocs et le bois mort. Avec -Images, l'eau de pres et de loin.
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
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadScree.h"
#include "OffroadTerrain.h"
#include "OffroadWaters.h"

using namespace offroad;

bool AOffroadAutoTest::RunStreams()
{
	if (StepTime < Mark) { return false; }
	const World& Map = OffroadMap::World();
	const AOffroadWaters* Waters = *TActorIterator<AOffroadWaters>(GetWorld());
	if (Sub == 0)
	{
		// Le lit : l'eau descend toujours, et reste entre ses rives.
		int32 Up = 0, Over = 0, Seen = 0;
		double Highest = 0.0;
		for (const Trail& Way : Map.Rivers)
		{
			for (size_t I = 1; I + 1 < Way.size(); ++I)
			{
				Up += Way[I].Z > Way[I - 1].Z + 0.001f;
				if (I % 37 || Way[I].Rock < 0.4f) { continue; }
				const FVector2D Flow = FVector2D(Way[I + 1].X - Way[I - 1].X, Way[I + 1].Y - Way[I - 1].Y).GetSafeNormal();
				double Low = 1.0e9;
				for (const double Side : { -1.0, 1.0 }) { double Bank = -1.0e9; for (const double Off : { 1.5, 3.0, 4.5 }) { Bank = FMath::Max(Bank, Map.HeightM(Way[I].X - Flow.Y * Side * (Way[I].Half + Off), Way[I].Y + Flow.X * Side * (Way[I].Half + Off))); } Low = FMath::Min(Low, Bank); }
				++Seen;
				Over += Low < Way[I].Z + 0.05;
			}
		}
		for (const AOffroadWaters::FFall& Fall : Waters->GetFalls()) { Highest = FMath::Max(Highest, Fall.HighM); }
		Check(Up == 0, TEXT("l'eau ne remonte jamais"));
		Check(Over * 50 < Seen, FString::Printf(TEXT("elle reste entre ses rives (%d debordements sur %d endroits)"), Over, Seen));
		Check(Waters->GetFalls().Num() > 800 && Highest > 2.0 && Highest < 5.0, FString::Printf(TEXT("%d petites chutes, la plus haute fait %.1f m"), Waters->GetFalls().Num(), Highest));

		// Les gues : calmes, peu profonds, sans bloc ni tronc.
		int32 Blocked = 0, Rough = 0;
		double Deepest = 0.0;
		TArray<FOffroadStone> Things;
		for (const TrailPoint& F : Map.Fords)
		{
			const TrailSpot River = Map.NearRiver(F.X, F.Y);
			Rough += River.Rock > 0.75;
			Deepest = FMath::Max(Deepest, Map.WaterAt(F.X, F.Y).LevelM - Map.HeightM(F.X, F.Y));
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				for (int32 DY = -1; DY <= 1; ++DY)
				{
					const FIntPoint Cell(FMath::FloorToInt32(F.X / 32.0) + DX, FMath::FloorToInt32(F.Y / 32.0) + DY);
					OffroadStones::Torrent(Cell, Things);
					for (const FOffroadStone& One : Things) { Blocked += Map.NearRoad(One.At.X, One.At.Y).Off < 1.9 + One.Size.X * 0.5; }
					OffroadStones::Logs(Cell, Things);
					for (const FOffroadStone& One : Things)
					{
						const FVector Way = One.Turn.Vector() * One.Size.X * 0.5;
						for (const double U : { -1.0, 0.0, 1.0 }) { Blocked += Map.NearRoad(One.At.X + U * Way.X, One.At.Y + U * Way.Y).Off < 2.4; }
					}
				}
			}
		}
		Check(Blocked == 0, FString::Printf(TEXT("%d gues libres : ni bloc ni tronc sur le passage (%d)"), static_cast<int32>(Map.Fords.size()), Blocked));
		Check(Deepest < 0.75 && Rough * 4 < static_cast<int32>(Map.Fords.size()), FString::Printf(TEXT("ils restent peu profonds (%.2f m au plus) et assez calmes (%d agites)"), Deepest, Rough));

		// Un lac ne deborde pas de ses rives. Moiry est retenu par son barrage.
		int32 Spills = 0, Shores = 0;
		double Worst = 0.0;
		TArray<int32> Cells;
		Cells.SetNumZeroed(Map.LakeLevels.size() + 1);
		for (const uint8 Lake : Map.LakeMap) { ++Cells[Lake]; }
		Cells[0] = 0;
		const int32 Moiry = Map.Moiry;
		Check(Moiry > 0 && Cells[Moiry] > 20000, TEXT("le plus grand lac est Moiry"));
		for (int32 X = 1; X + 1 < World::MapX; ++X)
		{
			for (int32 Y = 1; Y + 1 < World::MapY; ++Y)
			{
				const auto LakeAt = [&](int32 I, int32 J) { return static_cast<int32>(Map.LakeMap[static_cast<size_t>(I) * World::MapY + J]); };
				const int32 Lake = LakeAt(X, Y);
				if (Lake == 0 || Lake == Moiry || !Map.LakeHeart[static_cast<size_t>(X) * World::MapY + Y]) { continue; }
				for (const FIntPoint& D : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
				{
					if (LakeAt(X + D.X, Y + D.Y) == Lake) { continue; }
					const FVector2D At(World::MinX + X * World::MapStepM + D.X * 4.0, World::MinY + Y * World::MapStepM + D.Y * 4.0);
					if (const TrailSpot River = Map.NearRiver(At.X, At.Y); River.Trail >= 0 && River.Off < River.Half + 8.0) { continue; }
					const double Low = Map.LakeLevels[Lake - 1] - Map.HeightM(At.X, At.Y);
					++Shores;
					Spills += Low > 0.05;
					Worst = FMath::Max(Worst, Low);
				}
			}
		}
		Check(Spills * 100 < Shores, FString::Printf(TEXT("les lacs restent dans leurs rives (%d debordements sur %d bords, %.1f m au pire)"), Spills, Shores, Worst));

		// Tous les cours d'eau n'ecument pas : le blanc reste aux chutes et aux passages raides.
		int32 Points = 0, Bright = 0, Plain = 0;
		for (const Trail& Way : Map.Rivers) { for (const TrailPoint& P : Way) { ++Points; Bright += P.Rock > 0.6f; Plain += P.Rock < 0.2f; } }
		Check(Bright > Points / 50 && Bright * 6 < Points && Plain * 5 > Points * 2, FString::Printf(TEXT("%d %% d'eau blanche, %d %% d'eau presque lisse"), 100 * Bright / Points, 100 * Plain / Points));

		// Un torrent en foret : des blocs, dont certains percent l'eau, et du bois mort pose sur ses rives.
		int32 Rocks = 0, Proud = 0, Wood = 0, Floating = 0;
		for (size_t I = 0; I < Map.Rivers[16].size(); I += 24)
		{
			const TrailPoint& P = Map.Rivers[16][I];
			const FIntPoint Cell(FMath::FloorToInt32(P.X / 32.0), FMath::FloorToInt32(P.Y / 32.0));
			OffroadStones::Torrent(Cell, Things);
			Rocks += Things.Num();
			for (const FOffroadStone& One : Things) { const TrailSpot River = Map.NearRiver(One.At.X, One.At.Y); Proud += River.Off < River.Half && One.At.Z + 0.35 * One.Size.Z > Map.StreamZ(River.Trail, River.S, River.Across, River.Rock); }
			OffroadStones::Logs(Cell, Things);
			Wood += Things.Num();
			for (const FOffroadStone& One : Things)
			{
				double Least = 1.0e9;
				for (double U = -0.5; U <= 0.5; U += 0.05) { const FVector Q = One.At + One.Turn.Vector() * One.Size.X * U; const TrailSpot River = Map.NearRiver(Q.X, Q.Y); Least = FMath::Min(Least, Q.Z - FMath::Max(Map.HeightM(Q.X, Q.Y), River.Off < River.Half ? Map.StreamZ(River.Trail, River.S, River.Across, River.Rock) : -1.0e9)); }
				Floating += Least > 0.45;
			}
		}
		Check(Rocks > 400 && Proud > 80, FString::Printf(TEXT("au torrent de Saint-Luc, %d blocs, dont %d percent l'eau"), Rocks, Proud));
		Check(Wood > 25 && Floating * 12 < Wood, FString::Printf(TEXT("%d troncs morts, dont %d ne touchent rien"), Wood, Floating));
		Point = 0;
		Sub = 20;
		return !FApp::CanEverRender();
	}

	// --- Images : sur une riviere, a cette distance de sa source, un peu en aval, d'une rive ou de l'autre. River < 0 : des coordonnees suisses.
	struct FScene { const TCHAR* Name; double Hour; int32 River; double S, Back, Side, UpM; double Water; double East, North, ToEast, ToNorth; };
	static const FScene Scenes[] = {
		{ TEXT("eau_1_torrent_en_foret"), 10.5, 16, 905, 11, 1.1, 1.8, 0 },
		{ TEXT("eau_2_chute"), 10.5, 16, 1405, 8, -1.0, 1.7, 0 },
		{ TEXT("eau_3_au_milieu"), 15.5, 16, 2050, 13, 0.3, 2.2, 0 },
		{ TEXT("eau_4_navisence_calme"), 11.0, 0, 9800, 12, 1.2, 1.8, 0 },
		{ TEXT("eau_5_torrent_d_altitude"), 9.5, 12, 700, 12, 1.1, 2.0, 0 },
		{ TEXT("eau_6_gorge_sous_moiry"), 16.5, 5, 2300, 12, -1.1, 2.0, 0 },
		{ TEXT("eau_7_en_crue"), 13.0, 16, 905, 11, 1.1, 1.8, 0.8 },
		{ TEXT("eau_8_de_loin"), 10.0, -1, 0, 0, 0, 260.0, 0, 2612500, 1118300, 2613900, 1118100 },
		{ TEXT("eau_9_de_haut"), 10.5, 16, 905, 60, 1.0, 55.0, 0 },
		{ TEXT("eau_11_lac_de_moiry"), 13.5, -1, 0, 0, 0, 9.0, 0, 2610420, 1109400, 2610500, 1106500 },
		{ TEXT("eau_12_lac_de_moiry_rive"), 11.0, -1, 0, 0, 0, 2.5, 0, 2610640, 1108700, 2610300, 1107500 },
		{ TEXT("eau_13_lac_clair"), 11.0, -1, 0, 0, 0, 14.0, 0, 2616600, 1116610, 2616480, 1116440 },
		{ TEXT("eau_14_digue"), 11.0, -1, 0, 0, 0, 14.0, 0, 2614230, 1111350, 2614130, 1111300 },
		{ TEXT("eau_15_bois_mort"), 11.0, -2, 0, 0, 0, 1.9, 0 },
		{ TEXT("eau_10_gue"), 10.5, 16, 0, 0, 0, 1.8, 0, 2611613, 1118135, 2611628, 1118112 } };
	static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	while (Sub == 20 && Point < static_cast<int32>(UE_ARRAY_COUNT(Scenes)) && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
	if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Scenes))) { return true; }
	const FScene& Now = Scenes[Point];
	if (Sub == 20)
	{
		if (AHUD* Screen = GetWorld()->GetFirstPlayerController()->GetHUD()) { Screen->bShowHUD = false; }
		Terrain->SetClock(Now.Hour, 0.0);
		Terrain->SoakForTest(Now.Water);
		FVector Stand, Goal;
		if (Now.River == -2)
		{
			// Le premier tronc a moitie dans l'eau, vu de quelques metres en aval.
			TArray<FOffroadStone> Things;
			const FOffroadStone* Best = nullptr;
			for (size_t I = 900; I < Map.Rivers[16].size() && !Best; I += 20)
			{
				OffroadStones::Logs(FIntPoint(FMath::FloorToInt32(Map.Rivers[16][I].X / 32.0), FMath::FloorToInt32(Map.Rivers[16][I].Y / 32.0)), Things);
				Best = Things.FindByPredicate([&](const FOffroadStone& One) { const TrailSpot River = Map.NearRiver(One.At.X, One.At.Y); return River.Off < River.Half * 0.7 && One.Size.X > 6.0; });
			}
			Check(Best != nullptr, TEXT("un tronc dans l'eau"));
			if (!Best) { ++Point; return false; }
			const TrailSpot River = Map.NearRiver(Best->At.X, Best->At.Y);
			Stand = Best->At + FVector(River.DirX, River.DirY, 0.0) * 7.5 + FVector(0, 0, 1.6);
			Stand.Z = FMath::Max(Stand.Z, Map.HeightM(Stand.X, Stand.Y) + 1.7);
			Goal = Best->At;
		}
		else if (Now.East > 0.0)
		{
			const FVector2D A(World::SouthOf(Now.North), World::WestOf(Now.East)), B(World::SouthOf(Now.ToNorth), World::WestOf(Now.ToEast));
			Stand = FVector(A, FMath::Max(Map.HeightM(A.X, A.Y), 0.0 + Map.HeightM(A.X, A.Y)) + Now.UpM);
			Goal = FVector(B, Map.HeightM(B.X, B.Y));
		}
		else
		{
			const Trail& Way = Map.Rivers[Now.River];
			size_t I = 0, J = 0;
			while (I + 2 < Way.size() && Way[I].S < Now.S) { ++I; }
			for (J = I; J + 2 < Way.size() && Way[J].S < Now.S + Now.Back; ++J) {}
			const FVector2D Flow = FVector2D(Way[J + 1].X - Way[J - 1].X, Way[J + 1].Y - Way[J - 1].Y).GetSafeNormal(), At = FVector2D(Way[J].X, Way[J].Y) + FVector2D(-Flow.Y, Flow.X) * Now.Side * Way[J].Half;
			Stand = FVector(At, FMath::Max<double>(Map.HeightM(At.X, At.Y), Way[J].Z) + Now.UpM);
			Goal = FVector(Way[I].X, Way[I].Y, Way[I].Z + 0.4);
		}
		Terrain->Prepare(Stand.X, Stand.Y);
		Player->SetFlying(true);
		Player->SetActorLocation(Stand * 100.0 - FVector(0, 0, 72), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(Goal * 100.0);
		Mark = StepTime + 5.0;
		Noted = FPlatformTime::Seconds();
		Sub = 21;
		return false;
	}
	if (Sub == 21)
	{
		if ((!Terrain->GetView()->IsComplete() || !Waters->IsComplete() || TActorIterator<AOffroadHorizon>(GetWorld())->WaitingCount() > 0 || !TActorIterator<AOffroadForest>(GetWorld())->IsComplete() || !TActorIterator<AOffroadMeadow>(GetWorld())->IsComplete() || !TActorIterator<AOffroadScree>(GetWorld())->IsComplete())
			&& FPlatformTime::Seconds() - Noted < 60.0) { return false; }
		Mark = StepTime + 4.0;
		Sub = 22;
		return false;
	}
	if (Sub == 22)
	{
		Check(Now.UpM > 10.0 || Now.River < 0 || Waters->PieceCount() > 0, FString::Printf(TEXT("%s : %d troncons d'eau, %d blocs et troncs"), Now.Name, Waters->PieceCount(), TActorIterator<AOffroadScree>(GetWorld())->WetCount()));
		Shot(Now.Name);
		Mark = StepTime + 0.7;
		Sub = 23;
		return false;
	}
	if (Sub == 23 || Sub == 24)
	{
		// La meme vue, un peu plus tard.
		if (FParse::Param(FCommandLine::Get(), TEXT("OffroadSuite"))) { Shot(*FString::Printf(TEXT("%s_%s"), Now.Name, Sub == 23 ? TEXT("b") : TEXT("c"))); Mark = StepTime + 0.7; }
		++Sub;
		return false;
	}
	++Point;
	Sub = 20;
	return false;
}
