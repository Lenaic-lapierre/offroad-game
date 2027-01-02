#include "OffroadShare.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Offroad.h"
#include "OffroadBodywork.h"
#include "OffroadCharacter.h"
#include "OffroadGarage.h"
#include "OffroadItemActor.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadPlayerController.h"
#include "OffroadSession.h"
#include "OffroadSoundscape.h"
#include "OffroadGameState.h"

using namespace offroad;

// --- Messages -----------------------------------------------------------------

void FDeed::Write(Bytes& Out) const
{
	ByteWriter W(Out);
	W.Whole(static_cast<uint8>(Kind), 1);
	W.Whole(Who, 1);
	W.Whole(Ticket, 2);
	for (const double V : { At.X, At.Y, At.Z, Yaw }) { W.F32(static_cast<float>(V)); }
	W.Whole(Uid, 4);
	W.Whole(Point, 1);
	W.Whole(Index, 1);
	W.Whole(bOnStand ? 1 : 0, 1);
	W.Whole(Move.Uid, 4);
	W.Whole(static_cast<uint8>(Move.From), 1);
	W.Whole(static_cast<uint8>(Move.To), 1);
	W.Whole(Move.X, 2);
	W.Whole(Move.Y, 2);
	W.Whole(Move.Rotated ? 1 : 0, 1);
	StateIO::PutBag(W, Bag);
}

bool FDeed::Read(const Bytes& In)
{
	ByteReader R(In.data(), In.size());
	Kind = static_cast<EKind>(R.Whole(1, false));
	Who = static_cast<uint8>(R.Whole(1, false));
	Ticket = static_cast<uint16>(R.Whole(2, false));
	At.X = R.F32(); At.Y = R.F32(); At.Z = R.F32(); Yaw = R.F32();
	Uid = static_cast<uint32>(R.Whole(4, false));
	Point = static_cast<uint8>(R.Whole(1, false));
	Index = static_cast<uint8>(R.Whole(1, false));
	bOnStand = R.Whole(1, false) != 0;
	Move.Uid = static_cast<uint32>(R.Whole(4, false));
	Move.From = static_cast<MoveOrder::Place>(R.Whole(1, false));
	Move.To = static_cast<MoveOrder::Place>(R.Whole(1, false));
	Move.X = static_cast<int>(R.Whole(2, true));
	Move.Y = static_cast<int>(R.Whole(2, true));
	Move.Rotated = R.Whole(1, false) != 0;
	return StateIO::GetBag(R, Bag) && R.Done() && Kind < EKind::Count && !At.ContainsNaN();
}

void FDone::Write(Bytes& Out) const
{
	ByteWriter W(Out);
	W.Whole(Who, 1);
	W.Whole(Ticket, 2);
	W.Whole(bOk ? 1 : 0, 1);
	StateIO::PutBag(W, Bag);
	W.Whole(Says.Num(), 1);
	for (const FString& Text : Says)
	{
		const FTCHARToUTF8 Letters(*Text);
		const int32 Long = FMath::Min(Letters.Length(), 1000);
		W.Whole(Long, 2);
		for (int32 I = 0; I < Long; ++I) { W.Whole(static_cast<uint8>(Letters.Get()[I]), 1); }
	}
}

bool FDone::Read(const Bytes& In)
{
	ByteReader R(In.data(), In.size());
	Who = static_cast<uint8>(R.Whole(1, false));
	Ticket = static_cast<uint16>(R.Whole(2, false));
	bOk = R.Whole(1, false) != 0;
	if (!StateIO::GetBag(R, Bag)) { return false; }
	for (int64 Left = R.Whole(1, false); Left > 0 && R.Good(); --Left)
	{
		std::string Letters;
		for (int64 Long = R.Whole(2, false); Long > 0 && R.Good(); --Long) { Letters.push_back(static_cast<char>(R.Whole(1, true))); }
		Says.Add(FString(UTF8_TO_TCHAR(Letters.c_str())));
	}
	return R.Good() && R.Done();
}

// --- Les objets, l'etabli et la chaine ----------------------------------------------

namespace
{
	AOffroadGarage* GarageOf(const UWorld* World)
	{
		const AOffroadGameState* Valley = World->GetGameState<AOffroadGameState>();
		return Valley ? Valley->Garage : nullptr;
	}

	AOffroadCharacter* ByNumber(const UWorld* World, uint8 Number)
	{
		for (TActorIterator<AOffroadCharacter> It(World); It; ++It) { if (It->GetNumber() == Number) { return *It; } }
		return nullptr;
	}
}

uint64 AOffroadLink::WriteThings(Bytes& Out) const
{
	TArray<const AOffroadItemActor*> All;
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { if (!It->IsActorBeingDestroyed()) { All.Add(*It); } }
	All.Sort([](const AOffroadItemActor& A, const AOffroadItemActor& B) { return A.GetItem().Uid < B.GetItem().Uid; });
	ByteWriter W(Out);
	W.Whole(All.Num(), 2);
	for (const AOffroadItemActor* One : All)
	{
		StateIO::Put(W, One->GetItem());
		const FVector P = One->GetActorLocation();
		const FQuat Q = One->GetActorQuat();
		for (const double V : { P.X, P.Y, P.Z, Q.X, Q.Y, Q.Z, Q.W }) { W.F32(static_cast<float>(V)); }
	}
	const AOffroadGarage* Garage = GarageOf(GetWorld());
	StateIO::PutMotor(W, Garage->Stand);
	const AOffroadGarage::FHoist Hoist = Garage->GetHoist();
	W.Whole(Hoist.Count, 1);
	W.Whole((Hoist.bToStand ? 1 : 0) | (Hoist.bFromTrunk ? 2 : 0) | (Hoist.bExchange ? 4 : 0), 1);
	W.F32(static_cast<float>(Hoist.NewLengthCm));
	for (const double V : { Hoist.From.X, Hoist.From.Y, Hoist.From.Z }) { W.F32(static_cast<float>(V)); }
	const uint64 Print = StateIO::Print(Out);
	// Le temps ecoule change sans cesse : il ne compte pas comme un changement.
	W.Whole(Hoist.Leg, 1);
	W.F32(static_cast<float>(Hoist.Time));
	return Print;
}

bool AOffroadLink::ReadThings(const Bytes& In)
{
	struct FThing { Item Object; FTransform Place; };
	TArray<FThing> All;
	ByteReader R(In.data(), In.size());
	const int64 Count = R.Whole(2, false);
	for (int64 I = 0; I < Count; ++I)
	{
		std::optional<Item> One;
		if (!StateIO::Get(R, One) || !One) { return false; }
		FVector P;
		FQuat Q;
		P.X = R.F32(); P.Y = R.F32(); P.Z = R.F32();
		Q.X = R.F32(); Q.Y = R.F32(); Q.Z = R.F32(); Q.W = R.F32();
		Q.Normalize();
		All.Add({ *One, FTransform(Q, P) });
	}
	EngineBuild Stand;
	if (!StateIO::GetMotor(R, Stand)) { return false; }
	AOffroadGarage::FHoist Hoist;
	Hoist.Count = static_cast<uint8>(R.Whole(1, false));
	const int64 Flags = R.Whole(1, false);
	Hoist.bToStand = (Flags & 1) != 0;
	Hoist.bFromTrunk = (Flags & 2) != 0;
	Hoist.bExchange = (Flags & 4) != 0;
	Hoist.NewLengthCm = R.F32();
	Hoist.From.X = R.F32(); Hoist.From.Y = R.F32(); Hoist.From.Z = R.F32();
	Hoist.Leg = static_cast<uint8>(R.Whole(1, false));
	Hoist.Time = R.F32();
	if (!R.Good() || !R.Done()) { return false; }

	TMap<uint32, AOffroadItemActor*> Here;
	for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { if (!It->IsActorBeingDestroyed()) { Here.Add(It->GetItem().Uid, *It); } }
	for (const FThing& Thing : All)
	{
		AOffroadItemActor* Same = nullptr;
		if (Here.RemoveAndCopyValue(Thing.Object.Uid, Same) && Same->GetItem().Spec == Thing.Object.Spec) { Same->Follow(Thing.Object, Thing.Place); continue; }
		if (Same) { Same->Destroy(); }
		AOffroadItemActor::Place(GetWorld(), Thing.Object, Thing.Place);
	}
	for (const auto& [Uid, Taken] : Here) { Taken->Destroy(); }

	AOffroadGarage* Garage = GarageOf(GetWorld());
	Garage->Stand = Stand;
	Garage->FollowHoist(Hoist);
	return true;
}

void AOffroadLink::SendThings(FPeer* Only)
{
	Bytes All;
	const uint64 Print = WriteThings(All);
	if (Only) { SendTo(*Only, EMessage::Things, All); return; }
	if (Print == SeenThings) { return; }
	SeenThings = Print;
	SendToAll(EMessage::Things, All);
}

void AOffroadLink::SendPaint(FPeer* Only)
{
	const TArray<uint8> Coats = Jeep->GetBodywork()->GetPaint().Write();
	const Bytes Message(Coats.GetData(), Coats.GetData() + Coats.Num());
	if (Only) { SendTo(*Only, EMessage::Paint, Message); return; }
	if (Coats == SeenPaint) { return; }
	SeenPaint = Coats;
	SendToAll(EMessage::Paint, Message);
}

// --- Actions ------------------------------------------------------------------------

bool AOffroadLink::CanPerform(const FDeed& Deed) const { return bHand && !(IsGuest() && Deed.HoldsJeep()); }

void AOffroadLink::AskDeed(const FDeed& Deed) { HandleDeed(Deed); }

void AOffroadLink::HandleDeed(const FDeed& Deed)
{
	FDone Done;
	Done.Who = Deed.Who;
	Done.Ticket = Deed.Ticket;
	Done.Bag = Deed.Bag;
	if (CanPerform(Deed))
	{
		if (AOffroadCharacter* Who = ByNumber(GetWorld(), Deed.Who)) { Who->Answer(Deed, Done); }
		// L'objet pris disparait du sol chez l'autre avant d'arriver dans ses mains.
		ShareChanges();
		Reply(Done);
		return;
	}
	if (!IsGuest() && Deed.HoldsJeep() && AOffroadCharacter::InSeat(GetWorld(), AOffroadCharacter::DriverSeat))
	{
		Done.Says.Add(TEXT("Il y a quelqu'un dans la jeep"));
		Reply(Done);
		return;
	}
	// La main est ailleurs, ou en route : la demande la suit.
	FPeer* To = IsGuest() ? (Peers.Num() > 0 ? Peers[0].Get() : nullptr) : Find(Holder.Get());
	if (!To || (!IsGuest() && Deed.HoldsJeep())) { Parked.Add(Deed); return; }
	if (!IsGuest())
	{
		Forwarded.RemoveAll([&](const FDeed& D) { return D.Who == Deed.Who && D.Ticket == Deed.Ticket; });
		Forwarded.Add(Deed);
	}
	Bytes Message;
	Deed.Write(Message);
	SendTo(*To, EMessage::Deed, Message);
}

void AOffroadLink::Reply(const FDone& Done)
{
	AOffroadCharacter* Who = ByNumber(GetWorld(), Done.Who);
	Forwarded.RemoveAll([&](const FDeed& D) { return D.Who == Done.Who && D.Ticket == Done.Ticket; });
	if (!Who && !IsGuest())
	{
		// Parti entre-temps : ce que la reponse lui donnait reste la ou il etait.
		const int32 At = Gone.IndexOfByPredicate([&](const FGone& G) { return G.Number == Done.Who; });
		if (At != INDEX_NONE) { const FVector Where = Gone[At].Where; Gone.RemoveAt(At); LeaveBehind(Done.Who, Done.Bag, Where); }
		return;
	}
	if (Who && Who->IsLocallyControlled()) { Who->Finish(Done); return; }
	// L'hote garde une copie de ce que porte chacun.
	if (Who && !IsGuest()) { Who->Inventory = Done.Bag; }
	FPeer* To = nullptr;
	if (IsGuest()) { To = Peers.Num() > 0 ? Peers[0].Get() : nullptr; }
	else if (Who) { To = Find(Cast<AOffroadPlayerController>(Who->GetController())); }
	if (!To) { return; }
	Bytes Message;
	Done.Write(Message);
	SendTo(*To, EMessage::Done, Message);
}

bool AOffroadLink::HandleShared(FPeer& From, EMessage Kind, const Bytes& Message)
{
	switch (Kind)
	{
	case EMessage::Things:
		if (bHand) { return true; }
		if (!IsGuest()) { SendToAll(Kind, Message, &From); }
		return ReadThings(Message);

	case EMessage::Paint:
	{
		if (bHand) { return true; }
		if (!IsGuest()) { SendToAll(Kind, Message, &From); }
		FJeepPaint Paint;
		if (!Paint.Read(Message.data(), static_cast<int32>(Message.size()))) { return false; }
		Jeep->GetBodywork()->SetPaint(Paint);
		return true;
	}

	case EMessage::Deed:
	{
		FDeed Deed;
		if (!Deed.Read(Message)) { return false; }
		HandleDeed(Deed);
		return true;
	}
	case EMessage::Done:
	{
		FDone Done;
		if (!Done.Read(Message)) { return false; }
		Reply(Done);
		return true;
	}
	case EMessage::Bag:
	{
		PlayerInventory Bag;
		ByteReader R(Message.data(), Message.size());
		if (!StateIO::GetBag(R, Bag) || !R.Done()) { return false; }
		if (AOffroadCharacter* Who = !IsGuest() && From.Wire.IsValid() ? Cast<AOffroadCharacter>(From.Wire->GetPawn()) : nullptr) { Who->Inventory = Bag; }
		return true;
	}
	case EMessage::NoiseAt:
	{
		if (!IsGuest()) { SendToAll(Kind, Message, &From); }
		ByteReader R(Message.data(), Message.size());
		const uint8 Which = static_cast<uint8>(R.Whole(1, false));
		const double Volume = R.Scaled(0.01, 1, false);
		FVector Where;
		Where.X = R.F32(); Where.Y = R.F32(); Where.Z = R.F32();
		if (!R.Good() || Which >= static_cast<uint8>(Hit::Count)) { return false; }
		++HeardNoises;
		AOffroadSoundscape::PlayAt(GetWorld(), static_cast<Hit>(Which), Where, Volume);
		return true;
	}
	default: return true;
	}
}

void AOffroadLink::ShareNoise(Hit Kind, const FVector& Where, double Volume)
{
	AOffroadSoundscape::PlayAt(GetWorld(), Kind, Where, Volume);
	if (!IsLinked()) { return; }
	Bytes Message;
	ByteWriter W(Message);
	W.Whole(static_cast<uint8>(Kind), 1);
	W.Scaled(FMath::Min(Volume, 2.0), 0.01, 1, false);
	for (const double V : { Where.X, Where.Y, Where.Z }) { W.F32(static_cast<float>(V)); }
	SendToAll(EMessage::NoiseAt, Message);
}

void AOffroadLink::SendBag()
{
	const APlayerController* Mine = GetWorld()->GetFirstPlayerController();
	const AOffroadCharacter* Me = Mine ? Cast<AOffroadCharacter>(Mine->GetPawn()) : nullptr;
	if (!Me || !IsGuest()) { return; }
	Bytes Bag;
	ByteWriter W(Bag);
	StateIO::PutBag(W, Me->Inventory);
	const uint64 Print = StateIO::Print(Bag);
	if (Print == SeenBag) { return; }
	SeenBag = Print;
	SendTo(*Peers[0], EMessage::Bag, Bag);
}

void AOffroadLink::LeaveBehind(uint8 Number, const PlayerInventory& Bag, const FVector& Where)
{
	const auto Mine = [Number](const FDeed& D) { return D.Who == Number; };
	if (Forwarded.ContainsByPredicate(Mine) || Parked.ContainsByPredicate(Mine)) { Gone.Add({ Number, Where }); return; }
	for (const Item& One : Bag.Everything()) { Orphans.Add({ One, Where }); }
}

void AOffroadLink::SettleAccounts()
{
	if (!bHand) { return; }
	// Des demandes sans reponse, parce que celui qui devait les faire est parti.
	const TArray<FDeed> Late = MoveTemp(Parked);
	for (const FDeed& Deed : Late) { HandleDeed(Deed); }
	// Ce que portait un joueur parti reste par terre, la ou il etait.
	int32 I = 0;
	for (const FOrphan& One : Orphans)
	{
		const FVector Aside = FRotator(0, 60.0 * I, 0).Vector() * (I == 0 ? 0.0 : 55.0 + 8.0 * I);
		AOffroadItemActor::Drop(GetWorld(), One.Object, One.Where + Aside, 60.0f * I);
		++I;
	}
	if (I > 0)
	{
		if (UOffroadSession* Session = UOffroadSession::Get(GetWorld())) { Session->Tell(TEXT("Ses affaires sont restées par terre")); }
		Orphans.Reset();
	}
}
