// Partie « pieces » : la place d'exposition, prendre et monter une piece, les chaines. Avec -Images, les memes vues a chaque fois. -OffroadViews=1,4 n'en fait que certaines.
#include "OffroadAutoTest.h"

#include "Algo/Reverse.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGarage.h"
#include "OffroadGroundView.h"
#include "OffroadJeepPawn.h"
#include "OffroadPartShapes.h"
#include "OffroadShowroom.h"
#include "OffroadSim/World.h"
#include "OffroadTerrain.h"

using namespace offroad;

bool AOffroadAutoTest::RunParts()
{
	AOffroadShowroom* Show = AOffroadShowroom::Get(GetWorld());
	if (StepTime < Mark) { return false; }
	Mark = StepTime + 0.3;
	const auto Find = [Show](const char* Id, double Condition, bool bEngine)
	{
		return Show->GetExhibits().IndexOfByPredicate([&](const AOffroadShowroom::FExhibit& E) { return E.Spec->Id == Id && E.Condition == Condition && E.bEngine == bEngine; });
	};
	const auto Visit = [&](int32 Index) { const FVector At = Show->Where(Index); StandAt(At + FVector(0, 130, 0), At + FVector(0, 0, 0.5 * Show->GetExhibits()[Index].Size.Z)); };
	const auto Mount = [this](Slot Where)
	{
		for (const FWorkPoint& P : Player->CollectWorkPoints()) { if (!P.bOnStand && P.Kind == FWorkPoint::EKind::JeepSlot && P.Index == static_cast<int32>(Where)) { return Player->WorkOn(P) == WorkResult::Ok; } }
		return false;
	};
	static int32 Chosen = -1;
	switch (Sub++)
	{
	case 0: Mark = StepTime + 2.0; return false;
	case 1:
	{
		Check(Show != nullptr, TEXT("la place des pieces existe"));
		if (!Show) { return true; }
		const double Start = FPlatformTime::Seconds();
		Show->Finish();
		// --- Le terrain
		double Low = 1.0e9, High = -1.0e9, Steep = 0.0;
		for (double X = show::MinX; X <= show::MaxX; X += 1.0) { for (double Y = show::MinY; Y <= show::MaxY; Y += 1.0) { const double H = AOffroadTerrain::HeightM(X, Y); Low = FMath::Min(Low, H); High = FMath::Max(High, H); } }
		for (double X = show::MinX; X <= show::MaxX; X += 2.0) { for (double Y = show::MinY - 14.0; Y < show::MinY; Y += 1.0) { Steep = FMath::Max(Steep, FMath::Abs(AOffroadTerrain::HeightM(X, Y) - AOffroadTerrain::HeightM(X, Y + 1.0))); } }
		Check(High - Low < 0.12 && FMath::Abs(Low) < 0.12, FString::Printf(TEXT("la place est plate, au niveau de la cour (%.0f cm d'ecart), talus derriere a %.0f degres"), (High - Low) * 100.0, FMath::RadiansToDegrees(FMath::Atan(Steep))));
		// --- Tout y est
		FString Missing, Close, Flat;
		int32 Good = 0, Used = 0;
		const TArray<AOffroadShowroom::FExhibit>& All = Show->GetExhibits();
		for (const ItemSpec& S : Catalogue())
		{
			if (!OffroadPartShapes::Draws(S)) { continue; }
			const int32 As = Find(S.Id.c_str(), 1.0, S.Kind == ItemKind::EngineBlock);
			Good += As >= 0 ? 1 : 0;
			if (As < 0) { Missing += FString(UTF8_TO_TCHAR(S.Id.c_str())) + TEXT(" "); }
			if (StatLines(S).empty()) { Flat += FString(UTF8_TO_TCHAR(S.Id.c_str())) + TEXT(" "); }
		}
		for (int32 I = 0; I < All.Num(); ++I)
		{
			Used += All[I].Condition < 0.7 ? 1 : 0;
			if (All[I].Size.GetMin() < 1.0 || All[I].Size.GetMax() > 220.0) { Flat += FString(UTF8_TO_TCHAR(All[I].Spec->Id.c_str())) + TEXT(" "); }
			for (int32 J = 0; J < I; ++J)
			{
				const FVector Gap = (All[I].Spot - All[J].Spot).GetAbs() - 0.5 * (All[I].Size + All[J].Size);
				if (Gap.X < 2.0 && Gap.Y < 2.0) { Close += FString::Printf(TEXT("%s/%s "), UTF8_TO_TCHAR(All[I].Spec->Id.c_str()), UTF8_TO_TCHAR(All[J].Spec->Id.c_str())); }
			}
		}
		Check(Missing.IsEmpty() && Used > 25, FString::Printf(TEXT("%d pieces differentes et %d usees, toutes exposees%s%s, pretes en %.1f s"), Good, Used, Missing.IsEmpty() ? TEXT("") : TEXT(", sauf "), *Missing, FPlatformTime::Seconds() - Start));
		Check(Flat.IsEmpty(), FString::Printf(TEXT("chacune a sa taille et sa fiche %s"), *Flat));
		Check(Close.IsEmpty(), FString::Printf(TEXT("aucune n'en touche une autre %s"), *Close));
		// Chaque moteur tient sous le capot, dont le dessous est a 41 cm au milieu et l'origine du moteur a 9 cm.
		FString Tall;
		double Top = 0.0;
		for (const AOffroadShowroom::FExhibit& E : All)
		{
			if (!E.bEngine) { continue; }
			double High1 = 0.0;
			TArray<TObjectPtr<UStaticMeshComponent>> Made;
			OffroadPartShapes::AddEngine(Show, Show->GetRootComponent(), AOffroadShowroom::MakeEngine(*E.Spec, E.Condition), Made, &High1);
			for (UStaticMeshComponent* M : Made) { M->DestroyComponent(); }
			Top = FMath::Max(Top, High1);
			if (High1 > 32.0) { Tall += FString::Printf(TEXT("%s %.0f "), UTF8_TO_TCHAR(E.Spec->Id.c_str()), High1); }
		}
		Check(Tall.IsEmpty(), FString::Printf(TEXT("tous les moteurs tiennent sous le capot (%.0f cm) %s"), Top, *Tall));
		if (FApp::CanEverRender()) { Sub = 30; return false; }
		Chosen = Find("chaines_neige", 1.0, false);
		Visit(Chosen);
		return false;
	}
	case 2: Check(Player->Touching().What == AOffroadCharacter::ETouch::Show && Player->Touching().Uid == static_cast<uint32>(Chosen), TEXT("on vise les chaines de la place")); Key(EKeys::E); return false;
	case 3:
		Check(Player->Inventory.Hands && Player->Inventory.Hands->Spec->Id == "chaines_neige", TEXT("E met une chaine dans les mains"));
		// --- Au garage, sur la roue avant gauche, la jeep au sol
		StandAt(Jeep->WheelTop(0) + FVector(0, -120, 0), Jeep->WheelTop(0));
		return false;
	case 4:
	{
		const TArray<FWorkPoint> Seen = Player->VisibleWorkPoints();
		const int32 Aimed = Player->FindAimedPoint(Seen);
		Check(Aimed >= 0 && Seen[Aimed].Index == static_cast<int32>(Slot::ChainFL), TEXT("la chaine en main, on vise la roue pour l'y mettre"));
		Key(EKeys::R);
		return false;
	}
	case 5:
	{
		FScopeLock Lock(&Jeep->SimLock);
		Check(Jeep->Sim.IsChained(0) && !Jeep->Sim.IsChained(1) && !Player->Inventory.Hands, TEXT("R met la chaine sur cette roue seulement, sans cric ni outil"));
		return false;
	}
	case 6: Check(Jeep->PartMesh(Slot::ChainFL) && !Jeep->PartMesh(Slot::ChainFR), TEXT("on la voit sur la roue")); Key(EKeys::R); return false;
	case 7:
		Check(!Jeep->PartMesh(Slot::ChainFL) && Player->Inventory.Hands && Player->Inventory.Hands->Spec->Kind == ItemKind::Chain, TEXT("R la retire"));
		Visit(Chosen);
		return false;
	case 8: Key(EKeys::E); return false;
	case 9:
		Check(!Player->Inventory.Hands, TEXT("E la remet a sa place"));
		// --- Un moteur complet pour l'etabli
		Chosen = Find("bloc_v4_23_sport", 1.0, true);
		Visit(Chosen);
		return false;
	case 10: Key(EKeys::E); return false;
	case 11:
	{
		const EnginePeak Peak = Garage->Stand.Peak();
		Check(Garage->Stand.HasBlock() && Garage->Stand.BuildMap().Runs && Peak.PowerHp > 300.0, FString::Printf(TEXT("E pose le V4 sport complet sur l'etabli (%.0f ch)"), Peak.PowerHp));
		Chosen = Find("bloc_v8_62", 0.45, true);
		Visit(Chosen);
		return false;
	}
	case 12: Key(EKeys::E); return false;
	case 13: Check(Garage->Stand.Block()->Spec->Id == "bloc_v4_23_sport", TEXT("un deuxieme moteur ne remplace pas le premier sans prevenir")); Key(EKeys::E); return false;
	case 14:
	{
		Check(Garage->Stand.Block()->Spec->Id == "bloc_v8_62" && Garage->Stand.Block()->Condition < 0.5, TEXT("E encore une fois le remplace"));
		// --- Toutes les autres pieces sur la jeep, comme a l'atelier
		FScopeLock Lock(&Jeep->SimLock);
		Jeep->Sim = MakeSport();
		return false;
	}
	case 15:
	{
		int32 Seen = 0;
		for (int32 I = 1; I < SlotCount; ++I) { Seen += Jeep->PartMesh(static_cast<Slot>(I)) ? 1 : 0; }
		Check(Seen == SlotCount - 1 - WheelCount && Jeep->EnginePartCount() == 5, FString::Printf(TEXT("la jeep montre chaque piece montee (%d, et %d sur le moteur)"), Seen, Jeep->EnginePartCount()));
		Check(Jeep->Sim.GearCount() == 6, TEXT("la boite sport a six rapports"));
		// La roue au cric : on retire la roue, puis le frein.
		Player->Inventory.Hands.reset();
		StandAt(Jeep->WheelTop(0) + FVector(0, -120, 0), Jeep->WheelTop(0));
		Jeep->OnLoadChanged();
		Player->UseJack();
		Mark = StepTime + 3.0;
		return false;
	}
	case 16:
	{
		const bool bBlocked = Mount(Slot::BrakeFL);
		const bool bWheel = Mount(Slot::WheelFL);
		Player->Inventory.Hands.reset();
		const bool bBrake = Mount(Slot::BrakeFL);
		Check(!bBlocked && bWheel && bBrake && Player->Inventory.Hands && Player->Inventory.Hands->Spec->Id == "frein_sport", TEXT("au cric : la roue d'abord, puis le frein"));
		const bool bBack = Mount(Slot::BrakeFL);
		Player->Inventory.Hands = MakeItem("roue_rallye");
		Check(bBack && Mount(Slot::WheelFL), TEXT("et tout se remonte, avec un pneu de rallye"));
		return true;
	}

	// --- Images
	case 30:
		if (AHUD* Screen = GetWorld()->GetFirstPlayerController()->GetHUD()) { Screen->bShowHUD = false; }
		Terrain->Prepare(14, -12);
		Player->SetFlying(true);
		Noted = FPlatformTime::Seconds();
		Mark = StepTime + 4.0;
		return false;
	case 31:
		if (!(Terrain->GetView()->IsComplete() && TActorIterator<AOffroadForest>(GetWorld())->IsComplete()) && FPlatformTime::Seconds() - Noted < 40.0) { Sub = 31; }
		return false;
	case 32: return ShootParts();
	case 33:
	{

		Shot(*FString::Printf(TEXT("pieces_%d"), Point + 1));
		++Point;
		Mark = StepTime + 0.4;
		Sub = 32;
		return false;
	}
	default: return true;
	}
}

// La meilleure piece partout.
offroad::Jeep AOffroadAutoTest::MakeSport()
{
	offroad::Jeep Car = offroad::Jeep::MakeStarter();
	const WorkContext Shop{ true, true, true, -1 };
	std::optional<Item> Hand;
	// Du dehors vers le dedans, puis l'inverse.
	TArray<Slot> Order;
	for (int32 W = 0; W < WheelCount; ++W) { for (const Slot S : { WheelSlot(W), BrakeSlot(W), DamperSlot(W), SpringSlot(W) }) { Order.Add(S); } }
	Order.Append({ Slot::FrontShaft, Slot::RearShaft, Slot::FrontAxle, Slot::RearAxle, Slot::TransferCase, Slot::Gearbox, Slot::Radiator });
	for (const Slot S : Order) { Hand.reset(); Car.Remove(S, Hand, Shop); }
	Algo::Reverse(Order);
	for (const Slot S : Order)
	{
		const char* Id = nullptr;
		switch (S)
		{
		case Slot::FrontShaft: Id = "arbre_avant_sport"; break;
		case Slot::RearShaft: Id = "arbre_arriere_sport"; break;
		case Slot::FrontAxle: Id = "pont_avant_sport"; break;
		case Slot::RearAxle: Id = "pont_arriere_sport"; break;
		case Slot::TransferCase: Id = "transfert_sport"; break;
		case Slot::Gearbox: Id = "boite_sport"; break;
		case Slot::Radiator: Id = "radiateur_sport"; break;
		default: Id = S >= Slot::BrakeFL ? "frein_sport" : S >= Slot::WheelFL ? "roue_rallye" : S >= Slot::DamperFL ? "amortisseur_sport" : "ressort_sport"; break;
		}
		Hand = MakeItem(Id);
		Car.Install(S, Hand, Shop);
	}
	Car.Motor = AOffroadShowroom::MakeEngine(*FindSpec("bloc_v4_16_sport"), 1.0);
	return Car;
}

bool AOffroadAutoTest::ShootParts()
{
	// Dans la place, en cm : l'oeil et ce qu'il regarde. Car : dans le repere de la jeep. Setup : 1 sport, 2 usee avec chaines, 4 capot ouvert, 8 sur le pont, 16 culasse retiree a l'etabli.
	struct FView { FVector Eye, At; float Fov; bool bCar; int32 Setup; };
	static const FView Views[] = {
		{ FVector(1400, -350, 420), FVector(1400, -1500, 0), 90, false, 0 },          // 1 la place depuis la cour
		{ FVector(-500, -400, 700), FVector(1500, -1700, 0), 62, false, 0 },           // 2 d'en haut
		{ FVector(430, -830, 155), FVector(430, -1180, 35), 75, false, 0 },            // 3 a 6 le rang du fond de la cour, de gauche a droite
		{ FVector(1050, -830, 155), FVector(1050, -1180, 35), 75, false, 0 },
		{ FVector(1700, -830, 155), FVector(1700, -1180, 35), 75, false, 0 },
		{ FVector(2400, -830, 155), FVector(2400, -1180, 35), 75, false, 0 },
		{ FVector(430, -1520, 155), FVector(430, -1870, 35), 75, false, 0 },           // 7 a 10 le rang contre le talus
		{ FVector(1050, -1520, 155), FVector(1050, -1870, 35), 75, false, 0 },
		{ FVector(1700, -1520, 155), FVector(1700, -1870, 35), 75, false, 0 },
		{ FVector(2400, -1520, 155), FVector(2400, -1870, 35), 75, false, 0 },
		{ FVector(430, -150, 150), FVector(95, 0, 5), 42, true, 4 },                   // 11 sous le capot, d'origine
		{ FVector(430, -150, 150), FVector(95, 0, 5), 42, true, 5 },                   // 12 sous le capot, sport
		{ FVector(330, -330, 10), FVector(90, -40, -25), 40, true, 1 },                // 13 roue, frein et ressort sport
		{ FVector(330, -330, 10), FVector(90, -40, -25), 40, true, 2 },                // 14 les chaines
		{ FVector(260, -260, -115), FVector(20, 0, -25), 55, true, 9 },                // 15 dessous, sport
		{ FVector(-260, -260, -115), FVector(-20, 0, -25), 55, true, 8 },              // 16 dessous, d'origine
		{ FVector(330, 100, 190), FVector(150, 330, 105), 45, false, 16 },             // 17 l'etabli
		{ FVector(-12, -34, 78), FVector(90, -28, 60), 85, true, 1 } };                // 18 a la place du conducteur
	static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	static int32 Was = 0;
	while (Point < static_cast<int32>(UE_ARRAY_COUNT(Views)) && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
	// 19 : la fiche d'une piece, comme le joueur la voit. 20 : la piece dans les mains.
	if (Point == 18 || Point == 19)
	{
		const AOffroadShowroom* Show = AOffroadShowroom::Get(GetWorld());
		const int32 Seen = Show->GetExhibits().IndexOfByPredicate([&](const AOffroadShowroom::FExhibit& E) { return E.Spec->Id == (Point == 18 ? "bloc_v8_47_sport" : "ressort_long") && E.bEngine == (Point == 18); });
		APlayerController* Eyes = GetWorld()->GetFirstPlayerController();
		Player->SetFlying(false);
		Eyes->SetViewTarget(Player);
		Eyes->GetHUD()->bShowHUD = true;
		if (Point == 19) { Player->Inventory.Hands = MakeItem("roue_cloutee"); }
		const FVector At = Show->Where(FMath::Max(Seen, 0));
		StandAt(At + FVector(0, 130, 0), At + FVector(0, 0, 25));
		Mark = StepTime + 2.0;
		return false;
	}
	if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Views))) { return true; }
	const FView& V = Views[Point];
	if (V.Setup != Was)
	{
		{
			FScopeLock Lock(&Jeep->SimLock);
			Jeep->Sim = V.Setup & 1 ? MakeSport() : offroad::Jeep::MakeStarter();
			if (V.Setup & 2)
			{
				for (int32 W = 0; W < WheelCount; ++W) { std::optional<Item> Hand = MakeItem(W < 2 ? "chaines_neige" : "chaines_renforcees"); Jeep->Sim.Install(ChainSlot(W), Hand, WorkContext()); }
				for (const Slot S : { Slot::SpringFL, Slot::DamperFL, Slot::BrakeFL }) { Jeep->Sim.SetCondition(S, 0.3); }
			}
		}
		Jeep->OnLoadChanged();
		Jeep->SetHoodOpen((V.Setup & 4) != 0);
		if ((V.Setup & 8) != 0 && !Jeep->IsOnLift()) { Jeep->RaiseOnLift(); }
		if (V.Setup & 16)
		{
			Garage->Stand = AOffroadShowroom::MakeEngine(*FindSpec("bloc_v6_28_sport"), 1.0);
			std::optional<Item> Hand;
			Garage->Stand.Remove(EngineSlot::Intake, Hand, WorkContext{ true, true, true, -1 });
			Hand.reset();
			Garage->Stand.Remove(EngineSlot::Head, Hand, WorkContext{ true, true, true, -1 });
		}
		Was = V.Setup;
		Mark = StepTime + (V.Setup & 8 ? 6.0 : 3.0);
		Sub = 32;
		return false;
	}
	static TWeakObjectPtr<ACameraActor> Lens;
	if (!Lens.IsValid())
	{
		Lens = GetWorld()->SpawnActor<ACameraActor>();
		Lens->GetCameraComponent()->SetConstraintAspectRatio(false);
		Lens->GetCameraComponent()->PostProcessSettings = Player->GetCamera()->PostProcessSettings;
		GetWorld()->GetFirstPlayerController()->SetViewTarget(Lens.Get());
	}
	const FTransform From = V.bCar ? FTransform(Jeep->GetActorQuat(), Jeep->GetActorLocation()) : FTransform(AOffroadShowroom::Get(GetWorld())->GetActorLocation());
	const FVector Eye = From.TransformPosition(V.Eye), At = From.TransformPosition(V.At);
	Lens->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
	Lens->GetCameraComponent()->SetFieldOfView(V.Fov);
	Mark = StepTime + 1.6;
	return false;
}
