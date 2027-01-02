#include "OffroadSim/Link.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace offroad
{
	// --- Octets -------------------------------------------------------------------

	void ByteWriter::Whole(std::int64_t Value, int Size)
	{
		for (int I = 0; I < Size; ++I) { Out.push_back(static_cast<std::uint8_t>((Value >> (8 * I)) & 0xff)); }
	}
	void ByteWriter::Scaled(double Value, double Unit, int Size, bool Signed)
	{
		const double Top = std::ldexp(1.0, 8 * Size - (Signed ? 1 : 0)) - 1.0;
		const double Safe = std::isfinite(Value) ? Value : 0.0;
		Whole(static_cast<std::int64_t>(std::llround(std::clamp(Safe / Unit, Signed ? -Top : 0.0, Top))), Size);
	}
	void ByteWriter::F32(float Value) { std::uint32_t V; std::memcpy(&V, &Value, 4); Whole(V, 4); }
	void ByteWriter::F64(double Value) { std::int64_t V; std::memcpy(&V, &Value, 8); Whole(V, 8); }

	std::int64_t ByteReader::Whole(int Count, bool Signed)
	{
		if (At + static_cast<size_t>(Count) > Size) { Broken = true; At = Size; return 0; }
		std::uint64_t V = 0;
		for (int I = 0; I < Count; ++I) { V |= static_cast<std::uint64_t>(Data[At++]) << (8 * I); }
		if (Signed && Count < 8 && (V >> (8 * Count - 1)) & 1u) { V |= ~std::uint64_t(0) << (8 * Count); }
		return static_cast<std::int64_t>(V);
	}
	float ByteReader::F32() { const std::uint32_t V = static_cast<std::uint32_t>(Whole(4, false)); float F; std::memcpy(&F, &V, 4); return F; }
	double ByteReader::F64() { const std::int64_t V = Whole(8, false); double F; std::memcpy(&F, &V, 8); return F; }

	// --- Sol partage ----------------------------------------------------------------

	namespace
	{
		enum Op : std::uint8_t { OpPress = 1, OpStep = 2, OpCompare = 3 };
		constexpr double Lap = 40.96;   // les crampons se repetent
		constexpr double Turn = 6.283185307179586;

		// Le sol qui coule, arrondi : deux processeurs differents doivent lire la meme valeur.
		Soil Rounded(Soil S)
		{
			S.Repose = std::round(S.Repose * 1024.0) / 1024.0;
			S.FlowM2S = std::round(S.FlowM2S * 1.0e8) / 1.0e8;
			return S;
		}
	}

	void SharedGround::Write(ByteWriter& W, const Print& M, double Repose, double PushedShare)
	{
		// 4 octets : la carte s'etend a plus de 20 km du garage.
		W.Scaled(M.X, 0.001, 4, true);
		W.Scaled(M.Y, 0.001, 4, true);
		double Angle = std::atan2(M.DirY, M.DirX) / Turn;
		Angle -= std::floor(Angle);
		W.Whole(static_cast<std::int64_t>(std::llround(Angle * 65536.0)) & 0xffff, 2);
		W.Scaled(M.HalfWidthM, 0.001, 1, false);
		W.Scaled(M.RadiusM, 0.005, 1, false);
		W.Scaled(M.DepthM, 0.0001, 2, false);
		W.Scaled(M.TrailM, 0.002, 1, false);
		W.Scaled(std::fmod(M.AlongM, Lap), 0.001, 2, false);
		W.Scaled(M.Tread, 1.0 / 255.0, 1, false);
		W.Scaled(M.ThrownBack, 0.01, 1, true);
		W.Scaled(Repose, 0.01, 1, false);
		W.Scaled(PushedShare, 1.0 / 255.0, 1, false);
	}

	SharedGround::Stamp SharedGround::Read(ByteReader& R)
	{
		Stamp S;
		Print& M = S.Mark;
		M.X = R.Scaled(0.001, 4, true);
		M.Y = R.Scaled(0.001, 4, true);
		const double Angle = R.Scaled(1.0 / 65536.0, 2, false) * Turn;
		// Le cosinus peut differer d'un processeur a l'autre au dernier chiffre : on l'arrondit.
		M.DirX = std::round(std::cos(Angle) * 1.0e6) / 1.0e6;
		M.DirY = std::round(std::sin(Angle) * 1.0e6) / 1.0e6;
		M.HalfWidthM = R.Scaled(0.001, 1, false);
		M.RadiusM = R.Scaled(0.005, 1, false);
		M.DepthM = std::min(1.0, R.Scaled(0.0001, 2, false));   // au-dela, ce sont des octets abimes
		M.TrailM = R.Scaled(0.002, 1, false);
		M.AlongM = R.Scaled(0.001, 2, false);
		M.Tread = R.Scaled(1.0 / 255.0, 1, false);
		M.ThrownBack = R.Scaled(0.01, 1, true);
		S.Repose = R.Scaled(0.01, 1, false);
		S.PushedShare = R.Scaled(1.0 / 255.0, 1, false);
		return S;
	}

	bool SharedGround::Do(const Stamp& S)
	{
		Soil Ground;
		Ground.Repose = S.Repose;
		Ground.PushedShare = S.PushedShare;
		return Field.Press(S.Mark, Ground);
	}

	void SharedGround::SetHand(bool bNow)
	{
		const bool Gained = bNow && !Hand;
		Hand = bNow;
		if (!Gained) { return; }
		Bytes Pending;
		TakeAsked(Pending);
		ApplyAsked(Pending);
	}

	void SharedGround::Press(const Print& Mark, const Soil& Ground)
	{
		Bytes One;
		ByteWriter W(One);
		Write(W, Mark, Ground.Repose, Ground.PushedShare);
		if (!Hand) { Asked.insert(Asked.end(), One.begin(), One.end()); return; }
		// Celui qui a la main applique aussi la version arrondie : sinon les deux sols s'ecarteraient.
		ByteReader R(One.data(), One.size());
		if (!Do(Read(R)) || !Watched) { return; }
		Journal.push_back(OpPress);
		Journal.insert(Journal.end(), One.begin(), One.end());
	}

	void SharedGround::Step(double Dt, const Wetness& Wet, bool Wake, const std::vector<Spot>* Simplify)
	{
		if (!Hand) { return; }
		Bytes One;
		ByteWriter W(One);
		W.Scaled(Dt, 0.0001, 2, false);
		W.Scaled(Wet.Water, 1.0 / 65535.0, 2, false);
		W.Scaled(Wet.Pools, 1.0 / 65535.0, 2, false);
		W.Whole((Wake ? 1 : 0) | (Simplify ? 2 : 0), 1);
		if (Simplify)
		{
			const size_t Count = std::min<size_t>(Simplify->size(), 8);
			W.Whole(static_cast<std::int64_t>(Count), 1);
			for (size_t I = 0; I < Count; ++I) { W.Scaled((*Simplify)[I].first, 0.1, 3, true); W.Scaled((*Simplify)[I].second, 0.1, 3, true); }
		}
		ByteReader R(One.data(), One.size());
		DoStep(R);
		if (!Watched) { return; }
		Journal.push_back(OpStep);
		Journal.insert(Journal.end(), One.begin(), One.end());
	}

	void SharedGround::DoStep(ByteReader& R)
	{
		const double Dt = R.Scaled(0.0001, 2, false), Water = R.Scaled(1.0 / 65535.0, 2, false), Pools = R.Scaled(1.0 / 65535.0, 2, false);
		const std::int64_t Flags = R.Whole(1, false);
		std::vector<Spot> Near;
		if (Flags & 2)
		{
			const std::int64_t Count = R.Whole(1, false);
			for (std::int64_t I = 0; I < Count && R.Good(); ++I) { const double X = R.Scaled(0.1, 3, true); Near.push_back({ X, R.Scaled(0.1, 3, true) }); }
		}
		if (!R.Good()) { return; }
		Field.Advance(Dt);
		if (Flags & 1) { Field.Wake(); }
		Field.Flow(std::min(Dt, 0.2), [this, Wet = Wetness{ Water, Pools }](double X, double Y) { return Rounded(SoilAt(X, Y, Wet)); });
		if (Flags & 2) { Field.Simplify(Near, KeepWithinM, KeepForS, MaxFine); }
	}

	void SharedGround::Compare()
	{
		if (!Hand || !Watched) { return; }
		Journal.push_back(OpCompare);
		ByteWriter(Journal).Whole(static_cast<std::int64_t>(Digest()), 8);
	}

	void SharedGround::TakeJournal(Bytes& Out) { Out.clear(); std::swap(Out, Journal); }
	void SharedGround::TakeAsked(Bytes& Out) { Out.clear(); std::swap(Out, Asked); }

	bool SharedGround::Apply(const Bytes& In)
	{
		ByteReader R(In.data(), In.size());
		while (!R.Done() && R.Good())
		{
			switch (R.Whole(1, false))
			{
			case OpPress: { const Stamp S = Read(R); if (R.Good()) { Do(S); } break; }
			case OpStep: DoStep(R); break;
			case OpCompare:
			{
				const std::uint64_t Theirs = static_cast<std::uint64_t>(R.Whole(8, false));
				if (!R.Good()) { return false; }
				++Compared;
				Different += Theirs == Digest() ? 0 : 1;
				break;
			}
			default: return false;
			}
		}
		return R.Good();
	}

	bool SharedGround::ApplyAsked(const Bytes& In)
	{
		ByteReader R(In.data(), In.size());
		while (!R.Done())
		{
			const Stamp S = Read(R);
			if (!R.Good()) { return false; }
			Soil Ground;
			Ground.Repose = S.Repose;
			Ground.PushedShare = S.PushedShare;
			// Si la main est repartie entre-temps, la demande suit.
			Press(S.Mark, Ground);
		}
		return R.Good();
	}

	void SharedGround::WriteAll(Bytes& Out) const
	{
		ByteWriter W(Out);
		const std::vector<const GroundField::Tile*> Sorted = Field.SortedTiles();
		W.F64(Field.Now());
		W.Whole(static_cast<std::int64_t>(Sorted.size()), 4);
		for (const GroundField::Tile* T : Sorted) { WriteTile(W, *T); }
	}

	void SharedGround::WriteTile(ByteWriter& W, const GroundField::Tile& T)
	{
		W.Whole(T.X, 4);
		W.Whole(T.Y, 4);
		W.Whole((T.Fine ? 1 : 0) | (T.Flowing ? 2 : 0), 1);
		W.F64(T.LastPass);
		// Presque tout est plat : on compte les points intacts au lieu de les ecrire.
		const size_t Count = T.Fine ? T.Nodes.size() : T.Coarse.size();
		const auto Flat = [&T](size_t I) { return T.Fine ? T.Nodes[I].DepthM == 0.0f && T.Nodes[I].AlongM == 0.0f && T.Nodes[I].Lateral == 0 && T.Nodes[I].Tread == 0 : T.Coarse[I] == 0.0f; };
		for (size_t I = 0; I < Count;)
		{
			size_t Skip = 0, Keep = 0;
			while (I + Skip < Count && Skip < 65535 && Flat(I + Skip)) { ++Skip; }
			while (I + Skip + Keep < Count && Keep < 65535 && !Flat(I + Skip + Keep)) { ++Keep; }
			W.Whole(static_cast<std::int64_t>(Skip), 2);
			W.Whole(static_cast<std::int64_t>(Keep), 2);
			for (size_t K = I + Skip; K < I + Skip + Keep; ++K)
			{
				if (!T.Fine) { W.F32(T.Coarse[K]); continue; }
				W.F32(T.Nodes[K].DepthM);
				W.F32(T.Nodes[K].AlongM);
				W.Whole(T.Nodes[K].Lateral, 1);
				W.Whole(T.Nodes[K].Tread, 1);
			}
			I += Skip + Keep;
		}
	}

	bool SharedGround::ReadAll(const Bytes& In)
	{
		ByteReader R(In.data(), In.size());
		const double Clock = R.F64();
		const std::int64_t Count = R.Whole(4, false);
		std::vector<GroundField::Tile> All;
		for (std::int64_t N = 0; N < Count && R.Good(); ++N)
		{
			GroundField::Tile T;
			T.X = static_cast<int>(R.Whole(4, true));
			T.Y = static_cast<int>(R.Whole(4, true));
			const std::int64_t Flags = R.Whole(1, false);
			T.Fine = (Flags & 1) != 0;
			T.Flowing = (Flags & 2) != 0;
			T.LastPass = R.F64();
			const size_t Size = static_cast<size_t>(T.Fine ? GroundField::TileNodes * GroundField::TileNodes : GroundField::CoarseNodes * GroundField::CoarseNodes);
			if (T.Fine) { T.Nodes.resize(Size); } else { T.Coarse.resize(Size); }
			for (size_t I = 0; I < Size && R.Good();)
			{
				I += static_cast<size_t>(R.Whole(2, false));
				const size_t Keep = static_cast<size_t>(R.Whole(2, false));
				if (I + Keep > Size) { return false; }
				for (size_t K = 0; K < Keep; ++K, ++I)
				{
					if (!T.Fine) { T.Coarse[I] = R.F32(); continue; }
					T.Nodes[I].DepthM = R.F32();
					T.Nodes[I].AlongM = R.F32();
					T.Nodes[I].Lateral = static_cast<std::int8_t>(R.Whole(1, true));
					T.Nodes[I].Tread = static_cast<std::uint8_t>(R.Whole(1, false));
				}
			}
			All.push_back(std::move(T));
		}
		if (!R.Good() || !R.Done()) { return false; }
		Field.Replace(std::move(All), Clock);
		return true;
	}

	std::uint64_t SharedGround::Digest() const
	{
		std::uint64_t H = 1469598103934665603ull;
		const auto Mix = [&H](std::uint64_t V) { H = (H ^ V) * 1099511628211ull; H ^= H >> 29; };
		const auto Bits = [](float F) { std::uint32_t V; std::memcpy(&V, &F, 4); return V; };
		for (const GroundField::Tile* T : Field.SortedTiles())
		{
			Mix(GroundField::Key(T->X, T->Y));
			Mix(T->Fine ? 1u : 2u);
			for (const GroundNode& N : T->Nodes)
			{
				Mix((static_cast<std::uint64_t>(Bits(N.DepthM)) << 32) | Bits(N.AlongM));
				Mix(static_cast<std::uint64_t>(static_cast<std::uint8_t>(N.Lateral)) << 8 | N.Tread);
			}
			for (const float D : T->Coarse) { Mix(Bits(D)); }
		}
		return H;
	}

	// --- Tuyau ------------------------------------------------------------------------

	void Pipe::Send(std::uint8_t Kind, const Bytes& Message)
	{
		Queue.push_back(Kind);
		for (int I = 0; I < 4; ++I) { Queue.push_back(static_cast<std::uint8_t>((Message.size() >> (8 * I)) & 0xff)); }
		Queue.insert(Queue.end(), Message.begin(), Message.end());
	}

	bool Pipe::NextPacket(Bytes& Out)
	{
		const std::uint32_t OnTheWay = Sent - Confirmed;
		if (Queue.empty() || OnTheWay >= WindowBytes) { return false; }
		const size_t Count = std::min(Queue.size(), PacketBytes);
		Out.assign(Queue.begin(), Queue.begin() + static_cast<std::ptrdiff_t>(Count));
		Queue.erase(Queue.begin(), Queue.begin() + static_cast<std::ptrdiff_t>(Count));
		Sent += static_cast<std::uint32_t>(Count);
		Sent64 += Count;
		return true;
	}

	void Pipe::Receive(const std::uint8_t* Data, size_t Size)
	{
		Inbox.insert(Inbox.end(), Data, Data + Size);
		Total += static_cast<std::uint32_t>(Size);
	}

	bool Pipe::NextMessage(std::uint8_t& Kind, Bytes& Message)
	{
		if (Inbox.size() < 5) { return false; }
		size_t Size = 0;
		for (size_t I = 0; I < 4; ++I) { Size |= static_cast<size_t>(Inbox[1 + I]) << (8 * I); }
		if (Inbox.size() < 5 + Size) { return false; }
		Kind = Inbox[0];
		Message.assign(Inbox.begin() + 5, Inbox.begin() + 5 + static_cast<std::ptrdiff_t>(Size));
		Inbox.erase(Inbox.begin(), Inbox.begin() + 5 + static_cast<std::ptrdiff_t>(Size));
		return true;
	}

	// --- Etat de la jeep -----------------------------------------------------------------

	void StateIO::Put(ByteWriter& W, const std::optional<Item>& One)
	{
		if (!One) { W.Whole(0, 1); return; }
		const std::string& Id = One->Spec->Id;
		W.Whole(static_cast<std::int64_t>(Id.size()), 1);
		for (const char C : Id) { W.Whole(C, 1); }
		W.Whole(One->Uid, 4);
		W.F64(One->Condition);
		W.Whole(One->Punctured ? 1 : 0, 1);
	}

	bool StateIO::Get(ByteReader& R, std::optional<Item>& One)
	{
		One.reset();
		const std::int64_t Long = R.Whole(1, false);
		if (Long == 0) { return R.Good(); }
		std::string Id;
		for (std::int64_t I = 0; I < Long; ++I) { Id.push_back(static_cast<char>(R.Whole(1, true))); }
		Item Object;
		Object.Spec = FindSpec(Id);
		Object.Uid = static_cast<std::uint32_t>(R.Whole(4, false));
		Object.Condition = R.F64();
		Object.Punctured = R.Whole(1, false) != 0;
		if (!R.Good() || !Object.Spec) { return false; }
		KeepUid(Object.Uid);
		One = Object;
		return true;
	}

	void StateIO::PutGrid(ByteWriter& W, const Grid& G)
	{
		W.Whole(static_cast<std::int64_t>(G.Contents.size()), 1);
		for (const Grid::Entry& E : G.Contents)
		{
			Put(W, E.Object);
			W.Whole(E.X, 1);
			W.Whole(E.Y, 1);
			W.Whole(E.Rotated ? 1 : 0, 1);
		}
	}

	bool StateIO::GetGrid(ByteReader& R, Grid& G)
	{
		G.Contents.clear();
		const std::int64_t Count = R.Whole(1, false);
		for (std::int64_t I = 0; I < Count; ++I)
		{
			std::optional<Item> One;
			if (!Get(R, One) || !One) { return false; }
			Grid::Entry E;
			E.Object = *One;
			E.X = static_cast<int>(R.Whole(1, false));
			E.Y = static_cast<int>(R.Whole(1, false));
			E.Rotated = R.Whole(1, false) != 0;
			G.Contents.push_back(E);
		}
		return R.Good();
	}

	void StateIO::PutMotor(ByteWriter& W, const EngineBuild& Motor)
	{
		Put(W, Motor.BlockItem);
		for (const auto& Part : Motor.Parts) { Put(W, Part); }
		for (const auto& Piston : Motor.Pistons) { Put(W, Piston); }
	}

	bool StateIO::GetMotor(ByteReader& R, EngineBuild& Motor)
	{
		bool Ok = Get(R, Motor.BlockItem);
		for (auto& Part : Motor.Parts) { Ok = Ok && Get(R, Part); }
		for (auto& Piston : Motor.Pistons) { Ok = Ok && Get(R, Piston); }
		return Ok;
	}

	void StateIO::PutBag(ByteWriter& W, const PlayerInventory& Bag)
	{
		Put(W, Bag.Hands);
		for (const auto& One : Bag.Pockets) { Put(W, One); }
		for (const auto& One : Bag.BeltSlots) { Put(W, One); }
		PutGrid(W, Bag.Backpack);
	}

	bool StateIO::GetBag(ByteReader& R, PlayerInventory& Bag)
	{
		bool Ok = Get(R, Bag.Hands);
		for (auto& One : Bag.Pockets) { Ok = Ok && Get(R, One); }
		for (auto& One : Bag.BeltSlots) { Ok = Ok && Get(R, One); }
		return Ok && GetGrid(R, Bag.Backpack);
	}

	std::uint64_t StateIO::Print(const Bytes& In)
	{
		std::uint64_t H = 1469598103934665603ull;
		for (const std::uint8_t B : In) { H = (H ^ B) * 1099511628211ull; }
		return H;
	}

	std::vector<Item> StateIO::Everything(const EngineBuild& Motor)
	{
		std::vector<Item> All;
		const auto Add = [&All](const std::optional<Item>& One) { if (One) { All.push_back(*One); } };
		Add(Motor.BlockItem);
		for (const auto& Part : Motor.Parts) { Add(Part); }
		for (const auto& Piston : Motor.Pistons) { Add(Piston); }
		return All;
	}

	std::vector<Item> StateIO::Everything(const Jeep& Car)
	{
		std::vector<Item> All = Everything(Car.Motor);
		for (const auto& Part : Car.Parts) { if (Part) { All.push_back(*Part); } }
		for (const Grid* G : { &Car.Trunk, &Car.GloveBox }) { for (const Grid::Entry& E : G->Contents) { All.push_back(E.Object); } }
		for (const RoofRack::Entry& E : Car.Roof.Contents) { All.push_back(E.Object); }
		return All;
	}

	void StateIO::Write(const Jeep& Car, Bytes& Out)
	{
		ByteWriter W(Out);
		for (int I = 0; I < FirstSlots; ++I) { Put(W, Car.Parts[I]); }
		PutMotor(W, Car.Motor);
		PutGrid(W, Car.Trunk);
		PutGrid(W, Car.GloveBox);
		W.Whole(static_cast<std::int64_t>(Car.Roof.Contents.size()), 1);
		for (const RoofRack::Entry& E : Car.Roof.Contents) { Put(W, E.Object); W.F64(E.OffsetCm); }
		for (const Jeep::WheelState& S : Car.Wheels) { for (const double V : { S.Omega, S.StretchX, S.StretchY, S.SinkM }) { W.F64(V); } }
		for (const double V : { Car.TyrePressureBar, Car.Rpm, Car.TempC, Car.Boost, Car.UnderS, Car.DryS, Car.RadiatorWetness }) { W.F64(V); }
		W.Whole(Car.Drowned ? 1 : 0, 1);
		// Ajoutes apres coup, donc a la fin : une ancienne partie s'arrete ici.
		W.Whole(SlotCount - FirstSlots, 1);
		for (int I = FirstSlots; I < SlotCount; ++I) { Put(W, Car.Parts[I]); }
		for (const Jeep::WheelState& S : Car.Wheels) { W.F64(S.BrakeC); }
	}

	bool StateIO::Read(Jeep& Car, const Bytes& In)
	{
		// Dans une copie : des octets abimes ne doivent pas laisser une jeep a moitie changee.
		Jeep New = Car;
		ByteReader R(In.data(), In.size());
		bool Ok = true;
		for (int I = 0; I < FirstSlots; ++I) { Ok = Ok && Get(R, New.Parts[I]); }
		Ok = Ok && GetMotor(R, New.Motor);
		Ok = Ok && GetGrid(R, New.Trunk) && GetGrid(R, New.GloveBox);
		New.Roof.Contents.clear();
		const std::int64_t OnRoof = R.Whole(1, false);
		for (std::int64_t I = 0; I < OnRoof && Ok; ++I)
		{
			std::optional<Item> One;
			Ok = Get(R, One) && One.has_value();
			if (Ok) { New.Roof.Contents.push_back({ *One, R.F64() }); }
		}
		for (Jeep::WheelState& S : New.Wheels) { for (double* V : { &S.Omega, &S.StretchX, &S.StretchY, &S.SinkM }) { *V = R.F64(); } }
		for (double* V : { &New.TyrePressureBar, &New.Rpm, &New.TempC, &New.Boost, &New.UnderS, &New.DryS, &New.RadiatorWetness }) { *V = R.F64(); }
		New.Drowned = R.Whole(1, false) != 0;
		for (int I = FirstSlots; I < SlotCount; ++I) { New.Parts[I].reset(); }
		for (Jeep::WheelState& S : New.Wheels) { S.BrakeC = 20.0; }
		if (Ok && R.Good() && R.Done())
		{
			// Une partie d'avant : ses freins faisaient partie de la caisse. Des numeros a part, pour ne jamais prendre celui d'un objet pas encore relu.
			for (int W = 0; W < WheelCount; ++W) { New.Parts[static_cast<int>(BrakeSlot(W))] = Item{ 0x70000000u + static_cast<std::uint32_t>(W), FindSpec("frein_origine"), 0.82 }; }
		}
		else
		{
			const std::int64_t More = R.Whole(1, false);
			for (std::int64_t I = 0; I < More && Ok; ++I)
			{
				std::optional<Item> One;
				Ok = Get(R, One);
				if (Ok && I < SlotCount - FirstSlots) { New.Parts[static_cast<size_t>(FirstSlots + I)] = One; }
			}
			for (Jeep::WheelState& S : New.Wheels) { S.BrakeC = R.F64(); }
		}
		if (!Ok || !R.Good() || !R.Done()) { return false; }
		Car = New;
		return true;
	}

	std::uint64_t StateIO::Layout(const Jeep& Car)
	{
		std::uint64_t H = 1469598103934665603ull;
		const auto Mix = [&H](std::uint64_t V) { H = (H ^ V) * 1099511628211ull; };
		const auto Name = [&Mix](const std::optional<Item>& One) { if (One) { for (const char C : One->Spec->Id) { Mix(static_cast<std::uint8_t>(C)); } } Mix(256); };
		for (const auto& Part : Car.Parts) { Name(Part); }
		Name(Car.Motor.BlockItem);
		for (const auto& Part : Car.Motor.Parts) { Name(Part); }
		for (const auto& Piston : Car.Motor.Pistons) { Name(Piston); }
		for (const Grid* G : { &Car.Trunk, &Car.GloveBox })
		{
			for (const Grid::Entry& E : G->Contents) { Name(E.Object); Mix(static_cast<std::uint64_t>(E.X * 64 + E.Y * 2 + (E.Rotated ? 1 : 0))); }
			Mix(257);
		}
		for (const RoofRack::Entry& E : Car.Roof.Contents) { Name(E.Object); Mix(static_cast<std::uint64_t>(std::llround(E.OffsetCm))); }
		return H;
	}

	void StateIO::Follow(Jeep& Car, const JeepMove& Move)
	{
		Car.Rpm = Move.Rpm;
		Car.Boost = Move.BoostBar;
		Car.Drowned = Move.Drowned;
		for (size_t I = 0; I < WheelCount; ++I) { Car.Wheels[I].Omega = Move.WheelSpin[I]; Car.Wheels[I].SinkM = Move.Sink[I]; }
	}

	// --- Jeep vue de loin -----------------------------------------------------------------

	void JeepMove::Write(Bytes& Out) const
	{
		ByteWriter W(Out);
		W.Whole(static_cast<std::int64_t>(std::llround(TimeS * 10000.0)), 5);
		for (const double V : Place) { W.Scaled(V, 0.001, 4, true); }
		for (const double V : Turn) { W.Scaled(V, 1.0 / 32767.0, 2, true); }
		for (const double V : Speed) { W.Scaled(V, 0.002, 2, true); }
		for (const double V : Spin) { W.Scaled(V, 0.001, 2, true); }
		for (int I = 0; I < WheelCount; ++I)
		{
			W.Scaled(Strut[I], 0.004, 1, false);
			W.Scaled(Sink[I], 0.004, 1, false);
			W.Scaled(WheelSpin[I], 0.02, 2, true);
			W.Scaled(Slip[I], 0.1, 1, true);
		}
		W.Scaled(SteerDeg, 0.4, 1, true);
		W.Scaled(Rpm, 1.0, 2, false);
		W.Scaled(BoostBar, 0.01, 1, false);
		W.Scaled(Input.Throttle, 1.0 / 255.0, 1, false);
		W.Scaled(Input.Brake, 1.0 / 255.0, 1, false);
		W.Whole(Input.Gear, 1);
		std::int64_t Flags = 0;
		const bool All[] = { Input.Handbrake, Input.RearEngaged, Input.LowRange, Input.LockFront, Input.LockRear, Input.Ignition, Drowned, HoodOpen, Grounded[0], Grounded[1], Grounded[2], Grounded[3], Input.Parked, Input.Lamps };
		for (size_t I = 0; I < sizeof(All); ++I) { Flags |= static_cast<std::int64_t>(All[I]) << I; }
		W.Whole(Flags, 2);
		W.Whole(Jumps, 1);
		W.Whole(Hand, 1);
		W.Whole(Held, 1);
		W.Scaled(LiftM, 0.01, 1, false);
	}

	bool JeepMove::Read(const Bytes& In)
	{
		ByteReader R(In.data(), In.size());
		TimeS = static_cast<double>(R.Whole(5, false)) / 10000.0;
		for (double& V : Place) { V = R.Scaled(0.001, 4, true); }
		double Long = 0.0;
		for (double& V : Turn) { V = R.Scaled(1.0 / 32767.0, 2, true); Long += V * V; }
		Long = std::sqrt(Long);
		if (Long < 0.5) { return false; }
		for (double& V : Turn) { V /= Long; }
		for (double& V : Speed) { V = R.Scaled(0.002, 2, true); }
		for (double& V : Spin) { V = R.Scaled(0.001, 2, true); }
		for (int I = 0; I < WheelCount; ++I)
		{
			Strut[I] = R.Scaled(0.004, 1, false);
			Sink[I] = R.Scaled(0.004, 1, false);
			WheelSpin[I] = R.Scaled(0.02, 2, true);
			Slip[I] = R.Scaled(0.1, 1, true);
		}
		SteerDeg = R.Scaled(0.4, 1, true);
		Rpm = R.Scaled(1.0, 2, false);
		BoostBar = R.Scaled(0.01, 1, false);
		Input.Throttle = R.Scaled(1.0 / 255.0, 1, false);
		Input.Brake = R.Scaled(1.0 / 255.0, 1, false);
		Input.Gear = static_cast<int>(R.Whole(1, true));
		const std::int64_t Flags = R.Whole(2, false);
		bool* const All[] = { &Input.Handbrake, &Input.RearEngaged, &Input.LowRange, &Input.LockFront, &Input.LockRear, &Input.Ignition, &Drowned, &HoodOpen, &Grounded[0], &Grounded[1], &Grounded[2], &Grounded[3], &Input.Parked, &Input.Lamps };
		for (size_t I = 0; I < sizeof(All) / sizeof(All[0]); ++I) { *All[I] = ((Flags >> I) & 1) != 0; }
		Jumps = static_cast<std::uint8_t>(R.Whole(1, false));
		Hand = static_cast<std::uint8_t>(R.Whole(1, false));
		Held = static_cast<std::uint8_t>(R.Whole(1, false));
		LiftM = R.Scaled(0.01, 1, false);
		return R.Good() && R.Done();
	}

	void MoveTrack::Clear()
	{
		Moves.clear();
		Recent.clear();
		Started = false;
	}

	void MoveTrack::Push(const JeepMove& Move, double ArrivedS)
	{
		// Les paquets peuvent arriver dans le desordre : on range, sans doublon.
		auto At = Moves.end();
		while (At != Moves.begin() && std::prev(At)->TimeS > Move.TimeS) { --At; }
		if (At != Moves.begin() && std::prev(At)->TimeS == Move.TimeS) { return; }
		Moves.insert(At, Move);
		while (Moves.size() > 60) { Moves.pop_front(); }

		// Le trajet le plus rapide des dernieres secondes donne l'ecart entre les deux horloges.
		Recent.push_back({ ArrivedS, ArrivedS - Move.TimeS });
		while (Recent.size() > 2 && ArrivedS - Recent.front().ArrivedS > 4.0) { Recent.pop_front(); }
		double Most = Recent.front().OverS;
		Least = Most;
		for (const Late& L : Recent) { Least = std::min(Least, L.OverS); Most = std::max(Most, L.OverS); }
		// Assez d'avance pour couvrir l'irregularite, plus deux envois si l'un se perd.
		WantedLag = Least + std::clamp(Most - Least + 0.070, 0.080, 0.300);
		if (!Started || std::abs(WantedLag - Lag) > 0.5) { Lag = WantedLag; Last = ArrivedS; Started = true; }
	}

	bool MoveTrack::Sample(double NowS, JeepMove& Out)
	{
		if (Moves.empty()) { return false; }
		const double Dt = std::clamp(NowS - Last, 0.0, 0.1);
		Last = NowS;
		// Le retard change doucement : la jeep ne doit ni sauter ni reculer.
		Lag += std::clamp(WantedLag - Lag, -0.05 * Dt, 0.10 * Dt);
		const double T = NowS - Lag;

		size_t Next = 0;
		while (Next < Moves.size() && Moves[Next].TimeS <= T) { ++Next; }
		if (Next == 0) { Out = Moves.front(); return true; }
		const JeepMove& A = Moves[Next - 1];
		if (Next == Moves.size())
		{
			// Rien de plus recent : on prolonge un court instant.
			Out = A;
			const double Ahead = std::clamp(T - A.TimeS, 0.0, 0.12);
			for (int I = 0; I < 3; ++I) { Out.Place[I] += A.Speed[I] * Ahead; }
			Out.TimeS = A.TimeS + Ahead;
			return true;
		}
		const JeepMove& B = Moves[Next];
		const double Span = B.TimeS - A.TimeS, U = std::clamp((T - A.TimeS) / Span, 0.0, 1.0);
		if (A.Jumps != B.Jumps) { Out = A; return true; }
		Out = U < 0.5 ? A : B;
		Out.TimeS = T;
		const double U2 = U * U, U3 = U2 * U;
		for (int I = 0; I < 3; ++I)
		{
			Out.Place[I] = (2 * U3 - 3 * U2 + 1) * A.Place[I] + (U3 - 2 * U2 + U) * Span * A.Speed[I] + (-2 * U3 + 3 * U2) * B.Place[I] + (U3 - U2) * Span * B.Speed[I];
			Out.Speed[I] = A.Speed[I] + (B.Speed[I] - A.Speed[I]) * U;
			Out.Spin[I] = A.Spin[I] + (B.Spin[I] - A.Spin[I]) * U;
		}
		double Dot = 0.0, Long = 0.0;
		for (int I = 0; I < 4; ++I) { Dot += A.Turn[I] * B.Turn[I]; }
		for (int I = 0; I < 4; ++I) { Out.Turn[I] = A.Turn[I] * (1 - U) + (Dot < 0 ? -1.0 : 1.0) * B.Turn[I] * U; Long += Out.Turn[I] * Out.Turn[I]; }
		for (double& V : Out.Turn) { V /= std::sqrt(Long); }
		for (int I = 0; I < WheelCount; ++I)
		{
			Out.Strut[I] = A.Strut[I] + (B.Strut[I] - A.Strut[I]) * U;
			Out.Sink[I] = A.Sink[I] + (B.Sink[I] - A.Sink[I]) * U;
			Out.WheelSpin[I] = A.WheelSpin[I] + (B.WheelSpin[I] - A.WheelSpin[I]) * U;
			Out.Slip[I] = A.Slip[I] + (B.Slip[I] - A.Slip[I]) * U;
		}
		Out.SteerDeg = A.SteerDeg + (B.SteerDeg - A.SteerDeg) * U;
		Out.Rpm = A.Rpm + (B.Rpm - A.Rpm) * U;
		return true;
	}
}
