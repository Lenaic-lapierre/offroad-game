// Partie « voiture » : des images de la carrosserie, prises comme un photographe. -OffroadViews=1,4 n'en fait que certaines.
#include "OffroadAutoTest.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "OffroadAlp.h"
#include "OffroadBodywork.h"
#include "OffroadBodyworkShapes.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHUD.h"
#include "OffroadJeepPawn.h"
#include "OffroadLamps.h"
#include "OffroadLink.h"
#include "OffroadTerrain.h"

using namespace offroad;

bool AOffroadAutoTest::RunBodywork(float DeltaSeconds)
{
	// Dans le repere de la jeep, en cm. Open : 1 capot, 2 portieres, 4 porte arriere, 8 phares.
	struct FView { const TCHAR* Name; FVector Eye, At; float Fov; int32 Open; };
	static const FView Views[] = {
		{ TEXT("1_avant"), FVector(900, 0, 40), FVector(0, 0, 18), 26, 0 },
		{ TEXT("2_cote"), FVector(-6, -1050, 30), FVector(-6, 0, 18), 27, 0 },
		{ TEXT("3_arriere"), FVector(-900, 0, 45), FVector(0, 0, 18), 26, 0 },
		{ TEXT("4_trois_quarts"), FVector(700, -560, 105), FVector(5, 0, 10), 29, 0 },
		{ TEXT("5_trois_quarts_arriere"), FVector(-690, 560, 130), FVector(-15, 0, 10), 29, 0 },
		{ TEXT("6_conducteur"), FVector(-12, -34, 78), FVector(90, -28, 60), 85, 0 },
		{ TEXT("7_ouverte"), FVector(-620, -600, 190), FVector(-10, 0, 20), 33, 7 },
		{ TEXT("8_capot"), FVector(420, -260, 150), FVector(90, 0, 15), 40, 1 },
		{ TEXT("9_face_pres"), FVector(330, -130, 45), FVector(150, -12, 8), 40, 8 },
		{ TEXT("10_interieur"), FVector(-6, -160, 86), FVector(0, 0, 32), 60, 2 },
		{ TEXT("11_roue"), FVector(190, -260, 0), FVector(100, -70, -20), 36, 0 },
		{ TEXT("12_dessus"), FVector(260, -230, 480), FVector(-5, 0, 40), 36, 0 },
		{ TEXT("13_passager"), FVector(-12, 34, 78), FVector(40, -30, 45), 85, 0 } };
	static const TArray<FString> Only = [] { FString List; TArray<FString> Some; if (FParse::Value(FCommandLine::Get(), TEXT("OffroadViews="), List, false)) { List.ParseIntoArray(Some, TEXT(",")); } return Some; }();
	UOffroadBodywork* Body = Jeep->GetBodywork();
	if (!FApp::CanEverRender())
	{
		// Sans image : seulement le dessin, pour Tools/dessine-jeep.sh.
		Check(OffroadBodyworkShapes::Export(FPaths::ProjectSavedDir() / TEXT("jeep.dessin")), TEXT("le dessin de la jeep est ecrit"));
		return true;
	}
	const FView* Now = Sub > 1 && Point < static_cast<int32>(UE_ARRAY_COUNT(Views)) ? &Views[Point] : nullptr;
	if (Now && (Now->Open & 4)) { Body->OpenTailgate(); }   // a chaque image : le joueur la refermerait
	if (Now && (Now->Open & 2)) { Body->OpenDoor(1); Body->OpenDoor(2); }
	if (StepTime < Mark) { return false; }
	switch (Sub)
	{
	case 0:
	{
		if (AHUD* Screen = GetWorld()->GetFirstPlayerController()->GetHUD()) { Screen->bShowHUD = false; }
		const AOffroadAlp::FAlp& A = AOffroadAlp::Get(GetWorld())->List()[4];
		AOffroadLink::Get(GetWorld())->PlaceJeep(A.Piste.X, A.Piste.Y);
		// -OffroadTeinte=5 : une autre couleur ; -OffroadMate.
		int32 Tint = 0;
		FParse::Value(FCommandLine::Get(), TEXT("OffroadTeinte="), Tint);
		FJeepPaint Paint;
		Paint.Set(FJeepPaint::WholeCar, { static_cast<uint8>(FMath::Clamp(Tint, 0, FJeepPaint::Tints().Num() - 1)), FParse::Param(FCommandLine::Get(), TEXT("OffroadMate")) });
		if (FParse::Param(FCommandLine::Get(), TEXT("OffroadArlequin"))) { for (int32 I = 0; I < FJeepPaint::Panels; ++I) { Paint.Set(static_cast<uint8>(I), { static_cast<uint8>(I % FJeepPaint::Tints().Num()), I % 2 == 1 }); } }
		Body->SetPaint(Paint);
		Terrain->Prepare(A.Piste.X, A.Piste.Y);
		Player->SetFlying(true);
		Noted = FPlatformTime::Seconds();
		Mark = StepTime + 4.0;
		Sub = 1;
		return false;
	}
	case 1:
		if (!(Terrain->GetView()->IsComplete() && TActorIterator<AOffroadForest>(GetWorld())->IsComplete()) && FPlatformTime::Seconds() - Noted < 40.0) { return false; }
		Sub = 2;
		return false;
	case 2:
	{
		while (Point < static_cast<int32>(UE_ARRAY_COUNT(Views)) && Only.Num() > 0 && !Only.Contains(FString::FromInt(Point + 1))) { ++Point; }
		if (Point >= static_cast<int32>(UE_ARRAY_COUNT(Views))) { return true; }
		const FView& V = Views[Point];
		const FTransform Car(Jeep->GetActorQuat(), Jeep->GetActorLocation());
		const FVector Eye = Car.TransformPosition(V.Eye), At = Car.TransformPosition(V.At);
		// Une camera a part : l'oeil d'un joueur ne peut pas entrer dans la jeep.
		static TWeakObjectPtr<ACameraActor> Lens;
		if (!Lens.IsValid())
		{
			Lens = GetWorld()->SpawnActor<ACameraActor>();
			Lens->GetCameraComponent()->SetConstraintAspectRatio(false);
			Lens->GetCameraComponent()->PostProcessSettings = Player->GetCamera()->PostProcessSettings;
			GetWorld()->GetFirstPlayerController()->SetViewTarget(Lens.Get());
		}
		Lens->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
		Lens->GetCameraComponent()->SetFieldOfView(V.Fov);
		Jeep->SetHoodOpen((V.Open & 1) != 0);
		if (((V.Open & 8) != 0) != Jeep->GetLamps()->IsLit()) { Jeep->ToggleLamps(); }
		Mark = StepTime + (V.Open != 0 ? 2.6 : 1.6);
		Sub = 3;
		return false;
	}
	case 3:
		Shot(*FString::Printf(TEXT("voiture_%s"), Views[Point].Name));
		Mark = StepTime + 0.4;
		Sub = 4;
		return false;
	default:
		++Point;
		Sub = 2;
		return false;
	}
}

// Partie « peinture » : au clavier, a l'atelier. Une piece, toute la voiture, puis les portes qui s'ouvrent.
bool AOffroadAutoTest::RunPaint()
{
	if (StepTime < Mark) { return false; }
	Mark = StepTime + 0.25;
	UOffroadBodywork* Body = Jeep->GetBodywork();
	AOffroadHUD* Screen = Cast<AOffroadHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
	const auto At = [this](double X, double Y, double Z = 0.0) { return Jeep->GetActorTransform().TransformPosition(FVector(X, Y, Z)); };
	const auto Of = [Body](EPanel Panel) { return Body->GetPaint().Of[static_cast<int32>(Panel)]; };
	// D'ou l'on se tient, et ou l'on regarde, pour viser chaque piece.
	struct FAim { EPanel Panel; FVector From, To; };
	static const FAim Aims[] = {
		{ EPanel::Tub, FVector(-65, -240, 0), FVector(-65, -69, 20) }, { EPanel::Hood, FVector(235, -70, 0), FVector(110, 0, 41) }, { EPanel::DoorLeft, FVector(-9, -240, 0), FVector(-9, -66, 20) },
		{ EPanel::DoorRight, FVector(-9, 240, 0), FVector(-9, 66, 20) }, { EPanel::Grille, FVector(330, 0, 0), FVector(168, 0, 15) }, { EPanel::FenderFrontLeft, FVector(120, -240, 0), FVector(120, -80, 20) },
		{ EPanel::FenderFrontRight, FVector(120, 240, 0), FVector(120, 80, 20) }, { EPanel::FenderRearLeft, FVector(-120, -240, 0), FVector(-120, -80, 20) }, { EPanel::FenderRearRight, FVector(-120, 240, 0), FVector(-120, 80, 20) },
		{ EPanel::Tailgate, FVector(-330, 0, 0), FVector(-180, 0, 20) }, { EPanel::Roof, FVector(-120, -240, 0), FVector(-120, -62, 75) } };
	static_assert(UE_ARRAY_COUNT(Aims) == FJeepPaint::Panels);
	switch (Sub++)
	{
	case 0: Mark = StepTime + 2.5; return false;
	case 1:
		Check(Body->GetPaint() == FJeepPaint(), TEXT("au depart, tout est vert fonce brillant"));
		Player->SetActorLocation(FVector(4000, 4000, 200), false, nullptr, ETeleportType::ResetPhysics);
		Key(EKeys::P);
		return false;
	case 2: Check(!Player->IsPainting(), TEXT("loin de l'atelier, P ne sort pas le pistolet")); StandAt(At(-9, -240), At(-9, -66, 20)); return false;
	case 3: Check(Player->InWorkshop(), TEXT("a l'atelier, a cote de la portiere")); Key(EKeys::P); return false;
	case 4:
	{
		Check(Player->IsPainting(), TEXT("P ouvre le nuancier"));
		FString Wrong;
		for (const FAim& Aim : Aims)
		{
			const FTransform Car = Jeep->GetActorTransform();
			StandAt(Car.TransformPosition(Aim.From), Car.TransformPosition(Aim.To));
			LookAt(Car.TransformPosition(Aim.To));
			const FVector Eye = Player->GetCamera()->GetComponentLocation();
			const int32 Seen = Body->Aimed(Car.InverseTransformPosition(Eye), Car.InverseTransformVector(Car.TransformPosition(Aim.To) - Eye));
			if (Seen != static_cast<int32>(Aim.Panel)) { Wrong += FString::Printf(TEXT(" %s au lieu de %s ;"), Seen < 0 ? TEXT("rien") : FJeepPaint::PanelName(Seen), FJeepPaint::PanelName(static_cast<int32>(Aim.Panel))); }
		}
		Check(Wrong.IsEmpty(), FString::Printf(TEXT("les onze pieces se visent une par une%s"), *Wrong));
		StandAt(At(-9, -240), At(-9, -66, 20));
		for (int32 I = 0; I < 5; ++I) { Key(EKeys::MouseScrollUp); }
		return false;
	}
	case 5: Check(Player->GetBrush() == FJeepPaint::FCoat{ 5, false }, TEXT("cinq crans de molette : rouge")); LookAt(At(-9, -66, 20)); return false;
	case 6: Key(EKeys::E); return false;
	case 7:
	{
		Shot(TEXT("peinture"));
		FJeepPaint Wanted;
		Wanted.Set(static_cast<uint8>(EPanel::DoorLeft), { 5, false });
		Check(Body->GetPaint() == Wanted && !Player->IsAboard(), TEXT("E peint la portiere visee, elle seule, sans monter a bord"));
		for (int32 I = 0; I < 6; ++I) { Key(EKeys::MouseScrollDown); }
		Key(EKeys::B);
		return false;
	}
	case 8: Check(Player->GetBrush() == FJeepPaint::FCoat{ 9, true }, TEXT("la molette fait le tour, B rend mat")); Key(EKeys::T); return false;
	case 9:
	{
		FJeepPaint Wanted;
		Wanted.Set(FJeepPaint::WholeCar, { 9, true });
		Check(Body->GetPaint() == Wanted, TEXT("T peint toute la voiture en kaki mat"));
		FJeepPaint Again;
		const TArray<uint8> Bytes = Wanted.Write();
		Check(Again.Read(Bytes.GetData(), Bytes.Num()) && Again == Wanted && !Again.Read(Bytes.GetData(), 3) && Again == Wanted, TEXT("les couleurs s'ecrivent et se relisent, et un morceau abime ne change rien"));
		Key(EKeys::Escape);
		return false;
	}
	case 10: Check(!Player->IsPainting(), TEXT("Echap range le pistolet")); Key(EKeys::E); Mark = StepTime + 0.5; return false;
	case 11:
		Check(Player->IsAboard() && Body->GetDoorAngle(1) > 20.0 && Body->GetDoorAngle(2) < 1.0, FString::Printf(TEXT("E monte a bord, et sa portiere s'ouvre (%.0f degres)"), Body->GetDoorAngle(1)));
		Mark = StepTime + 2.0;
		return false;
	case 12: Check(Body->GetDoorAngle(1) < 0.5, TEXT("puis se referme")); Player->LeaveJeep(); Mark = StepTime + 2.0; return false;
	case 13: StandAt(At(-270, 0), Jeep->TrunkLocation()); return false;
	case 14: Key(EKeys::E); Mark = StepTime + 1.5; return false;
	case 15: Check(Screen && Screen->IsTrunkOpen() && Body->GetTailgateAngle() > 80.0, FString::Printf(TEXT("ouvrir le coffre ouvre la porte arriere (%.0f degres)"), Body->GetTailgateAngle())); Key(EKeys::E); Mark = StepTime + 2.0; return false;
	case 16: Check(Body->GetTailgateAngle() < 0.5, TEXT("et le fermer la referme")); return false;
	default: return true;
	}
}
