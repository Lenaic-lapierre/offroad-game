#include "OffroadHUD.h"

#include "CanvasItem.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ScopeLock.h"
#include "OffroadCharacter.h"
#include "OffroadItemActor.h"
#include "OffroadGarage.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadPanel.h"
#include "OffroadSave.h"
#include "OffroadSession.h"
#include "OffroadPartShapes.h"
#include "OffroadShapes.h"
#include "OffroadShowroom.h"
#include "OffroadSoundscape.h"
#include "OffroadTerrain.h"

using namespace offroad;
using OffroadShapes::ToF;

namespace
{
	const FLinearColor Back(0.015f, 0.018f, 0.016f, 0.80f);
	const FLinearColor Line(0.55f, 0.55f, 0.48f, 0.55f);
	const FLinearColor Ink(0.92f, 0.90f, 0.82f);
	const FLinearColor Dim(0.55f, 0.55f, 0.50f);
	const FLinearColor Warm(1.00f, 0.62f, 0.18f);
	const FLinearColor Bad(1.00f, 0.25f, 0.15f);
	const FLinearColor Good(0.45f, 0.85f, 0.40f);

	FLinearColor StateColor(const PartReport& Report)
	{
		if (Report.Missing) { return Dim; }
		if (Report.State == "Crevé" || Report.Condition < 0.40) { return Bad; }
		return Report.Condition < 0.85 ? Warm : Good;
	}
}

void AOffroadHUD::Panel(double X, double Y, double W, double H, const FLinearColor& Color)
{
	FCanvasTileItem Tile(FVector2D(X, Y), FVector2D(W, H), Color);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
}

void AOffroadHUD::Frame(double X, double Y, double W, double H, const FLinearColor& Color)
{
	FCanvasBoxItem Item(FVector2D(X, Y), FVector2D(W, H));
	Item.SetColor(Color);
	Canvas->DrawItem(Item);
}

void AOffroadHUD::Text(const FString& Value, double X, double Y, const FLinearColor& Color, int32 Size, bool bCenter)
{
	// Le canevas exige une vraie police du moteur.
	if (!Font) { Font = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto")); }
	FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(Value), FSlateFontInfo(Font, Size, TEXT("Regular")), Color);
	Item.bCentreX = bCenter;
	Item.EnableShadow(FLinearColor(0, 0, 0, 0.7f));
	Canvas->DrawItem(Item);
}

void AOffroadHUD::DrawHUD()
{
	Super::DrawHUD();
	AOffroadCharacter* Walker = Cast<AOffroadCharacter>(GetOwningPawn());
	if (!Walker || !Walker->Jeep || !Walker->Terrain) { return; }
	for (const FString& Message : Walker->Jeep->TakeMessages()) { Walker->Say(Message); }

	if (!bOpen) { DrawFriends(*Walker); }
	if (Walker->IsAboard())
	{
		if (bOpen) { ToggleInventory(Walker); }
		if (Walker->Jeep->IsDrivenHere()) { DrawDriving(*Walker->Jeep); } else { DrawRiding(*Walker->Jeep); }
	}
	else if (bOpen) { DrawInventory(); }
	else { DrawOnFoot(*Walker); }
	DrawMessages(*Walker);
}

double AOffroadHUD::MiddleX() const
{
	const double Hidden = Settings && !bOpen ? SOffroadPanel::PanelWidth * Canvas->ClipY / 1080.0 : 0.0;
	return 0.5 * (Canvas->ClipX - Hidden);
}

void AOffroadHUD::DrawMessages(AOffroadCharacter& Player)
{
	const double Now = GetWorld()->GetTimeSeconds();
	Player.Messages.RemoveAll([Now](const AOffroadCharacter::FMessage& M) { return Now - M.Time > 5.0; });
	double Y = Canvas->ClipY * (bOpen ? 0.84 : 0.20);
	for (const auto& Message : Player.Messages)
	{
		Text(Message.Text, MiddleX(), Y, Ink, 16, true);
		Y += 28;
	}
}

// --- Conduite ---------------------------------------------------------------

void AOffroadHUD::DrawDriving(const AOffroadJeepPawn& Jeep)
{
	const double X = 28, Y = Canvas->ClipY - 196;
	Panel(X, Y, 392, 168, Back);

	FScopeLock Lock(&Jeep.SimLock);
	const offroad::Jeep& Sim = Jeep.Sim;
	const Controls& In = Jeep.Input;
	Text(FString::Printf(TEXT("%.0f km/h"), FMath::Abs(Jeep.SpeedMs()) * 3.6), X + 14, Y + 8, Ink, 24);
	Text(In.Gear < 0 ? FString(TEXT("R")) : FString::FromInt(In.Gear), X + 160, Y + 8, Warm, 24);
	Text(FString::Printf(TEXT("%.0f tr/min"), Sim.EngineRpm()), X + 200, Y + 10, Dim, 13);
	// Le voyant : rouge si l'on accelere contre le frein.
	if (In.Handbrake) { Text(In.Parked ? TEXT("(P) serré") : TEXT("(P)"), X + 312, Y + 10, In.Parked && In.Throttle > 0.2 ? Bad : Warm, 13); }
	const FString DownKey = AOffroadJeepPawn::ShiftDownKey().GetDisplayName().ToString();
	Text(TEXT("[E] rapport +"), X + 200, Y + 30, Jeep.IsOverRevving() ? Warm : Dim, 12);
	Text(FString::Printf(TEXT("[%s] rapport -"), *DownKey), X + 286, Y + 30, Jeep.IsLugging() ? Warm : Dim, 12);

	const bool bRear = Sim.RearDriven(In);
	const FString Drive = bRear ? TEXT("4x4") : (In.RearEngaged ? TEXT("4x4 : arbre arrière absent") : TEXT("Traction"));
	Text(FString::Printf(TEXT("[X] %s"), *Drive), X + 14, Y + 50, bRear ? Good : (In.RearEngaged ? Bad : Dim), 13);
	const bool bDark = Jeep.GetNight() > 0.4;
	Text(TEXT("[F] phares"), X + 312, Y + 50, In.Lamps ? Good : (bDark ? Warm : Dim), 13);
	Text(FString::Printf(TEXT("[L] Gamme %s"), In.LowRange ? TEXT("courte") : TEXT("longue")), X + 14, Y + 70, In.LowRange ? Good : Dim, 13);
	Text(FString::Printf(TEXT("[B] Différentiels %s"), In.LockFront ? TEXT("bloqués") : TEXT("libres")), X + 178, Y + 70, In.LockFront ? Good : Dim, 13);
	Text(FString::Printf(TEXT("[P] Pneus %.1f bar"), Sim.TyrePressureBar), X + 14, Y + 90, Sim.TyrePressureBar < 1.0 ? Good : Dim, 13);
	const double Temp = Sim.EngineTempC();
	Text(FString::Printf(TEXT("Moteur %.0f °C"), Temp), X + 178, Y + 90, Temp > 118.0 ? Bad : (Temp > 105.0 ? Warm : Dim), 13);
	Text(Jeep.GetHourText(), X + 334, Y + 90, Dim, 13);
	const MassProperties Mass = Sim.ComputeMass();
	const FRotator Tilt = Jeep.GetActorRotation();
	Text(FString::Printf(TEXT("%.0f kg   dévers %.0f° (bascule %.0f°)   pente %.0f°"), Mass.MassKg, FMath::Abs(Tilt.Roll), Mass.RolloverDeg(), Tilt.Pitch),
		X + 14, Y + 116, FMath::Abs(Tilt.Roll) > Mass.RolloverDeg() * 0.65 ? Bad : Dim, 12);

	double Sink = 0.0;
	const FString Ground = Jeep.GroundName(Sink);
	const double Deep = Jeep.GetWaterM();
	FString Below = Sink > 0.015 ? FString::Printf(TEXT("%s, roues enfoncées de %.0f cm"), *Ground, Sink * 100.0) : Ground;
	if (Deep > 0.05) { Below = FString::Printf(TEXT("Eau : %.0f cm"), Deep * 100.0); }
	double Fade = 1.0, Hottest = 0.0;
	for (int32 W = 0; W < WheelCount; ++W) { Fade = FMath::Min(Fade, Sim.BrakeFade(W)); Hottest = FMath::Max(Hottest, Sim.BrakeTempC(W)); }
	const bool bHotBrakes = Fade < 0.9;
	if (bHotBrakes) { Below = FString::Printf(TEXT("Freins trop chauds : %.0f °C, il reste %.0f %% de leur force"), Hottest, Fade * 100.0); }
	if (Sim.IsDrowned()) { Below = TEXT("Moteur noyé, sors la prise d'air de l'eau"); }
	Text(Below, X + 14, Y + 138, Sim.IsDrowned() || bHotBrakes || Deep > 0.65 || Sink > 0.18 ? Bad : (Deep > 0.4 || Sink > 0.08 ? Warm : Dim), 12);

	DrawHandle(Jeep);
	Text(TEXT("Regarde la poignée pour descendre   [C] caméra   [Espace] frein à main, avec [S] il reste serré   [J] redresser la jeep   [O] réglages"), MiddleX(), Canvas->ClipY - 34, Dim, 12, true);
}

void AOffroadHUD::DrawHandle(const AOffroadJeepPawn& Jeep)
{
	if (!Jeep.LooksAtHandle()) { return; }
	const FVector Screen = Project(Jeep.HandleLocation());
	if (!Jeep.IsChaseView() && Screen.Z > 0.0) { Frame(Screen.X - 22, Screen.Y - 12, 44, 24, Ink); }
	Text(TEXT("[E] ouvrir la portière"), Canvas->ClipX * 0.5, Canvas->ClipY * 0.5 + 60, Ink, 14, true);
}

void AOffroadHUD::DrawRiding(const AOffroadJeepPawn& Jeep)
{
	const double X = 28, Y = Canvas->ClipY - 104;
	Panel(X, Y, 250, 76, Back);
	Text(FString::Printf(TEXT("%.0f km/h"), FMath::Abs(Jeep.SpeedMs()) * 3.6), X + 14, Y + 8, Ink, 24);
	const AOffroadCharacter* Driver = Jeep.GetDriver();
	Text(Driver ? FString::Printf(TEXT("Passager. Joueur %d conduit"), Driver->GetNumber()) : FString(TEXT("Passager. Personne ne conduit")), X + 14, Y + 46, Dim, 13);
	DrawHandle(Jeep);
	Text(TEXT("Regarde la poignée pour descendre   [C] caméra   [O] réglages"), MiddleX(), Canvas->ClipY - 34, Dim, 12, true);
}

void AOffroadHUD::DrawFriends(const AOffroadCharacter& Me)
{
	const APlayerController* Eyes = GetOwningPlayerController();
	if (!Eyes || !Eyes->PlayerCameraManager) { return; }
	const FVector Eye = Eyes->PlayerCameraManager->GetCameraLocation();
	for (TActorIterator<AOffroadCharacter> It(GetWorld()); It; ++It)
	{
		// Assis cote a cote, un nom colle au visage ne sert a rien.
		if (*It == &Me || !It->IsBodyBuilt() || (It->IsAboard() && Me.IsAboard())) { continue; }
		const FVector Head = It->HeadLocation();
		const FVector Screen = Project(Head + FVector(0, 0, 32));
		if (Screen.Z <= 0.0) { continue; }
		const double Far = FVector::Dist(Eye, Head) * 0.01;
		const FString Name = FString::Printf(TEXT("Joueur %d"), It->GetNumber());
		Text(Far > 12.0 ? FString::Printf(TEXT("%s   %.0f m"), *Name, Far) : Name, Screen.X, Screen.Y - 18, Ink, 12, true);
	}
}

// --- A pied -----------------------------------------------------------------

void AOffroadHUD::DrawOnFoot(AOffroadCharacter& Player)
{
	const double CX = Canvas->ClipX * 0.5, CY = Canvas->ClipY * 0.5;
	Panel(CX - 2, CY - 2, 4, 4, Ink);
	if (Player.IsPainting()) { DrawPaint(Player); return; }
	if (!Player.IsFlying()) { DrawWorkshop(Player); }

	TArray<FString> Hints;
	const std::optional<Item>& Hands = Player.Inventory.Hands;
	const bool bStanding = Player.Jeep && Player.Jeep->GetHold() == AOffroadJeepPawn::EHold::None;
	const AOffroadCharacter::FTouch Touch = Player.Touching();
	using ETouch = AOffroadCharacter::ETouch;
	switch (Touch.What)
	{
	case ETouch::Item:
	{
		const Item& Aimed = Player.GetAimedItem()->GetItem();
		const ItemSpec& Spec = *Aimed.Spec;
		const bool bHoist = Player.NeedsHoist(Aimed);
		if (OffroadPartShapes::Draws(Spec)) { DrawCard(Spec, Aimed.Condition, false); }
		if (bHoist && Spec.MassKg > Player.LiftLimitKg()) { Hints.Add(FString::Printf(TEXT("%s, %.0f kg : il faut le palan portable, devant le garage"), *ToF(Spec.Name), Spec.MassKg)); }
		else { Hints.Add(FString::Printf(TEXT("[E] %s : %s (%.0f kg)"), bHoist ? TEXT("charger au palan dans le coffre") : TEXT("ramasser"), *ToF(Spec.Name), Spec.MassKg)); }
		break;
	}
	case ETouch::Door:
		if (Hands || !bStanding) { break; }
		if (const AOffroadCharacter* There = AOffroadCharacter::InSeat(GetWorld(), Touch.Seat)) { Hints.Add(FString::Printf(TEXT("Joueur %d est assis là"), There->GetNumber())); }
		else { Hints.Add(Touch.Seat == AOffroadCharacter::DriverSeat ? TEXT("[E] conduire") : TEXT("[E] monter côté passager")); }
		break;
	case ETouch::Roof:
		if (Hands) { Hints.Add(TEXT("[E] attacher sur le toit")); break; }
		for (const AOffroadJeepPawn::FRoofLoad& Load : Player.Jeep->RoofLoads())
		{
			if (Load.Uid != Touch.Uid) { continue; }
			Hints.Add(FString::Printf(TEXT("[E] prendre : %s (%.0f kg)"), *ToF(Load.Spec->Name), Load.Spec->MassKg));
			// Entoure celui qui sera pris : trois planches se ressemblent.
			// Vu de cote, seulement le bout tourne vers nous : le reste est cache par les voisins.
			const double EyeY = Player.Jeep->GetActorTransform().InverseTransformPosition(Player.GetCamera()->GetComponentLocation()).Y;
			const bool bAside = FMath::Abs(EyeY) > Load.Half.Y;
			FBox2D Around(ForceInit);
			for (int32 I = 0; I < 8; ++I)
			{
				const double Way = bAside ? FMath::Sign(EyeY) : I & 2 ? 1.0 : -1.0;
				const FVector Corner = Load.Center + Load.Half * FVector(I & 1 ? 1 : -1, Way, I & 4 ? 1 : -1);
				const FVector Point = Project(Player.Jeep->GetActorTransform().TransformPosition(Corner));
				if (Point.Z > 0.0) { Around += FVector2D(Point.X, Point.Y); }
			}
			if (Around.bIsValid) { Frame(Around.Min.X - 3, Around.Min.Y - 3, Around.GetSize().X + 6, Around.GetSize().Y + 6, Warm); }
		}
		break;
	case ETouch::Show:
	{
		const AOffroadShowroom::FExhibit& One = AOffroadShowroom::Get(GetWorld())->GetExhibits()[Touch.Uid];
		DrawCard(*One.Spec, One.Condition, One.bEngine);
		if (One.bEngine) { Hints.Add(TEXT("[E] poser ce moteur complet sur l'établi du garage")); }
		else if (!Hands) { Hints.Add(FString::Printf(TEXT("[E] prendre : %s (%.0f kg)"), *ToF(One.Spec->Name), One.Spec->MassKg)); }
		else if (Hands->Spec == One.Spec) { Hints.Add(TEXT("[E] remettre à sa place")); }
		break;
	}
	case ETouch::Hood: if (!AOffroadCharacter::InSeat(GetWorld(), AOffroadCharacter::DriverSeat)) { Hints.Add(Player.Jeep->IsHoodOpen() ? TEXT("[E] fermer le capot") : TEXT("[E] ouvrir le capot")); } break;
	case ETouch::Trunk: Hints.Add(TEXT("[E] ouvrir le coffre")); break;
	case ETouch::Flag: Hints.Add(TEXT("[E] enregistrer la partie")); break;
	default: break;
	}
	if (Player.Jeep && Player.Jeep->GetHold() == AOffroadJeepPawn::EHold::Jack) { Hints.Add(TEXT("[K] retirer le cric")); }
	else if (bStanding && Player.NearWheel() >= 0) { Hints.Add(TEXT("[K] lever cette roue au cric")); }
	if (Hands && Touch.What != ETouch::Roof && Player.NearRoof())
	{
		FScopeLock Lock(&Player.Jeep->SimLock);
		if (Player.Jeep->Sim.Roof.Check(*Hands) == PlaceResult::Ok) { Hints.Add(TEXT("Regarde le toit pour l'y attacher")); }
	}
	if (Hands) { Hints.Add(FString::Printf(TEXT("[G] poser : %s (%.0f kg)"), *ToF(Hands->Spec->Name), Hands->Spec->MassKg)); }
	double Y = Canvas->ClipY * 0.74;
	for (const FString& Hint : Hints) { Text(Hint, MiddleX(), Y, Ink, 14, true); Y += 24; }
	if (Player.IsFlying())
	{
		Text(FString::Printf(TEXT("%.0f km/h     altitude %.0f m"), Player.FlySpeedMs() * 3.6, Player.GetActorLocation().Z * 0.01 + offroad::World::GarageAltM), MiddleX(), Canvas->ClipY - 58, Ink, 13, true);
		Text(TEXT("[Espace] monter   [Ctrl] descendre   [Maj] très vite   [molette] vitesse   [O] se poser"), MiddleX(), Canvas->ClipY - 32, Dim, 10, true);
		return;
	}
	const bool bDark = Player.Terrain && Player.Terrain->GetNight() > 0.4;
	Text(FString(bDark ? TEXT("[F] lampe   ") : TEXT("")) + TEXT("[I] inventaire   [Maj] courir   [O] réglages, jouer à deux"), MiddleX(), Canvas->ClipY - 34, Dim, 12, true);
}

void AOffroadHUD::DrawCard(const ItemSpec& Spec, double Condition, bool bEngine)
{
	FString Name = ToF(Spec.Name);
	TArray<FString> Lines;
	double Kg = Spec.MassKg;
	if (bEngine)
	{
		// Un moteur complet se calcule : pas a chaque image.
		static const ItemSpec* Last = nullptr;
		static double LastCondition = -1.0;
		static EngineBuild Motor;
		if (Last != &Spec || LastCondition != Condition) { Last = &Spec; LastCondition = Condition; Motor = AOffroadShowroom::MakeEngine(Spec, Condition); }
		const EnginePeak Peak = Motor.Peak();
		Name.ReplaceInline(TEXT("Bloc"), TEXT("Moteur"));
		Kg = Motor.MassKg();
		Lines.Add(FString::Printf(TEXT("%.0f ch à %.0f tr/min"), Peak.PowerHp, Peak.PowerRpm));
		Lines.Add(FString::Printf(TEXT("%.0f Nm à %.0f tr/min"), Peak.TorqueNm, Peak.TorqueRpm));
		Lines.Add(Motor.Part(EngineSlot::Turbo) ? TEXT("Complet, avec turbo") : TEXT("Complet, sans turbo"));
	}
	else { for (const std::string& One : StatLines(Spec)) { Lines.Add(ToF(One)); } }
	const FString Quality = ToF(QualityLabel(Spec, Condition));
	const FLinearColor Shade = Condition < 0.40 ? Bad : Condition < 0.70 ? Warm : Spec.Grade == 2 ? Good : Ink;
	const double W = 380, H = 66 + 20.0 * Lines.Num(), X = FMath::Min(Canvas->ClipX * 0.5 + 60.0, Canvas->ClipX - W - 10.0), Y = Canvas->ClipY * 0.5 - H - 20.0;
	Panel(X, Y, W, H, Back);
	Frame(X, Y, W, H, Shade);
	Text(Name, X + 12, Y + 8, Ink, 15);
	Text(FString::Printf(TEXT("%s, %.0f %%   %.0f kg"), *Quality, Condition * 100.0, Kg), X + 12, Y + 32, Shade, 13);
	double Next = Y + 54;
	for (const FString& One : Lines) { Text(One, X + 12, Next, Ink, 12); Next += 20; }
}

void AOffroadHUD::DrawWorkshop(AOffroadCharacter& Player)
{
	const TArray<FWorkPoint> Points = Player.VisibleWorkPoints();
	if (Points.IsEmpty()) { return; }
	const int32 Aimed = Player.FindAimedPoint(Points);

	for (int32 I = 0; I < Points.Num(); ++I)
	{
		const FVector Screen = Project(Points[I].Location);
		if (Screen.Z <= 0.0) { continue; }
		const double Size = I == Aimed ? 18.0 : 9.0;
		Frame(Screen.X - Size, Screen.Y - Size, Size * 2, Size * 2, StateColor(Points[I].Report));
	}
	if (Aimed != INDEX_NONE)
	{
		const PartReport& Report = Points[Aimed].Report;
		const FVector Screen = Project(Points[Aimed].Location);
		const double W = 380, H = 78 + 20.0 * Report.Effects.size();
		const double X = FMath::Clamp(Screen.X + 30, 10.0, Canvas->ClipX - W - 10), Y = FMath::Clamp(Screen.Y - H * 0.5, 10.0, Canvas->ClipY - H - 10);
		Panel(X, Y, W, H, Back);
		Frame(X, Y, W, H, StateColor(Report));
		Text(ToF(Report.Name), X + 12, Y + 8, Ink, 16);
		if (!Player.InWorkshop() && !Report.Missing && Report.Where < Slot::ChainFL)
		{
			// Sans atelier, pas de diagnostic precis.
			Text(TEXT("État à vérifier à l'atelier"), X + 12, Y + 32, Dim, 13);
			Text(Player.Inventory.Hands ? TEXT("[R] monter la pièce tenue") : TEXT("[R] démonter"), X + 12, Y + 54, Dim, 12);
			return;
		}
		Text(Report.Missing ? ToF(Report.State) : FString::Printf(TEXT("%s, %.0f %%"), *ToF(Report.State), Report.Condition * 100.0), X + 12, Y + 32, StateColor(Report), 13);
		double Line_ = Y + 52;
		for (const std::string& Effect : Report.Effects) { Text(ToF(Effect), X + 12, Line_, Ink, 12); Line_ += 20; }
		Text(Player.Inventory.Hands ? TEXT("[R] monter la pièce tenue") : (Report.Missing ? TEXT("Prends la pièce en main pour la monter") : TEXT("[R] démonter")), X + 12, Line_, Dim, 12);
	}

	if (!Player.InWorkshop()) { return; }
	FString Action, Before;
	Player.DescribeHoist(Action, Before);
	FScopeLock Lock(&Player.Jeep->SimLock);
	const EngineBuild& Motor = Player.Jeep->Sim.Motor;
	const EnginePeak Peak = Motor.Peak();
	Panel(28, 28, 400, 154, Back);
	Text(TEXT("ATELIER"), 42, 36, Warm, 14);
	Text(Motor.HasBlock() ? FString::Printf(TEXT("%s : %.0f ch, %.0f Nm, %.0f kg"), *ToF(Motor.Block()->Spec->Name), Peak.PowerHp, Peak.TorqueNm, Motor.MassKg())
		: FString(TEXT("Pas de moteur dans la jeep")), 42, 60, Ink, 13);
	Text(Player.Jeep->GetLiftCm() > 1.0 ? TEXT("[U] redescendre la jeep") : TEXT("[U] lever la jeep sur le pont"), 42, 84, Dim, 12);
	Text(TEXT("[P] peindre la carrosserie"), 42, 104, Dim, 12);
	double Next = 124;
	if (!Action.IsEmpty()) { Text(Action, 42, Next, Before.IsEmpty() ? Good : Dim, 12); Next += 20; }
	if (!Before.IsEmpty()) { Text(Before, 42, Next, Warm, 12); }
}

void AOffroadHUD::DrawPaint(const AOffroadCharacter& Player)
{
	const TArray<FJeepPaint::FTint>& Tints = FJeepPaint::Tints();
	const FJeepPaint::FCoat& Brush = Player.GetBrush();
	const auto Named = [&Tints](const FJeepPaint::FCoat& Coat) { return FString::Printf(TEXT("%s, %s"), Tints[Coat.Tint].Name, Coat.bMatte ? TEXT("mat") : TEXT("brillant")); };
	constexpr double Side = 32.0, Step = 37.0;
	Panel(28, 28, 428, 140, Back);
	Text(TEXT("PEINTURE"), 42, 36, Warm, 14);
	for (int32 I = 0; I < Tints.Num(); ++I)
	{
		FLinearColor Color = Tints[I].Color;
		Color.A = 1.0f;
		Panel(42 + Step * I, 62, Side, Side, Color);
		Frame(42 + Step * I, 62, Side, Side, I == Brush.Tint ? Ink : Line);
		if (I == Brush.Tint) { Frame(40 + Step * I, 60, Side + 4, Side + 4, Ink); }
	}
	Text(Named(Brush), 42, 102, Ink, 13);
	Text(FString::Printf(TEXT("[Molette] teinte   [B] %s"), Brush.bMatte ? TEXT("rendre brillant") : TEXT("rendre mat")), 42, 124, Dim, 12);
	Text(TEXT("[E] peindre la pièce visée   [T] toute la voiture   [P] ranger"), 42, 146, Dim, 12);

	const int32 Aimed = Player.AimedPanel();
	const double Y = Canvas->ClipY * 0.74;
	if (Aimed < 0) { Text(TEXT("Regarde une pièce de la carrosserie"), MiddleX(), Y, Dim, 14, true); return; }
	Text(FString::Printf(TEXT("[E] peindre : %s"), FJeepPaint::PanelName(Aimed)), MiddleX(), Y, Ink, 14, true);
	Text(FString::Printf(TEXT("maintenant : %s"), *Named(Player.Jeep->GetBodywork()->GetPaint().Of[Aimed])), MiddleX(), Y + 24, Dim, 12, true);
}

// --- Inventaire -------------------------------------------------------------

double AOffroadHUD::Cell() const
{
	int32 W = 1280, H = 720;
	if (GetOwningPlayerController()) { GetOwningPlayerController()->GetViewportSize(W, H); }
	return FMath::Clamp(H / 17.0, 30.0, 64.0);
}

FVector2D AOffroadHUD::Origin() const
{
	int32 W = 1280, H = 720;
	if (GetOwningPlayerController()) { GetOwningPlayerController()->GetViewportSize(W, H); }
	return FVector2D(W * 0.5 - Cell() * 10.5, H * 0.24);
}

Grid* AOffroadHUD::Box() const
{
	if (!Owner_) { return nullptr; }
	return bTrunk && Owner_->Jeep ? &Owner_->Jeep->Sim.Trunk : &Owner_->Inventory.Backpack;
}

FVector2D AOffroadHUD::GridCell(int32 X, int32 Y) const { return Origin() + FVector2D(X + 0.5, Y + 0.5) * Cell(); }
FVector2D AOffroadHUD::HandsCell() const { return Origin() + FVector2D(18.0, 0.5) * Cell(); }

FVector2D AOffroadHUD::MousePoint() const
{
	float X = 0.0f, Y = 0.0f;
	if (GetOwningPlayerController()) { GetOwningPlayerController()->GetMousePosition(X, Y); }
	return FVector2D(X, Y);
}

void AOffroadHUD::ToggleInventory(AOffroadCharacter* Player, bool bWithTrunk)
{
	Dragged.reset();
	bOpen = !bOpen;
	Owner_ = Player;
	bTrunk = bTrunkOpen = bOpen && bWithTrunk;
	// L'inventaire a besoin de toute la largeur.
	if (Settings) { Settings->SetVisibility(bOpen ? EVisibility::Collapsed : EVisibility::Visible); }
	ApplyCursor();
}

void AOffroadHUD::ApplyCursor()
{
	APlayerController* Controller = GetOwningPlayerController();
	if (!Controller) { return; }
	const bool bCursor = bOpen || Settings.IsValid();
	Controller->SetShowMouseCursor(bCursor);
	if (bCursor)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Controller->SetInputMode(Mode);
	}
	else
	{
		Controller->SetInputMode(FInputModeGameOnly());
	}
}

// --- Panneau de reglages ----------------------------------------------------

void AOffroadHUD::TogglePanel()
{
	if (Settings) { ClosePanel(); return; }
	UGameViewportClient* View = GetWorld()->GetGameViewport();
	AOffroadTerrain* Ground = AOffroadTerrain::Get(GetWorld());
	if (!View || !Ground || bOpen) { return; }
	const TWeakObjectPtr<AOffroadTerrain> Terrain(Ground);
	SAssignNew(Settings, SOffroadPanel)
		.Sound(AOffroadSoundscape::Get(GetWorld()))
		.Session(UOffroadSession::Get(GetWorld()))
		.RainLabel(TAttribute<FText>::CreateLambda([Terrain] { return FText::FromString(Terrain.IsValid() && Terrain->IsRaining() ? TEXT("Arrêter la pluie") : TEXT("Faire pleuvoir")); }))
		.OnRain(FSimpleDelegate::CreateLambda([Terrain] { if (Terrain.IsValid()) { Terrain->SetRaining(!Terrain->IsRaining()); } }))
		.Hour(TAttribute<double>::CreateLambda([Terrain] { return Terrain.IsValid() ? Terrain->GetHour() : 12.0; }))
		.Pace(TAttribute<double>::CreateLambda([Terrain] { return Terrain.IsValid() ? Terrain->GetPace() : 1.0; }))
		.OnHour(FOnHourChosen::CreateLambda([Terrain](double Hour) { if (Terrain.IsValid()) { Terrain->SetClock(Hour, Terrain->GetPace()); } }))
		.OnPace(FOnHourChosen::CreateLambda([Terrain](double Pace) { if (Terrain.IsValid()) { Terrain->SetClock(Terrain->GetHour(), Pace); } }))
		.Save(AOffroadSave::Get(GetWorld()))
		.FlyLabel(TAttribute<FText>::CreateWeakLambda(this, [this] { const AOffroadCharacter* Who = Cast<AOffroadCharacter>(GetOwningPawn()); return FText::FromString(Who && Who->IsFlying() ? TEXT("Se poser") : TEXT("Voler")); }))
		.OnFly(FSimpleDelegate::CreateWeakLambda(this, [this] { if (AOffroadCharacter* Who = Cast<AOffroadCharacter>(GetOwningPawn())) { Who->SetFlying(!Who->IsFlying()); } }))
		.OnGarage(FSimpleDelegate::CreateWeakLambda(this, [this] { SendJeep(0.0, 0.0); }))
		.OnPlace(FOnPlaceChosen::CreateWeakLambda(this, [this](int32 I) { const OffroadMap::FPlace& P = OffroadMap::Places()[I]; SendJeep(P.X, P.Y); }))
		.OnClose(FSimpleDelegate::CreateWeakLambda(this, [this] { ClosePanel(); }));
	View->AddViewportWidgetContent(Settings.ToSharedRef(), 20);
	ApplyCursor();
}

void AOffroadHUD::ClosePanel()
{
	if (!Settings) { return; }
	if (UGameViewportClient* View = GetWorld() ? GetWorld()->GetGameViewport() : nullptr) { View->RemoveViewportWidgetContent(Settings.ToSharedRef()); }
	Settings.Reset();
	ApplyCursor();
}

void AOffroadHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClosePanel();
	Super::EndPlay(EndPlayReason);
}

void AOffroadHUD::SendJeep(double X, double Y)
{
	AOffroadCharacter* Walker = Cast<AOffroadCharacter>(GetOwningPawn());
	AOffroadLink* Link = AOffroadLink::Get(GetWorld());
	if (!Walker || !Walker->Jeep || !Link) { return; }
	if (Walker->Jeep->GetHold() != AOffroadJeepPawn::EHold::None || Walker->Garage->IsHoistBusy())
	{
		Walker->Say(TEXT("Repose d'abord la jeep au sol"));
		return;
	}
	Link->PlaceJeep(X, Y);
	if (!Walker->IsAboard())
	{
		if (AOffroadTerrain* Ground = AOffroadTerrain::Get(GetWorld())) { Ground->Prepare(X, Y); }
		Walker->SetActorLocation(AOffroadTerrain::OnGround(X + 1.0, Y - 2.6, 100.0), false, nullptr, ETeleportType::ResetPhysics);
	}
}

void AOffroadHUD::SwitchContainer()
{
	if (IsTrunkOpen() && !Dragged) { bTrunk = !bTrunk; }
}

AOffroadHUD::FSpot AOffroadHUD::SpotAt(const FVector2D& Point) const
{
	const FVector2D P = (Point - Origin()) / Cell();
	FSpot Spot;
	Spot.X = FMath::FloorToInt32(P.X);
	Spot.Y = FMath::FloorToInt32(P.Y);
	const Grid* Current = Box();
	if (Current && P.X >= 0 && P.Y >= 0 && P.X < Current->Width() && P.Y < Current->Height()) { Spot.Place = EPlace::Box; return Spot; }
	const double Middle = P.X - 11.5;
	if (Middle >= 0 && Middle < PlayerInventory::PocketCount && P.Y >= 0 && P.Y < 1) { Spot.Place = EPlace::Pocket; Spot.X = FMath::FloorToInt32(Middle); return Spot; }
	if (Middle >= 0 && Middle < PlayerInventory::BeltCount && P.Y >= 2.5 && P.Y < 3.5) { Spot.Place = EPlace::Belt; Spot.X = FMath::FloorToInt32(Middle); return Spot; }
	if (P.X >= 17.5 && P.X < 18.5 && P.Y >= 0 && P.Y < 1) { Spot.Place = EPlace::Hands; }
	return Spot;
}

void AOffroadHUD::MousePressed() { if (bOpen) { PressAt(MousePoint()); } }
void AOffroadHUD::MouseReleased() { if (bOpen) { ReleaseAt(MousePoint()); } }
void AOffroadHUD::RotateDragged() { if (Dragged) { bRotated = !bRotated; } }

void AOffroadHUD::PressAt(const FVector2D& Point)
{
	if (Dragged || !Owner_ || Owner_->IsWaiting()) { return; }
	Pointer = Point;
	const PlayerInventory& Bag = Owner_->Inventory;
	From = SpotAt(Point);
	bRotated = false;
	switch (From.Place)
	{
	case EPlace::Hands: Dragged = Bag.Hands; break;
	case EPlace::Pocket: Dragged = Bag.Pocket(From.X); break;
	case EPlace::Belt: Dragged = Bag.Belt(From.X); break;
	case EPlace::Box:
	{
		FScopeLock Lock(&Owner_->Jeep->SimLock);
		for (const Grid::Entry& E : Box()->Entries())
		{
			if (From.X >= E.X && From.X < E.X + E.Width() && From.Y >= E.Y && From.Y < E.Y + E.Height()) { Dragged = E.Object; bRotated = E.Rotated; break; }
		}
		break;
	}
	default: break;
	}
}

MoveOrder::Place AOffroadHUD::PlaceOf(const FSpot& Spot) const
{
	switch (Spot.Place)
	{
	case EPlace::Hands: return MoveOrder::Place::Hands;
	case EPlace::Pocket: return MoveOrder::Place::Pocket;
	case EPlace::Belt: return MoveOrder::Place::Belt;
	case EPlace::Box: return bTrunk ? MoveOrder::Place::Trunk : MoveOrder::Place::Backpack;
	default: return MoveOrder::Place::None;
	}
}

void AOffroadHUD::ReleaseAt(const FVector2D& Point)
{
	if (!Dragged || !Owner_) { return; }
	Pointer = Point;
	const Item Object = *Dragged;
	Dragged.reset();
	const FSpot Target = SpotAt(Point);
	MoveOrder Order;
	Order.Uid = Object.Uid;
	Order.From = PlaceOf(From);
	Order.To = PlaceOf(Target);
	Order.X = Target.X;
	Order.Rotated = bRotated;
	if (Target.Place == EPlace::Hands && From.Place == EPlace::Hands) { return; }
	if (Target.Place == EPlace::Box)
	{
		// L'objet est tenu par son centre.
		const ItemSpec& Spec = *Object.Spec;
		const int32 W = bRotated ? Spec.GridH : Spec.GridW, H = bRotated ? Spec.GridW : Spec.GridH;
		const FVector2D Corner = (Point - Origin()) / Cell() - FVector2D(W - 1, H - 1) * 0.5;
		Order.X = FMath::FloorToInt32(Corner.X);
		Order.Y = FMath::FloorToInt32(Corner.Y);
	}
	Owner_->MoveItem(Order);
}

void AOffroadHUD::DrawItem(const Item& Object, double X, double Y, double W, double H, float Alpha)
{
	FLinearColor Fill = OffroadShapes::ColorOf(*Object.Spec) * 0.8f + FLinearColor(0.03f, 0.03f, 0.03f);
	Fill.A = 0.92f * Alpha;
	Panel(X + 1, Y + 1, W - 2, H - 2, Fill);
	Frame(X + 1, Y + 1, W - 2, H - 2, Line);
	const int32 Letters = FMath::Max(3, FMath::FloorToInt32(W / 7.0));
	Text(ToF(Object.Spec->Name).Left(Letters), X + 5, Y + 4, Ink, 9);
	if (H > 40) { Text(FString::Printf(TEXT("%.1f kg"), Object.Spec->MassKg), X + 5, Y + H - 18, Dim, 8); }
}

void AOffroadHUD::DrawInventory()
{
	if (!Owner_) { return; }
	// La jeep est partie, ou quelqu'un l'a emmenee : le coffre se referme.
	if (bTrunkOpen && !Owner_->NearTrunk()) { ToggleInventory(Owner_); return; }
	if (Dragged && !Owner_->IsActorBeingDestroyed() && GetOwningPlayerController()->IsInputKeyDown(EKeys::LeftMouseButton)) { Pointer = MousePoint(); }

	const double C = Cell();
	const FVector2D O = Origin();
	Panel(0, 0, Canvas->ClipX, Canvas->ClipY, FLinearColor(0, 0, 0, 0.45f));
	Panel(O.X - C, O.Y - 1.6 * C, C * 25, C * 10.4, Back);

	FScopeLock Lock(&Owner_->Jeep->SimLock);
	const Grid& Current = *Box();
	const PlayerInventory& Bag = Owner_->Inventory;
	Text(bTrunk ? TEXT("COFFRE") : TEXT("SAC À DOS"), O.X, O.Y - 1.1 * C, Warm, 15);
	Text(FString::Printf(TEXT("%.1f kg"), Current.MassKg()), O.X + 5 * C, O.Y - 1.1 * C, Dim, 13);
	if (bTrunkOpen) { Text(bTrunk ? TEXT("[Tab] voir le sac") : TEXT("[Tab] voir le coffre"), O.X, O.Y + (Current.Height() + 0.3) * C, Dim, 12); }
	for (int32 Y = 0; Y < Current.Height(); ++Y)
	{
		for (int32 X = 0; X < Current.Width(); ++X) { Frame(O.X + X * C, O.Y + Y * C, C, C, FLinearColor(0.4f, 0.4f, 0.36f, 0.25f)); }
	}
	const auto Fade = [this](const Item& Object) { return Dragged && Dragged->Uid == Object.Uid ? 0.25f : 1.0f; };
	for (const Grid::Entry& E : Current.Entries()) { DrawItem(E.Object, O.X + E.X * C, O.Y + E.Y * C, E.Width() * C, E.Height() * C, Fade(E.Object)); }

	const auto Row = [&](const TCHAR* Title, double Y, int32 Count, auto Get)
	{
		Text(Title, O.X + 11.5 * C, O.Y + (Y - 0.65) * C, Dim, 12);
		for (int32 I = 0; I < Count; ++I)
		{
			Frame(O.X + (11.5 + I) * C, O.Y + Y * C, C, C, Line);
			if (const std::optional<Item>& Object = Get(I)) { DrawItem(*Object, O.X + (11.5 + I) * C, O.Y + Y * C, C, C, Fade(*Object)); }
		}
	};
	Row(TEXT("POCHES"), 0.0, PlayerInventory::PocketCount, [&](int32 I) -> const std::optional<Item>& { return Bag.Pocket(I); });
	Row(TEXT("CEINTURE"), 2.5, PlayerInventory::BeltCount, [&](int32 I) -> const std::optional<Item>& { return Bag.Belt(I); });

	// L'objet tenu : une seule case, quelle que soit sa vraie taille.
	Text(TEXT("DANS LES MAINS"), O.X + 17.0 * C, O.Y - 0.65 * C, Dim, 12);
	Frame(O.X + 17.5 * C, O.Y, C, C, Warm);
	if (Bag.Hands) { DrawItem(*Bag.Hands, O.X + 17.5 * C, O.Y, C, C, Fade(*Bag.Hands)); }
	if (const std::optional<Item>& Shown = Dragged ? Dragged : Bag.Hands)
	{
		Text(ToF(Shown->Spec->Name), O.X + 17.0 * C, O.Y + 1.3 * C, Ink, 13);
		Text(FString::Printf(TEXT("%d x %d cases, %.1f kg"), Shown->Spec->GridW, Shown->Spec->GridH, Shown->Spec->MassKg), O.X + 17.0 * C, O.Y + 1.9 * C, Dim, 12);
	}
	Text(FString::Printf(TEXT("Porté : %.1f kg, marche à %.0f %%"), Bag.MassKg(), Bag.WalkSpeedFactor() * 100.0), O.X + 11.5 * C, O.Y + 6.0 * C, Dim, 12);
	Text(bTrunkOpen ? TEXT("[Souris] déplacer   [R] tourner   [E] fermer") : TEXT("[Souris] déplacer   [R] tourner   [I] fermer"), O.X + 11.5 * C, O.Y + 6.7 * C, Dim, 12);

	if (Dragged)
	{
		// Des qu'on le deplace, l'objet reprend sa vraie taille. Vert : la place est libre.
		const ItemSpec& Spec = *Dragged->Spec;
		const int32 W = bRotated ? Spec.GridH : Spec.GridW, H = bRotated ? Spec.GridW : Spec.GridH;
		const FVector2D Corner = (Pointer - O) / C - FVector2D(W - 1, H - 1) * 0.5;
		const int32 GX = FMath::FloorToInt32(Corner.X), GY = FMath::FloorToInt32(Corner.Y);
		if (SpotAt(Pointer).Place == EPlace::Box)
		{
			FLinearColor Tint = Current.CanPlace(*Dragged, GX, GY, bRotated, Dragged->Uid) ? Good : Bad;
			Tint.A = 0.25f;
			Panel(O.X + GX * C, O.Y + GY * C, W * C, H * C, Tint);
		}
		DrawItem(*Dragged, Pointer.X - 0.5 * W * C, Pointer.Y - 0.5 * H * C, W * C, H * C, 0.75f);
	}
}
