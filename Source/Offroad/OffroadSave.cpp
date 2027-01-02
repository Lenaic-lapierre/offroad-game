#include "OffroadSave.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadAlp.h"
#include "OffroadBodywork.h"
#include "OffroadCharacter.h"
#include "OffroadGameState.h"
#include "OffroadGarage.h"
#include "OffroadItemActor.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadSession.h"
#include "OffroadTerrain.h"

using namespace offroad;

namespace
{
	constexpr int64 PackedMagic = 0x5241504f;   // "OPAR"
	FString Earlier(const FString& Folder) { return Folder / TEXT("partie-avant.sav"); }

	FString AgoText(const FDateTime& When)
	{
		const FTimespan Ago = FDateTime::Now() - When;
		if (Ago.GetTotalMinutes() < 1.0) { return TEXT("à l'instant"); }
		if (Ago.GetTotalHours() < 1.0) { return FString::Printf(TEXT("il y a %d min"), static_cast<int32>(Ago.GetTotalMinutes())); }
		if (Ago.GetTotalHours() < 12.0) { return FString::Printf(TEXT("il y a %d h %02d"), static_cast<int32>(Ago.GetTotalHours()), Ago.GetMinutes()); }
		return FString::Printf(TEXT("le %02d.%02d à %02dh%02d"), When.GetDay(), When.GetMonth(), When.GetHour(), When.GetMinute());
	}

	// X va vers le sud, Y vers l'ouest.
	const TCHAR* WayText(const FVector2D& To)
	{
		static const TCHAR* const Names[] = { TEXT("au sud"), TEXT("au sud-ouest"), TEXT("à l'ouest"), TEXT("au nord-ouest"), TEXT("au nord"), TEXT("au nord-est"), TEXT("à l'est"), TEXT("au sud-est") };
		return Names[(FMath::RoundToInt32(FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)) / 45.0) + 8) % 8];
	}
}

namespace
{
	// Dans les premieres parties, le garage etait 100 m plus au nord-ouest, dans une vallee inventee qui n'existe plus.
	enum class EOldPlace { Garage, Valley, Map };
	EOldPlace OldPlace(const FVector& Cm)
	{
		const double X = Cm.X * 0.01, Y = Cm.Y * 0.01;
		if (FMath::Abs(X) < 14.0 && FMath::Abs(Y) < 14.0) { return EOldPlace::Garage; }
		return X > -60.0 && X < 330.0 && FMath::Abs(Y) < 140.0 ? EOldPlace::Valley : EOldPlace::Map;
	}

	// Carte refaite : un chalet a pu se retrouver a la place de quelque chose. On le pousse devant, cote piste. En metres.
	FVector2D PastChalets(const FVector& Cm, double Out)
	{
		const FVector2D At = FVector2D(Cm) * 0.01;
		for (const AOffroadAlp::FAlp& Alp : AOffroadAlp::Spots())
		{
			if (FVector2D::Distance(Alp.At, At) > 8.5) { continue; }
			const FVector2D Way = Alp.Piste - Alp.At, Side = FVector2D(-Way.Y, Way.X).GetSafeNormal();
			return Alp.At + Way.GetSafeNormal() * FMath::Min(Way.Size(), Out) + Side * FMath::Clamp((At - Alp.At) | Side, -4.0, 4.0);
		}
		return At;
	}
}

// Le garage garde ses affaires, le reste de la carte garde sa vraie place, et ce qui trainait dans la vallee disparue est range.
void AOffroadSave::MoveHome(const FVector& Shift)
{
	TArray<AOffroadItemActor*> Lost;
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It)
	{
		const FVector At = It->GetActorLocation();
		if (OldPlace(At) == EOldPlace::Valley) { Lost.Add(*It); }
		else if (OldPlace(At) == EOldPlace::Map) { It->SetActorLocation(At + Shift, false, nullptr, ETeleportType::TeleportPhysics); }
	}
	int32 Loose = 0;
	for (AOffroadItemActor* One : Lost)
	{
		const Item Object = One->GetItem();
		One->Destroy();
		// La jeep de depart est complete maintenant : l'arbre qu'il fallait aller chercher est deja monte.
		if (Object.Spec->Id == "arbre_arriere" && !Valley->Jeep->Sim.Part(Slot::RearShaft))
		{
			std::optional<Item> Shaft = Object;
			{
				FScopeLock Lock(&Valley->Jeep->SimLock);
				Valley->Jeep->Sim.Install(Slot::RearShaft, Shaft, WorkContext{ true, true, true, -1 });
			}
			Valley->Jeep->OnLoadChanged();
			if (!Shaft) { UE_LOG(LogOffroad, Display, TEXT("L'arbre arriere est monte sur la jeep")); continue; }
		}
		Valley->Rehome(Object, Loose);
	}
	// Les traces suivent la carte, par carres de 4 m.
	FScopeLock Lock(&Valley->Terrain->GroundLock);
	GroundField& Field = Valley->Terrain->Field;
	const int32 DX = FMath::RoundToInt32(Shift.X * 0.01 / GroundField::TileM), DY = FMath::RoundToInt32(Shift.Y * 0.01 / GroundField::TileM);
	std::vector<GroundField::Tile> All;
	for (const GroundField::Tile* T : Field.SortedTiles())
	{
		if (OldPlace(FVector(T->X + 0.5, T->Y + 0.5, 0.0) * (GroundField::TileM * 100.0)) != EOldPlace::Map) { continue; }
		All.push_back(*T);
		All.back().X += DX;
		All.back().Y += DY;
	}
	Field.Replace(std::move(All), Field.Now());
}

FString AOffroadSave::FileIn(const FString& InFolder) { return InFolder / TEXT("partie.sav"); }

AOffroadSave::AOffroadSave()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

AOffroadSave* AOffroadSave::Get(const UWorld* World)
{
	TActorIterator<AOffroadSave> It(World);
	return It ? *It : nullptr;
}

bool AOffroadSave::IsWanted()
{
	const TCHAR* Line = FCommandLine::Get();
	FString Value;
	if (FParse::Value(Line, TEXT("OffroadPartie="), Value)) { return true; }
	// La deuxieme fenetre d'un essai sur le meme PC ne doit pas ecraser la partie de la premiere.
	return !FParse::Value(Line, TEXT("OffroadTest="), Value) && !FParse::Param(Line, TEXT("OffroadTest")) && !FParse::Value(Line, TEXT("OffroadPair="), Value)
		&& !FParse::Value(Line, TEXT("OffroadRejoindre="), Value);
}

bool AOffroadSave::Begin(AOffroadGameState* InValley, AOffroadCharacter* InMe)
{
	Valley = InValley;
	Me = InMe;
	Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Partie"));
	FString Other;
	if (FParse::Value(FCommandLine::Get(), TEXT("OffroadPartie="), Other)) { Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FPaths::GetCleanFilename(Other)); }
	Closing = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &AOffroadSave::OnClosing);

	UOffroadSession* Session = UOffroadSession::Get(GetWorld());
	for (const FString& Path : { FileIn(Folder), Earlier(Folder) })
	{
		if (!FPaths::FileExists(Path)) { continue; }
		const double Start = FPlatformTime::Seconds();
		SaveFile File;
		const ERestore Result = ReadFile(Path, File) ? Restore(File) : ERestore::Unreadable;
		if (Result == ERestore::Done)
		{
			UE_LOG(LogOffroad, Display, TEXT("Partie reprise en %.0f ms : %s"), (FPlatformTime::Seconds() - Start) * 1000.0, *FPaths::GetCleanFilename(Path));
			return true;
		}
		// On ne l'efface pas : elle pourra peut-etre se reparer.
		const FString Aside = Folder / FString::Printf(TEXT("partie-illisible-%s.sav"), *FDateTime::Now().ToString());
		IFileManager::Get().Move(*Aside, *Path);
		UE_LOG(LogOffroad, Error, TEXT("Partie illisible, mise de cote : %s"), *FPaths::GetCleanFilename(Aside));
		if (Session) { Session->Tell(TEXT("Une partie enregistrée est illisible. Je l'ai mise de côté dans le dossier Partie")); }
		// A moitie relue : on repart d'un monde propre plutot que de melanger.
		if (Result == ERestore::Half) { Restart(); return true; }
	}
	return false;
}

void AOffroadSave::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Valley || !Me || GetNetMode() == NM_Client) { return; }
	if (Writing.IsValid() && Writing.IsCompleted())
	{
		const bool bOk = Writing.GetResult();
		const auto Tell = [this](const FString& Text) { Me->Say(Text); if (Asker.IsValid() && Asker != Me) { Asker->Inform(Text); } };
		if (bOk)
		{
			LastWhen = FDateTime::Now();
			LastPlace = Valley->Alps->List()[PackedAlp].Name;
			UE_LOG(LogOffroad, Display, TEXT("Partie enregistree : %s"), *LastPlace);
			Tell(LastPlace + TEXT(" : partie enregistrée"));
		}
		else { Tell(TEXT("Impossible d'enregistrer la partie. Le disque est-il plein ?")); }
		bFailed = !bOk;
		Writing = {};
	}
	if (bAsked && !bCopying && !Writing.IsValid())
	{
		bCopying = true;
		bAsked = false;
		FScopeLock Lock(&Valley->Terrain->GroundLock);
		Copy.Begin(Valley->Terrain->Field);
	}
	if (!bCopying) { return; }
	const double Start = FPlatformTime::Seconds();
	bool bDone;
	{
		FScopeLock Lock(&Valley->Terrain->GroundLock);
		bDone = Copy.Continue(Valley->Terrain->Field, 0.6);
	}
	if (bDone)
	{
		bCopying = false;
		Writing = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Packed = Pack()] { return WriteFile(*Packed); }, UE::Tasks::ETaskPriority::BackgroundLow);
	}
	WorstCopyMs = FMath::Max(WorstCopyMs, (FPlatformTime::Seconds() - Start) * 1000.0);
}

void AOffroadSave::Ask(int32 Flag, AOffroadCharacter* Who)
{
	if (IsBusy() || !Valley->Alps->List().IsValidIndex(Flag)) { return; }
	bAsked = true;
	PackedAlp = Flag;
	Asker = Who;
}

void AOffroadSave::OnClosing(UWorld* World)
{
	if (World != GetWorld() || bClosed) { return; }
	// Quitter juste apres avoir appuye : on finit.
	if (bAsked || bCopying) { SaveNow(); }
	bClosed = true;
}

void AOffroadSave::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(Closing);
	if (Writing.IsValid()) { Writing.Wait(); }
	Super::EndPlay(EndPlayReason);
}

void AOffroadSave::SaveNow()
{
	if (bClosed || !Valley || !Me || !Valley->Jeep || GetNetMode() == NM_Client) { return; }
	if (Writing.IsValid()) { Writing.Wait(); Writing = {}; }
	const double Start = FPlatformTime::Seconds();
	{
		FScopeLock Lock(&Valley->Terrain->GroundLock);
		Copy.Begin(Valley->Terrain->Field);
		Copy.Continue(Valley->Terrain->Field, -1.0);
	}
	bAsked = bCopying = false;
	bFailed = !WriteFile(*Pack());
	if (!bFailed) { LastWhen = FDateTime::Now(); LastPlace = Valley->Alps->List()[PackedAlp].Name; }
	UE_LOG(LogOffroad, Display, TEXT("Partie enregistree en %.0f ms"), (FPlatformTime::Seconds() - Start) * 1000.0);
}

AOffroadSave::FMark AOffroadSave::Look() const
{
	FMark Mark;
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It)
	{
		if (!It->IsActorBeingDestroyed()) { Mark.Things.Add({ It->GetItem().Uid, FString(UTF8_TO_TCHAR(It->GetItem().Spec->Id.c_str())), It->GetActorLocation(), It->GetItem().Condition }); }
	}
	for (const Item& One : Me->Inventory.Everything()) { Mark.Things.Add({ One.Uid, FString(UTF8_TO_TCHAR(One.Spec->Id.c_str())), FVector::ZeroVector, One.Condition }); }
	Mark.Things.Sort([](const FMark::FThing& A, const FMark::FThing& B) { return A.Uid < B.Uid; });
	Mark.Layout = Valley->Jeep->Layout();
	Mark.Paint = Valley->Jeep->GetBodywork()->GetPaint().Write();
	Mark.Jeep = Valley->Jeep->GetActorLocation();
	Mark.JeepYaw = Valley->Jeep->GetActorRotation().Yaw;
	Mark.Held = static_cast<int32>(Valley->Jeep->GetHold()) * 10 + Valley->Jeep->GetJackedWheel();
	Mark.Me = Me->GetActorLocation();
	Mark.Water = Valley->Terrain->GetWater();
	Mark.Hour = Valley->Terrain->GetHour();
	{ FScopeLock Lamps(&Valley->Jeep->SimLock); Mark.bLamps = Valley->Jeep->Input.Lamps; }
	Mark.Pools = Valley->Terrain->GetPools();
	FScopeLock Lock(&Valley->Terrain->GroundLock);
	Mark.Ground = Valley->Terrain->Shared.Digest();
	Mark.Tiles = static_cast<int32>(Valley->Terrain->Field.AllTiles().size());
	for (const auto& Pair : Valley->Terrain->Field.AllTiles())
	{
		for (const GroundNode& N : Pair.second.Nodes) { Mark.DepthM += FMath::Abs(N.DepthM); }
		for (const float D : Pair.second.Coarse) { Mark.DepthM += 4.0 * FMath::Abs(D); }
	}
	return Mark;
}

void AOffroadSave::FMark::Archive(FArchive& Ar)
{
	int32 Count = Things.Num();
	Ar << Count;
	Things.SetNum(FMath::Clamp(Count, 0, 100000));
	for (FThing& T : Things) { Ar << T.Uid << T.What << T.At << T.Condition; }
	Ar << Layout << Ground << Tiles << Held << DepthM << Water << Pools << JeepYaw << Jeep << Me << Hour << bLamps << Paint;
}

FString AOffroadSave::FMark::Differs(const FMark& Other, bool bExact) const
{
	if (Things.Num() != Other.Things.Num()) { return FString::Printf(TEXT("%d objets au lieu de %d"), Things.Num(), Other.Things.Num()); }
	for (int32 I = 0; I < Things.Num(); ++I)
	{
		const FThing& A = Things[I];
		const FThing& B = Other.Things[I];
		if (A.Uid != B.Uid || A.What != B.What || FMath::Abs(A.Condition - B.Condition) > 1.0e-9) { return FString::Printf(TEXT("%s au lieu de %s"), *A.What, *B.What); }
		// Ce qu'un ami portait se retrouve par terre : la hauteur change.
		const bool bLaidDown = B.At.Z < -5.0e6;
		if (bLaidDown ? FVector::Dist2D(A.At, B.At) > 1.0 : FVector::Dist(A.At, B.At) > 1.0) { return FString::Printf(TEXT("%s a bouge de %.1f cm"), *A.What, FVector::Dist(A.At, B.At)); }
	}
	if (Layout != Other.Layout) { return TEXT("la jeep n'a pas les memes pieces ou le meme chargement"); }
	if (Paint != Other.Paint) { return TEXT("la jeep n'a pas les memes couleurs"); }
	if (Held != Other.Held) { return FString::Printf(TEXT("pont ou cric : %d au lieu de %d"), Held, Other.Held); }
	if (FVector::Dist(Jeep, Other.Jeep) > 3.0 || FMath::Abs(FMath::FindDeltaAngleDegrees(JeepYaw, Other.JeepYaw)) > 0.5) { return FString::Printf(TEXT("la jeep est a %.1f cm de sa place"), FVector::Dist(Jeep, Other.Jeep)); }
	if (FVector::Dist(Me, Other.Me) > 5.0) { return FString::Printf(TEXT("le joueur est a %.1f cm de sa place"), FVector::Dist(Me, Other.Me)); }
	if (FMath::Abs(Pools - Other.Pools) > 0.02) { return TEXT("les flaques n'ont pas la meme eau"); }
	if (FMath::Abs(Hour - Other.Hour) > 0.001 || bLamps != Other.bLamps) { return TEXT("l'heure ou les phares ont change"); }
	if (FMath::Abs(Water - Other.Water) > 0.02) { return TEXT("le sol n'est pas aussi mouille"); }
	if (Tiles != Other.Tiles || FMath::Abs(DepthM - Other.DepthM) > 0.01 * Other.DepthM) { return FString::Printf(TEXT("traces : %d carres au lieu de %d"), Tiles, Other.Tiles); }
	if (bExact && Ground != Other.Ground) { return TEXT("les traces different un peu"); }
	return FString();
}

TSharedRef<AOffroadSave::FPacked> AOffroadSave::Pack() const
{
	TSharedRef<FPacked> Packed = MakeShared<FPacked>();
	Packed->Folder = Folder;
	Packed->Ground = Copy.Take();
	Packed->Clock = Copy.Clock();
	SaveFile& File = Packed->File;
	const AOffroadTerrain& Terrain = *Valley->Terrain;
	{
		Bytes Out;
		ByteWriter W(Out);
		W.Whole(OffroadMap::World().Checksum(), 4);
		W.Whole(FDateTime::Now().GetTicks(), 8);
		File.Put("carte", MoveTemp(Out));
	}
	{
		// Ou est le garage dans la vraie vallee : si on le deplace un jour, tout se retrouve.
		Bytes Out;
		ByteWriter W(Out);
		for (const double V : { World::GarageEast, World::GarageNorth, World::GarageAltM }) { W.F64(V); }
		File.Put("repere", MoveTemp(Out));
	}
	{
		const FTCHARToUTF8 Name(*Valley->Alps->List()[FMath::Max(0, PackedAlp)].Name);
		File.Put("lieu", Bytes(reinterpret_cast<const uint8*>(Name.Get()), reinterpret_cast<const uint8*>(Name.Get()) + Name.Length()));
	}
	{
		Bytes Out;
		ByteWriter W(Out);
		W.F64(Terrain.GetRain());
		W.F64(Terrain.GetWater());
		W.Whole(Terrain.IsRaining() ? 1 : 0, 1);
		W.F64(Terrain.GetPools());
		File.Put("temps", MoveTemp(Out));
	}
	{
		Bytes Out;
		ByteWriter W(Out);
		W.F64(Terrain.GetHour());
		W.F64(Terrain.GetPace());
		File.Put("heure", MoveTemp(Out));
	}
	{
		Bytes Out;
		Valley->Jeep->WriteSave(Out);
		File.Put("jeep", MoveTemp(Out));
	}
	{
		const TArray<uint8> Coats = Valley->Jeep->GetBodywork()->GetPaint().Write();
		File.Put("peinture", Bytes(Coats.GetData(), Coats.GetData() + Coats.Num()));
	}
	{
		Bytes Out;
		Valley->Link->WriteThings(Out);
		File.Put("objets", MoveTemp(Out));
	}
	{
		// A bord ou en vol, on reprend a pied, la ou l'on peut se tenir.
		const FVector Where = Me->StandingPlace();
		const FRotator Eyes = Me->GetControlRotation();
		Bytes Out;
		ByteWriter W(Out);
		for (const double V : { Where.X, Where.Y, Where.Z, Eyes.Pitch, Eyes.Yaw }) { W.F64(V); }
		StateIO::PutBag(W, Me->Inventory);
		File.Put("joueur", MoveTemp(Out));
	}
	{
		// Ce que porte un ami appartient a cette partie : on le retrouvera par terre, la ou il etait.
		TArray<const AOffroadCharacter*> Friends;
		for (TActorIterator<AOffroadCharacter> It(GetWorld()); It; ++It) { if (*It != Me && !It->Inventory.Everything().empty()) { Friends.Add(*It); } }
		Bytes Out;
		ByteWriter W(Out);
		W.Whole(Friends.Num(), 1);
		for (const AOffroadCharacter* Friend : Friends)
		{
			const FVector Where = Friend->StandingPlace();
			for (const double V : { Where.X, Where.Y, Where.Z }) { W.F64(V); }
			const std::vector<Item> All = Friend->Inventory.Everything();
			W.Whole(static_cast<int64>(All.size()), 1);
			for (const Item& One : All) { StateIO::Put(W, One); }
		}
		File.Put("amis", MoveTemp(Out));
	}
	return Packed;
}

// Sans toucher au jeu : peut se faire en arriere-plan.
bool AOffroadSave::WriteFile(FPacked& Packed)
{
	Bytes Ground, All;
	GroundCopy::Join(Packed.Clock, Packed.Ground, Ground);
	Packed.File.Put("sol", MoveTemp(Ground));
	Packed.File.Write(All);
	int64 Size = 0;
	if (!FCompression::CompressMemoryBound(NAME_Zlib, Size, static_cast<int64>(All.size()))) { return false; }
	TArray64<uint8> Small;
	Small.SetNumUninitialized(12 + Size);
	if (!FCompression::CompressMemory(NAME_Zlib, Small.GetData() + 12, Size, All.data(), static_cast<int64>(All.size()), COMPRESS_BiasSpeed)) { return false; }
	Small.SetNum(12 + Size, EAllowShrinking::No);
	Bytes Head;
	ByteWriter W(Head);
	W.Whole(PackedMagic, 4);
	W.Whole(static_cast<int64>(All.size()), 8);
	FMemory::Memcpy(Small.GetData(), Head.data(), 12);

	// Un fichier a part, puis un simple changement de nom : une coupure de courant ne peut pas abimer la partie.
	IFileManager& Files = IFileManager::Get();
	Files.MakeDirectory(*Packed.Folder, true);
	const FString Now = FileIn(Packed.Folder), Next = Packed.Folder / TEXT("partie.tmp");
	if (!FFileHelper::SaveArrayToFile(Small, *Next) || Files.FileSize(*Next) != Small.Num()) { return false; }
	if (Files.FileExists(*Now) && !Files.Move(*Earlier(Packed.Folder), *Now, true)) { return false; }
	return Files.Move(*Now, *Next, true);
}

bool AOffroadSave::ReadFile(const FString& Path, SaveFile& Out)
{
	TArray64<uint8> Small;
	if (!FFileHelper::LoadFileToArray(Small, *Path) || Small.Num() < 13) { return false; }
	ByteReader R(Small.GetData(), 12);
	const int64 Known = R.Whole(4, false), Size = R.Whole(8, false);
	if (Known != PackedMagic || Size <= 0 || Size > (static_cast<int64>(4) << 30)) { return false; }
	Bytes All(static_cast<size_t>(Size));
	return FCompression::UncompressMemory(NAME_Zlib, All.data(), Size, Small.GetData() + 12, Small.Num() - 12) && Out.Read(All);
}

// Une nouveaute du jeu se range dans un nouveau morceau, facultatif : les anciennes parties restent lisibles.
AOffroadSave::ERestore AOffroadSave::Restore(const SaveFile& File)
{
	const Bytes* Map = File.Find("carte");
	const Bytes* Sky = File.Find("temps");
	const Bytes* Car = File.Find("jeep");
	const Bytes* Things = File.Find("objets");
	const Bytes* Mine = File.Find("joueur");
	const Bytes* Ground = File.Find("sol");
	const Bytes* Friends = File.Find("amis");
	if (!Map || !Sky || !Car || !Things || !Mine || !Ground || !Friends) { return ERestore::Unreadable; }
	AOffroadTerrain& Terrain = *Valley->Terrain;

	// D'abord ce qui se lit sans rien changer : une partie a moitie lue ne doit pas commencer.
	ByteReader M(Map->data(), Map->size());
	const bool bSameMap = static_cast<uint32>(M.Whole(4, false)) == OffroadMap::World().Checksum();
	const FDateTime When(M.Whole(8, false));
	ByteReader P(Mine->data(), Mine->size());
	FVector Where;
	FRotator Eyes(0, 0, 0);
	Where.X = P.F64(); Where.Y = P.F64(); Where.Z = P.F64(); Eyes.Pitch = P.F64(); Eyes.Yaw = P.F64();
	PlayerInventory Bag;
	if (!StateIO::GetBag(P, Bag) || !P.Done() || Where.ContainsNaN() || Eyes.ContainsNaN()) { return ERestore::Unreadable; }
	struct FLeft { FVector Where; Item Object; };
	TArray<FLeft> Left;
	ByteReader F(Friends->data(), Friends->size());
	for (int64 N = F.Whole(1, false); N > 0; --N)
	{
		FVector There;
		There.X = F.F64(); There.Y = F.F64(); There.Z = F.F64();
		for (int64 K = F.Whole(1, false); K > 0; --K)
		{
			std::optional<Item> One;
			if (!StateIO::Get(F, One) || !One) { return ERestore::Unreadable; }
			Left.Add({ There, *One });
		}
	}
	if (!F.Good() || !F.Done()) { return ERestore::Unreadable; }

	{
		FScopeLock Lock(&Terrain.GroundLock);
		if (!Terrain.Shared.ReadAll(*Ground)) { return ERestore::Unreadable; }
	}
	double Was[3] = { 2611300.0, 1118476.0, 1198.0 };
	if (const Bytes* Mark = File.Find("repere")) { ByteReader G(Mark->data(), Mark->size()); for (double& V : Was) { V = G.F64(); } if (!G.Done()) { return ERestore::Half; } }
	const FVector Shift((World::GarageNorth - Was[1]) * 100.0, (World::GarageEast - Was[0]) * 100.0, (Was[2] - World::GarageAltM) * 100.0);
	const auto Elsewhere = [&](const FVector& Old) -> TOptional<FVector2D>
	{
		if (bSameMap || OldPlace(Old) == EOldPlace::Garage) { return {}; }
		if (!Shift.IsNearlyZero() && OldPlace(Old) == EOldPlace::Valley) { return FVector2D(16.0, 0.0); }
		return PastChalets(Old + Shift, 1.0e3);
	};
	if (!Valley->Link->RestoreThings(*Things) || !Valley->Jeep->ReadSave(*Car, Elsewhere)) { return ERestore::Half; }
	{
		// Une partie d'avant la peinture : la jeep est vert fonce.
		FJeepPaint Paint;
		if (const Bytes* Coats = File.Find("peinture")) { Paint.Read(Coats->data(), static_cast<int32>(Coats->size())); }
		Valley->Jeep->GetBodywork()->SetPaint(Paint);
	}
	ByteReader S(Sky->data(), Sky->size());
	const double Rain = S.F64(), Water = S.F64();
	const bool bRaining = S.Whole(1, false) != 0;
	// Une partie d'avant les flaques n'en dit rien.
	const double Pools = S.Done() ? FMath::Max(Water, Weather::StartPools) : S.F64();
	Terrain.FollowWeather(Rain, { Water, Pools }, bRaining);
	// Une partie d'avant l'heure qui tourne reprend au matin.
	if (const Bytes* Time = File.Find("heure"))
	{
		ByteReader T(Time->data(), Time->size());
		const double Hour = T.F64(), Pace = T.F64();
		if (T.Done()) { Terrain.SetClock(Hour, Pace); }
	}

	Me->Inventory = Bag;
	if (!Shift.IsNearlyZero())
	{
		UE_LOG(LogOffroad, Display, TEXT("Partie d'avant Vissoie : le garage a change de place"));
		MoveHome(Shift);
		const auto Moved = [&Shift](const FVector& At, const FVector& Home) { return OldPlace(At) == EOldPlace::Garage ? At : OldPlace(At) == EOldPlace::Map ? At + Shift : Home; };
		Where = Moved(Where, FVector(900, 320, 100));
		for (FLeft& L : Left) { L.Where = Moved(L.Where, FVector(1100, 500, 100)); }
	}
	Terrain.Prepare(Where.X * 0.01, Where.Y * 0.01);
	if (!bSameMap)
	{
		// La carte a ete refaite depuis : le relief a pu bouger un peu.
		UE_LOG(LogOffroad, Display, TEXT("Partie faite sur une carte un peu differente : tout est repose au sol"));
		const FVector2D Stand = PastChalets(Where, 12.0);
		Terrain.Prepare(Stand.X, Stand.Y);
		Where = AOffroadTerrain::OnGround(Stand.X, Stand.Y, 100.0);
		TArray<AOffroadItemActor*> Lost;
		for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It)
		{
			const FVector At = It->GetActorLocation() * 0.01;
			const double Up = At.Z - AOffroadTerrain::HeightM(At.X, At.Y);
			if (Up < -0.2 || Up > 3.0 || PastChalets(It->GetActorLocation(), 9.5) != FVector2D(At)) { Lost.Add(*It); }
		}
		for (AOffroadItemActor* One : Lost)
		{
			const FVector2D At = PastChalets(One->GetActorLocation(), 9.5);
			Terrain.Prepare(At.X, At.Y);
			AOffroadItemActor::Drop(GetWorld(), One->GetItem(), AOffroadTerrain::OnGround(At.X, At.Y, 60.0), static_cast<float>(One->GetActorRotation().Yaw));
			One->Destroy();
		}
	}
	for (int32 I = 0; I < Left.Num(); ++I)
	{
		Terrain.Prepare(Left[I].Where.X * 0.01, Left[I].Where.Y * 0.01);
		AOffroadItemActor::Drop(GetWorld(), Left[I].Object, Left[I].Where + FRotator(0, 60.0 * I, 0).Vector() * (I == 0 ? 0.0 : 55.0 + 8.0 * I), 60.0f * I);
	}
	Me->SetActorLocation(Where, false, nullptr, ETeleportType::ResetPhysics);
	if (AController* Head = Me->GetController()) { Head->SetControlRotation(Eyes); }
	if (const Bytes* Name = File.Find("lieu")) { LastPlace = FString(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(Name->data()), static_cast<int32>(Name->size()))); }
	LastWhen = When;
	Me->Say(FString::Printf(TEXT("Partie reprise : %s, %s"), *LastPlace, *AgoText(When)));
	return ERestore::Done;
}

void AOffroadSave::StartOver()
{
	UOffroadSession* Session = UOffroadSession::Get(GetWorld());
	if (!Session || !Me) { return; }
	if (Session->GetState() != UOffroadSession::EState::Alone) { Me->Say(TEXT("Ferme d'abord ta partie à ton ami")); return; }
	if (Writing.IsValid()) { Writing.Wait(); Writing = {}; }
	bCopying = false;
	IFileManager& Files = IFileManager::Get();
	const FString Kept = FString::Printf(TEXT("partie-du-%s.sav"), *FDateTime::Now().ToString());
	// La derniere lisible : si le fichier principal a ete mis de cote, c'est celle d'avant.
	const FString Last = Files.FileExists(*FileIn(Folder)) ? FileIn(Folder) : Earlier(Folder);
	if (Files.FileExists(*Last) && !Files.Move(*(Folder / Kept), *Last, true)) { Me->Say(TEXT("Impossible de garder l'ancienne partie : je ne recommence pas")); return; }
	Files.Delete(*Earlier(Folder));
	Session->Tell(TEXT("Nouvelle partie. L'ancienne est gardée dans le dossier Partie"));
	Restart();
}

void AOffroadSave::Restart()
{
	bClosed = true;
	if (UOffroadSession* Session = UOffroadSession::Get(GetWorld())) { Session->HoldNews(); }
	GetWorld()->GetFirstPlayerController()->ClientTravel(TEXT("?restart"), TRAVEL_Relative);
}

FString AOffroadSave::Describe() const
{
	if (bFailed) { return TEXT("Impossible d'enregistrer. Le disque est-il plein ?"); }
	if (!Valley || !Me) { return FString(); }
	const FString Last = LastPlace.IsEmpty() ? FString(TEXT("Pas encore enregistrée.")) : FString::Printf(TEXT("Enregistrée : %s, %s."), *LastPlace, *AgoText(LastWhen));
	double Far = 0.0;
	const FVector2D Here = FVector2D(Me->GetActorLocation()) * 0.01;
	const int32 Near = Valley->Alps->Nearest(Here, Far);
	const AOffroadAlp::FAlp& Next = Valley->Alps->List()[Near];
	const FString Way = Far < 1000.0 ? FString::Printf(TEXT("%.0f m"), Far) : FString::Printf(TEXT("%.1f km"), Far * 0.001);
	return Last + FString::Printf(TEXT("\nPour enregistrer : au drapeau, touche E. Le plus proche : %s, à %s %s. Quitter sans enregistrer fait reprendre au dernier drapeau."), *Next.Name, *Way, WayText(Next.At - Here));
}
