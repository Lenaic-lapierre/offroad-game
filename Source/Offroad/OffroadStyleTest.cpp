// Partie « style » : les memes vues dans chaque style, pour les comparer. A lancer avec -OffroadStyle=realiste ou cartoon.
#include "OffroadAutoTest.h"

#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "OffroadAlp.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadScree.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"
#include "RenderTimer.h"
#include "RHI.h"

using namespace offroad;

bool AOffroadAutoTest::RunStyle()
{
	// Alp : un alpage, avec la jeep garee a cote ; East et North sont alors un decalage en metres dans son repere (vers la piste, sur le cote).
	// Sinon, un endroit de la carte suisse. ToEast et ToNorth : vers ou l'on regarde.
	struct FView { const TCHAR* Name; int32 Alp; double East, North, ToEast, ToNorth, UpM, Pitch; };
	static const FView Views[] = {
		{ TEXT("1_chalet"), 4, 21, -9, 0, 2, 1.9, -2 },
		{ TEXT("2_jeep"), 4, 23, 4, 14, 0, 1.3, -4 },
		{ TEXT("3_foret"), 6, 26, -16, 0, 0, 1.9, 2 },
		{ TEXT("4_vallee"), 0, 2613730, 1117330, 2614500, 1109400, 3.0, -7 },
		{ TEXT("5_pierrier"), 0, 2611330, 1107330, 2611700, 1107360, 2.0, 2 },
		{ TEXT("6_sommets"), 0, 2614529, 1109439, 2617500, 1102000, 2.0, 7 },
		{ TEXT("7_glacier"), 0, 2616629, 1100970, 2619460, 1101508, 3.0, 9 },
		{ TEXT("8_survol"), 0, 2613100, 1118720, 2612850, 1119150, 130.0, -20 },
		// Celles-ci avancent a 20 m/s : la foret de Zinal, puis les pres au-dessus de Saint-Luc.
		{ TEXT("9_roule_foret"), 0, 2614529, 1109439, 2614800, 1109000, 2.5, -3 },
		{ TEXT("10_roule_pre"), 0, 2613730, 1117330, 2614000, 1116800, 2.5, -3 },
		// Sur la piste abimee : le sol le plus detaille du jeu.
		{ TEXT("11_roule_piste"), 0, 2611800, 1116409, 2611800, 1116309, 1.7, -9 },
		// Les deux sentiers de la zone d'essai.
		{ TEXT("12_roule_sentier"), 0, 2611848, 1115168, 2611858, 1115064, 1.7, -9 }, { TEXT("13_roule_pierrier"), 0, 2611764, 1115118, 2611768, 1115040, 1.7, -9 } };
	static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	if (StepTime < Mark) { return false; }
	while (Sub == 0 && Point < static_cast<int32>(UE_ARRAY_COUNT(Views)) && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
	if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Views))) { return true; }
	const FView& V = Views[Point];
	if (Sub == 0)
	{
		if (AHUD* Screen = GetWorld()->GetFirstPlayerController()->GetHUD()) { Screen->bShowHUD = false; }
		FVector2D From, To;
		if (V.Alp > 0)
		{
			const AOffroadAlp::FAlp& A = AOffroadAlp::Get(GetWorld())->List()[V.Alp];
			AOffroadLink::Get(GetWorld())->PlaceJeep(A.Piste.X, A.Piste.Y);
			From = A.At + FVector2D(V.East, V.North).GetRotated(A.Yaw);
			To = A.At + FVector2D(V.ToEast, V.ToNorth).GetRotated(A.Yaw);
		}
		else
		{
			From = FVector2D(World::SouthOf(V.North), World::WestOf(V.East));
			To = FVector2D(World::SouthOf(V.ToNorth), World::WestOf(V.ToEast));
		}
		Terrain->Prepare(From.X, From.Y);
		Player->SetFlying(true);
		Player->SetActorLocation(AOffroadTerrain::OnGround(From.X, From.Y, V.UpM * 100.0), false, nullptr, ETeleportType::ResetPhysics);
		Player->GetController()->SetControlRotation(FRotator(V.Pitch, FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X)), 0));
		Mark = StepTime + 5.0;
		Noted = FPlatformTime::Seconds();
		Sub = 1;
		return false;
	}
	if (Sub == 1)
	{
		TActorIterator<AOffroadHorizon> Horizon(GetWorld());
		TActorIterator<AOffroadForest> Forest(GetWorld());
		TActorIterator<AOffroadScree> Scree(GetWorld());
		TActorIterator<AOffroadMeadow> Meadow(GetWorld());
		const bool bCalm = Terrain->GetView()->IsComplete() && Horizon->WaitingCount() == 0 && Forest->IsComplete() && Scree->IsComplete() && (!Meadow || Meadow->IsComplete());
		if (!bCalm && FPlatformTime::Seconds() - Noted < 40.0) { return false; }
		Check(bCalm, FString::Printf(TEXT("%s : tout est affiche (%.0f s, %d arbres, %d pierres)"), V.Name, FPlatformTime::Seconds() - Noted, Forest->TreeCount(), Scree->StoneCount()));
		int32 Scans = 0, Both = 0;
		const int32 Wrong = Forest->WrongCount(Scans, Both);
		Check(Wrong == 0, FString::Printf(TEXT("%s : chaque sapin est dessine comme il faut (%d mal, %d scans, %d en fondu)"), V.Name, Wrong, Scans, Both));
		// Le temps que l'eclairage se pose.
		Mark = StepTime + 3.0;
		Sub = 2;
		return false;
	}
	if (Sub == 2)
	{
		// Puis trois secondes de mesure. Avec -OffroadViteMesure seulement : ailleurs, la cadence est bridee.
		static TArray<double> Frames;
		static double Card = 0.0, Game = 0.0, Draw = 0.0;
		static const bool bMeasure = FParse::Param(FCommandLine::Get(), TEXT("OffroadViteMesure"));
		const double Now = FPlatformTime::Seconds();
		if (Frames.IsEmpty()) { Noted = Now; Card = Game = Draw = 0.0; }
		Frames.Add(FApp::GetDeltaTime() * 1000.0);
		Card += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
		Draw += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		if (bMeasure && Point >= 8)
		{
			const FVector2D Way = FVector2D(World::SouthOf(V.ToNorth) - World::SouthOf(V.North), World::WestOf(V.ToEast) - World::WestOf(V.East)).GetSafeNormal() * 20.0 * (Now - Noted);
			Player->SetActorLocation(AOffroadTerrain::OnGround(World::SouthOf(V.North) + Way.X, World::WestOf(V.East) + Way.Y, V.UpM * 100.0), false, nullptr, ETeleportType::TeleportPhysics);
		}
		// Le detail du temps de la carte graphique, dans le journal : -OffroadProfil.
		static const bool bProfile = FParse::Param(FCommandLine::Get(), TEXT("OffroadProfil"));
		static bool bProfiled = false;
		if (bProfile && !bProfiled && Now - Noted > 2.0) { bProfiled = true; GEngine->Exec(GetWorld(), TEXT("r.ProfileGPU.ShowUI 0")); GEngine->Exec(GetWorld(), TEXT("ProfileGPU")); }
		if (bMeasure && Now - Noted < (Point >= 8 ? 12.0 : 3.0)) { return false; }
		const int32 Count = Frames.Num();
		double Whole = 0.0;
		for (const double One : Frames) { Whole += One; }
		Frames.Sort();
		FIntPoint Size = FIntPoint::ZeroValue;
		if (GEngine->GameViewport && GEngine->GameViewport->Viewport) { Size = GEngine->GameViewport->Viewport->GetSizeXY(); }
		UE_LOG(LogTemp, Display, TEXT("ESSAI : %dx%d %s : %.0f images par seconde, 1 %% les plus lentes %.0f, la pire %.0f ms (carte %.1f ms, jeu %.1f ms, dessin %.1f ms)"), Size.X, Size.Y, V.Name, 1000.0 * Count / Whole, 1000.0 / Frames[Count * 99 / 100], Frames.Last(), Card / Count, Game / Count, Draw / Count);
		Frames.Reset();
		if (Point >= 8)
		{
			int32 Scans = 0, Both = 0;
			const int32 Wrong = TActorIterator<AOffroadForest>(GetWorld())->WrongCount(Scans, Both);
			Check(Wrong == 0, FString::Printf(TEXT("%s : apres avoir roule, chaque sapin est dessine comme il faut (%d mal, %d scans, %d en fondu)"), V.Name, Wrong, Scans, Both));
			Mark = StepTime;
			Sub = 3;
			return false;
		}
		Shot(*FString::Printf(TEXT("style_%s_%s"), OffroadStyle::IsToon() ? TEXT("cartoon") : OffroadStyle::IsReal() ? TEXT("realiste") : TEXT("photo"), V.Name));
		Mark = StepTime + 0.7;
		Sub = 3;
		return false;
	}
	Sub = 0;
	++Point;
	return false;
}
