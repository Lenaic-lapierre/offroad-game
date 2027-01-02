// L'essai du depart : le garage dans Vissoie, la jeep complete, et les pieces a trouver.
#include "OffroadAutoTest.h"

#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadItemActor.h"
#include "OffroadJeepPawn.h"
#include "OffroadMap.h"
#include "OffroadTerrain.h"

using namespace offroad;

bool AOffroadAutoTest::RunStart()
{
	if (StepTime < Mark) { return false; }
	const World& Map = OffroadMap::World();
	const FVector Car = Jeep->GetActorLocation() * 0.01;
	switch (Sub)
	{
	case 0: Mark = StepTime + 2.5; ++Sub; return false;
	case 1:
	{
		// --- La cour
		double Low = 1.0e9, High = -1.0e9;
		for (double X = -5.0; X <= 28.0; X += 1.0) { for (double Y = -8.0; Y <= 8.0; Y += 1.0) { const double H = AOffroadTerrain::HeightM(X, Y); Low = FMath::Min(Low, H); High = FMath::Max(High, H); } }
		Check(High - Low < 0.12 && FMath::Abs(Low) < 0.12, FString::Printf(TEXT("le garage et sa cour sont a plat (%.0f cm d'ecart)"), (High - Low) * 100.0));
		Check(FVector2D::Distance(FVector2D(OffroadMap::Places()[0].X, OffroadMap::Places()[0].Y), FVector2D(0, 0)) < 400.0, TEXT("le garage est dans Vissoie"));
		int32 Tries = 0;
		// La ou deux pistes se rejoignent, leurs pentes se fondent. Avant, le sol y faisait une marche, jusqu'a 2,4 m de haut.
		double Jump = 0.0;
		int32 Joins = 0;
		for (int32 T = 0; T < static_cast<int32>(Map.Pistes.size()); ++T)
		{
			for (const offroad::TrailPoint& End : { Map.Pistes[T].front(), Map.Pistes[T].back() })
			{
				bool bMeets = false;
				for (int32 U = 0; U < static_cast<int32>(Map.Pistes.size()) && !bMeets; ++U)
				{
					if (U == T) { continue; }
					for (const offroad::TrailPoint& P : Map.Pistes[U]) { if (FMath::Square(P.X - End.X) + FMath::Square(P.Y - End.Y) < 36.0f) { bMeets = true; break; } }
				}
				if (!bMeets) { continue; }
				++Joins;
				for (double X = End.X - 8.0; X < End.X + 8.0; X += 0.5)
				{
					for (double Y = End.Y - 8.0; Y < End.Y + 8.0; Y += 0.5)
					{
						const offroad::TrailSpot Here = Map.NearRoad(X, Y);
						if (Here.Off > Here.Half) { continue; }
						const double H = Map.HeightM(X, Y, false);
						Jump = FMath::Max3(Jump, FMath::Abs(Map.HeightM(X + 0.25, Y, false) - H), FMath::Abs(Map.HeightM(X, Y + 0.25, false) - H));
					}
				}
			}
		}
		Check(Joins > 30 && Jump < 0.30, FString::Printf(TEXT("aucune marche aux carrefours (%d raccords, au pire %.0f cm sur 25 cm)"), Joins, 100.0 * Jump));
		for (const OffroadMap::FPlace& P : OffroadMap::Places())
		{
			if (!FString(P.Name).StartsWith(TEXT("Essai"))) { continue; }
			const TrailSpot T = Map.NearPiste(P.X, P.Y);
			const PathKind Kind = Tries == 0 ? PathKind::Track : Tries == 1 ? PathKind::Forest : Tries == 2 ? PathKind::Scree : Tries == 3 ? PathKind::Concrete : PathKind::Hike;
			++Tries;
			Check(T.Off < 1.5 && T.Rough > 0.5 && T.Kind == Kind && !Map.WaterAt(P.X, P.Y).Found, FString::Printf(TEXT("« %s » pose la jeep sur ce sentier (a %.1f m du milieu)"), P.Name, T.Off));
		}
		Check(Tries == 5, TEXT("les cinq boutons d'essai existent"));
		Check(!Map.WaterAt(0, 0).Found && Map.ForestAt(0, 0) == 0.0 && Map.ForestAt(12, 0) == 0.0, TEXT("ni eau ni arbre dans la cour"));

		// --- Le lointain est peint pour cette carte-la : sinon pistes et forets se decalent quand on approche.
		for (const TCHAR* Folder : { TEXT("Styles"), TEXT("Materials") })
		{
			FString Note;
			TArray<FString> Parts;
			FFileHelper::LoadFileToString(Note, *(FPaths::ProjectContentDir() / Folder / TEXT("repere.txt")));
			Note.ParseIntoArrayWS(Parts);
			const bool bSame = Parts.Num() == 3 && FMath::IsNearlyEqual(FCString::Atod(*Parts[0]), World::MinX, 0.05) && FMath::IsNearlyEqual(FCString::Atod(*Parts[1]), World::MinY, 0.05) && FMath::IsNearlyEqual(FCString::Atod(*Parts[2]), World::GarageAltM, 0.05);
			Check(bSame, FString::Printf(TEXT("les materiaux de %s sont faits pour cette carte (%s)"), Folder, *Note));
		}

		// --- La jeep : rien ne manque, tout a vecu
		{
			FScopeLock Lock(&Jeep->SimLock);
			int32 Missing = 0, Bad = 0;
			for (int32 I = 0; I < SlotCount; ++I)
			{
				const Slot Where = static_cast<Slot>(I);
				if (Where == Slot::Engine || Where >= Slot::ChainFL) { continue; }
				if (!Jeep->Sim.Part(Where)) { ++Missing; continue; }
				const double C = Jeep->Sim.Part(Where)->Condition;
				Bad += C < 0.75 || C > 0.95 ? 1 : 0;
			}
			Check(Missing == 0 && Bad == 0, FString::Printf(TEXT("la jeep est complete, avec des pieces usees (%d manquantes, %d hors de l'usure voulue)"), Missing, Bad));
		}
		Check(FVector2D(Car).Size() < 1.0 && FMath::Abs(Jeep->GetActorRotation().Roll) < 1.0 && FMath::Abs(Jeep->GetActorRotation().Pitch) < 1.0 && Jeep->SpeedMs() < 0.05, TEXT("elle attend dans le garage, droite et immobile"));
		Check(Player->Messages.IsEmpty(), TEXT("aucune mission au depart : le joueur decide"));
		const double Up = Player->GetActorLocation().Z * 0.01 - Terrain->MeshHeightM(Player->GetActorLocation().X * 0.01, Player->GetActorLocation().Y * 0.01);
		Check(Up > 0.5 && Up < 1.6 && Player->GetActorLocation().Size2D() < 1500.0, FString::Printf(TEXT("le joueur est debout devant (%.2f m)"), Up));

		// --- Les objets
		int32 Near = 0, Far = 0;
		for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It)
		{
			const FVector At = It->GetActorLocation() * 0.01;
			const FString Name = UTF8_TO_TCHAR(It->GetItem().Spec->Id.c_str());
			const double Above = At.Z - AOffroadTerrain::HeightM(At.X, At.Y);
			if (Above < -0.15 || Above > 1.2) { Check(false, FString::Printf(TEXT("%s : a %.2f m du sol"), *Name, Above)); }
			if (FVector2D(At).Size() < 15.0) { ++Near; continue; }
			++Far;
			const TrailSpot Piste = Map.NearPiste(At.X, At.Y);
			const double Slope = FMath::RadiansToDegrees(FMath::Acos(It->GetActorUpVector().Z));
			if (Piste.Off > 16.0 || Piste.Off < 3.2 || Map.WaterAt(At.X, At.Y).Found || Slope > 28.0) { Check(false, FString::Printf(TEXT("%s : mal place (piste a %.1f m, pente %.0f degres)"), *Name, Piste.Off, Slope)); }
		}
		Check(Near == 13 && Far == 17, FString::Printf(TEXT("%d objets au garage, %d a trouver au bord des pistes"), Near, Far));

		// --- Sortir du garage, et rejoindre Vissoie par la piste. Deja verifie quand on ne vient que pour les images.
		if (FApp::CanEverRender()) { Sub = 3; return false; }
		Player->EnterJeep();
		FullDrive();
		Mark = StepTime + 1.0;
		Noted = StepTime;
		WorstTilt = 0.0;
		++Sub;
		return false;
	}
	case 2:
	{
		if (Car.X < 12.0) { DriveTo(FVector2D(18.0, 0.0), 3.0, 0.5); }
		else { Follow(0, 5.0); }
		WorstTilt = FMath::Max3(WorstTilt, FMath::Abs(static_cast<double>(Jeep->GetActorRotation().Roll)), 0.0);
		const Trail& Way = Map.Pistes[0];
		const double Left = FVector2D::Distance(FVector2D(Car), FVector2D(Way.back().X, Way.back().Y));
		if (Left > 12.0 && StepTime < Noted + 120.0) { return false; }
		Stop();
		Check(Left <= 12.0 && WorstTilt < 25.0, FString::Printf(TEXT("la jeep sort du garage et rejoint le centre de Vissoie (%.0f m en %.0f s, devers maximal %.0f degres)"), Way.back().S, StepTime - Noted, WorstTilt));
		Mark = StepTime + 1.5;
		++Sub;
		return false;
	}
	case 3:
		Player->LeaveJeep();
		Point = 0;
		++Sub;
		return !FApp::CanEverRender();
	case 4:
	{
		// Images : le garage de face, la cour vers le sud, le garage d'en haut, l'epave.
		const FVector2D Wreck = OffroadMap::Beside(6, 0.14);
		if (Point == 0) { Jeep->PlaceAt(AOffroadTerrain::OnGround(0, 0), 0.0f); }
		static const FVector From[] = { { 26, 9, 1.7 }, { 5.5, -6, 1.7 }, { 55, 45, 30 }, { 0, 0, 1.7 }, { 2.2, 2.4, 1.7 } };
		static const FVector To[] = { { 0, 0, 2 }, { 60, 8, 1.5 }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, -3.0, 0.8 } };
		FVector Eye = From[Point], Goal = To[Point];
		if (Point == 3) { const TrailSpot Piste = Map.NearPiste(Wreck.X, Wreck.Y); Eye = FVector(Wreck.X + 7.0 * Piste.DirX - Piste.DirY * 3.0, Wreck.Y + 7.0 * Piste.DirY + Piste.DirX * 3.0, 1.7); Goal = FVector(Wreck.X, Wreck.Y, 0.5); }
		Terrain->Prepare(Eye.X, Eye.Y);
		Player->SetFlying(Eye.Z > 3.0);
		Player->SetActorLocation(AOffroadTerrain::OnGround(Eye.X, Eye.Y, Eye.Z > 3.0 ? Eye.Z * 100.0 : 95.0), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(AOffroadTerrain::OnGround(Goal.X, Goal.Y, Goal.Z * 100.0));
		Mark = StepTime + 6.0;
		Noted = FPlatformTime::Seconds();
		++Sub;
		return false;
	}
	case 5:
	{
		TActorIterator<AOffroadHorizon> Horizon(GetWorld());
		if ((!Terrain->GetView()->IsComplete() || Horizon->WaitingCount() > 0 || !TActorIterator<AOffroadForest>(GetWorld())->IsComplete()) && FPlatformTime::Seconds() - Noted < 25.0) { return false; }
		static const TCHAR* const Names[] = { TEXT("depart_1_garage"), TEXT("depart_2_cour"), TEXT("depart_3_d_en_haut"), TEXT("depart_4_epave"), TEXT("depart_5_dedans") };
		Shot(Names[Point]);
		Mark = StepTime + 0.6;
		Sub = ++Point < static_cast<int32>(UE_ARRAY_COUNT(Names)) ? 4 : 6;
		return false;
	}
	default: return true;
	}
}
