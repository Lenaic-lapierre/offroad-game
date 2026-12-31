#include "OffroadSim/GroundField.h"

#include <algorithm>
#include <cmath>

namespace offroad
{
	namespace
	{
		int FloorDiv(int A, int B) { return A >= 0 ? A / B : -((B - 1 - A) / B); }

		// Hauteur du cercle de la roue a une distance S de son point le plus bas.
		double Arc(double S, double Radius)
		{
			const double C = std::min(std::abs(S), Radius * 0.98);
			return Radius - std::sqrt(Radius * Radius - C * C);
		}

		// Une bosse de 0 a 0 en passant par 1, presque un sinus. Le vrai sinus peut differer
		// d'un processeur a l'autre au dernier chiffre, et deux jeux relies s'ecarteraient.
		double Hump(double U)
		{
			const double V = U * (1.0 - U);
			return 16.0 * V / (5.0 - 4.0 * V);
		}
	}

	const GroundField::Tile* GroundField::FindTile(int TX, int TY) const
	{
		const auto Found = Tiles.find(Key(TX, TY));
		return Found == Tiles.end() ? nullptr : &Found->second;
	}

	GroundNode GroundField::ReadNode(int NX, int NY) const
	{
		const int TX = FloorDiv(NX, TileNodes), TY = FloorDiv(NY, TileNodes);
		const Tile* T = FindTile(TX, TY);
		if (!T) { return GroundNode(); }
		const int IX = NX - TX * TileNodes, IY = NY - TY * TileNodes;
		if (T->Fine) { return T->Nodes[IY * TileNodes + IX]; }

		// Tuile simplifiee : on interpole entre ses points.
		GroundNode Node;
		const int CX = IX / CoarseStep, CY = IY / CoarseStep;
		const int RX = IX % CoarseStep, RY = IY % CoarseStep;
		const auto At = [&](int X, int Y) { return T->Coarse[std::min(Y, CoarseNodes - 1) * CoarseNodes + std::min(X, CoarseNodes - 1)]; };
		const float U = static_cast<float>(RX) / CoarseStep, V = static_cast<float>(RY) / CoarseStep;
		Node.DepthM = (At(CX, CY) * (1 - U) + At(CX + 1, CY) * U) * (1 - V) + (At(CX, CY + 1) * (1 - U) + At(CX + 1, CY + 1) * U) * V;
		return Node;
	}

	double GroundField::DepthAt(double X, double Y) const
	{
		const double GX = X / NodeM, GY = Y / NodeM;
		const int NX = static_cast<int>(std::floor(GX)), NY = static_cast<int>(std::floor(GY));
		const double U = GX - NX, V = GY - NY;
		return (ReadNode(NX, NY).DepthM * (1 - U) + ReadNode(NX + 1, NY).DepthM * U) * (1 - V)
			+ (ReadNode(NX, NY + 1).DepthM * (1 - U) + ReadNode(NX + 1, NY + 1).DepthM * U) * V;
	}

	double GroundField::SupportDepth(double X, double Y, double DirX, double DirY, double RadiusM) const
	{
		if (Tiles.empty()) { return 0.0; }
		double Best = 1.0e9;
		for (int I = -4; I <= 4; ++I)
		{
			const double S = I * 0.2 * RadiusM;
			double Sum = 0.0;
			for (const double T : { -0.04, 0.0, 0.04 }) { Sum += DepthAt(X + DirX * S - DirY * T, Y + DirY * S + DirX * T); }
			Best = std::min(Best, Sum / 3.0 + Arc(S, RadiusM));
		}
		return Best;
	}

	GroundField::Tile& GroundField::Touch(int TX, int TY)
	{
		Tile& T = Tiles[Key(TX, TY)];
		if (T.Nodes.empty())
		{
			std::vector<GroundNode> Nodes(TileNodes * TileNodes);
			if (!T.Coarse.empty())
			{
				for (int Y = 0; Y < TileNodes; ++Y)
				{
					for (int X = 0; X < TileNodes; ++X) { Nodes[Y * TileNodes + X] = ReadNode(TX * TileNodes + X, TY * TileNodes + Y); }
				}
				std::vector<float>().swap(T.Coarse);
			}
			T.X = TX;
			T.Y = TY;
			T.Nodes = std::move(Nodes);
			T.Fine = true;
			++T.Version;
		}
		return T;
	}

	bool GroundField::Press(const Print& Mark, const Soil& Ground)
	{
		if (Mark.DepthM < 0.001) { return false; }
		constexpr double Bulge = 0.04;    // le flanc du pneu
		constexpr double BermM = 0.20;    // largeur du bourrelet
		const double Flat = Mark.HalfWidthM + Bulge;
		const double Slope = std::clamp(Ground.Repose, 0.5, 2.0);
		const double Chord = std::sqrt(std::max(0.0, 2.0 * Mark.RadiusM * Mark.DepthM - Mark.DepthM * Mark.DepthM));
		const double Long = Chord + Mark.TrailM + 0.45, Wide = Flat + std::max(BermM, Mark.DepthM / Slope) + NodeM;
		const double Reach = std::sqrt(Long * Long + Wide * Wide);

		const int X0 = static_cast<int>(std::floor((Mark.X - Reach) / NodeM)), X1 = static_cast<int>(std::ceil((Mark.X + Reach) / NodeM));
		const int Y0 = static_cast<int>(std::floor((Mark.Y - Reach) / NodeM)), Y1 = static_cast<int>(std::ceil((Mark.Y + Reach) / NodeM));

		const auto Visit = [&](auto&& Do)
		{
			for (int TY = FloorDiv(Y0, TileNodes); TY <= FloorDiv(Y1, TileNodes); ++TY)
			{
				for (int TX = FloorDiv(X0, TileNodes); TX <= FloorDiv(X1, TileNodes); ++TX)
				{
					Tile* T = nullptr;
					bool Changed = false;
					for (int NY = std::max(Y0, TY * TileNodes); NY <= std::min(Y1, TY * TileNodes + TileNodes - 1); ++NY)
					{
						for (int NX = std::max(X0, TX * TileNodes); NX <= std::min(X1, TX * TileNodes + TileNodes - 1); ++NX)
						{
							const double DX = NX * NodeM - Mark.X, DY = NY * NodeM - Mark.Y;
							const double S = DX * Mark.DirX + DY * Mark.DirY;
							const double Side = DY * Mark.DirX - DX * Mark.DirY;
							const auto Node = [&]() -> GroundNode&
							{
								if (!T) { T = &Touch(TX, TY); }
								Changed = true;
								return T->Nodes[(NY - TY * TileNodes) * TileNodes + NX - TX * TileNodes];
							};
							Do(S, Side, NX, NY, Node);
						}
					}
					if (Changed)
					{
						++T->Version;
						T->LastPass = Clock;
						T->Flowing = true;
					}
				}
			}
		};

		// 1. Creuser. La forme est celle de la roue, prolongee sur le chemin parcouru.
		double Volume = 0.0;
		Visit([&](double S, double Side, int NX, int NY, auto&& Node)
		{
			const double Ahead = S > 0.0 ? S : std::min(0.0, S + Mark.TrailM);
			const double Out = std::max(0.0, std::abs(Side) - Flat);
			if (std::abs(Ahead) > Chord + NodeM || Out * Slope > Mark.DepthM) { return; }
			const double Want = Mark.DepthM - Arc(Ahead, Mark.RadiusM) - Out * Slope;
			const double Old = ReadNode(NX, NY).DepthM;
			if (Want <= Old + 1.0e-4 || Want <= 0.0) { return; }
			GroundNode& N = Node();
			Volume += Want - Old;
			N.DepthM = static_cast<float>(Want);
			if (Out <= 0.0)
			{
				N.AlongM = static_cast<float>(std::fmod(Mark.AlongM + S, 40.96));
				N.Lateral = static_cast<std::int8_t>(std::clamp(Side / Flat, -1.0, 1.0) * 127.0);
				N.Tread = static_cast<std::uint8_t>(std::clamp(Mark.Tread, 0.0, 1.0) * 255.0);
			}
		});
		if (Volume <= 0.0) { return false; }

		// 2. Repousser une partie de la matiere sur les bords, et derriere si la roue patine.
		const double MaxBerm = std::min(0.16, 0.6 * Mark.DepthM);
		const double Thrown = std::abs(Mark.ThrownBack);
		const auto Weight = [&](double S, double Side)
		{
			double W = 0.0;
			const double Out = std::abs(Side) - Flat;
			if (Out > 0.0 && Out < BermM && std::abs(S) < Chord + 0.10) { W += (1.0 - Thrown) * Hump(Out / BermM); }
			const double Behind = (Mark.ThrownBack > 0.0 ? -S : S) - Chord;
			if (Thrown > 0.0 && Behind > 0.0 && Behind < 0.40 && std::abs(Side) < Flat + 0.08) { W += 1.5 * Thrown * Hump(Behind / 0.40); }
			return W;
		};
		double Total = 0.0;
		Visit([&](double S, double Side, int, int, auto&&) { Total += Weight(S, Side); });
		if (Total <= 0.0) { return true; }
		const double Give = Volume * Ground.PushedShare / Total;
		Visit([&](double S, double Side, int, int, auto&& Node)
		{
			const double W = Give * Weight(S, Side);
			if (W < 1.0e-6) { return; }
			GroundNode& N = Node();
			N.DepthM = static_cast<float>(std::max(std::min(static_cast<double>(N.DepthM), -MaxBerm), N.DepthM - W));
			N.Tread = static_cast<std::uint8_t>(N.Tread * 0.97);
		});
		return true;
	}

	std::vector<const GroundField::Tile*> GroundField::SortedTiles() const
	{
		std::vector<const Tile*> All;
		All.reserve(Tiles.size());
		for (const auto& Pair : Tiles) { All.push_back(&Pair.second); }
		std::sort(All.begin(), All.end(), [](const Tile* A, const Tile* B) { return Key(A->X, A->Y) < Key(B->X, B->Y); });
		return All;
	}

	void GroundField::Replace(std::vector<Tile>&& All, double InClock)
	{
		// Les anciennes tuiles changent de version : l'affichage doit les relire.
		std::uint32_t Newest = 0;
		for (const auto& Pair : Tiles) { Newest = std::max(Newest, Pair.second.Version); }
		Tiles.clear();
		Clock = InClock;
		for (Tile& T : All)
		{
			T.Version = Newest + 1;
			const std::uint64_t Id = Key(T.X, T.Y);
			Tiles[Id] = std::move(T);
		}
	}

	void GroundField::Flow(double Dt, const SoilAt& Ground)
	{
		for (const Tile* Sorted : SortedTiles())
		{
			Tile& T = const_cast<Tile&>(*Sorted);
			if (!T.Flowing || !T.Fine) { continue; }
			const Soil G = Ground((T.X + 0.5) * TileM, (T.Y + 0.5) * TileM);
			// Trop dur pour couler : la tuile se rendort. Elle se reveillera au prochain passage ou sous la pluie.
			if (G.FlowM2S < 5.0e-6) { T.Flowing = false; continue; }

			const float Rate = static_cast<float>(std::min(0.20, G.FlowM2S * Dt / (NodeM * NodeM)));
			const float Hold = static_cast<float>(G.Repose * NodeM);
			Moves.assign(TileNodes * TileNodes, 0.0f);
			Tile* Next[2] = { nullptr, nullptr };
			const auto Right = Tiles.find(Key(T.X + 1, T.Y)), Up = Tiles.find(Key(T.X, T.Y + 1));
			if (Right != Tiles.end() && Right->second.Fine) { Next[0] = &Right->second; }
			if (Up != Tiles.end() && Up->second.Fine) { Next[1] = &Up->second; }

			const auto Slide = [Rate, Hold](float A, float B)
			{
				const float D = A - B;
				const float Extra = std::abs(D) - Hold;
				return Extra <= 0.0f ? 0.0f : std::copysign(Rate * Extra, D);
			};
			float Most = 0.0f;
			for (int Y = 0; Y < TileNodes; ++Y)
			{
				for (int X = 0; X < TileNodes; ++X)
				{
					const int I = Y * TileNodes + X;
					const float D = T.Nodes[I].DepthM;
					if (X + 1 < TileNodes)
					{
						const float M = Slide(D, T.Nodes[I + 1].DepthM);
						Moves[I] -= M;
						Moves[I + 1] += M;
						Most = std::max(Most, std::abs(M));
					}
					else if (Next[0])
					{
						float& Other = Next[0]->Nodes[Y * TileNodes].DepthM;
						const float M = Slide(D, Other);
						Moves[I] -= M;
						Other += M;
						if (M != 0.0f) { ++Next[0]->Nudges; }
						if (std::abs(M) > 1.0e-5f) { Next[0]->Flowing = true; ++Next[0]->Version; }
					}
					if (Y + 1 < TileNodes)
					{
						const float M = Slide(D, T.Nodes[I + TileNodes].DepthM);
						Moves[I] -= M;
						Moves[I + TileNodes] += M;
						Most = std::max(Most, std::abs(M));
					}
					else if (Next[1])
					{
						float& Other = Next[1]->Nodes[X].DepthM;
						const float M = Slide(D, Other);
						Moves[I] -= M;
						Other += M;
						if (M != 0.0f) { ++Next[1]->Nudges; }
						if (std::abs(M) > 1.0e-5f) { Next[1]->Flowing = true; ++Next[1]->Version; }
					}
				}
			}
			if (Most < 2.0e-6f) { T.Flowing = false; continue; }
			// Le dessin des crampons fond avec la boue.
			const float Melt = std::max(0.0f, 1.0f - static_cast<float>(G.FlowM2S * Dt * 60.0));
			for (int I = 0; I < TileNodes * TileNodes; ++I)
			{
				GroundNode& N = T.Nodes[I];
				if (Moves[I] == 0.0f && N.Tread == 0) { continue; }
				N.DepthM += Moves[I];
				N.Tread = static_cast<std::uint8_t>(N.Tread * Melt);
			}
			++T.Version;
		}
	}

	void GroundField::Simplify(const std::vector<std::pair<double, double>>& Near, double KeepWithinM, double KeepForS, int MaxFine)
	{
		struct Candidate { double Score; Tile* T; };
		std::vector<Candidate> Detailed;
		for (const Tile* Sorted : SortedTiles())
		{
			Tile& T = const_cast<Tile&>(*Sorted);
			double Away = 1.0e9;
			for (const auto& [X, Y] : Near)
			{
				const double DX = (T.X + 0.5) * TileM - X, DY = (T.Y + 0.5) * TileM - Y;
				Away = std::min(Away, std::sqrt(DX * DX + DY * DY));
			}
			if (!T.Fine)
			{
				// On revient pres d'une vieille trace : elle reprend une grille fine, sans les details perdus.
				if (Away < KeepWithinM * 0.7) { Touch(T.X, T.Y); }
				continue;
			}
			const double Age = Clock - T.LastPass;
			Detailed.push_back({ Away < KeepWithinM ? Away * 0.01 : 1.0 + Age / KeepForS, &T });
		}
		std::sort(Detailed.begin(), Detailed.end(), [](const Candidate& A, const Candidate& B) { return A.Score != B.Score ? A.Score < B.Score : Key(A.T->X, A.T->Y) < Key(B.T->X, B.T->Y); });
		for (size_t I = 0; I < Detailed.size(); ++I)
		{
			Tile& T = *Detailed[I].T;
			if (Detailed[I].Score < 2.0 && static_cast<int>(I) < MaxFine) { continue; }
			std::vector<float> Coarse(CoarseNodes * CoarseNodes);
			for (int CY = 0; CY < CoarseNodes; ++CY)
			{
				for (int CX = 0; CX < CoarseNodes; ++CX)
				{
					// Moyenne des voisins : la forme reste, les details partent.
					float Sum = 0.0f, Count = 0.0f;
					for (int DY = -1; DY <= 1; ++DY)
					{
						for (int DX = -1; DX <= 1; ++DX)
						{
							const int NX = CX * CoarseStep + DX, NY = CY * CoarseStep + DY;
							if (NX < 0 || NY < 0 || NX >= TileNodes || NY >= TileNodes) { continue; }
							const float W = (DX == 0 ? 2.0f : 1.0f) * (DY == 0 ? 2.0f : 1.0f);
							Sum += W * T.Nodes[NY * TileNodes + NX].DepthM;
							Count += W;
						}
					}
					Coarse[CY * CoarseNodes + CX] = Sum / Count;
				}
			}
			T.Coarse = std::move(Coarse);
			std::vector<GroundNode>().swap(T.Nodes);
			T.Fine = false;
			T.Flowing = false;
			++T.Version;
		}
	}

	void GroundField::CopyTile(int TX, int TY, int Step, std::vector<GroundNode>& Out) const
	{
		const int Count = TileNodes / Step + 3;
		Out.resize(static_cast<size_t>(Count) * Count);
		const Tile* T = FindTile(TX, TY);
		for (int J = 0; J < Count; ++J)
		{
			for (int I = 0; I < Count; ++I)
			{
				const int IX = (I - 1) * Step, IY = (J - 1) * Step;
				const bool Inside = T && T->Fine && IX >= 0 && IY >= 0 && IX < TileNodes && IY < TileNodes;
				Out[J * Count + I] = Inside ? T->Nodes[IY * TileNodes + IX] : ReadNode(TX * TileNodes + IX, TY * TileNodes + IY);
			}
		}
	}

	size_t GroundField::MemoryBytes() const
	{
		size_t Bytes = 0;
		for (const auto& Pair : Tiles)
		{
			Bytes += sizeof(Tile) + Pair.second.Nodes.capacity() * sizeof(GroundNode) + Pair.second.Coarse.capacity() * sizeof(float);
		}
		return Bytes;
	}

	void ReadGround(const GroundField& Field, double X, double Y, double DirX, double DirY,
		double RadiusM, double WidthM, double SinkM, WheelContact& Contact)
	{
		const double Sink = std::max(0.0, SinkM);
		const double Ahead = std::sqrt(std::max(0.0, 2.0 * RadiusM * Sink - Sink * Sink)) + 0.10;
		const double Side = 0.5 * WidthM + 0.16;
		Contact.RutM = Field.SupportDepth(X, Y, DirX, DirY, RadiusM);
		Contact.RutFrontM = Field.DepthAt(X + DirX * Ahead, Y + DirY * Ahead);
		Contact.RutBackM = Field.DepthAt(X - DirX * Ahead, Y - DirY * Ahead);
		// Repere d'Unreal : X devant, Y a droite.
		Contact.RutRightM = Field.DepthAt(X - DirY * Side, Y + DirX * Side);
		Contact.RutLeftM = Field.DepthAt(X + DirY * Side, Y - DirX * Side);
	}
}
