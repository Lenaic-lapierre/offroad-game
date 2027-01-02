#include "OffroadLink.h"

#include "OffroadMap.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadCharacter.h"
#include "OffroadJeepPawn.h"
#include "OffroadPlayerController.h"
#include "OffroadSession.h"
#include "OffroadTerrain.h"

using namespace offroad;

namespace
{
	constexpr double SendEveryS = 1.0 / 30.0;
	TArray<uint8> ToArray(const Bytes& In) { return TArray<uint8>(In.data(), static_cast<int32>(In.size())); }
}

AOffroadLink::AOffroadLink()
{
	PrimaryActorTick.bCanEverTick = true;
	// Apres la physique : la position lue correspond alors a l'heure du jeu.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

AOffroadLink* AOffroadLink::Get(const UWorld* World)
{
	TActorIterator<AOffroadLink> It(World);
	return It ? *It : nullptr;
}

double AOffroadLink::Now() const { return GetWorld()->GetRealTimeSeconds(); }

// La physique tourne a cote du jeu : la position affichee a une image de retard sur l'horloge.
// Quand les images durent inegalement, l'oublier decalerait la jeep de plusieurs centimetres.
double AOffroadLink::PoseTime() const { return GetWorld()->GetTimeSeconds() - GetWorld()->GetDeltaSeconds(); }

void AOffroadLink::Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep)
{
	Terrain = InTerrain;
	Jeep = InJeep;
	if (!IsGuest()) { return; }
	// L'hote a la main au depart.
	bHand = false;
	Jeep->FollowOther();
	FScopeLock Lock(&Terrain->GroundLock);
	Terrain->Shared.SetHand(false);
}

bool AOffroadLink::IsLinked() const
{
	if (IsGuest()) { return Peers.Num() > 0 && Peers[0]->bReady && !bAwaitsGround; }
	return Peers.ContainsByPredicate([](const TUniquePtr<FPeer>& P) { return P->bReady; });
}

uint64 AOffroadLink::SentBytes() const
{
	uint64 Sum = SentBefore;
	for (const TUniquePtr<FPeer>& P : Peers) { Sum += P->Pipe.SentBytes(); }
	return Sum;
}

AOffroadLink::FPeer* AOffroadLink::Find(const AOffroadPlayerController* Wire)
{
	for (const TUniquePtr<FPeer>& P : Peers) { if (Wire && P->Wire.Get() == Wire) { return P.Get(); } }
	return nullptr;
}

void AOffroadLink::UpdatePeers()
{
	if (IsGuest())
	{
		if (Peers.Num() > 0) { return; }
		AOffroadPlayerController* Mine = Cast<AOffroadPlayerController>(GetWorld()->GetFirstPlayerController());
		if (!Mine) { return; }
		Peers.Add(MakeUnique<FPeer>());
		Peers[0]->Wire = Mine;
		bAwaitsGround = true;
		Bytes Map;
		ByteWriter W(Map);
		W.Whole(OffroadMap::World().SharedSum(), 4);
		SendTo(*Peers[0], EMessage::Hello, Map);
		return;
	}
	const int32 Before = Peers.Num();
	UOffroadSession* Session = UOffroadSession::Get(GetWorld());
	for (const TUniquePtr<FPeer>& P : Peers)
	{
		if (P->Wire.IsValid()) { continue; }
		SentBefore += P->Pipe.SentBytes();
		if (Session && P->Number > 0) { Session->Tell(FString::Printf(TEXT("Joueur %d est parti"), P->Number)); }
	}
	Peers.RemoveAll([](const TUniquePtr<FPeer>& P) { return !P->Wire.IsValid(); });
	if (Peers.Num() == Before) { return; }
	UE_LOG(LogOffroad, Display, TEXT("Un joueur est parti"));
	if (!bHand && !Holder.IsValid())
	{
		// Il conduisait : l'hote reprend la jeep la ou on l'a vue.
		LastShown.Hand = static_cast<uint8>(HandCount + 1);
		HoldHand(LastShown);
		Parked.Append(Forwarded);
		Forwarded.Reset();
	}
	if (Peers.Num() == 0)
	{
		FScopeLock Lock(&Terrain->GroundLock);
		Terrain->Shared.SetWatched(false);
	}
}

// --- Reception ----------------------------------------------------------------

void AOffroadLink::ReceiveData(AOffroadPlayerController* From, const TArray<uint8>& Data)
{
	FPeer* Peer = Find(From);
	if (!Peer)
	{
		if (IsGuest()) { return; }
		Peer = Peers.Add_GetRef(MakeUnique<FPeer>()).Get();
		Peer->Wire = From;
	}
	Peer->Pipe.Receive(Data.GetData(), static_cast<size_t>(Data.Num()));
}

void AOffroadLink::ReceiveJeep(AOffroadPlayerController* From, const TArray<uint8>& Data, uint32 Received)
{
	FPeer* Peer = Find(From);
	if (!Peer) { return; }
	Peer->Pipe.OnReceived(Received);
	if (Data.IsEmpty() || bHand) { return; }
	if (!IsGuest())
	{
		if (Holder.Get() != From) { return; }
		for (const TUniquePtr<FPeer>& P : Peers) { if (P.Get() != Peer && P->bReady) { P->Wire->SendJeep(Data, P->Pipe.Received()); } }
	}
	JeepMove Move;
	if (!Move.Read(Bytes(Data.GetData(), Data.GetData() + Data.Num()))) { return; }
	if (static_cast<int8>(Move.Hand - TrackHand) < 0) { return; }   // envoye par le conducteur d'avant
	if (Move.Hand != TrackHand)
	{
		// Un autre conduit : son horloge n'est pas la meme.
		TrackHand = Move.Hand;
		HandCount = Move.Hand;
		Track.Clear();
	}
	Track.Push(Move, Now());
}

void AOffroadLink::Handle(FPeer& From, EMessage Kind, const Bytes& Message)
{
	bool bOk = true;
	switch (Kind)
	{
	case EMessage::Hello:
		if (IsGuest()) { return; }
		UE_LOG(LogOffroad, Display, TEXT("Un joueur arrive"));
		{
			ByteReader R(Message.data(), Message.size());
			const uint32 Theirs = static_cast<uint32>(R.Whole(4, false));
			if (!R.Good() || Theirs != OffroadMap::World().SharedSum())
			{
				UE_LOG(LogOffroad, Error, TEXT("Les deux joueurs n'ont pas la meme carte"));
				if (UOffroadSession* Session = UOffroadSession::Get(GetWorld())) { Session->Tell(TEXT("Ton ami n'a pas la même carte : renvoie-lui le jeu")); }
			}
		}
		{
			FScopeLock Lock(&Terrain->GroundLock);
			Terrain->Shared.SetWatched(true);
		}
		if (const AOffroadCharacter* Who = From.Wire.IsValid() ? Cast<AOffroadCharacter>(From.Wire->GetPawn()) : nullptr)
		{
			From.Number = Who->GetNumber();
			if (UOffroadSession* Session = UOffroadSession::Get(GetWorld())) { Session->Tell(FString::Printf(TEXT("Joueur %d arrive"), From.Number)); }
		}
		if (bHand) { SendJournal(); } else { Replay(true); }
		From.bReady = true;
		SendGround(From);
		{
			Bytes State;
			Jeep->WriteState(State);
			SendTo(From, EMessage::State, State);
		}
		SendPaint(&From);
		SendThings(&From);
		WeatherTimer = 1.0;
		return;

	case EMessage::Journal:
	{
		if (bHand) { return; }
		if (!IsGuest()) { SendToAll(Kind, Message, &From); }
		ByteReader R(Message.data(), Message.size());
		FBatch Batch;
		Batch.Hand = static_cast<uint8>(R.Whole(1, false));
		Batch.StampS = R.F64();
		if (!R.Good()) { return; }
		Batch.ArrivedS = Now();
		Batch.Moves.assign(Message.begin() + 9, Message.end());
		Pending.Add(MoveTemp(Batch));
		return;
	}
	case EMessage::Asked:
	{
		FScopeLock Lock(&Terrain->GroundLock);
		bOk = Terrain->Shared.ApplyAsked(Message);
		break;
	}
	case EMessage::All:
	{
		if (bHand) { return; }
		Replay(true);
		FScopeLock Lock(&Terrain->GroundLock);
		bOk = Terrain->Shared.ReadAll(Message);
		bAwaitsGround = false;
		From.bReady = true;
		break;
	}
	case EMessage::State:
		if (bHand) { return; }
		if (!IsGuest()) { SendToAll(Kind, Message, &From); }
		bOk = Jeep->ReadState(Message);
		break;

	case EMessage::Weather:
	{
		ByteReader R(Message.data(), Message.size());
		const double Rain = R.F32(), Water = R.F32(), Pools = R.F32();
		const bool bRaining = R.Whole(1, false) != 0;
		const double Hour = R.F32(), Pace = R.F32();
		if (IsGuest() && R.Good()) { Terrain->FollowWeather(Rain, { Water, Pools }, bRaining); Terrain->FollowClock(Hour, Pace); }
		return;
	}
	case EMessage::Clock:
	{
		ByteReader R(Message.data(), Message.size());
		const double Hour = R.F32(), Pace = R.F32();
		if (!IsGuest() && R.Done()) { Terrain->SetClock(Hour, Pace); WeatherTimer = 1.0; }
		return;
	}
	case EMessage::Rain:
		if (!IsGuest() && !Message.empty()) { Terrain->SetRaining(Message[0] != 0); WeatherTimer = 1.0; }
		return;

	case EMessage::WantHand:
		if (IsGuest() && bHand) { GiveHand(From); }
		return;

	case EMessage::Noise:
	{
		if (bHand) { return; }
		if (!IsGuest()) { SendToAll(Kind, Message, &From); }
		ByteReader R(Message.data(), Message.size());
		FNoise Noise;
		Noise.Hand = static_cast<uint8>(R.Whole(1, false));
		Noise.StampS = R.F64();
		Noise.ArrivedS = Now();
		for (int32 Left = static_cast<int32>(R.Whole(1, false)); Left > 0; --Left)
		{
			const uint8 Which = static_cast<uint8>(R.Whole(1, false));
			Noise.Volume = R.Scaled(0.01, 1, false);
			Noise.Kind = static_cast<Hit>(Which);
			if (R.Good() && Which < static_cast<uint8>(Hit::Count) && Noises.Num() < 64) { Noises.Add(Noise); }
		}
		return;
	}
	case EMessage::Place:
	{
		ByteReader R(Message.data(), Message.size());
		const double X = R.F64(), Y = R.F64();
		if (R.Good() && FMath::IsFinite(X) && FMath::IsFinite(Y)) { PlaceJeep(X, Y); }
		return;
	}

	case EMessage::Hand:
	{
		JeepMove Move;
		if (bHand || !Move.Read(Message)) { return; }
		HoldHand(Move);
		return;
	}
	case EMessage::Things:
	case EMessage::Deed:
	case EMessage::Done:
	case EMessage::Bag:
	case EMessage::NoiseAt:
	case EMessage::Paint:
		bOk = HandleShared(From, Kind, Message);
		break;

	case EMessage::Resend:
		if (bHand || !IsGuest())
		{
			++Resent;
			if (bHand) { SendJournal(); } else { Replay(true); }
			SendGround(From);
		}
		return;
	}
	if (!bOk) { UE_LOG(LogOffroad, Warning, TEXT("Message illisible, genre %d, %d octets"), static_cast<int32>(Kind), static_cast<int32>(Message.size())); }
}

bool AOffroadLink::IsDue(uint8 Hand, double StampS, double ArrivedS) const
{
	double Shown = 0.0;
	const bool bPlaying = Track.PlayTime(Now(), Shown);
	const bool bOld = static_cast<int8>(Hand - TrackHand) < 0;
	return bOld || (Hand == TrackHand && bPlaying && Shown >= StampS) || Now() - ArrivedS > 0.6;
}

void AOffroadLink::PlayNoises()
{
	for (int32 I = 0; I < Noises.Num(); ++I)
	{
		const FNoise& N = Noises[I];
		if (!bHand && !IsDue(N.Hand, N.StampS, N.ArrivedS)) { continue; }
		Jeep->Hear(N.Kind, N.Volume);
		++HeardNoises;
		Noises.RemoveAt(I--);
	}
}

void AOffroadLink::Replay(bool bAll)
{
	int32 Ready = 0;
	for (const FBatch& B : Pending)
	{
		// Le sol suit la jeep montree : l'orniere apparait sous la roue, pas devant.
		if (!bAll && !IsDue(B.Hand, B.StampS, B.ArrivedS)) { break; }
		++Ready;
	}
	if (Ready == 0) { return; }
	const double Start = FPlatformTime::Seconds();
	int32 Different = 0;
	bool bOk = true;
	{
		FScopeLock Lock(&Terrain->GroundLock);
		const int32 Before = Terrain->Shared.Different;
		for (int32 I = 0; I < Ready; ++I) { bOk = Terrain->Shared.Apply(Pending[I].Moves) && bOk; }
		Different = Terrain->Shared.Different - Before;
	}
	Pending.RemoveAt(0, Ready);
	WorstReplayMs = FMath::Max(WorstReplayMs, (FPlatformTime::Seconds() - Start) * 1000.0);
	if ((Different > 0 || !bOk) && !bAwaitsGround)
	{
		// Ne devrait pas arriver. Si le sol differe quand meme, on le redemande en entier.
		UE_LOG(LogOffroad, Warning, TEXT("Le sol differe de celui du conducteur : je le redemande"));
		bAwaitsGround = true;
		if (FPeer* Who = IsGuest() ? Peers[0].Get() : Find(Holder.Get())) { SendTo(*Who, EMessage::Resend, {}); }
	}
}

// --- La main ------------------------------------------------------------------

void AOffroadLink::FollowDriver(float DeltaSeconds)
{
	const AOffroadCharacter* Driver = AOffroadCharacter::InSeat(GetWorld(), AOffroadCharacter::DriverSeat);
	const AOffroadPlayerController* Wanted = Driver && !Driver->IsLocallyControlled() ? Cast<AOffroadPlayerController>(Driver->GetController()) : nullptr;
	if (bHand)
	{
		FPeer* Who = Find(Wanted);
		if (Who && Who->bReady) { GiveHand(*Who); }
		return;
	}
	if (Holder.Get() == Wanted) { AskTimer = 0.0; return; }
	// L'invite la rend des qu'il est descendu : on redemande jusque-la.
	if ((AskTimer -= DeltaSeconds) > 0.0) { return; }
	AskTimer = 0.25;
	if (FPeer* Last = Find(Holder.Get())) { SendTo(*Last, EMessage::WantHand, {}); }
}

void AOffroadLink::PlaceJeep(double X, double Y)
{
	if (bHand)
	{
		if (Jeep->GetHold() == AOffroadJeepPawn::EHold::None) {
			const offroad::TrailSpot Piste = OffroadMap::World().NearPiste(X, Y);
			const bool bAlong = offroad::valley::Outside(X, Y) > 0.0 && Piste.Off < 12.0;
			Jeep->PlaceAt(AOffroadTerrain::OnGround(X, Y), bAlong ? static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Piste.DirY, Piste.DirX))) : 0.0f);
		}
		return;
	}
	FPeer* Who = IsGuest() ? (Peers.Num() > 0 ? Peers[0].Get() : nullptr) : Find(Holder.Get());
	if (!Who) { return; }
	Bytes Message;
	ByteWriter W(Message);
	W.F64(X);
	W.F64(Y);
	SendTo(*Who, EMessage::Place, Message);
}

void AOffroadLink::GiveHand(FPeer& To)
{
	if (!Jeep->CanChangeHand()) { return; }
	JeepMove Move = Jeep->Describe(PoseTime());
	Jeep->FollowOther();
	SendJournal();
	{
		FScopeLock Lock(&Terrain->GroundLock);
		Terrain->Shared.SetHand(false);
	}
	SendJournal();   // une empreinte de la physique a pu se glisser juste avant
	SendNoises();
	SendState();
	SendPaint();
	SendThings();
	Move.Hand = static_cast<uint8>(HandCount + 1);
	Bytes Data;
	Move.Write(Data);
	SendTo(To, EMessage::Hand, Data);
	bHand = false;
	Holder = To.Wire;
	LastShown = Move;
	Track.Clear();
	TrackHand = HandCount;
	UE_LOG(LogOffroad, Display, TEXT("La jeep est maintenant calculee par un autre joueur"));
}

void AOffroadLink::HoldHand(const JeepMove& Move)
{
	Replay(true);
	HandCount = TrackHand = Move.Hand;
	Track.Clear();
	Holder.Reset();
	bHand = true;
	bAwaitsGround = false;
	Jeep->TakeOver(Move);
	SeenThings = 0;
	SeenPaint.Reset();
	FScopeLock Lock(&Terrain->GroundLock);
	Terrain->Shared.SetWatched(true);
	Terrain->Shared.SetHand(true);
	UE_LOG(LogOffroad, Display, TEXT("La jeep est maintenant calculee ici"));
}

void AOffroadLink::AskRain(bool bWant)
{
	if (IsGuest() && Peers.Num() > 0) { SendTo(*Peers[0], EMessage::Rain, { static_cast<uint8>(bWant ? 1 : 0) }); }
}

void AOffroadLink::AskClock(double Hour, double Pace)
{
	if (!IsGuest() || Peers.IsEmpty()) { return; }
	Bytes Message;
	ByteWriter W(Message);
	W.F32(static_cast<float>(Hour));
	W.F32(static_cast<float>(Pace));
	SendTo(*Peers[0], EMessage::Clock, Message);
}

// --- Envoi --------------------------------------------------------------------

void AOffroadLink::SendToAll(EMessage Kind, const Bytes& Message, const FPeer* Except)
{
	for (const TUniquePtr<FPeer>& P : Peers) { if (P->bReady && P.Get() != Except) { SendTo(*P, Kind, Message); } }
}

void AOffroadLink::SendGround(FPeer& To)
{
	Bytes All;
	{
		FScopeLock Lock(&Terrain->GroundLock);
		Terrain->Shared.WriteAll(All);
	}
	UE_LOG(LogOffroad, Display, TEXT("Envoi du sol entier : %d ko"), static_cast<int32>(All.size() / 1024));
	SendTo(To, EMessage::All, All);
}

void AOffroadLink::SendJournal()
{
	Bytes Moves;
	{
		FScopeLock Lock(&Terrain->GroundLock);
		Terrain->Shared.TakeJournal(Moves);
	}
	if (Moves.empty()) { return; }
	Bytes Message;
	ByteWriter W(Message);
	W.Whole(HandCount, 1);
	W.F64(GetWorld()->GetTimeSeconds());
	Message.insert(Message.end(), Moves.begin(), Moves.end());
	SendToAll(EMessage::Journal, Message);
}

void AOffroadLink::SendNoises()
{
	const TArray<AOffroadJeepPawn::FSoundEvent> Made = Jeep->TakeEcho();
	if (Made.IsEmpty()) { return; }
	Bytes Message;
	ByteWriter W(Message);
	W.Whole(HandCount, 1);
	W.F64(GetWorld()->GetTimeSeconds());
	W.Whole(Made.Num(), 1);
	for (const AOffroadJeepPawn::FSoundEvent& E : Made)
	{
		W.Whole(static_cast<uint8>(E.Kind), 1);
		W.Scaled(FMath::Min(E.Volume, 2.0), 0.01, 1, false);
	}
	SendToAll(EMessage::Noise, Message);
}

void AOffroadLink::SendState()
{
	Bytes State;
	Jeep->WriteState(State);
	SendToAll(EMessage::State, State);
	StateTimer = 0.0;
	SeenLayout = Jeep->Layout();
}

void AOffroadLink::ShareChanges()
{
	if (!bHand || !IsLinked()) { return; }
	if (Jeep->Layout() != SeenLayout) { SendState(); }
	SendPaint();
	SendThings();
}

void AOffroadLink::SendEverything()
{
	TArray<uint8> Position;
	if (bHand)
	{
		if (CompareTimer > 5.0)
		{
			CompareTimer = 0.0;
			FScopeLock Lock(&Terrain->GroundLock);
			Terrain->Shared.Compare();
		}
		SendJournal();
		SendNoises();
		if (StateTimer > 1.0) { SendState(); }
		ShareChanges();
		JeepMove Move = Jeep->Describe(PoseTime());
		Move.Hand = HandCount;
		Bytes Data;
		Move.Write(Data);
		Position = ToArray(Data);
	}
	else
	{
		Bytes Asked;
		{
			FScopeLock Lock(&Terrain->GroundLock);
			Terrain->Shared.TakeAsked(Asked);
		}
		FPeer* Driver = IsGuest() ? Peers[0].Get() : Find(Holder.Get());
		if (!Asked.empty() && Driver) { SendTo(*Driver, EMessage::Asked, Asked); }
	}
	SendBag();
	if (!IsGuest() && WeatherTimer > 0.5)
	{
		WeatherTimer = 0.0;
		Bytes Message;
		ByteWriter W(Message);
		W.F32(static_cast<float>(Terrain->GetRain()));
		W.F32(static_cast<float>(Terrain->GetWater()));
		W.F32(static_cast<float>(Terrain->GetPools()));
		W.Whole(Terrain->IsRaining() ? 1 : 0, 1);
		W.F32(static_cast<float>(Terrain->GetHour()));
		W.F32(static_cast<float>(Terrain->GetPace()));
		SendToAll(EMessage::Weather, Message);
	}
	for (const TUniquePtr<FPeer>& P : Peers) { if (P->Wire.IsValid()) { P->Wire->SendJeep(P->bReady ? Position : TArray<uint8>(), P->Pipe.Received()); } }
}

void AOffroadLink::Transmit()
{
	Bytes Packet;
	for (const TUniquePtr<FPeer>& P : Peers)
	{
		while (P->Wire.IsValid() && P->Pipe.NextPacket(Packet)) { P->Wire->SendData(ToArray(Packet)); }
	}
}

void AOffroadLink::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Jeep || !Terrain) { return; }
	const bool bWantEcho = bHand && IsLinked();
	if (bWantEcho != bEcho) { bEcho = bWantEcho; Jeep->SetEcho(bEcho); }
	// Partie refermee : on reprend la jeep, et on oublie les autres.
	if (GetNetMode() == NM_Standalone)
	{
		if (Peers.Num() > 0) { UpdatePeers(); }
		SettleAccounts();
		return;
	}
	UpdatePeers();
	SettleAccounts();
	if (Peers.Num() == 0) { return; }
	if (!IsGuest()) { FollowDriver(DeltaSeconds); }

	uint8 Kind = 0;
	Bytes Message;
	for (int32 I = 0; I < Peers.Num(); ++I)
	{
		while (Peers[I]->Pipe.NextMessage(Kind, Message)) { Handle(*Peers[I], static_cast<EMessage>(Kind), Message); }
	}
	JeepMove Shown;
	const bool bShown = !bHand && Track.Sample(Now(), Shown);
	if (bShown) { Jeep->Show(Shown); LastShown = Shown; }
	Replay(false);
	PlayNoises();

	SendTimer += DeltaSeconds;
	StateTimer += DeltaSeconds;
	WeatherTimer += DeltaSeconds;
	CompareTimer += DeltaSeconds;
	if (SendTimer >= SendEveryS)
	{
		SendTimer = FMath::Fmod(SendTimer, SendEveryS);
		SendEverything();
	}
	Transmit();

	if (Trace && (bHand || bShown))
	{
		if (bHand) { Shown = Jeep->Describe(PoseTime()); Shown.Hand = HandCount; }
		Trace->Add(FString::Printf(TEXT("%d;%d;%.5f;%.5f;%.5f;%.5f;%.5f;%.5f;%.5f;%.5f;%.5f;%.3f;%.4f"), bHand ? 1 : 0, Shown.Hand, Shown.TimeS, Now(), Shown.Place[0], Shown.Place[1], Shown.Place[2],
			Shown.Turn[0], Shown.Turn[1], Shown.Turn[2], Shown.Turn[3], FMath::Sqrt(FMath::Square(Shown.Speed[0]) + FMath::Square(Shown.Speed[1]) + FMath::Square(Shown.Speed[2])), Shown.Strut[0]));
	}
}
