// La suite de AOffroadAutoTest : voler, puis enregistrer et reprendre une partie.
#include "OffroadAutoTest.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadAlp.h"
#include "OffroadBodywork.h"
#include "OffroadCharacter.h"
#include "OffroadForest.h"
#include "OffroadGroundView.h"
#include "OffroadHorizon.h"
#include "OffroadItemActor.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadSave.h"
#include "OffroadScree.h"
#include "OffroadTerrain.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

using namespace offroad;

// --- Voler ---------------------------------------------------------------------

bool AOffroadAutoTest::RunFlight(float DeltaSeconds)
{
	const FVector Me = Player->GetActorLocation() * 0.01;
	const auto UpM = [this](const FVector& P) { return P.Z - Terrain->MeshHeightM(P.X, P.Y); };
	if (Player->IsFlying()) { Lowest = FMath::Min(Lowest, UpM(Me)); }
	if (StepTime < Mark) { return false; }
	const TArray<AOffroadAlp::FAlp>& Alps = AOffroadAlp::Get(GetWorld())->List();
	static FVector From;
	static uint64 Ground = 0;
	const auto Digest = [this] { FScopeLock Lock(&Terrain->GroundLock); return static_cast<uint64>(Terrain->Field.AllTiles().size()); };
	const auto Aim = [this, &Me](const FVector2D& To) { const FVector2D Way = To - FVector2D(Me); Player->GetController()->SetControlRotation(FRotator(-10, FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 0)); };
	switch (Sub)
	{
	case 0:
		Check(Alps.Num() == 14, FString::Printf(TEXT("%d alpages et un garage"), Alps.Num() - 1));
		for (int32 I = 1; I < Alps.Num(); ++I)
		{
			const AOffroadAlp::FAlp& A = Alps[I];
			const double Off = OffroadMap::World().NearPiste(A.At.X, A.At.Y).Off;
			TArray<FOffroadStone> Stones;
			double Nearest = 1.0e9;
			for (int32 DX = -1; DX <= 1; ++DX) { for (int32 DY = -1; DY <= 1; ++DY) { OffroadStones::Blocks(FIntPoint(FMath::FloorToInt32(A.At.X / 32.0) + DX, FMath::FloorToInt32(A.At.Y / 32.0) + DY), Stones); for (const FOffroadStone& One : Stones) { Nearest = FMath::Min(Nearest, FVector2D::Distance(FVector2D(One.At), A.At)); } } }
			Check(Nearest > 6.0, FString::Printf(TEXT("%s : pas de bloc contre le chalet (%.0f m)"), *A.Name, FMath::Min(Nearest, 99.0)));
			Check(A.HighM - A.LowM < 4.5 && A.Trees < 0.4 && Off > 12.0 && FVector2D::Distance(A.At, A.Piste) < 34.0,
				FString::Printf(TEXT("%s : au bord de la piste (%.0f m), terrain sur %.1f m, arbres %.2f, altitude %.0f m"), *A.Name, Off, A.HighM - A.LowM, A.Trees, A.HighM + World::GarageAltM));
		}
		Mark = StepTime + 1.0;
		++Sub;
		return false;
	case 1:
		Ground = Digest();
		Player->SetFlying(true);
		Check(Player->IsFlying(), TEXT("on vole"));
		From = Me;
		Lowest = 1.0e9;
		Key(EKeys::SpaceBar, true, false);
		Mark = StepTime + 1.0;
		++Sub;
		return false;
	case 2:
		Key(EKeys::SpaceBar, false, true);
		Check(FMath::Abs(Me.Z - From.Z - 30.0) < 3.0, FString::Printf(TEXT("Espace fait monter (%.0f m en 1 s)"), Me.Z - From.Z));
		Mark = StepTime + 0.2;
		++Sub;
		return false;
	case 3:
		if (Point == 0) { From = Me; Point = 1; Mark = StepTime + 0.5; return false; }
		Check(FVector::Dist(Me, From) < 0.1, TEXT("sans touche, on reste sur place en l'air"));
		From = Me;
		Key(EKeys::LeftControl, true, false);
		Mark = StepTime + 0.5;
		++Sub;
		return false;
	case 4:
		Key(EKeys::LeftControl, false, true);
		Check(FMath::Abs(From.Z - Me.Z - 15.0) < 4.0, FString::Printf(TEXT("Ctrl fait descendre (%.0f m en une demi-seconde)"), From.Z - Me.Z));
		From = Me;
		Key(EKeys::LeftShift, true, false);
		Key(EKeys::W, true, false);
		Mark = StepTime + 2.0;
		++Sub;
		return false;
	case 5:
		Check(FVector::Dist2D(Me, From) > 300.0, FString::Printf(TEXT("Maj va tres vite (%.0f m en 2 s)"), FVector::Dist2D(Me, From)));
		for (int32 I = 0; I < 12; ++I) { Key(EKeys::MouseScrollUp); }
		Terrain->WorstTickMs = 0.0;
		From = Me;
		Noted = StepTime;
		Point = 0;
		++Sub;
		return false;
	case 6:
	{
		// D'un bout a l'autre de la carte, au plus vite, sans toucher a la hauteur : le relief doit nous soulever.
		static const TCHAR* const Tour[] = { TEXT("Alpage de Châteaupré"), TEXT("Alpage d'Arpitettaz"), TEXT("Alpage du Toûno"), TEXT("Alpage de Torrent") };
		const AOffroadAlp::FAlp* Goal = Alps.FindByPredicate([this](const AOffroadAlp::FAlp& A) { return A.Name == Tour[Point]; });
		if (!Goal) { Check(false, TEXT("l'alpage existe")); return true; }
		Aim(Goal->At);
		if (FVector2D::Distance(FVector2D(Me), Goal->At) > 12.0 * World::StepM && StepTime < Noted + 200.0) { TurnMeters += FVector::Dist2D(Me, From); From = Me; return false; }
		if (++Point < UE_ARRAY_COUNT(Tour)) { return false; }
		Key(EKeys::W, false, true);
		Key(EKeys::LeftShift, false, true);
		Check(StepTime - Noted < 120.0, FString::Printf(TEXT("%.0f km de carte en %.0f s"), TurnMeters * 0.001, StepTime - Noted));
		Check(Lowest > 0.8, FString::Printf(TEXT("jamais sous le sol (%.1f m au plus bas)"), Lowest));
		Check(Terrain->WorstTickMs < 60.0, FString::Printf(TEXT("le sol suit sans a-coup (pire image %.0f ms, %d carres solides)"), Terrain->WorstTickMs, Terrain->SolidCount()));
		Check(Digest() == Ground, TEXT("voler ne laisse aucune trace"));
		Mark = StepTime + 0.5;
		++Sub;
		return false;
	}
	case 7:
		Player->SetFlying(false);
		Mark = StepTime + 1.5;
		++Sub;
		return false;
	case 8:
	{
		Check(!Player->IsFlying() && Player->GetCharacterMovement()->IsMovingOnGround() && UpM(Me) > 0.5 && UpM(Me) < 1.6, FString::Printf(TEXT("on se pose sur le sol (%.2f m)"), UpM(Me)));
		Player->SetFlying(true);
		// Le lac de Moiry, au milieu.
		const double X = World::SouthOf(1108700.0), Y = World::WestOf(2610350.0);
		Player->SetActorLocation(AOffroadTerrain::OnGround(X, Y, 9000.0), false, nullptr, ETeleportType::ResetPhysics);
		Check(Terrain->WaterDepthM(X, Y) > 5.0, FString::Printf(TEXT("au-dessus du lac (%.0f m de fond)"), Terrain->WaterDepthM(X, Y)));
		Player->SetFlying(false);
		Check(Player->IsFlying(), TEXT("on ne peut pas se poser au milieu d'un lac"));
		// Sur le toit du garage.
		Player->SetActorLocation(FVector(0, 0, 3000), false, nullptr, ETeleportType::ResetPhysics);
		Player->SetFlying(false);
		Mark = StepTime + 1.0;
		++Sub;
		return false;
	}
	case 9:
		Check(!Player->IsFlying() && UpM(Me) > 2.5, FString::Printf(TEXT("on se pose sur un toit, pas dessous (%.1f m)"), UpM(Me)));
		Player->EnterJeep();
		Mark = StepTime + 0.5;
		++Sub;
		return false;
	case 10:
		Check(Player->IsAboard(), TEXT("assis dans la jeep"));
		Player->SetFlying(true);
		Mark = StepTime + 0.3;
		++Sub;
		return false;
	case 11:
		Check(Player->IsFlying() && !Player->IsAboard() && !Jeep->GetRider(), TEXT("voler depuis la jeep en fait descendre"));
		Player->EnterJeep();
		Mark = StepTime + 0.5;
		++Sub;
		return false;
	case 12:
		Check(Player->IsAboard() && !Player->IsFlying(), TEXT("monter dans la jeep arrete le vol"));
		Player->LeaveJeep();
		Point = 1;
		++Sub;
		if (!FApp::CanEverRender()) { return true; }
		return false;
	case 13:
	{
		// Images des alpages.
		const AOffroadAlp::FAlp& A = Alps[Point];
		const FVector2D Side = (A.Piste - A.At).GetSafeNormal().GetRotated(28.0) * 24.0 + A.At;
		Terrain->Prepare(Side.X, Side.Y);
		Player->SetFlying(true);
		Player->SetActorLocation(AOffroadTerrain::OnGround(Side.X, Side.Y, 300.0), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(FVector(A.At.X, A.At.Y, A.HighM + 2.0) * 100.0);
		Mark = StepTime + 6.0;
		Noted = FPlatformTime::Seconds();
		++Sub;
		return false;
	}
	case 14:
	{
		TActorIterator<AOffroadHorizon> Horizon(GetWorld());
		if ((!Terrain->GetView()->IsComplete() || Horizon->WaitingCount() > 0) && FPlatformTime::Seconds() - Noted < 25.0) { return false; }
		Shot(*FString::Printf(TEXT("alpage_%02d"), Point));
		Mark = StepTime + 0.6;
		Sub = ++Point < Alps.Num() ? 13 : 15;
		return false;
	}
	default: return true;
	}
}

// --- La partie enregistree --------------------------------------------------------

int32 AOffroadAutoTest::ReadStage() const
{
	FString Text;
	return Save && FFileHelper::LoadFileToString(Text, *(Save->GetFolder() / TEXT("etape.txt"))) ? FCString::Atoi(*Text) : 0;
}

void AOffroadAutoTest::WriteStage(int32 Stage) const
{
	FFileHelper::SaveStringToFile(FString::FromInt(Stage), *(Save->GetFolder() / TEXT("etape.txt")));
}

void AOffroadAutoTest::CompareSaved(bool bExact)
{
	TArray<uint8> Data;
	AOffroadSave::FMark Wanted;
	if (!FFileHelper::LoadFileToArray(Data, *(Save->GetFolder() / TEXT("marque.bin")))) { Check(false, TEXT("la marque de l'essai est la")); return; }
	FMemoryReader Ar(Data);
	Wanted.Archive(Ar);
	const FString Differs = Save->Look().Differs(Wanted, bExact);
	Check(Differs.IsEmpty(), FString::Printf(TEXT("tout est revenu : %d objets, %d carres de sol creuse, la jeep et moi a nos places %s"), Wanted.Things.Num(), Wanted.Tiles, *Differs));
}

bool AOffroadAutoTest::RunSave()
{
	if (StepTime == 0.0 || !Save)
	{
		// Dans l'image ou le monde commence, avant que quoi que ce soit ne bouge.
		Save = AOffroadSave::Get(GetWorld());
		if (!Save || Save->GetFolder().Contains(TEXT("/Partie"))) { Check(false, TEXT("l'essai a son propre dossier")); return true; }
		Point = ReadStage();
		if (Point == 1) { CompareSaved(true); }
		if (Point == 2) { CompareSaved(false); }
		Sub = 0;
	}
	if (StepTime < Mark) { return false; }
	const TArray<AOffroadAlp::FAlp>& Alps = AOffroadAlp::Get(GetWorld())->List();
	const AOffroadAlp::FAlp& Alp = Alps[3];
	const FString File = AOffroadSave::FileIn(Save->GetFolder());
	IFileManager& Files = IFileManager::Get();
	const auto Told = [this](const TCHAR* What) { return Player->Messages.ContainsByPredicate([What](const AOffroadCharacter::FMessage& M) { return M.Text.Contains(What); }); };
	const auto Keep = [this](const AOffroadSave::FMark& Now) { AOffroadSave::FMark Copy = Now; TArray<uint8> Data; FMemoryWriter Ar(Data); Copy.Archive(Ar); FFileHelper::SaveArrayToFile(Data, *(Save->GetFolder() / TEXT("marque.bin"))); };
	const auto Restart = [this](int32 Stage) { WriteStage(Stage); GetWorld()->GetFirstPlayerController()->ClientTravel(TEXT("?restart"), TRAVEL_Relative); Mark = 1.0e9; };
	static FDateTime Before;
	// Debout devant le drapeau, les yeux sur la boite.
	const auto AtFlag = [this, &Alps](int32 Which)
	{
		const FVector Flag = Alps[Which].Flag, Stand = (Flag + FVector(-130, 0, 0)) * 0.01;
		Terrain->Prepare(Stand.X, Stand.Y);
		Player->SetActorLocation(AOffroadTerrain::OnGround(Stand.X, Stand.Y, 92.0), false, nullptr, ETeleportType::ResetPhysics);
		LookAt(Flag);
	};
	const auto Times = [this](const TCHAR* What) { int32 N = 0; for (const AOffroadCharacter::FMessage& M : Player->Messages) { N += M.Text.Contains(What) ? 1 : 0; } return N; };

	if (Point == 0)
	{
		switch (Sub++)
		{
		case 0: Mark = StepTime + 1.5; return false;
		case 1:
			Check(!Files.FileExists(*File) && !Told(TEXT("Partie reprise")) && Save->Describe().Contains(TEXT("Pas encore")), TEXT("une partie neuve : rien ne s'enregistre tout seul"));
			AtFlag(0);
			Mark = StepTime + 0.3;
			return false;
		case 2:
			Check(Player->Touching().What == AOffroadCharacter::ETouch::Flag, TEXT("on voit le drapeau du garage"));
			Key(EKeys::E);
			Mark = StepTime + 1.5;
			return false;
		case 3:
			Check(!Save->IsBusy() && Files.FileExists(*File) && Told(TEXT("Garage : partie enregistrée")), TEXT("E au drapeau du garage enregistre"));
			// Loin de tout alpage, on creuse des traces.
			Player->EnterJeep();
			FullDrive();
			Terrain->SoakForTest(0.5, 0.8);
			Terrain->SetClock(21.25, 0.0);
			Jeep->ToggleLamps();
			Jeep->PlaceAt(AOffroadTerrain::OnGround(100.0, AOffroadTerrain::TrackY(100.0)), 0.0f);
			Mark = StepTime + 0.5;
			return false;
		case 4: Before = Files.GetTimeStamp(*File); Noted = StepTime; return false;
		case 5:
		{
			const double X = Jeep->GetActorLocation().X * 0.01;
			DriveTo(FVector2D(X + 8.0, AOffroadTerrain::TrackY(X + 8.0)), 4.0, 0.5);
			if (StepTime < Noted + 10.0) { --Sub; return false; }
			return false;
		}
		case 6:
			Stop();
			Check(Save->Describe().Contains(TEXT("Garage")) && Save->Describe().Contains(TEXT("touche E")), TEXT("le panneau dit ou l'on reprendrait, et comment enregistrer"));
			Player->LeaveJeep();
			// L'alpage de Nava. On y change un peu tout.
			AOffroadLink::Get(GetWorld())->PlaceJeep(Alp.Piste.X, Alp.Piste.Y);
			Mark = StepTime + 0.5;
			return false;
		case 7:
		{
			const FVector Near = Jeep->GetActorLocation() * 0.01;
			Terrain->Prepare(Near.X + 3.0, Near.Y + 3.0);
			Player->SetActorLocation(AOffroadTerrain::OnGround(Near.X + 2.0, Near.Y + 3.0, 96.0), false, nullptr, ETeleportType::ResetPhysics);
			for (int32 I = 0; I < 3; ++I) { AOffroadItemActor::Drop(GetWorld(), MakeItem(I == 1 ? "buche" : "planche", 0.9 - 0.1 * I), AOffroadTerrain::OnGround(Near.X + 5.0 + I, Near.Y - 4.0, 60.0), 25.0f * I); }
			std::optional<Item> One = MakeItem("piston_98", 0.31);
			Player->Inventory.Backpack.Place(One, 1, 2, false);
			Player->Inventory.Hands = MakeItem("carte");
			{
				FScopeLock Lock(&Jeep->SimLock);
				std::optional<Item> Plank = MakeItem("planche"), Tool = MakeItem("cric");
				Jeep->Sim.Roof.Place(Plank);
				Jeep->Sim.Trunk.Place(Tool, 0, 0, false);
			}
			Jeep->OnLoadChanged();
			Jeep->SetHoodOpen(true);
			{
				FJeepPaint Paint;
				Paint.Set(FJeepPaint::WholeCar, { 9, true });
				Paint.Set(static_cast<uint8>(EPanel::Hood), { 7, false });
				Jeep->GetBodywork()->SetPaint(Paint);
			}
			Mark = StepTime + 4.0;
			return false;
		}
		case 8:
			Check(Told(*(Alp.Name + TEXT(". Va au drapeau"))) && Files.GetTimeStamp(*File) == Before, TEXT("arriver a l'alpage l'annonce, sans enregistrer"));
			AtFlag(3);
			Mark = StepTime + 0.3;
			return false;
		case 9:
			Check(Player->Touching().What == AOffroadCharacter::ETouch::Flag && Player->Touching().Uid == 3, TEXT("on voit son drapeau"));
			Shot(TEXT("29_drapeau"));
			Key(EKeys::E);
			Key(EKeys::E);
			Mark = StepTime + 1.5;
			return false;
		case 10:
		{
			Check(Times(*(Alp.Name + TEXT(" : partie enregistrée"))) == 1 && Files.GetTimeStamp(*File) > Before, FString::Printf(TEXT("E au drapeau enregistre, une seule fois (%s)"), *Alp.Name));
			Check(Save->WorstCopyMs < 6.0, FString::Printf(TEXT("sans figer le jeu (%.1f ms au pire dans une image)"), Save->WorstCopyMs));
			// Un ami porte une lampe : elle appartient a cette partie.
			const FVector Aside = AOffroadTerrain::OnGround(Player->GetActorLocation().X * 0.01 + 2.0, Player->GetActorLocation().Y * 0.01 + 1.0, 96.0);
			FActorSpawnParameters Anyhow;
			Anyhow.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AOffroadCharacter* Friend = GetWorld()->SpawnActor<AOffroadCharacter>(Aside, FRotator::ZeroRotator, Anyhow);
			Friend->Inventory.Hands = MakeItem("lampe");
			Save->SaveNow();
			AOffroadSave::FMark Now = Save->Look();
			Now.Things.Add({ Friend->Inventory.Hands->Uid, TEXT("lampe"), FVector(Friend->GetActorLocation().X, Friend->GetActorLocation().Y, -1.0e7), 1.0 });
			Now.Things.Sort([](const AOffroadSave::FMark::FThing& A, const AOffroadSave::FMark::FThing& B) { return A.Uid < B.Uid; });
			Keep(Now);
			Before = Files.GetTimeStamp(*File);
			Friend->Destroy();
			// Rester a l'alpage n'enregistre rien. Puis on part, on perd des choses, et on quitte n'importe ou.
			AOffroadLink::Get(GetWorld())->PlaceJeep(OffroadMap::Places()[3].X, OffroadMap::Places()[3].Y);
			const FVector There = AOffroadTerrain::OnGround(OffroadMap::Places()[3].X + 4.0, OffroadMap::Places()[3].Y, 100.0);
			Terrain->Prepare(There.X * 0.01, There.Y * 0.01);
			Player->SetActorLocation(There, false, nullptr, ETeleportType::ResetPhysics);
			Player->Inventory = PlayerInventory();
			Mark = StepTime + 7.0;
			return false;
		}
		default:
			Check(Files.GetTimeStamp(*File) == Before, TEXT("ensuite, plus rien ne s'enregistre"));
			Restart(1);
			return false;
		}
	}
	if (Point == 1)
	{
		// Le meme jeu, un monde neuf : retour au dernier alpage.
		switch (Sub++)
		{
		case 0:
			Check(Told(TEXT("Partie reprise")), TEXT("le jeu dit ou l'on reprend"));
			{
				const FJeepPaint& Paint = Jeep->GetBodywork()->GetPaint();
				Check(Paint.Of[static_cast<int32>(EPanel::Hood)] == FJeepPaint::FCoat{ 7, false } && Paint.Of[static_cast<int32>(EPanel::Roof)] == FJeepPaint::FCoat{ 9, true }, TEXT("la jeep a garde ses couleurs : kaki mat, capot orange"));
			}
			Check(Jeep->IsHoodOpen() && Player->Inventory.Hands && Player->Inventory.Hands->Spec->Id == "carte" && Player->Inventory.Backpack.Width() == 6, TEXT("capot ouvert, carte en main, sac a dos"));
			Handed.Place[0] = Jeep->GetActorLocation().X; Handed.Place[1] = Jeep->GetActorLocation().Y; Handed.Place[2] = Jeep->GetActorLocation().Z;
			Mark = StepTime + 3.0;
			return false;
		case 1:
		{
			const FVector Was(Handed.Place[0], Handed.Place[1], Handed.Place[2]);
			const double Up = Player->GetActorLocation().Z * 0.01 - Terrain->MeshHeightM(Player->GetActorLocation().X * 0.01, Player->GetActorLocation().Y * 0.01);
			Check(FVector::Dist(Was, Jeep->GetActorLocation()) < 12.0 && Jeep->SpeedMs() < 0.1, FString::Printf(TEXT("la jeep reste ou elle etait (%.1f cm)"), FVector::Dist(Was, Jeep->GetActorLocation())));
			Check(Player->GetCharacterMovement()->IsMovingOnGround() && Up > 0.4 && Up < 1.6, FString::Printf(TEXT("je suis debout sur le sol (%.2f m)"), Up));
			// La meme chose quand on descend normalement : le frein a main doit tenir aussi.
			Jeep->SetHoodOpen(false);
			Player->EnterJeep();
			Mark = StepTime + 1.0;
			return false;
		}
		case 2: Player->LeaveJeep(); Mark = StepTime + 1.0; return false;
		case 3: Spot = FVector2D(Jeep->GetActorLocation()); Mark = StepTime + 4.0; return false;
		case 4:
			Check(FVector2D::Distance(Spot, FVector2D(Jeep->GetActorLocation())) < 4.0, FString::Printf(TEXT("garee dans la pente, elle ne descend pas toute seule (%.1f cm en 4 s, %.3f m/s)"), FVector2D::Distance(Spot, FVector2D(Jeep->GetActorLocation())), Jeep->SpeedMs()));
			Jeep->RaiseOnJack(1);
			Mark = StepTime + 3.5;
			return false;
		case 5:
			// La partie "reprise" relance le jeu, la jeep sur le cric.
			Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::Jack && Jeep->IsRaised(), TEXT("la jeep est sur le cric"));
			AtFlag(3);
			Mark = StepTime + 1.0;
			return false;
		case 6:
			// Le drapeau, puis on quitte le jeu.
			Key(EKeys::E);
			Keep(Save->Look());
			WriteStage(2);
			return false;
		case 7: return true;
		}
	}
	if (Point == 2)
	{
		// Un autre lancement du jeu.
		switch (Sub++)
		{
		case 0:
			Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::Jack && Jeep->IsRaised() && Jeep->GetJackedWheel() == 1, TEXT("la jeep est toujours sur le cric"));
			Check(Jeep->LowerToGround(), TEXT("on peut la redescendre"));
			Mark = StepTime + 4.0;
			return false;
		case 1:
		{
			Check(Jeep->GetHold() == AOffroadJeepPawn::EHold::None && Jeep->SpeedMs() < 0.1, TEXT("elle repose sur ses roues"));
			std::uint32_t Most = 0;
			for (const AOffroadSave::FMark::FThing& T : Save->Look().Things) { Most = FMath::Max<std::uint32_t>(Most, T.Uid); }
			Check(MakeItem("planche").Uid > Most, TEXT("un nouvel objet a un numero libre"));
			// Le fichier est abime pendant qu'on est loin : le precedent sert.
			AOffroadLink::Get(GetWorld())->PlaceJeep(OffroadMap::Places()[3].X, OffroadMap::Places()[3].Y);
			const FVector There = AOffroadTerrain::OnGround(OffroadMap::Places()[3].X + 4.0, OffroadMap::Places()[3].Y, 100.0);
			Terrain->Prepare(There.X * 0.01, There.Y * 0.01);
			Player->SetActorLocation(There, false, nullptr, ETeleportType::ResetPhysics);
			Mark = StepTime + 5.0;
			return false;
		}
		default:
		{
			TArray64<uint8> Data;
			FFileHelper::LoadFileToArray(Data, *File);
			UE_LOG(LogOffroad, Display, TEXT("ESSAI : la partie pese %.0f ko"), Data.Num() / 1024.0);
			for (int64 I = Data.Num() / 2; I < Data.Num() / 2 + 40 && I < Data.Num(); ++I) { Data[I] ^= 0x5A; }
			FFileHelper::SaveArrayToFile(Data, *File);
			Restart(3);
			return false;
		}
		}
	}
	if (Point == 3)
	{
		switch (Sub++)
		{
		case 0: Mark = StepTime + 1.0; return false;
		case 1:
		{
			TArray<FString> Found;
			Files.FindFiles(Found, *(Save->GetFolder() / TEXT("partie-illisible-*.sav")), true, false);
			Check(Found.Num() == 1 && Told(TEXT("illisible")) && Told(TEXT("Partie reprise")) && FVector2D::Distance(FVector2D(Player->GetActorLocation()) * 0.01, Alp.At) < 60.0, TEXT("un fichier abime est mis de cote, et l'enregistrement d'avant reprend"));
			WriteStage(4);
			Save->StartOver();
			Mark = 1.0e9;
			return false;
		}
		default: return true;
		}
	}
	if (Point == 4)
	{
		if (Sub++ == 0) { Mark = StepTime + 1.5; return false; }
		TArray<FString> Found;
		Files.FindFiles(Found, *(Save->GetFolder() / TEXT("partie-du-*.sav")), true, false);
		int32 Count = 0;
		for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { ++Count; }
		Check(Found.Num() == 1 && Player->GetActorLocation().Size2D() < 2000.0 && Count > 10 && Told(TEXT("Nouvelle partie")) && !Told(TEXT("Partie reprise")), FString::Printf(TEXT("recommencer : tout est neuf (%d objets), et l'ancienne partie est gardee"), Count));
		int32 Tiles = 0;
		{ FScopeLock Lock(&Terrain->GroundLock); Tiles = static_cast<int32>(Terrain->Field.AllTiles().size()); }
		Check(Tiles < 10 && !Player->Inventory.Hands, TEXT("plus aucune trace, mains vides"));
		return true;
	}
	// Une partie d'une ancienne version du jeu, gardee dans Tests/Parties : elle doit rester lisible.
	if (Sub++ == 0) { Mark = StepTime + 2.0; return false; }
	const AOffroadSave::FMark Now = Save->Look();
	// Elle date d'avant Vissoie : le garage a change de place, et tout doit s'y retrouver.
	int32 Lost = 0;
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It)
	{
		const FVector At = It->GetActorLocation() * 0.01;
		const double Above = At.Z - AOffroadTerrain::HeightM(At.X, At.Y);
		if (Above < -0.25 || Above > 1.5 || OffroadMap::World().WaterAt(At.X, At.Y).Found) { ++Lost; UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s a %.2f m du sol en (%.0f, %.0f)"), UTF8_TO_TCHAR(It->GetItem().Spec->Id.c_str()), Above, At.X, At.Y); }
	}
	const double CarUp = Jeep->GetActorLocation().Z * 0.01 - Terrain->MeshHeightM(Jeep->GetActorLocation().X * 0.01, Jeep->GetActorLocation().Y * 0.01);
	Check(Lost == 0 && CarUp > 0.2 && CarUp < 1.6, FString::Printf(TEXT("ses objets et la jeep sont poses au sol (%d perdus, jeep a %.2f m)"), Lost, CarUp));
	Check(Told(TEXT("Partie reprise")) && Now.Things.Num() > 15 && Now.Tiles > 0 && FVector2D::Distance(FVector2D(Now.Me), FVector2D(Now.Jeep)) < 6000.0 && FVector2D(Now.Jeep).Size() > 1.0e5, FString::Printf(TEXT("une ancienne partie se relit (%d objets, %d carres de sol creuse)"), Now.Things.Num(), Now.Tiles));
	Check(Jeep->GetBodywork()->GetPaint() == FJeepPaint(), TEXT("sa jeep, d'avant la peinture, est vert fonce"));
	return true;
}
