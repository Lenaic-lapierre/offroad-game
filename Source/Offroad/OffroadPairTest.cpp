#include "OffroadPairTest.h"

#include <algorithm>

#include "Components/SceneComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadBody.h"
#include "OffroadBodywork.h"
#include "OffroadCharacter.h"
#include "OffroadGameState.h"
#include "OffroadGarage.h"
#include "OffroadHUD.h"
#include "OffroadItemActor.h"
#include "OffroadJeepPawn.h"
#include "OffroadLamps.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadSession.h"
#include "OffroadSpray.h"
#include "OffroadShowroom.h"
#include "OffroadTerrain.h"
#include "UnrealClient.h"

using namespace offroad;

namespace
{
	bool GWasVisiting = false;   // ce jeu est deja alle chez l'autre

	AOffroadCharacter* MeIn(const UWorld* World)
	{
		const APlayerController* Mine = World->GetFirstPlayerController();
		return Mine ? Cast<AOffroadCharacter>(Mine->GetPawn()) : nullptr;
	}
}

AOffroadPairTest::AOffroadPairTest() { PrimaryActorTick.bCanEverTick = true; }

void AOffroadPairTest::Begin(const FString& InSide)
{
	Side = InSide;
	bLeaves = FParse::Param(FCommandLine::Get(), TEXT("OffroadPairLeave"));
	bCloses = FParse::Param(FCommandLine::Get(), TEXT("OffroadPairClose"));
	bImages = FParse::Param(FCommandLine::Get(), TEXT("OffroadPairImages"));
	bThings = FParse::Param(FCommandLine::Get(), TEXT("OffroadPairThings"));
	if (FParse::Param(FCommandLine::Get(), TEXT("OffroadPairFar"))) { FindFar(); }
	UE_LOG(LogOffroad, Display, TEXT("A DEUX : debut (%s, %s)"), *Side, GetNetMode() == NM_Client ? TEXT("chez l'autre") : TEXT("chez soi"));
}

int32 AOffroadPairTest::Raised() const
{
	int32 Count = 0;
	for (TActorIterator<AOffroadSpray> It(GetWorld()); It; ++It)
	{
		for (const AOffroadSpray::EPuff Kind : { AOffroadSpray::EPuff::Dust, AOffroadSpray::EPuff::Mist, AOffroadSpray::EPuff::Powder }) { Count += It->Thrown(Kind); }
		for (const AOffroadSpray::EBit Kind : { AOffroadSpray::EBit::Stone, AOffroadSpray::EBit::Earth, AOffroadSpray::EBit::Mud, AOffroadSpray::EBit::Water }) { Count += It->Thrown(Kind); }
	}
	return Count;
}

void AOffroadPairTest::Check(bool bOk, const TCHAR* What)
{
	Failed += bOk ? 0 : 1;
	UE_LOG(LogOffroad, Display, TEXT("A DEUX : %s : %s (%.1f s)"), bOk ? TEXT("ok") : TEXT("ECHEC"), What, Linked);
}

void AOffroadPairTest::Shot(const TCHAR* Name)
{
	if (bImages) { FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("deux_%s_%s.png"), *Side, Name), true, false); }
}

bool AOffroadPairTest::Once(double At) { return Before < At && Linked >= At; }

void AOffroadPairTest::Hold(const FKey& Which, bool bDown)
{
	if (Down.Contains(Which) == bDown) { return; }
	APlayerController* Keys = GetWorld()->GetFirstPlayerController();
	Keys->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.0f : 0.0f));
	if (bDown) { Down.Add(Which); } else { Down.Remove(Which); }
}

void AOffroadPairTest::Tap(const FKey& Which)
{
	Hold(Which, true);
	Tapped = Which;
	TapPause = 0.7;
}

AOffroadCharacter* AOffroadPairTest::Friend() const
{
	for (TActorIterator<AOffroadCharacter> It(GetWorld()); It; ++It) { if (!It->IsLocallyControlled()) { return *It; } }
	return nullptr;
}

// Les 160 m les moins raides de toutes les pistes a plus de 15 km du garage.
void AOffroadPairTest::FindFar()
{
	const std::vector<offroad::Trail>& All = OffroadMap::World().Pistes;
	double Best = 1.0e9;
	constexpr int32 Span = 40;
	for (int32 T = 0; T < static_cast<int32>(All.size()); ++T)
	{
		for (int32 I = 0; I + Span < static_cast<int32>(All[T].size()); I += 5)
		{
			if (All[T][I].X < 15000.0f) { continue; }
			double Worst = 0.0;
			for (int32 K = I; K < I + Span; ++K) { Worst = FMath::Max<double>(Worst, FMath::Abs(All[T][K + 1].Z - All[T][K].Z)); }
			if (Worst < Best) { Best = Worst; FarTrail = T; FarFrom = All[T][I].S; }
		}
	}
	const FVector2D At = RouteAt(54.0);
	UE_LOG(LogOffroad, Display, TEXT("A DEUX : loin du depart, en (%.0f, %.0f), pente %.0f %%"), At.X, At.Y, Best * 25.0);
}

FVector2D AOffroadPairTest::RouteAt(double X, double Aside) const
{
	if (FarTrail < 0) { return FVector2D(X, AOffroadTerrain::TrackY(X) + 4.5 + Aside); }
	const offroad::Trail& Way = OffroadMap::World().Pistes[FarTrail];
	const double S = FarFrom + X - 54.0;
	int32 I = 0;
	while (I + 2 < static_cast<int32>(Way.size()) && Way[I + 1].S < S) { ++I; }
	const FVector2D A(Way[I].X, Way[I].Y), B(Way[I + 1].X, Way[I + 1].Y), T = (B - A).GetSafeNormal();
	return A + T * FMath::Clamp(S - Way[I].S, 0.0, FVector2D::Distance(A, B)) + FVector2D(-T.Y, T.X) * Aside;
}

double AOffroadPairTest::RouteX() const
{
	const FVector Here = GetWorld()->GetGameState<AOffroadGameState>()->Jeep->GetActorLocation() * 0.01;
	return FarTrail < 0 ? Here.X : OffroadMap::World().NearPiste(Here.X, Here.Y).S - FarFrom + 54.0;
}

// Le long de la piste, sur la terre, puis tout droit dans la boue et le sable. Au clavier.
void AOffroadPairTest::Drive(double SpeedMs)
{
	AOffroadJeepPawn* Jeep = GetWorld()->GetGameState<AOffroadGameState>()->Jeep;
	Jeep->SetLook(0, -6);
	const FVector Here = Jeep->GetActorLocation() * 0.01;
	const FVector2D Next = RouteAt(RouteX() + 9.0) - FVector2D(Here);
	const double Wanted = FMath::RadiansToDegrees(FMath::Atan2(Next.Y, Next.X));
	const double Error = FRotator::NormalizeAxis(Wanted - Jeep->GetActorRotation().Yaw);
	const FKey Left = AOffroadJeepPawn::ShiftDownKey() == EKeys::A ? EKeys::Q : EKeys::A;
	Hold(EKeys::SpaceBar, false);
	Hold(EKeys::D, Error > 3.0);
	Hold(Left, Error < -3.0);
	Hold(EKeys::W, Jeep->SpeedMs() < SpeedMs);
	if (TapPause <= 0.0 && Jeep->IsOverRevving()) { Tap(EKeys::E); }
	else if (TapPause <= 0.0 && Jeep->IsLugging()) { Tap(AOffroadJeepPawn::ShiftDownKey()); }
	if (!LastPlace.IsZero()) { Driven += FVector::Dist2D(LastPlace, Jeep->GetActorLocation()) * 0.01; }
	LastPlace = Jeep->GetActorLocation();
}

void AOffroadPairTest::Brake()
{
	for (const FKey& K : TArray<FKey>(Down.Array())) { if (K != Tapped) { Hold(K, false); } }
	Hold(EKeys::SpaceBar, true);
	LastPlace = FVector::ZeroVector;
}

void AOffroadPairTest::StandAtDoor(uint8 Seat)
{
	AOffroadCharacter* Me = MeIn(GetWorld());
	Hold(EKeys::SpaceBar, false);
	// Les yeux sur la portiere : ni le capot, ni le coffre, ni le toit.
	const double Way = Seat == 2 ? 1.0 : -1.0;
	StandBy(-10, Way * 165.0, Me->Jeep->GetActorTransform().TransformPosition(FVector(-14, Way * 68.0, 36)));
}

void AOffroadPairTest::LookAtHandle()
{
	AOffroadJeepPawn* Jeep = MeIn(GetWorld())->Jeep;
	Jeep->SetLook(Jeep->GetRiderSeat() == AOffroadCharacter::PassengerSeat ? 48 : -48, -47);
}

void AOffroadPairTest::Walk()
{
	AOffroadCharacter* Me = MeIn(GetWorld());
	const FVector2D Start = FarTrail < 0 ? FVector2D(126.0, AOffroadTerrain::TrackY(130.0) - 12.0) : RouteAt(120.0, -2.0);
	if (FVector2D::Distance(FVector2D(Me->GetActorLocation()) * 0.01, Start) > 30.0) { Me->SetActorLocation(AOffroadTerrain::OnGround(Start.X, Start.Y, 100.0), false, nullptr, ETeleportType::ResetPhysics); }
	Me->GetController()->SetControlRotation(FRotator(0, FMath::Fmod(Linked, 10.0) < 5.0 ? 0 : 180, 0));
	Hold(EKeys::W, true);
}

// --- L'hote : conduit, laisse le volant, monte a cote, puis conduit encore ---------

void AOffroadPairTest::PlayHost()
{
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	AOffroadCharacter* Me = MeIn(GetWorld());
	AOffroadJeepPawn* Jeep = Valley->Jeep;
	if (Once(0.2)) { Jeep->AutoOff(); }
	if (Once(1.0)) { StandAtDoor(1); }
	if (Once(1.2)) { Valley->Terrain->SoakForTest(Valley->Terrain->GetWater(), 0.80); }   // l'invite doit voir la meme eau dans les creux
	if (Once(1.4)) { Tap(EKeys::E); }
	if (Once(3.0)) { Check(Me->GetSeat() == 1 && Jeep->IsDrivenHere() && Valley->Link->HasHand(), TEXT("je conduis")); }
	if (Once(5.8)) { Check(Friend() && Friend()->GetSeat() == 2, TEXT("mon ami est assis a cote")); Check(Jeep->Input.Ignition, TEXT("le moteur tourne")); }
	if (Linked > 6.0 && Linked < 16.0) { if (RouteX() < 106.0) { Drive(3.5); } else { Brake(); } }
	if (Once(10.0)) { Jeep->SetLook(70, -8); Shot(TEXT("1_ami_passager")); }
	if (Once(16.0)) { Brake(); Check(Driven > 15.0, TEXT("je conduis au clavier")); }
	if (Once(18.4)) { LookAtHandle(); }
	if (Once(18.8)) { Tap(EKeys::E); }
	if (Once(19.8)) { Check(Me->GetSeat() == 0 && !Me->IsAboard(), TEXT("je descends")); }
	if (Once(23.0)) { StandAtDoor(2); }
	if (bImages && Once(23.1) && Friend()) { Me->GetController()->SetControlRotation((Friend()->HeadLocation() - Me->GetActorLocation() - FVector(0, 0, 85)).Rotation()); }
	if (Once(23.4)) { Shot(TEXT("2_ami_au_volant")); Tap(EKeys::E); }
	if (Once(25.4)) { RaisedByMe = Raised(); Check(Me->GetSeat() == 2 && !Valley->Link->HasHand(), TEXT("je suis passager, mon ami conduit")); }
	if (bCloses)
	{
		if (Once(31.0)) { UOffroadSession::Get(GetWorld())->Leave(); }
		if (Once(32.5))
		{
			Check(GetNetMode() == NM_Standalone && !Friend(), TEXT("partie fermee, mon ami n'est plus la"));
			Check(Valley->Link->HasHand() && !Jeep->IsRemote() && !Jeep->GetDriver() && !Jeep->Input.Ignition, TEXT("je recupere la jeep, moteur coupe"));
			Check(Me->GetSeat() == 2, TEXT("je suis reste assis"));
		}
	}
	if (!bLeaves && !bCloses && Once(33.0))
	{
		Check(Jeep->GetVelocity().Size() > 50.0, TEXT("la jeep de mon ami avance"));
		Check(Raised() - RaisedByMe > 5, *FString::Printf(TEXT("je vois ce que ses roues soulevent (%d bouffees et morceaux)"), Raised() - RaisedByMe));
		Check(Friend() && FVector::Dist(Friend()->GetBody()->GetComponentLocation(), Jeep->GetActorTransform().TransformPosition(AOffroadJeepPawn::SeatPoint(1))) < 1.0, TEXT("mon ami est bien au volant"));
		Jeep->SetLook(-55, -8);
		Shot(TEXT("3_ami_conduit"));
	}
	if (Once(40.0)) { LookAtHandle(); }
	if (Once(40.4)) { Tap(EKeys::E); }
	if (Once(41.6)) { Check(Me->GetSeat() == 0, TEXT("je redescends")); }
	if (Once(42.4) && Friend()) { Me->GetController()->SetControlRotation((Friend()->GetActorLocation() - Me->GetActorLocation() - FVector(0, 0, 60)).Rotation()); }
	if (Once(42.8)) { Shot(TEXT("4_ami_a_pied")); }
	if (Once(43.4)) { StandAtDoor(1); }
	if (Once(43.8)) { Tap(EKeys::E); Driven = 0.0; }
	if (Once(45.4)) { Check(Me->GetSeat() == 1 && Valley->Link->HasHand(), TEXT("je reprends le volant")); }
	if (Linked > 46.5 && Linked < 54.0) { Drive(6.0); }
	if (Once(54.0)) { Brake(); Check(Driven > 0.4, TEXT("je conduis encore, meme embourbe")); }
	if (Once(56.4)) { LookAtHandle(); }
	if (Once(56.8)) { Tap(EKeys::E); }
	// Debout sur le toit : mon ami doit m'y voir.
	if (Once(58.0)) { Me->SetActorLocation(Jeep->GetActorTransform().TransformPosition(FVector(-40, 0, 230)), false, nullptr, ETeleportType::ResetPhysics); }
	if (Once(61.5)) { NotePlaces(); }
	if (Linked > (bCloses ? 57.5 : 64.0)) { Finish(); }
}

// --- L'invite : passager, puis conducteur ------------------------------------------

void AOffroadPairTest::PlayGuest()
{
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	AOffroadCharacter* Me = MeIn(GetWorld());
	AOffroadJeepPawn* Jeep = Valley->Jeep;
	if (Once(0.3)) { Check(Me->GetNumber() == 2 && FVector::Dist2D(Me->GetActorLocation(), Friend() ? Friend()->GetActorLocation() : FVector::ZeroVector) < 1500.0, TEXT("j'arrive a cote de mon ami")); }
	if (Once(3.2)) { StandAtDoor(1); }
	if (bImages && Once(3.3) && Friend()) { Me->GetController()->SetControlRotation((Friend()->HeadLocation() - Me->GetActorLocation() - FVector(0, 0, 85)).Rotation()); }
	if (Once(3.6)) { Shot(TEXT("1_ami_au_volant")); Tap(EKeys::E); }
	if (Once(4.3))
	{
		Check(Me->GetSeat() == 0 && Me->Messages.ContainsByPredicate([](const AOffroadCharacter::FMessage& M) { return M.Text.Contains(TEXT("conduit"));}), TEXT("la place du conducteur est refusee"));
		StandAtDoor(2);
	}
	if (Once(4.7)) { Tap(EKeys::E); }
	if (Once(5.5))
	{
		// L'horloge de l'hote avance depuis 21 h : ici, elle doit donner la meme heure, et les phares etre vus allumes.
		Check(Valley->Terrain->GetHour() > 21.0 && Valley->Terrain->GetHour() < 22.0 && Valley->Terrain->GetPace() == 1.0, *FString::Printf(TEXT("j'ai l'heure de mon ami (%.3f h)"), Valley->Terrain->GetHour()));
		Check(Jeep->GetLamps()->IsLit(), TEXT("je vois ses phares allumes"));
	}
	if (Once(5.6)) { Check(FMath::Abs(Valley->Terrain->GetPools() - 0.80) < 0.03, *FString::Printf(TEXT("les flaques ont la meme eau que chez mon ami (%.2f)"), Valley->Terrain->GetPools())); }
	if (Once(5.8)) { Check(Me->GetSeat() == 2 && GetWorld()->GetFirstPlayerController()->GetViewTarget() == Jeep, TEXT("je suis passager")); }
	if (Once(12.0))
	{
		Check(Jeep->GetVelocity().Size() > 50.0, TEXT("la jeep de mon ami avance"));
		Check(Friend() && Friend()->GetSeat() == 1 && FVector::Dist(Friend()->GetBody()->GetComponentLocation(), Jeep->GetActorTransform().TransformPosition(AOffroadJeepPawn::SeatPoint(1))) < 1.0, TEXT("mon ami est bien au volant"));
		Check(FVector::Dist(Me->GetActorLocation(), Jeep->GetActorLocation()) < 200.0, TEXT("je voyage avec la jeep"));
		Jeep->SetLook(-75, -10);
		Shot(TEXT("2_ami_conduit"));
	}
	if (Once(14.0)) { Jeep->SetLook(20, -8); Tap(EKeys::C); }
	if (Once(15.0)) { Shot(TEXT("3_vue_exterieure")); }
	if (Once(15.6)) { Tap(EKeys::C); }
	if (Once(18.4)) { LookAtHandle(); }
	if (Once(18.8)) { Tap(EKeys::E); }
	if (Once(19.8)) { Check(Me->GetSeat() == 0 && !Me->IsAboard(), TEXT("je descends")); }
	if (Once(20.2) && Friend())
	{
		// Devant lui, a quelques pas.
		const FVector There = Friend()->GetActorLocation() + (Friend()->GetActorForwardVector() - Friend()->GetActorRightVector() * 0.6) * 260.0;
		Me->SetActorLocation(There + FVector(0, 0, 20), false, nullptr, ETeleportType::ResetPhysics);
		Me->GetController()->SetControlRotation((Friend()->GetActorLocation() + FVector(0, 0, 10) - There - FVector(0, 0, 72)).Rotation());
	}
	if (Once(21.2)) { Shot(TEXT("4_ami_a_pied")); }
	if (Once(21.7)) { StandAtDoor(1); }
	if (Once(22.1)) { Tap(EKeys::E); }
	if (Once(23.6)) { Check(Me->GetSeat() == 1 && Valley->Link->HasHand(), TEXT("je prends le volant")); }
	if (Once(26.0)) { Check(Jeep->Input.Ignition, TEXT("j'ai demarre le moteur")); }
	if (Linked > 26.5 && Linked < 35.5) { Drive(6.0); }
	if (bLeaves && Linked > 31.0) { Finish(); return; }
	if (Once(35.5)) { Brake(); Check(Driven > 5.0, TEXT("je conduis au clavier")); }
	if (Once(39.0)) { LookAtHandle(); }
	if (Once(39.4)) { Tap(EKeys::E); }
	if (Once(40.6)) { Check(Me->GetSeat() == 0, TEXT("je redescends")); }
	// Marcher devant mon ami, puis dans la boue.
	if (Once(41.0) && Friend()) { Me->SetActorLocation(Friend()->GetActorLocation() + FVector(420, 160, 30), false, nullptr, ETeleportType::ResetPhysics); Me->GetController()->SetControlRotation(FRotator(0, -90, 0)); Hold(EKeys::SpaceBar, false); }
	if (Once(41.8)) { Hold(EKeys::W, true); }
	if (Once(43.2)) { Hold(EKeys::W, false); }
	if (Linked > 45.0 && Linked < 56.0) { Walk(); }
	if (Once(56.0)) { Hold(EKeys::W, false); }
	// Debout sur l'etabli du garage : mon ami doit m'y voir.
	if (Once(58.0)) { Me->SetActorLocation(Valley->Garage->GetActorLocation() + FVector(110, 330, 175), false, nullptr, ETeleportType::ResetPhysics); }
	if (Once(61.5)) { NotePlaces(); }
	if (Linked > 62.3) { Finish(); }
}

// --- Les affaires communes ------------------------------------------------------------

void AOffroadPairTest::PrepareThings()
{
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	AOffroadJeepPawn* Jeep = Valley->Jeep;
	Jeep->PlaceAt(Valley->Garage->GetActorLocation(), 0.0f);
	{
		FScopeLock Lock(&Jeep->SimLock);
		for (const char* Id : { "planche", "arbre_arriere", "planche" }) { std::optional<Item> One = MakeItem(Id); Jeep->Sim.Roof.Place(One); }
		// 7 colonnes sur 10 : il reste juste la place du radiateur, tourne.
		std::optional<Item> Block = MakeItem("bloc_4");
		Jeep->Sim.Trunk.Place(Block, 0, 0, false);
	}
	Jeep->OnLoadChanged();
}

void AOffroadPairTest::LookAt(const FVector& Target)
{
	AOffroadCharacter* Me = MeIn(GetWorld());
	Me->GetController()->SetControlRotation((Target - Me->GetActorLocation() - FVector(0, 0, 72)).Rotation());
}

void AOffroadPairTest::StandBy(double X, double Y, const FVector& Target)
{
	AOffroadCharacter* Me = MeIn(GetWorld());
	const FVector There = Me->Jeep->GetActorTransform().TransformPosition(FVector(X, Y, 0)) * 0.01;
	Me->SetActorLocation(AOffroadTerrain::OnGround(There.X, There.Y, 92.0), false, nullptr, ETeleportType::ResetPhysics);
	LookAt(Target);
}

int32 AOffroadPairTest::ExhibitIndex() const
{
	const AOffroadShowroom* Show = AOffroadShowroom::Get(GetWorld());
	return Show ? Show->GetExhibits().IndexOfByPredicate([](const AOffroadShowroom::FExhibit& E) { return E.Spec->Id == "chaines_neige"; }) : -1;
}

void AOffroadPairTest::ToExhibit()
{
	const AOffroadShowroom* Show = AOffroadShowroom::Get(GetWorld());
	if (!Show) { return; }
	const FVector There = Show->Where(ExhibitIndex()) * 0.01;
	MeIn(GetWorld())->SetActorLocation(AOffroadTerrain::OnGround(There.X, There.Y + 1.4, 92.0), false, nullptr, ETeleportType::ResetPhysics);
	LookAt(Show->Where(ExhibitIndex()));
}

void AOffroadPairTest::GoTo(const char* Id)
{
	AOffroadCharacter* Me = MeIn(GetWorld());
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It)
	{
		if (It->GetItem().Spec->Id != Id) { continue; }
		// Chacun de son cote.
		const FVector There = It->GetActorLocation() * 0.01 + FVector(Side == TEXT("hote") ? 1.1 : -1.1, 0.3, 0);
		Me->SetActorLocation(AOffroadTerrain::OnGround(There.X, There.Y, 92.0), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(It->GetActorLocation() + FVector(0, 0, 4));
		return;
	}
	Check(false, *FString::Printf(TEXT("trouver %s"), UTF8_TO_TCHAR(Id)));
}

bool AOffroadPairTest::Holds(const AOffroadCharacter* Who, const char* Id) const { return Who && Who->Inventory.Hands && Who->Inventory.Hands->Spec->Id == Id; }

const FJeepPaint::FCoat& AOffroadPairTest::CoatOf(EPanel Panel) const { return GetWorld()->GetGameState<AOffroadGameState>()->Jeep->GetBodywork()->GetPaint().Of[static_cast<int32>(Panel)]; }

bool AOffroadPairTest::OnGround(const char* Id) const
{
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { if (It->GetItem().Spec->Id == Id && !It->IsActorBeingDestroyed()) { return true; } }
	return false;
}

bool AOffroadPairTest::InTrunk(const char* Id) const
{
	const AOffroadJeepPawn* Jeep = GetWorld()->GetGameState<AOffroadGameState>()->Jeep;
	FScopeLock Lock(&Jeep->SimLock);
	for (const Grid::Entry& E : Jeep->Sim.Trunk.Entries()) { if (E.Object.Spec->Id == Id) { return true; } }
	return false;
}

void AOffroadPairTest::Drag(const FVector2D& From, const FVector2D& To)
{
	AOffroadHUD* Screen = Cast<AOffroadHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
	Screen->PressAt(From);
	Screen->ReleaseAt(To);
}

// Tout ce qui existe, range par numero. Les deux jeux doivent ecrire la meme chose.
void AOffroadPairTest::NoteThings()
{
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	const auto List = [](const TCHAR* Where, std::vector<Item> All)
	{
		std::sort(All.begin(), All.end(), [](const Item& A, const Item& B) { return A.Uid < B.Uid; });
		FString Text;
		for (const Item& One : All) { Text += FString::Printf(TEXT(" %u=%s"), One.Uid, UTF8_TO_TCHAR(One.Spec->Id.c_str())); }
		UE_LOG(LogOffroad, Display, TEXT("A DEUX : objets %s :%s"), Where, *Text);
	};
	std::vector<Item> Ground;
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { if (!It->IsActorBeingDestroyed()) { Ground.push_back(It->GetItem()); } }
	List(TEXT("sol"), Ground);
	{
		FScopeLock Lock(&Valley->Jeep->SimLock);
		List(TEXT("jeep"), StateIO::Everything(Valley->Jeep->Sim));
	}
	List(TEXT("etabli"), StateIO::Everything(Valley->Garage->Stand));
	for (TActorIterator<AOffroadCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsLocallyControlled() || Side == TEXT("hote")) { List(*FString::Printf(TEXT("joueur%d"), It->GetNumber()), It->Inventory.Everything()); }
	}
	Bytes Unused;
	UE_LOG(LogOffroad, Display, TEXT("A DEUX : empreinte %llx %llx %s"), Valley->Link->WriteThings(Unused), Valley->Jeep->Layout(), *BytesToHex(Valley->Jeep->GetBodywork()->GetPaint().Write().GetData(), FJeepPaint::Panels + 1));
}

void AOffroadPairTest::ThingsHost()
{
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	AOffroadCharacter* Me = MeIn(GetWorld());
	AOffroadJeepPawn* Jeep = Valley->Jeep;
	AOffroadHUD* Screen = Cast<AOffroadHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
	if (Once(0.3)) { NoteThings(); }
	if (Once(3.0)) { Check(Holds(Friend(), "lampe") && !OnGround("lampe") && Friend()->GetCarried() > 0, TEXT("je vois mon ami ramasser la lampe")); }
	if (Once(4.6)) { Check(Friend() && !Friend()->Inventory.Hands && Friend()->Inventory.Backpack.Entries().size() == 1, TEXT("je sais ce qu'il a dans son sac")); }
	// Tous les deux sur le meme objet, au meme instant.
	if (Once(5.0)) { GoTo("sangles"); }
	if (Once(6.0)) { Tap(EKeys::E); }
	if (Once(7.4))
	{
		bWon = Holds(Me, "sangles");
		Check(bWon != Holds(Friend(), "sangles") && !OnGround("sangles"), TEXT("un seul de nous deux a les sangles"));
		if (bWon) { Tap(EKeys::G); }
	}
	if (Once(8.8)) { Check(OnGround("sangles") && !Me->Inventory.Hands, TEXT("les sangles sont reposees")); StandBy(235, -70, Jeep->HoodLocation()); }
	if (Once(9.75)) { Check(Holds(Friend(), "chaines_neige"), TEXT("mon ami a pris une chaine sur la place des pieces")); }
	if (Once(9.3)) { Tap(EKeys::E); }
	if (Once(9.8)) { StandBy(230, 150, Jeep->PartLocation(Slot::Radiator)); }
	if (Once(12.4)) { Check(!Jeep->Sim.Part(Slot::Radiator) && Holds(Friend(), "radiateur_origine"), TEXT("mon ami a demonte le radiateur")); }
	if (Once(12.6) && Friend()) { LookAt(Friend()->GetActorLocation() + FVector(0, 0, 20)); }
	if (Once(12.9)) { Shot(TEXT("5_ami_porte")); }
	if (Once(15.2)) { Check(InTrunk("radiateur_origine"), TEXT("il l'a range dans le coffre")); StandBy(-270, 30, Jeep->TrunkLocation()); }
	if (Once(15.6)) { Tap(EKeys::E); }
	if (Once(16.4)) { Check(Screen->IsTrunkOpen(), TEXT("j'ouvre le coffre a mon tour")); Drag(Screen->GridCell(9, 1), Screen->HandsCell()); }
	if (Once(17.0)) { Check(Holds(Me, "radiateur_origine"), TEXT("je reprends le radiateur dans le coffre")); Tap(EKeys::E); }
	if (Once(17.8)) { StandBy(235, -70, Jeep->PartLocation(Slot::Radiator)); }
	if (Once(18.2)) { Tap(EKeys::R); }
	if (Once(19.0)) { Check(Jeep->Sim.Part(Slot::Radiator).has_value(), TEXT("je le remonte")); }
	if (Once(25.0)) { Check(Jeep->IsOnLift(), TEXT("mon ami a leve la jeep sur le pont")); }
	if (Once(27.0)) { Check(!Jeep->Sim.Part(Slot::WheelFL) && Holds(Friend(), "roue_origine"), TEXT("il a demonte une roue")); }
	if (Once(32.4)) { Check(CoatOf(EPanel::DoorLeft) == FJeepPaint::FCoat{ 2, false } && CoatOf(EPanel::DoorRight) == FJeepPaint::FCoat(), TEXT("mon ami a peint la portiere gauche en blanc, elle seule")); }
	if (Once(33.62)) { Check(CoatOf(EPanel::Hood) == FJeepPaint::FCoat{ 2, true } && CoatOf(EPanel::DoorLeft) == FJeepPaint::FCoat{ 2, true }, TEXT("puis toute la voiture en blanc mat")); }
	if (Once(33.68)) { Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::None && Jeep->Sim.Part(Slot::WheelFL).has_value(), TEXT("la roue est remontee, la jeep est au sol")); }
	if (Once(35.6)) { Check(Holds(Friend(), "arbre_arriere") && Jeep->RoofLoads().Num() == 2, TEXT("il a pris l'arbre entre les deux planches")); }
	if (Once(37.6)) { Check(Friend() && !Friend()->Inventory.Hands && Jeep->RoofLoads().Num() == 3, TEXT("il l'a rattache")); }
	if (Once(41.4)) { Check(Jeep->GetJackedWheel() == 0, TEXT("il a pose le cric")); }
	// Il est au volant : c'est son jeu qui calcule la jeep, et moi qui fouille.
	if (Once(48.0)) { GoTo("carte"); }
	if (Once(48.5)) { Check(!Valley->Link->HasHand(), TEXT("la jeep est calculee chez mon ami")); Tap(EKeys::E); }
	if (Once(49.4)) { Check(Holds(Me, "carte") && !OnGround("carte"), TEXT("je ramasse pendant qu'il est au volant")); StandBy(-270, 30, Jeep->TrunkLocation()); }
	if (Once(49.8)) { Tap(EKeys::E); }
	if (Once(50.4)) { Drag(Screen->HandsCell(), Screen->GridCell(9, 5)); }
	if (Once(51.2)) { Check(InTrunk("carte") && !Me->Inventory.Hands, TEXT("je range dans le coffre pendant qu'il est au volant")); Tap(EKeys::E); }
	// Peindre pendant qu'il est au volant : la demande part chez lui, et la couleur revient.
	if (Once(51.3)) { StandBy(235, -70, Jeep->HoodLocation()); Me->TogglePaint(); }
	if (Once(51.4)) { Check(Me->IsPainting() && Me->AimedPanel() == static_cast<int32>(EPanel::Hood), TEXT("je vise le capot, pistolet en main")); Me->PaintPanel(static_cast<uint8>(EPanel::Hood)); }
	if (Once(52.1)) { Check(CoatOf(EPanel::Hood) == FJeepPaint::FCoat() && CoatOf(EPanel::Roof) == FJeepPaint::FCoat{ 2, true }, TEXT("je repeins le capot en vert pendant qu'il est au volant")); Me->TogglePaint(); }
	if (Once(52.2)) { Tap(EKeys::E); }
	if (Once(53.0)) { Check(!Jeep->IsHoodOpen() && Me->Messages.ContainsByPredicate([](const AOffroadCharacter::FMessage& M) { return M.Text.Contains(TEXT("volant")); }), TEXT("pas de capot ouvert devant le conducteur")); }
	if (Once(56.6)) { Check(Valley->Link->HasHand() && Valley->Garage->Stand.HasBlock() && !InTrunk("bloc_4") && Valley->Garage->IsHoistBusy(), TEXT("il a sorti le bloc du coffre a la chaine")); Shot(TEXT("6_chaine")); }
	if (Once(59.0)) { NoteThings(); Check(Holds(Friend(), "roue_origine"), TEXT("il porte la roue de secours")); }
	if (Once(63.5)) { Check(!Friend() && OnGround("roue_origine") && OnGround("lampe"), TEXT("il est parti, ses affaires sont par terre")); UE_LOG(LogOffroad, Display, TEXT("A DEUX : apres le depart")); NoteThings(); }
	if (Linked > 64.0) { Finish(); }
}

void AOffroadPairTest::ThingsGuest()
{
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	AOffroadCharacter* Me = MeIn(GetWorld());
	AOffroadJeepPawn* Jeep = Valley->Jeep;
	AOffroadHUD* Screen = Cast<AOffroadHUD>(GetWorld()->GetFirstPlayerController()->GetHUD());
	if (Once(0.3)) { NoteThings(); }
	if (Once(1.0)) { GoTo("lampe"); }
	if (Once(1.8)) { Tap(EKeys::E); }
	if (Once(3.0)) { Check(Holds(Me, "lampe") && !OnGround("lampe"), TEXT("je ramasse la lampe")); Tap(EKeys::I); }
	if (Once(3.6)) { Drag(Screen->HandsCell(), Screen->GridCell(0, 0)); }
	if (Once(4.0)) { Check(!Me->Inventory.Hands && Me->Inventory.Backpack.Entries().size() == 1, TEXT("je la mets dans mon sac")); Tap(EKeys::I); }
	if (Once(5.0)) { GoTo("sangles"); }
	if (Once(6.0)) { Tap(EKeys::E); }
	if (Once(7.4))
	{
		bWon = Holds(Me, "sangles");
		Check(!OnGround("sangles") && (bWon || Me->Messages.ContainsByPredicate([](const AOffroadCharacter::FMessage& M) { return M.Text.Contains(TEXT("Trop tard")); }) || !Me->GetAimedItem()), TEXT("les sangles sont prises une seule fois"));
		if (bWon) { Tap(EKeys::G); }
	}
	if (Once(8.8)) { Check(OnGround("sangles") && !Me->Inventory.Hands, TEXT("les sangles sont reposees")); ToExhibit(); }
	if (Once(9.1)) { Me->TakeShown(ExhibitIndex()); }
	if (Once(10.1)) { Check(Holds(Me, "chaines_neige"), TEXT("je prends une chaine sur la place des pieces")); Me->TakeShown(ExhibitIndex()); }
	if (Once(10.6)) { Check(Jeep->IsHoodOpen(), TEXT("mon ami a ouvert le capot")); StandBy(235, -70, Jeep->PartLocation(Slot::Radiator)); }
	if (Once(11.1)) { Check(!Me->Inventory.Hands, TEXT("et je la remets")); }
	if (Once(11.2)) { Tap(EKeys::R); }
	if (Once(12.4)) { Check(Holds(Me, "radiateur_origine") && !Jeep->Sim.Part(Slot::Radiator), TEXT("je demonte le radiateur")); }
	if (Once(13.2)) { StandBy(-270, 0, Jeep->TrunkLocation()); }
	if (Once(13.6)) { Tap(EKeys::E); }
	if (Once(14.2)) { Check(Screen->IsTrunkOpen(), TEXT("j'ouvre le coffre")); Screen->PressAt(Screen->HandsCell()); Screen->RotateDragged(); Screen->ReleaseAt(Screen->GridCell(8, 2)); }
	if (Once(15.2)) { Check(!Me->Inventory.Hands && InTrunk("radiateur_origine"), TEXT("je range le radiateur dans le coffre")); Tap(EKeys::E); }
	if (Once(17.6)) { Check(!InTrunk("radiateur_origine"), TEXT("mon ami l'a repris")); }
	if (Once(19.4)) { Check(Jeep->Sim.Part(Slot::Radiator).has_value(), TEXT("et remonte")); StandBy(20, -260, Jeep->PartLocation(Slot::WheelFL)); }
	if (Once(20.0)) { Tap(EKeys::U); }
	if (Once(25.4)) { Check(Jeep->IsOnLift(), TEXT("la jeep est levee")); LookAt(Jeep->PartLocation(Slot::WheelFL)); }
	if (Once(25.8)) { Tap(EKeys::R); }
	if (Once(27.0)) { Check(Holds(Me, "roue_origine") && !Jeep->Sim.Part(Slot::WheelFL), TEXT("je demonte une roue")); Shot(TEXT("5_pont")); }
	if (Once(27.6)) { Tap(EKeys::R); }
	if (Once(28.8)) { Check(!Me->Inventory.Hands && Jeep->Sim.Part(Slot::WheelFL).has_value(), TEXT("je la remonte")); Tap(EKeys::U); }
	if (Once(29.6)) { Me->TogglePaint(); }
	if (Once(29.7)) { Tap(EKeys::MouseScrollUp); }
	if (Once(30.5)) { Tap(EKeys::MouseScrollUp); }
	if (Once(31.3)) { LookAt(Jeep->GetActorTransform().TransformPosition(FVector(-9, -66, 25))); }
	if (Once(31.4)) { Check(Me->IsPainting() && Me->AimedPanel() == static_cast<int32>(EPanel::DoorLeft), TEXT("je vise la portiere gauche, pistolet en main")); Tap(EKeys::E); }
	if (Once(32.15)) { Check(CoatOf(EPanel::DoorLeft) == FJeepPaint::FCoat{ 2, false }, TEXT("elle est blanche")); }
	if (Once(32.2)) { Tap(EKeys::B); }
	if (Once(32.95)) { Tap(EKeys::T); }
	if (Once(33.7)) { Check(CoatOf(EPanel::Roof) == FJeepPaint::FCoat{ 2, true }, TEXT("toute la voiture est blanc mat")); Me->TogglePaint(); }
	if (Once(33.8)) { Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::None, TEXT("la jeep est redescendue")); const auto Load = Jeep->RoofLoads(); StandBy(-10, -190, Jeep->GetActorTransform().TransformPosition(Load.Num() > 1 ? Load[1].Center - FVector(0, Load[1].Half.Y, 0) : FVector::ZeroVector)); }
	if (Once(34.4)) { Tap(EKeys::E); }
	if (Once(35.6)) { Check(Holds(Me, "arbre_arriere") && Jeep->RoofLoads().Num() == 2, TEXT("je prends l'arbre vise sur le toit")); }
	if (Once(36.2)) { Tap(EKeys::E); }
	if (Once(37.6)) { Check(!Me->Inventory.Hands && Jeep->RoofLoads().Num() == 3, TEXT("je le rattache")); StandBy(110, -190, Jeep->PartLocation(Slot::WheelFL)); }
	if (Once(38.0)) { GoTo("cric"); }
	if (Once(38.4)) { Tap(EKeys::E); }
	if (Once(39.0)) { StandBy(110, -190, Jeep->PartLocation(Slot::WheelFL)); }
	if (Once(38.9)) { Check(Holds(Me, "cric"), TEXT("je prends le cric")); }
	if (Once(39.2)) { Tap(EKeys::K); }
	if (Once(41.8)) { Check(Jeep->GetJackedWheel() == 0 && Jeep->IsJackShown(), TEXT("la roue est levee, et je vois le cric")); Tap(EKeys::K); }
	if (Once(42.6)) { Tap(EKeys::G); }
	if (Once(44.6)) { Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::None && !Jeep->IsJackShown() && !Me->Inventory.Hands, TEXT("le cric est retire")); StandAtDoor(1); }
	if (Once(45.0)) { Tap(EKeys::E); }
	if (Once(47.5)) { Check(Me->GetSeat() == 1 && Valley->Link->HasHand(), TEXT("je suis au volant")); }
	if (Once(52.6)) { Check(CoatOf(EPanel::Hood) == FJeepPaint::FCoat() && CoatOf(EPanel::Roof) == FJeepPaint::FCoat{ 2, true }, TEXT("je vois le capot redevenir vert depuis le volant")); }
	if (Once(51.4)) { Check(InTrunk("carte"), TEXT("mon ami a range la carte pendant que je tiens le volant")); }
	if (Once(53.2)) { LookAtHandle(); }
	if (Once(53.6)) { Tap(EKeys::E); }
	if (Once(54.8)) { Check(Me->GetSeat() == 0, TEXT("je descends")); }
	if (Once(55.2)) { Tap(EKeys::H); }
	if (Once(56.8)) { Check(Valley->Garage->Stand.HasBlock() && Valley->Garage->IsHoistBusy(), TEXT("la chaine pose le bloc sur l'etabli")); GoTo("roue_origine"); }
	if (Once(57.3)) { Tap(EKeys::E); }
	if (Once(59.0)) { NoteThings(); Check(Holds(Me, "roue_origine"), TEXT("je prends la roue de secours")); }
	if (Linked > 60.5) { Finish(); }
}

void AOffroadPairTest::NotePlaces()
{
	const AOffroadJeepPawn* Jeep = GetWorld()->GetGameState<AOffroadGameState>()->Jeep;
	for (TActorIterator<AOffroadCharacter> It(GetWorld()); It; ++It)
	{
		const FVector P = It->GetActorLocation(), In = Jeep->GetActorTransform().InverseTransformPosition(P);
		UE_LOG(LogOffroad, Display, TEXT("A DEUX : place joueur %d monde %.1f %.1f %.1f jeep %.1f %.1f %.1f"), It->GetNumber(), P.X, P.Y, P.Z, In.X, In.Y, In.Z);
	}
}

void AOffroadPairTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	if (!Valley || !Valley->Link || bDone) { return; }
	AOffroadLink* Link = Valley->Link;
	AOffroadJeepPawn* Jeep = Valley->Jeep;
	UOffroadSession* Session = UOffroadSession::Get(GetWorld());
	const bool bHost = Side == TEXT("hote");
	Waited += DeltaSeconds;
	int32 Port = 7777;
	FParse::Value(FCommandLine::Get(), TEXT("OffroadPort="), Port);

	if (GetNetMode() == NM_Client) { GWasVisiting = true; }
	if (!bHost && GetNetMode() == NM_Standalone)
	{
		if (GWasVisiting)
		{
			if (Waited < 3.0) { return; }
			const AOffroadCharacter* Me = MeIn(GetWorld());
			Check(Me && Me->Messages.ContainsByPredicate([](const AOffroadCharacter::FMessage& M) { return M.Text.Contains(TEXT("est finie")); }), TEXT("je suis prevenu que la partie est finie"));
			Check(Link->HasHand() && !Jeep->IsRemote() && Session->GetState() == UOffroadSession::EState::Alone, TEXT("je rejoue seul, avec ma jeep"));
			UE_LOG(LogOffroad, Display, TEXT("A DEUX : fin, %d echec(s)"), Failed);
			bDone = true;
			FPlatformMisc::RequestExit(false);
			return;
		}
		if (Waited > 1.5 && !bAsked) { bAsked = true; Session->Join(FString::Printf(TEXT("127.0.0.1:%d"), Port)); }
		if (Waited > 40.0) { Check(false, TEXT("rejoindre")); Finish(); }
		return;
	}
	if (bHost && bThings && !bPlaced && Waited > 1.0) { bPlaced = true; PrepareThings(); }
	if (bHost && !bPlaced && Waited > 1.0)
	{
		// Avant l'arrivee de l'invite : une jeep 4x4, dans la boue, sous la pluie, et des traces deja faites.
		bPlaced = true;
		{
			FScopeLock Lock(&Jeep->SimLock);
			std::optional<Item> Shaft = MakeItem("arbre_arriere"), Box = MakeItem("boite_outils");
			Jeep->Sim.Install(Slot::RearShaft, Shaft, WorkContext{ true, true, true, -1 });
			Jeep->Sim.Trunk.PlaceAnywhere(Box);
			Jeep->Input.RearEngaged = Jeep->Input.LockFront = Jeep->Input.LockRear = true;
			Jeep->Sim.TyrePressureBar = 0.6;
		}
		Jeep->OnLoadChanged();
		const FVector2D From = RouteAt(54.0), To = RouteAt(58.0), Beside = RouteAt(56.0, -5.5);
		Jeep->PlaceAt(AOffroadTerrain::OnGround(From.X, From.Y), FarTrail < 0 ? 0.0f : static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X))));
		if (AOffroadCharacter* Me = MeIn(GetWorld())) { Me->SetActorLocation(AOffroadTerrain::OnGround(Beside.X, Beside.Y, 100.0), false, nullptr, ETeleportType::ResetPhysics); }
		Valley->Terrain->SetRaining(true);
		Valley->Terrain->SetClock(21.0, 1.0);
		Jeep->ToggleLamps();
	}
	if (bHost && bPlaced && Linked < 0.0 && !Link->IsLinked())
	{
		if (!bAsked && Waited > 2.0) { bAsked = true; Session->Open(); }
		if (bThings) {}
		else if (RouteX() < 60.0) { Jeep->AutoDriveTo(RouteAt(70.0), 3.5, 1.0); } else { Jeep->AutoStop(); }
	}
	if (Linked < 0.0)
	{
		if (Link->IsLinked() && MeIn(GetWorld()) && MeIn(GetWorld())->Jeep && Friend())
		{
			// Sur un meme PC, les deux jeux lisent la meme horloge : l'hote fixe le depart, l'invite le lit.
			FString Name = TEXT("deux"), Text;
			FParse::Value(FCommandLine::Get(), TEXT("OffroadPairName="), Name);
			ClockFile = FPaths::ProjectSavedDir() / TEXT("Logs") / Name + TEXT("-depart.txt");
			if (bHost)
			{
				Began = FPlatformTime::Seconds() + (bImages || FParse::Param(FCommandLine::Get(), TEXT("OffroadPairSlow")) ? 6.0 : 1.5);
				FFileHelper::SaveStringToFile(FString::Printf(TEXT("%.6f"), Began), *ClockFile);
			}
			else if (FFileHelper::LoadFileToString(Text, *ClockFile)) { Began = FCString::Atod(*Text); }
			else { return; }
			Linked = 0.0;
			Link->Trace = &Trace;
			UE_LOG(LogOffroad, Display, TEXT("A DEUX : relie apres %.1f s"), Waited);
		}
		else if (Waited > 150.0) { Check(false, TEXT("personne en face")); Finish(); }
		return;
	}
	Before = Linked;
	Linked = FMath::Max(0.0, FPlatformTime::Seconds() - Began);
	WorstFrame = FMath::Max<double>(WorstFrame, DeltaSeconds);
	FrameSum += DeltaSeconds;
	Frames += 1.0;
	TapPause -= DeltaSeconds;
	if (Tapped.IsValid() && TapPause < 0.6) { Hold(Tapped, false); Tapped = FKey(); }
	if (!MeIn(GetWorld())) { Check(false, TEXT("la partie est coupee")); Finish(); return; }
	if (bThings) { if (bHost) { ThingsHost(); } else { ThingsGuest(); } }
	else if (bHost) { PlayHost(); } else { PlayGuest(); }
}

void AOffroadPairTest::Finish()
{
	bDone = true;
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	AOffroadLink* Link = Valley->Link;
	Link->Trace = nullptr;
	FString Name = TEXT("deux");
	FParse::Value(FCommandLine::Get(), TEXT("OffroadPairName="), Name);
	FFileHelper::SaveStringArrayToFile(Trace, *(FPaths::ProjectSavedDir() / TEXT("Logs") / FString::Printf(TEXT("%s-%s.csv"), *Name, *Side)));
	int32 Compared = 0, Different = 0, Tiles = 0;
	{
		FScopeLock Lock(&Valley->Terrain->GroundLock);
		Compared = Valley->Terrain->Shared.Compared;
		Different = Valley->Terrain->Shared.Different;
		Tiles = static_cast<int32>(Valley->Terrain->Field.AllTiles().size());
	}
	if (Side == TEXT("hote")) { Check(Link->HasHand(), TEXT("l'hote a la jeep a la fin")); }
	Check(Link->HeardNoises > 0, TEXT("j'entends les bruits de la jeep de l'autre"));
	int32 Jeeps = 0;
	for (TActorIterator<AOffroadJeepPawn> It(GetWorld()); It; ++It) { ++Jeeps; }
	Check(Jeeps == 1, TEXT("une seule jeep"));
	UE_LOG(LogOffroad, Display, TEXT("A DEUX : sol compare %d fois, %d different(s), %d tuiles, %d renvoi(s), %d bruit(s) recus"), Compared, Different, Tiles, Link->Resent, Link->HeardNoises);
	UE_LOG(LogOffroad, Display, TEXT("A DEUX : envoye %.1f ko/s de messages, rejouer le sol au pire %.1f ms, image moyenne %.1f ms, pire %.0f ms, chargement %d kg"),
		Link->SentBytes() / 1024.0 / FMath::Max(1.0, Linked), Link->WorstReplayMs, 1000.0 * FrameSum / FMath::Max(1.0, Frames), WorstFrame * 1000.0, FMath::RoundToInt32(Valley->Jeep->Sim.ComputeMass().MassKg));
	UE_LOG(LogOffroad, Display, TEXT("A DEUX : fin, %d echec(s)"), Failed);
	FPlatformMisc::RequestExit(false);
}
