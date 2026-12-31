// Prepare la carte du jeu a partir du vrai val d'Anniviers : Monde/anniviers.bin et l'image des couleurs.
//   Lancer Tools/make-world.sh, pas ce fichier directement.
// Le relief est une base, pas un modele a copier : on aplanit la cour du garage, on creuse les lacs,
// on trace des pistes par niveau de difficulte, avec des passages de rochers et des bourbiers.
#include "SwissTiles.h"
#include "OffroadSim/World.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <thread>

using namespace offroad;

namespace
{
	constexpr int SX = World::SideX, SY = World::SideY, MX = World::MapX, MY = World::MapY;
	World& W = World::Get();
	std::vector<float> Real;                 // 2 m, ligne 0 au nord
	std::vector<std::uint8_t> Photo;         // 2 m, BGR, meme ordre
	std::vector<std::uint8_t> Tint;          // 4 m, BGR, dans l'ordre du jeu
	const auto Started = std::chrono::steady_clock::now();

	void Say(const char* What) { std::printf("[%5.1f s] %s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - Started).count(), What); std::fflush(stdout); }
	size_t At(int X, int Y) { return static_cast<size_t>(X) * SY + Y; }
	size_t MapAt(int X, int Y) { return static_cast<size_t>(X) * MY + Y; }
	double Lerp(double A, double B, double T) { return A + (B - A) * T; }
	using noise::Smooth;

	void Parallel(int Count, const std::function<void(int)>& Do)
	{
		const int Threads = std::max(1u, std::thread::hardware_concurrency() / 2);
		std::vector<std::thread> All;
		for (int T = 0; T < Threads; ++T) { All.emplace_back([&, T] { for (int I = T; I < Count; I += Threads) { Do(I); } }); }
		for (std::thread& T : All) { T.join(); }
	}

	// Numero de pixel de 2 m juste au nord-ouest d'un point de la grille.
	int RowOf(int X) { return static_cast<int>((swiss::North0 + swiss::High * 2 - (World::GarageNorth - (World::MinX + X * 4.0))) / 2.0); }
	int ColumnOf(int Y) { return static_cast<int>((World::GarageEast - (World::MinY + Y * 4.0) - swiss::East0) / 2.0); }

	void BuildGrid()
	{
		W.Heights.resize(static_cast<size_t>(SX) * SY);
		Tint.resize(W.Heights.size() * 3);
		Parallel(SX, [](int X)
		{
			for (int Y = 0; Y < SY; ++Y)
			{
				const int Row = RowOf(X), Column = ColumnOf(Y);
				double H = 0.0, C[3] = {};
				for (int I = -1; I <= 0; ++I)
				{
					for (int J = -1; J <= 0; ++J)
					{
						const size_t P = static_cast<size_t>(std::clamp(Row + I, 0, swiss::High - 1)) * swiss::Wide + std::clamp(Column + J, 0, swiss::Wide - 1);
						H += Real[P] * 0.25;
						for (int K = 0; K < 3; ++K) { C[K] += Photo[P * 3 + K] * 0.25; }
					}
				}
				W.Heights[At(X, Y)] = static_cast<float>(H - World::GarageAltM);
				for (int K = 0; K < 3; ++K) { Tint[At(X, Y) * 3 + K] = static_cast<std::uint8_t>(C[K] + 0.5); }
			}
		});
	}

	// La cour du garage : plate, et la pente se raccorde en douceur autour.
	void PlaceYard()
	{
		for (int X = 0; X < SX; ++X)
		{
			for (int Y = 0; Y < SY; ++Y)
			{
				const double Away = yard::Outside(World::MinX + X * 4.0, World::MinY + Y * 4.0);
				if (Away < 18.0) { float& H = W.Heights[At(X, Y)]; H = static_cast<float>(H * Smooth(4.0, 18.0, Away)); }
			}
		}
	}

	// --- Lacs : les surfaces parfaitement plates du releve ----------------------

	void FindLakes()
	{
		std::vector<std::uint8_t> Flat(W.Heights.size(), 0);
		Parallel(SX - 2, [&](int I)
		{
			const int X = I + 1;
			for (int Y = 1; Y + 1 < SY; ++Y)
			{
				const float H = W.Heights[At(X, Y)];
				bool bFlat = true;
				for (const int N : { -SY - 1, -SY, -SY + 1, -1, 1, SY - 1, SY, SY + 1 }) { bFlat = bFlat && std::abs(W.Heights[At(X, Y) + N] - H) < 0.02f; }
				Flat[At(X, Y)] = bFlat;
			}
		});
		W.LakeMap.assign(static_cast<size_t>(MX) * MY, 0);
		W.LakeLevels.clear();
		std::vector<size_t> Stack, Lake;
		std::vector<float> Shore(W.Heights.size(), 0.0f);
		const std::vector<float> Before = W.Heights;
		for (int X0 = 2; X0 + 2 < SX; ++X0)
		{
			for (int Y0 = 2; Y0 + 2 < SY; ++Y0)
			{
				if (Flat[At(X0, Y0)] != 1) { continue; }
				Lake.clear();
				Stack.assign(1, At(X0, Y0));
				Flat[At(X0, Y0)] = 2;
				const float Level = W.Heights[At(X0, Y0)];
				while (!Stack.empty())
				{
					const size_t P = Stack.back();
					Stack.pop_back();
					Lake.push_back(P);
					for (const int N : { -SY, -1, 1, SY }) { if (Flat[P + N] == 1 && std::abs(W.Heights[P + N] - Level) < 0.05f) { Flat[P + N] = 2; Stack.push_back(P + N); } }
				}
				if (Lake.size() < 110 || W.LakeLevels.size() >= 250) { continue; }
				W.LakeLevels.push_back(Level - 0.05f);
				const std::uint8_t Id = static_cast<std::uint8_t>(W.LakeLevels.size());
				// Distance a la rive, de proche en proche, puis on creuse une cuvette.
				for (const size_t P : Lake) { Shore[P] = 1.0e6f; }
				std::sort(Lake.begin(), Lake.end());
				for (const size_t P : Lake) { Shore[P] = std::min({ Shore[P], Shore[P - 1] + 4.0f, Shore[P - SY] + 4.0f, Shore[P - SY - 1] + 5.7f, Shore[P - SY + 1] + 5.7f }); }
				for (size_t I = Lake.size(); I-- > 0;) { const size_t P = Lake[I]; Shore[P] = std::min({ Shore[P], Shore[P + 1] + 4.0f, Shore[P + SY] + 4.0f, Shore[P + SY + 1] + 5.7f, Shore[P + SY - 1] + 5.7f }); }
				for (const size_t P : Lake)
				{
					W.Heights[P] = Level - std::min(60.0f, 0.35f * Shore[P]);
					const int MXi = static_cast<int>(P / SY) / 2, MYi = static_cast<int>(P % SY) / 2;
					for (int I = -2; I <= 3; ++I) { for (int J = -2; J <= 3; ++J) { const int NX = std::clamp(MXi + I, 0, MX - 1), NY = std::clamp(MYi + J, 0, MY - 1); if (Before[At(NX * 2, NY * 2)] > Level - 0.3f) { W.LakeMap[MapAt(NX, NY)] = Id; } } }
				}
				const double PX = World::MinX + static_cast<double>(Lake[Lake.size() / 2] / SY) * 4.0, PY = World::MinY + static_cast<double>(Lake[Lake.size() / 2] % SY) * 4.0;
				if (Lake.size() > 900) { std::printf("   lac a %.0f m, %.1f hectares, E %.0f N %.0f\n", Level + World::GarageAltM, Lake.size() * 0.0016, World::GarageEast - PY, World::GarageNorth - PX); }
			}
		}
		std::printf("   %d lacs\n", static_cast<int>(W.LakeLevels.size()));
	}

	// --- Ecoulement : ou va l'eau ? Grille de 8 m -------------------------------

	std::vector<float> Coarse, Filled;
	std::vector<std::int8_t> Down;
	std::vector<float> Area;                 // surface qui s'ecoule par la, en km2
	constexpr int DX8[8] = { -1, -1, -1, 0, 0, 1, 1, 1 }, DY8[8] = { -1, 0, 1, -1, 1, -1, 0, 1 };

	double CoarseX(int X) { return World::MinX + X * 8.0; }
	double CoarseY(int Y) { return World::MinY + Y * 8.0; }
	int NodeX(double X) { return std::clamp(static_cast<int>(std::lround((X - World::MinX) / 8.0)), 0, MX - 1); }
	int NodeY(double Y) { return std::clamp(static_cast<int>(std::lround((Y - World::MinY) / 8.0)), 0, MY - 1); }

	void Shrink()
	{
		Coarse.resize(static_cast<size_t>(MX) * MY);
		for (int X = 0; X < MX; ++X) { for (int Y = 0; Y < MY; ++Y) { Coarse[MapAt(X, Y)] = W.Heights[At(std::min(X * 2, SX - 1), std::min(Y * 2, SY - 1))]; } }
	}

	void FlowWater()
	{
		Shrink();
		Filled = Coarse;
		Down.assign(Coarse.size(), -1);
		std::vector<std::uint8_t> Seen(Coarse.size(), 0);
		using Spot = std::pair<float, std::uint32_t>;
		std::priority_queue<Spot, std::vector<Spot>, std::greater<Spot>> Edge;
		std::vector<std::uint32_t> Order;
		Order.reserve(Coarse.size());
		for (int X = 0; X < MX; ++X) { for (int Y = 0; Y < MY; ++Y) { if (X == 0 || Y == 0 || X == MX - 1 || Y == MY - 1) { Seen[MapAt(X, Y)] = 1; Edge.push({ Coarse[MapAt(X, Y)], static_cast<std::uint32_t>(MapAt(X, Y)) }); } } }
		while (!Edge.empty())
		{
			const std::uint32_t P = Edge.top().second;
			Edge.pop();
			Order.push_back(P);
			const int X = static_cast<int>(P / MY), Y = static_cast<int>(P % MY);
			for (int N = 0; N < 8; ++N)
			{
				const int NX = X + DX8[N], NY = Y + DY8[N];
				if (NX < 0 || NY < 0 || NX >= MX || NY >= MY || Seen[MapAt(NX, NY)]) { continue; }
				const size_t Q = MapAt(NX, NY);
				Seen[Q] = 1;
				Filled[Q] = std::max(Coarse[Q], Filled[P] + 0.001f);
				Down[Q] = static_cast<std::int8_t>(7 - N);
				Edge.push({ Filled[Q], static_cast<std::uint32_t>(Q) });
			}
		}
		// Vers la plus forte pente quand il y en a une.
		for (int X = 1; X + 1 < MX; ++X)
		{
			for (int Y = 1; Y + 1 < MY; ++Y)
			{
				double Best = 0.0;
				for (int N = 0; N < 8; ++N)
				{
					const double Fall = (Filled[MapAt(X, Y)] - Filled[MapAt(X + DX8[N], Y + DY8[N])]) / (DX8[N] && DY8[N] ? 1.41421 : 1.0);
					if (Fall > Best) { Best = Fall; Down[MapAt(X, Y)] = static_cast<std::int8_t>(N); }
				}
			}
		}
		std::sort(Order.begin(), Order.end(), [](std::uint32_t A, std::uint32_t B) { return Filled[A] != Filled[B] ? Filled[A] > Filled[B] : A < B; });
		Area.assign(Coarse.size(), 64.0f / 1.0e6f);
		for (const std::uint32_t P : Order) { if (Down[P] >= 0) { Area[MapAt(static_cast<int>(P / MY) + DX8[Down[P]], static_cast<int>(P % MY) + DY8[Down[P]])] += Area[P]; } }
	}

	// Un trace en points de grille devient une courbe avec un point tous les 4 m.
	Trail Curve(std::vector<std::array<double, 2>> P, int Rounds, double Every = 4.0)
	{
		for (int R = 0; R < Rounds; ++R)
		{
			std::vector<std::array<double, 2>> N{ P.front() };
			for (size_t I = 0; I + 1 < P.size(); ++I)
			{
				N.push_back({ Lerp(P[I][0], P[I + 1][0], 0.25), Lerp(P[I][1], P[I + 1][1], 0.25) });
				N.push_back({ Lerp(P[I][0], P[I + 1][0], 0.75), Lerp(P[I][1], P[I + 1][1], 0.75) });
			}
			N.push_back(P.back());
			P = std::move(N);
		}
		Trail Out;
		double Left = 0.0;
		for (size_t I = 0; I + 1 < P.size(); ++I)
		{
			const double Long = std::hypot(P[I + 1][0] - P[I][0], P[I + 1][1] - P[I][1]);
			for (; Left < Long; Left += Every)
			{
				TrailPoint Q;
				Q.X = static_cast<float>(Lerp(P[I][0], P[I + 1][0], Left / Long));
				Q.Y = static_cast<float>(Lerp(P[I][1], P[I + 1][1], Left / Long));
				Out.push_back(Q);
			}
			Left -= Long;
		}
		TrailPoint End;
		End.X = static_cast<float>(P.back()[0]);
		End.Y = static_cast<float>(P.back()[1]);
		if (Out.empty() || std::hypot(End.X - Out.back().X, End.Y - Out.back().Y) > 1.0) { Out.push_back(End); }
		return Out;
	}

	double Bilinear(double X, double Y)
	{
		const double GX = std::clamp((X - World::MinX) / 4.0, 0.0, SX - 1.001), GY = std::clamp((Y - World::MinY) / 4.0, 0.0, SY - 1.001);
		const int IX = static_cast<int>(GX), IY = static_cast<int>(GY);
		return Lerp(Lerp(W.Heights[At(IX, IY)], W.Heights[At(IX, IY + 1)], GY - IY), Lerp(W.Heights[At(IX + 1, IY)], W.Heights[At(IX + 1, IY + 1)], GY - IY), GX - IX);
	}

	// Creuse ou remblaie autour d'un trace : talus de 45 degres vers le haut, 39 vers le bas.
	std::vector<std::uint8_t> Concrete;      // SX x SY

	void Carve(const Trail& Way, double Reach, double Flat, double CutSlope, double FillSlope, bool bFill)
	{
		struct Hit { float Off = 1.0e9f, Z = 0.0f; };
		std::vector<std::pair<size_t, Hit>> Touched;
		std::vector<std::uint32_t> Slot(W.Heights.size(), 0);
		for (size_t I = 0; I + 1 < Way.size(); ++I)
		{
			const TrailPoint& A = Way[I];
			const TrailPoint& B = Way[I + 1];
			const int X0 = std::max(0, static_cast<int>((std::min(A.X, B.X) - Reach - World::MinX) / 4.0)), X1 = std::min(SX - 1, static_cast<int>((std::max(A.X, B.X) + Reach - World::MinX) / 4.0) + 1);
			const int Y0 = std::max(0, static_cast<int>((std::min(A.Y, B.Y) - Reach - World::MinY) / 4.0)), Y1 = std::min(SY - 1, static_cast<int>((std::max(A.Y, B.Y) + Reach - World::MinY) / 4.0) + 1);
			const double DX = B.X - A.X, DY = B.Y - A.Y, Long = DX * DX + DY * DY;
			for (int X = X0; X <= X1; ++X)
			{
				for (int Y = Y0; Y <= Y1; ++Y)
				{
					const double PX = World::MinX + X * 4.0 - A.X, PY = World::MinY + Y * 4.0 - A.Y;
					const double T = Long > 0.0 ? std::clamp((PX * DX + PY * DY) / Long, 0.0, 1.0) : 0.0;
					const float Off = static_cast<float>(std::hypot(PX - DX * T, PY - DY * T));
					// Le barrage ne se terrasse pas.
					if (Off > Reach || (!Concrete.empty() && Concrete[At(X, Y)])) { continue; }
					std::uint32_t& S = Slot[At(X, Y)];
					if (S == 0) { Touched.push_back({ At(X, Y), {} }); S = static_cast<std::uint32_t>(Touched.size()); }
					Hit& H = Touched[S - 1].second;
					if (Off < H.Off) { H.Off = Off; H.Z = static_cast<float>(Lerp(A.Z, B.Z, T)); }
				}
			}
		}
		for (const auto& [P, H] : Touched)
		{
			const double Out = std::max(0.0, H.Off - Flat);
			const double Low = bFill ? H.Z - Out * FillSlope : -1.0e9;
			W.Heights[P] = static_cast<float>(std::clamp(static_cast<double>(W.Heights[P]), std::min(Low, H.Z + Out * CutSlope), H.Z + Out * CutSlope));
		}
	}

	// --- Rivieres ---------------------------------------------------------------

	std::vector<std::uint8_t> Wet;           // grille de 8 m : 1 pres d'une riviere, 2 dans un lac
	std::vector<std::uint8_t> Bed;           // grille de 8 m : a moins de 60 m d'une riviere

	void AddRiver(Trail Way, double FixedStart, double FixedEnd)
	{
		if (Way.size() < 8) { return; }
		// L'eau descend toujours.
		std::vector<double> Z(Way.size());
		for (size_t I = 0; I < Way.size(); ++I)
		{
			double Low = 1.0e9;
			for (const double Side : { -4.0, 0.0, 4.0 }) { Low = std::min({ Low, Bilinear(Way[I].X + Side, Way[I].Y), Bilinear(Way[I].X, Way[I].Y + Side) }); }
			Z[I] = Low - 0.35;
		}
		if (FixedStart < 1.0e8) { Z.front() = FixedStart; }
		if (FixedEnd < 1.0e8) { Z.back() = FixedEnd; for (size_t I = Z.size() - 1; I-- > 0;) { Z[I] = std::max(Z[I], Z[I + 1] + 0.002); } }
		for (size_t I = 1; I < Z.size(); ++I) { Z[I] = std::min(Z[I], Z[I - 1] - 0.002); }
		for (int Round = 0; Round < 12; ++Round) { std::vector<double> N = Z; for (size_t I = 1; I + 1 < Z.size(); ++I) { N[I] = 0.25 * Z[I - 1] + 0.5 * Z[I] + 0.25 * Z[I + 1]; } Z = N; }
		for (size_t I = 0; I < Way.size(); ++I) { Way[I].Z = static_cast<float>(Z[I]); }
		Trail Bed = Way;
		for (TrailPoint& P : Bed) { P.Z += 0.5f; }
		Carve(Bed, 42.0, Way[Way.size() / 2].Half + 3.0, 0.75, 0.6, true);
		W.Rivers.push_back(std::move(Way));
	}

	void FindRivers()
	{
		W.Rivers.clear();
		constexpr float Least = 7.0f;        // km2 : la Navisence, la Gougra et les grands torrents
		std::vector<std::uint8_t> Done(Coarse.size(), 0);
		std::vector<std::uint32_t> Heads;
		for (int X = 1; X + 1 < MX; ++X)
		{
			for (int Y = 1; Y + 1 < MY; ++Y)
			{
				if (Area[MapAt(X, Y)] < Least) { continue; }
				bool bHead = true;
				for (int N = 0; N < 8; ++N) { const size_t Q = MapAt(X + DX8[N], Y + DY8[N]); bHead = bHead && !(Area[Q] >= Least && Down[Q] == 7 - N); }
				if (bHead) { Heads.push_back(static_cast<std::uint32_t>(MapAt(X, Y))); }
			}
		}
		// La plus longue d'abord : les affluents s'y jettent.
		const auto Follow = [&](std::uint32_t P) { std::vector<std::uint32_t> Path; while (Path.size() < 20000) { Path.push_back(P); if (Down[P] < 0) { break; } P = static_cast<std::uint32_t>(MapAt(static_cast<int>(P / MY) + DX8[Down[P]], static_cast<int>(P % MY) + DY8[Down[P]])); } return Path; };
		std::sort(Heads.begin(), Heads.end(), [&](std::uint32_t A, std::uint32_t B) { return Coarse[A] > Coarse[B]; });
		std::vector<Trail> Found;
		for (const std::uint32_t Head : Heads)
		{
			const std::vector<std::uint32_t> Path = Follow(Head);
			std::vector<std::array<double, 2>> Points;
			std::vector<float> Areas;
			const auto Flush = [&]
			{
				if (Points.size() > 12)
				{
					Trail Way = Curve(Points, 2);
					for (size_t I = 0; I < Way.size(); ++I) { const double A = Areas[std::min(Areas.size() - 1, I * Areas.size() / Way.size())]; Way[I].Half = static_cast<float>(std::clamp(1.1 * std::pow(A, 0.33), 1.8, 6.0)); }
					Found.push_back(std::move(Way));
				}
				Points.clear();
				Areas.clear();
			};
			for (const std::uint32_t P : Path)
			{
				const int X = static_cast<int>(P / MY), Y = static_cast<int>(P % MY);
				const int Lake = W.LakeMap[P];
				if (Lake > 0 && Coarse[P] < W.LakeLevels[Lake - 1] - 0.1f) { Flush(); if (Done[P]) { break; } Done[P] = 1; continue; }
				Points.push_back({ CoarseX(X), CoarseY(Y) });
				Areas.push_back(Area[P]);
				if (Done[P]) { break; }
				Done[P] = 1;
			}
			Flush();
		}
		for (Trail& Way : Found) { AddRiver(std::move(Way), 1.0e9, 1.0e9); }

		double Long = 0.0;
		W.Index();
		for (const Trail& Way : W.Rivers) { Long += Way.back().S; }
		std::printf("   %d rivieres, %.1f km\n", static_cast<int>(W.Rivers.size()), Long / 1000.0);

		Wet.assign(Coarse.size(), 0);
		for (size_t P = 0; P < Coarse.size(); ++P)
		{
			const int Lake = W.LakeMap[P];
			if (Lake > 0 && Coarse[P] < W.LakeLevels[Lake - 1] + 0.5f) { Wet[P] = 2; continue; }
			if (W.NearRiver(CoarseX(static_cast<int>(P / MY)), CoarseY(static_cast<int>(P % MY))).Off < 13.0) { Wet[P] = 1; }
		}
		Bed.assign(Coarse.size(), 0);
		for (int X = 7; X + 7 < MX; ++X) { for (int Y = 7; Y + 7 < MY; ++Y) { if (Wet[MapAt(X, Y)] == 1) { for (int I = -7; I <= 7; ++I) { for (int J = -7; J <= 7; ++J) { if (I * I + J * J < 52) { Bed[MapAt(X + I, Y + J)] = 1; } } } } } }
	}

	// --- Le barrage de Moiry ----------------------------------------------------

	// Absent du releve : le relief s'arrete net au bord du lac. La crete suit l'arc du vrai, 118 m au-dessus de la vallee.
	constexpr auto& DamArc = dam::Arc;
	constexpr double DamTopM = dam::TopM;

	void BuildDam()
	{
		Concrete.assign(W.Heights.size(), 0);
		std::vector<std::array<double, 2>> Points;
		for (const auto& P : DamArc) { Points.push_back({ World::SouthOf(P[1]), World::WestOf(P[0]) }); }
		const Trail Arc = Curve(Points, 3);
		// Distance a l'arc, positive cote vallee (au nord, donc vers les X plus petits).
		const auto Side = [&Arc](double X, double Y)
		{
			double Best = 1.0e9, Out = 1.0e9;
			for (size_t I = 0; I + 1 < Arc.size(); ++I)
			{
				const double SXm = Arc[I + 1].X - Arc[I].X, SYm = Arc[I + 1].Y - Arc[I].Y, TX = X - Arc[I].X, TY = Y - Arc[I].Y;
				const double T = std::clamp((TX * SXm + TY * SYm) / (SXm * SXm + SYm * SYm), 0.0, 1.0), D = std::hypot(TX - SXm * T, TY - SYm * T);
				if (D < Best) { Best = D; Out = SXm * TY - SYm * TX > 0.0 ? -D : D; }
			}
			return Out;
		};
		const double Sign = Side(World::SouthOf(1109700.0), World::WestOf(2610200.0)) > 0.0 ? 1.0 : -1.0;
		for (int X = static_cast<int>((World::SouthOf(1109800.0) - World::MinX) / 4); X < static_cast<int>((World::SouthOf(1109380.0) - World::MinX) / 4); ++X)
		{
			for (int Y = static_cast<int>((World::WestOf(2610560.0) - World::MinY) / 4); Y < static_cast<int>((World::WestOf(2609860.0) - World::MinY) / 4); ++Y)
			{
				const double D = Sign * Side(World::MinX + X * 4.0, World::MinY + Y * 4.0);
				// Une crete, puis des faces tres raides. Le mur lisse que l'on voit est devant (AOffroadDam).
				const double H = D > 5.0 ? DamTopM - (D - 5.0) * 4.0 : D < -3.0 ? DamTopM - (-3.0 - D) * 5.0 : DamTopM;
				if (H > W.Heights[At(X, Y)]) { W.Heights[At(X, Y)] = static_cast<float>(H); Concrete[At(X, Y)] = 1; }
			}
		}
		for (int X = 0; X < MX; ++X) { for (int Y = 0; Y < MY; ++Y) { if (W.LakeMap[MapAt(X, Y)] && std::hypot(CoarseX(X) - World::SouthOf(1109500.0), CoarseY(Y) - World::WestOf(2610200.0)) < 450.0) { const double D = Sign * Side(CoarseX(X), CoarseY(Y)); if (D > 5.0) { W.LakeMap[MapAt(X, Y)] = 0; } } } }
		// Le torrent ressort au pied du mur.
		for (Trail& Way : W.Rivers)
		{
			size_t Last = 0;
			for (size_t I = 0; I < Way.size(); ++I) { if (std::abs(Side(Way[I].X, Way[I].Y)) < 42.0) { Last = I + 1; } }
			if (Last > 0) { Way.erase(Way.begin(), Way.begin() + static_cast<std::ptrdiff_t>(Last)); }
		}
		W.Rivers.erase(std::remove_if(W.Rivers.begin(), W.Rivers.end(), [](const Trail& T) { return T.size() < 8; }), W.Rivers.end());
		W.Index();
		std::printf("   barrage : %d m2 de beton\n", 16 * static_cast<int>(std::count(Concrete.begin(), Concrete.end(), 1)));
	}

	// --- Pistes -----------------------------------------------------------------

	struct Place { const char* Name; double East, North; };
	// Direct : nombre de premiers troncons tires a la main, sans chercher de chemin.
	struct Route { const char* Name; int Level; std::vector<Place> Stops; int Direct = 0; };

	Place Here(const char* Name, double X, double Y) { return { Name, World::GarageEast - Y, World::GarageNorth - X }; }

	// Chemin le moins penible, avec un cout pour les virages : on obtient de vrais lacets.
	struct Finder
	{
		static constexpr int Ways = 32, Cell = 2;           // noeuds de 16 m
		static constexpr int NX = MX / Cell, NY = MY / Cell;
		std::array<std::array<int, 2>, Ways> Moves;
		std::array<double, Ways> Length;
		std::vector<float> H, Cost;
		std::vector<std::uint8_t> Water, From;

		Finder()
		{
			std::vector<std::array<int, 2>> All;
			for (int X = -3; X <= 3; ++X) { for (int Y = -3; Y <= 3; ++Y) { int A = std::abs(X), B = std::abs(Y); if (A + B == 0) { continue; } while (B) { const int T = A % B; A = B; B = T; } if (A == 1) { All.push_back({ X, Y }); } } }
			std::sort(All.begin(), All.end(), [](const auto& A, const auto& B) { return std::atan2(A[1], A[0]) < std::atan2(B[1], B[0]); });
			for (int I = 0; I < Ways; ++I) { Moves[I] = All[I]; Length[I] = 16.0 * std::hypot(All[I][0], All[I][1]); }
			H.resize(static_cast<size_t>(NX) * NY);
			Water.resize(H.size());
			for (int X = 0; X < NX; ++X)
			{
				for (int Y = 0; Y < NY; ++Y)
				{
					H[static_cast<size_t>(X) * NY + Y] = Coarse[MapAt(X * Cell, Y * Cell)];
					// Aucune piste ne passe a travers le garage.
					if (std::abs(CoarseX(X * Cell)) < 14.0 && std::abs(CoarseY(Y * Cell)) < 14.0) { Water[static_cast<size_t>(X) * NY + Y] = 2; continue; }
					for (int I = 0; I < Cell; ++I) { for (int J = 0; J < Cell; ++J) { std::uint8_t& Q = Water[static_cast<size_t>(X) * NY + Y]; Q = std::max(Q, Wet[MapAt(X * Cell + I, Y * Cell + J)]); } }
				}
			}
		}

		std::vector<std::array<double, 2>> Find(double AX, double AY, double BX, double BY, int Level)
		{
			const double Easy = std::array<double, 6>{ 0.07, 0.08, 0.10, 0.14, 0.17, 0.20 }[Level], Most = std::array<double, 6>{ 0.15, 0.17, 0.21, 0.27, 0.33, 0.38 }[Level];
			const auto CellOf = [](double V, double Low, int Count) { return std::clamp(static_cast<int>(std::lround((V - Low) / 16.0)), 0, Count - 1); };
			const int X0 = CellOf(AX, World::MinX, NX), Y0 = CellOf(AY, World::MinY, NY), X1 = CellOf(BX, World::MinX, NX), Y1 = CellOf(BY, World::MinY, NY);
			Cost.assign(H.size() * Ways, 1.0e9f);
			From.assign(H.size() * Ways, 255);
			using Spot = std::pair<float, std::uint32_t>;
			std::priority_queue<Spot, std::vector<Spot>, std::greater<Spot>> Open;
			const auto Guess = [&](int X, int Y) { return static_cast<float>(16.0 * std::hypot(X - X1, Y - Y1)); };
			for (int D = 0; D < Ways; ++D) { const std::uint32_t S = static_cast<std::uint32_t>((static_cast<size_t>(X0) * NY + Y0) * Ways + D); Cost[S] = 0.0f; Open.push({ Guess(X0, Y0), S }); }
			std::int64_t End = -1;
			while (!Open.empty())
			{
				const auto [F, S] = Open.top();
				Open.pop();
				const size_t P = S / Ways;
				const int D = static_cast<int>(S % Ways), X = static_cast<int>(P / NY), Y = static_cast<int>(P % NY);
				if (F > Cost[S] + Guess(X, Y) + 0.01f) { continue; }
				if (X == X1 && Y == Y1) { End = S; break; }
				for (int N = 0; N < Ways; ++N)
				{
					const int NewX = X + Moves[N][0], NewY = Y + Moves[N][1];
					if (NewX < 2 || NewY < 2 || NewX >= NX - 2 || NewY >= NY - 2) { continue; }
					const size_t Q = static_cast<size_t>(NewX) * NY + NewY;
					if (Water[Q] == 2) { continue; }
					const double Grade = std::abs(H[Q] - H[P]) / Length[N];
					if (Grade > Most) { continue; }
					// Devers : une piste a flanc demande plus de terrassement.
					const double Across = std::abs(H[static_cast<size_t>(NewX + 1) * NY + NewY] - H[static_cast<size_t>(NewX - 1) * NY + NewY]) + std::abs(H[Q + 1] - H[Q - 1]);
					const int Apart = std::abs(N - D), Turn = std::min(Apart, Ways - Apart);
					const double Bend = Turn <= 1 ? 0.0 : Turn <= 4 ? 3.0 * Turn : Turn <= 9 ? 30.0 + 6.0 * Turn : 150.0;
					double Step = Length[N] * (1.0 + (Grade / Easy) * (Grade / Easy) * 0.5 + std::max(0.0, Across / 32.0 - 0.45) * 2.0) + Bend;
					if (Water[Q] == 1) { Step += 55.0; }
					if (Water[P] == 1 && Water[Q] == 1) { Step += Length[N] * 4.0; }
					const float New = Cost[S] + static_cast<float>(Step);
					const size_t T = Q * Ways + N;
					if (New < Cost[T] - 0.01f) { Cost[T] = New; From[T] = static_cast<std::uint8_t>(D); Open.push({ New + Guess(NewX, NewY), static_cast<std::uint32_t>(T) }); }
				}
			}
			std::vector<std::array<double, 2>> Out;
			if (End < 0) { return Out; }
			for (size_t S = static_cast<size_t>(End);;)
			{
				const int D = static_cast<int>(S % Ways), X = static_cast<int>(S / Ways / NY), Y = static_cast<int>(S / Ways % NY);
				Out.push_back({ World::MinX + X * 16.0, World::MinY + Y * 16.0 });
				if (From[S] == 255) { break; }
				S = (static_cast<size_t>(X - Moves[D][0]) * NY + (Y - Moves[D][1])) * Ways + From[S];
			}
			std::reverse(Out.begin(), Out.end());
			Out.front() = { AX, AY };
			Out.back() = { BX, BY };
			return Out;
		}
	};

	std::vector<int> Levels;

	void TracePistes()
	{
		const Place Vissoie{ "Vissoie", 2611465, 1118147 }, StLuc{ "St-Luc", 2612138, 1118790 }, Tignousa{ "Tignousa", 2613282, 1119720 }, Weisshorn{ "Hotel Weisshorn", 2613790, 1117470 };
		const Place Lake{ "Lac du Touno", 2616350, 1116440 }, Mission{ "Mission", 2611892, 1115458 }, Ayer{ "Ayer", 2612653, 1114268 }, Zinal{ "Zinal", 2614529, 1109439 }, Flat{ "Plat de la Le", 2615180, 1107300 };
		const Place Grimentz{ "Grimentz", 2610540, 1114400 }, Dam{ "Barrage de Moiry", 2610560, 1109850 }, Glacier{ "Glacier de Moiry", 2611130, 1106120 }, Bendolla{ "Bendolla", 2609289, 1114359 }, Lona{ "Lona", 2607500, 1111800 };
		const Place Sorebois{ "Sorebois", 2612402, 1110513 }, Mayoux{ "Mayoux", 2611101, 1117715 }, StJean{ "St-Jean", 2611281, 1116154 }, Pinsec{ "Pinsec", 2610197, 1118720 };
		const Place SmallMountet{ "Petit Mountet", 2614800, 1104500 }, ZinalIce{ "Glacier de Zinal", 2614845, 1101778 }, Mountet{ "Cabane du Mountet", 2616629, 1100970 };
		const Place Arpitettaz{ "Cabane Arpitettaz", 2618613, 1105516 }, Tracuit{ "Cabane de Tracuit", 2618640, 1108770 }, Bishorn{ "Bishorn", 2621330, 1107440 };
		// La piste de la crete suit exactement l'arc du barrage.
		std::vector<Place> Crest;
		for (size_t I = std::size(DamArc); I-- > 0;) { Crest.push_back({ "arc", DamArc[I][0], DamArc[I][1] + 1.0 }); }
		const std::vector<Route> Routes = {
			{ "Garage - Vissoie", 1, { Here("garage", 13.0, 0.0), Here("cour", 34.0, 0.0), Vissoie }, 1 },
			{ "Garage - Mayoux", 1, { Here("cour", 34.0, 0.0), Mayoux } },
			{ "Sorebois - Barrage", 4, { Sorebois, Dam } },
			{ "Vissoie - St-Luc", 2, { Vissoie, StLuc } },
			{ "St-Luc - Tignousa - Hotel Weisshorn", 2, { StLuc, Tignousa, Weisshorn } },
			{ "Weisshorn - Lac du Touno", 3, { Weisshorn, Lake } },
			{ "Vissoie - Mission", 1, { Vissoie, Mission } },
			{ "Mission - Ayer - Zinal", 1, { Mission, Ayer, Zinal } },
			{ "Zinal - Plat de la Le", 2, { Zinal, Flat } },
			{ "Mission - Grimentz", 3, { Mission, Grimentz } },
			{ "Mayoux - St-Jean - Grimentz", 3, { Mayoux, StJean, Grimentz } },
			{ "Mayoux - Pinsec", 2, { Mayoux, Pinsec } },
			{ "Grimentz - Barrage de Moiry", 4, { Grimentz, Dam } },
			{ "Barrage - Glacier de Moiry", 4, { Dam, Glacier } },
			{ "Crete du barrage", 1, Crest, static_cast<int>(Crest.size()) - 1 },
			{ "Zinal - Sorebois", 2, { Zinal, Sorebois } },
			{ "Grimentz - Bendolla - Lona", 4, { Grimentz, Bendolla, Lona } },
			{ "Weisshorn - Ayer", 3, { Weisshorn, Ayer } },
			{ "Plat de la Le - Glacier de Zinal", 4, { Flat, SmallMountet, ZinalIce } },
			{ "Glacier de Zinal - Mountet, sous le Rothorn", 5, { ZinalIce, Mountet } },
			{ "Zinal - Arpitettaz, sous le Weisshorn", 5, { Flat, Arpitettaz } },
			{ "Zinal - Tracuit", 5, { Zinal, Tracuit } },
			{ "Tracuit - Bishorn", 5, { Tracuit, Bishorn } },
		};
		const Finder Base;
		std::vector<Trail> Made(Routes.size());
		std::vector<std::string> Notes(Routes.size());
		const auto Trace = [&](int R)
		{
			Finder Search = Base;
			std::vector<std::array<double, 2>> Points;
			for (size_t I = 0; I + 1 < Routes[R].Stops.size(); ++I)
			{
				const Place& A = Routes[R].Stops[I];
				const Place& B = Routes[R].Stops[I + 1];
				std::vector<std::array<double, 2>> Part;
				int Level = Routes[R].Level;
				// La vraie pente l'emporte parfois : on accepte alors une piste plus raide.
				if (static_cast<int>(I) < Routes[R].Direct) { Part = { { World::SouthOf(A.North), World::WestOf(A.East) }, { World::SouthOf(B.North), World::WestOf(B.East) } }; ++Level; }
				for (; Level <= 5 && Part.empty(); ++Level) { Part = Search.Find(World::SouthOf(A.North), World::WestOf(A.East), World::SouthOf(B.North), World::WestOf(B.East), Level); }
				if (Part.empty()) { Notes[R] += std::string(" PAS DE CHEMIN ") + A.Name + " - " + B.Name; continue; }
				if (Level - 1 > Routes[R].Level) { Notes[R] += std::string(" (plus raide : ") + A.Name + " - " + B.Name + ")"; }
				Points.insert(Points.end(), Part.begin() + (Points.empty() ? 0 : 1), Part.end());
			}
			if (Points.size() > 1) { Made[R] = Curve(Points, 3); }
		};
		// Quatre recherches a la fois : chacune prend environ 200 Mo.
		std::vector<std::thread> Threads;
		std::atomic<int> Next{ 0 };
		for (int T = 0; T < 5; ++T) { Threads.emplace_back([&] { for (int R; (R = Next++) < static_cast<int>(Routes.size());) { Trace(R); } }); }
		for (std::thread& T : Threads) { T.join(); }
		Say("pistes trouvees");

		W.Fords.clear();
		for (size_t R = 0; R < Routes.size(); ++R)
		{
			Trail& Way = Made[R];
			if (Way.empty()) { std::printf("   %s :%s\n", Routes[R].Name, Notes[R].c_str()); continue; }
			const int Level = Routes[R].Level;
			const size_t Count = Way.size();
			std::vector<double> Z(Count);
			std::vector<std::uint8_t> Held(Count, 0);
			for (size_t I = 0; I < Count; ++I) { Z[I] = Bilinear(Way[I].X, Way[I].Y); }
			// La piste entre a plat dans la cour du garage.
			for (size_t I = 0; I < Count; ++I) { if (yard::Outside(Way[I].X, Way[I].Y) < 2.0) { Held[I] = 1; Z[I] = 0.0; } }
			for (size_t I = 0; I < Count; ++I) { if (Concrete[At(static_cast<int>((Way[I].X - World::MinX) / 4.0 + 0.5), static_cast<int>((Way[I].Y - World::MinY) / 4.0 + 0.5))] && Routes[R].Direct > 4) { Held[I] = 1; Z[I] = DamTopM; } }
			// Un gue la ou la piste coupe une riviere : la profondeur suit le niveau.
			for (size_t I = 1; I + 1 < Count; ++I)
			{
				const TrailSpot River = W.NearRiver(Way[I].X, Way[I].Y);
				const TrailSpot Before = W.NearRiver(Way[I - 1].X, Way[I - 1].Y), After = W.NearRiver(Way[I + 1].X, Way[I + 1].Y);
				if (River.Off > River.Half + 1.0 || River.Off > Before.Off || River.Off >= After.Off) { continue; }
				TrailPoint F = Way[I];
				F.Z = static_cast<float>(River.Z);
				F.Rock = std::array<float, 6>{ 0.3f, 0.3f, 0.36f, 0.48f, 0.62f, 0.55f }[Level];
				W.Fords.push_back(F);
				for (size_t J = 0; J < Count; ++J) { if (std::hypot(Way[J].X - F.X, Way[J].Y - F.Y) < River.Half + 3.0) { Held[J] = 1; Z[J] = River.Z - 0.1; } }
			}
			const std::vector<double> Ground = Z;
			for (int Round = 0; Round < 40; ++Round)
			{
				std::vector<double> N = Z;
				for (size_t I = 1; I + 1 < Count; ++I) { if (!Held[I]) { N[I] = 0.3 * Z[I - 1] + 0.4 * Z[I] + 0.3 * Z[I + 1]; } }
				Z = N;
			}
			const double Most = std::array<double, 6>{ 0.18, 0.20, 0.25, 0.32, 0.40, 0.44 }[Level] * 4.0;
			for (size_t I = 1; I < Count; ++I) { if (!Held[I]) { Z[I] = std::clamp(Z[I], Z[I - 1] - Most, Z[I - 1] + Most); } }
			for (size_t I = Count - 1; I-- > 0;) { if (!Held[I]) { Z[I] = std::clamp(Z[I], Z[I + 1] - Most, Z[I + 1] + Most); } }

			double Steep = 0.0, Dig = 0.0;
			for (size_t I = 0; I < Count; ++I)
			{
				TrailPoint& P = Way[I];
				P.Z = static_cast<float>(Z[I]);
				P.Half = Level >= 4 ? 2.6f : 3.0f;
				Dig = std::max(Dig, std::abs(Z[I] - Ground[I]));
				if (I > 0) { Steep = std::max(Steep, std::abs(Z[I] - Z[I - 1]) / 4.0); }
			}
			// Passages difficiles, par troncons de 70 m, jamais au depart ni devant le garage.
			double Rocks = 0.0, Muds = 0.0;
			for (size_t I = 0; I < Count; ++I)
			{
				const double S = I * 4.0, Part = std::floor(S / 70.0);
				const double Dice = noise::Lattice(static_cast<std::int64_t>(Part), static_cast<std::int64_t>(R) * 77 + 5), Force = noise::Lattice(static_cast<std::int64_t>(Part), static_cast<std::int64_t>(R) * 77 + 6);
				const double Rock = std::array<double, 6>{ 0.0, 0.05, 0.13, 0.27, 0.42, 0.45 }[Level], Mud = std::array<double, 6>{ 0.0, 0.05, 0.13, 0.16, 0.17, 0.10 }[Level];
				const double Fade = Smooth(0.0, 12.0, S - Part * 70.0) * (1.0 - Smooth(58.0, 70.0, S - Part * 70.0)) * Smooth(20.0, 60.0, yard::Outside(Way[I].X, Way[I].Y)) * (Held[I] ? 0.0 : 1.0);
				const size_t A = I > 6 ? I - 6 : 0, B = std::min(Count - 1, I + 6);
				const double Grade = std::abs(Z[B] - Z[A]) / (4.0 * (B - A));
				if (S < 150.0 || Routes[R].Direct > 4) { continue; }
				const double Soft = Level <= 1 ? 0.6 : 1.0;
				if (Dice < Rock) { Way[I].Rock = static_cast<float>(Fade * Lerp(0.6, 0.75 + 0.2 * Level, Force)); Rocks += 4.0 * (Way[I].Rock > 0.45f); }
				else if (Dice < Rock + Mud && Way[I].Z + World::GarageAltM < 2350.0) { Way[I].Mud = static_cast<float>(Fade * Soft * Lerp(0.6, 1.0, Force) * (1.0 - Smooth(0.07, 0.13, Grade))); Muds += 4.0 * (Way[I].Mud > 0.45f); }
			}
			Carve(Way, 30.0, Way[0].Half + 1.5, 1.0, 0.8, true);
			std::printf("   niveau %d, %-38s %5.1f km, pente max %2.0f %%, rochers %4.0f m, boue %4.0f m, terrassement %2.0f m%s\n", Level, Routes[R].Name, Count * 0.004, Steep * 100.0, Rocks, Muds, Dig, Notes[R].c_str());
			W.Pistes.push_back(Way);
			Levels.push_back(Level);
		}
		W.Index();
		double Long = 0.0;
		for (const Trail& Way : W.Pistes) { Long += Way.back().S; }
		std::printf("   %.0f km de pistes, %d gues\n", Long / 1000.0, static_cast<int>(W.Fords.size()));
	}

	// La photo autour d'un point : couleur moyenne, grain, et part de vert et de jaune dans la lumiere.
	// Cette part vaut 0,05 sur un pierrier, 0,10 a 0,20 quand l'herbe s'y mele, 0,30 a 0,45 sur un pre.
	struct Patch { double R = 0.0, G = 0.0, B = 0.0, Light = 0.0, Grain = 0.0, Green = 0.0; };
	Patch LookAt(int Row, int Column, int Reach)
	{
		double Sum[3] = {}, Square = 0.0;
		for (int I = -Reach; I < Reach; ++I)
		{
			const std::uint8_t* Line = &Photo[static_cast<size_t>(std::clamp(Row + I, 0, swiss::High - 1)) * swiss::Wide * 3];
			for (int J = -Reach; J < Reach; ++J)
			{
				const std::uint8_t* C = Line + std::clamp(Column + J, 0, swiss::Wide - 1) * 3;
				const double L = (C[0] + C[1] + C[2]) / 3.0;
				for (int K = 0; K < 3; ++K) { Sum[K] += C[K]; }
				Square += L * L;
			}
		}
		const double Count = 4.0 * Reach * Reach;
		Patch P;
		P.B = Sum[0] / Count; P.G = Sum[1] / Count; P.R = Sum[2] / Count;
		P.Light = (P.R + P.G + P.B) / 3.0;
		P.Grain = std::sqrt(std::max(0.0, Square / Count - P.Light * P.Light));
		P.Green = ((P.G - P.B) + 0.5 * (P.R - P.B)) / std::max(P.Light, 20.0);
		return P;
	}
	double SlopeAt(int X, int Y)
	{
		const int X0 = std::max(X - 1, 0), X1 = std::min(X + 1, SX - 1), Y0 = std::max(Y - 1, 0), Y1 = std::min(Y + 1, SY - 1);
		return std::hypot((W.Heights[At(X1, Y)] - W.Heights[At(X0, Y)]) / (4.0 * (X1 - X0)), (W.Heights[At(X, Y1)] - W.Heights[At(X, Y0)]) / (4.0 * (Y1 - Y0)));
	}
	std::vector<std::uint8_t> Hidden;        // 4 m : ici la photo montrait un toit ou une route

	// Toits, routes et parkings ne sont que des taches sur la photo : on les remplace par l'herbe d'a cote.
	// Un pierrier est gris aussi, mais large et en pente : celui-la reste.
	void HideBuildings()
	{
		Hidden.assign(W.Heights.size(), 0);
		std::vector<std::uint32_t> Grey(static_cast<size_t>(SX + 1) * (SY + 1), 0);
		const auto GreyAt = [&Grey](int X, int Y) -> std::uint32_t& { return Grey[static_cast<size_t>(X) * (SY + 1) + Y]; };
		Parallel(SX, [&](int X) { for (int Y = 0; Y < SY; ++Y) { const Patch P = LookAt(RowOf(X), ColumnOf(Y), 1); GreyAt(X + 1, Y + 1) = P.Green < 0.20 && P.Light > 85.0 && SlopeAt(X, Y) > 0.42; } });
		for (int X = 1; X <= SX; ++X) { for (int Y = 1; Y <= SY; ++Y) { GreyAt(X, Y) += GreyAt(X, Y - 1); } }
		for (int X = 1; X <= SX; ++X) { for (int Y = 1; Y <= SY; ++Y) { GreyAt(X, Y) += GreyAt(X - 1, Y); } }
		const auto Stony = [&](int X, int Y)
		{
			const int X0 = std::max(X - 4, 0), X1 = std::min(X + 5, SX), Y0 = std::max(Y - 4, 0), Y1 = std::min(Y + 5, SY);
			return static_cast<double>(GreyAt(X1, Y1) - GreyAt(X0, Y1) - GreyAt(X1, Y0) + GreyAt(X0, Y0)) / ((X1 - X0) * (Y1 - Y0));
		};
		constexpr int Wide = 16, GX = SX / Wide + 1, GY = SY / Wide + 1;      // carres de 64 m
		std::vector<std::array<double, 4>> Grass(static_cast<size_t>(GX) * GY);
		const auto Look = [](int X, int Y, double& Light, double& Green) { const std::uint8_t* C = &Tint[At(X, Y) * 3]; Light = (C[0] + C[1] + C[2]) / 3.0; Green = C[1] - 0.5 * (C[0] + C[2]); };
		Parallel(GX, [&](int I)
		{
			for (int X = I * Wide; X < std::min(SX, (I + 1) * Wide); ++X)
			{
				for (int Y = 0; Y < SY; ++Y)
				{
					double Light, Green;
					Look(X, Y, Light, Green);
					if (Green < 9.0 || Light < 60.0 || Light > 150.0) { continue; }
					auto& G = Grass[static_cast<size_t>(I) * GY + Y / Wide];
					for (int K = 0; K < 3; ++K) { G[K] += Tint[At(X, Y) * 3 + K]; }
					G[3] += 1.0;
				}
			}
		});
		for (int Round = 0; Round < 3; ++Round)
		{
			const auto Old = Grass;
			for (int X = 0; X < GX; ++X) { for (int Y = 0; Y < GY; ++Y) { for (const auto& [DX, DY] : { std::pair{ -1, 0 }, std::pair{ 1, 0 }, std::pair{ 0, -1 }, std::pair{ 0, 1 } }) { if (X + DX >= 0 && Y + DY >= 0 && X + DX < GX && Y + DY < GY) { for (int K = 0; K < 4; ++K) { Grass[static_cast<size_t>(X) * GY + Y][K] += 0.5 * Old[static_cast<size_t>(X + DX) * GY + Y + DY][K]; } } } } }
		}
		Parallel(SX, [&](int X)
		{
			for (int Y = 0; Y < SY; ++Y)
			{
				const double Alt = W.Heights[At(X, Y)] + World::GarageAltM;
				if (Alt > 2000.0 || Bed[MapAt(X / 2, Y / 2)] || Wet[MapAt(X / 2, Y / 2)]) { continue; }
				double Light, Green;
				Look(X, Y, Light, Green);
				if (Light < 66.0) { continue; }
				const double Slope = SlopeAt(X, Y);
				const double Hide = (1.0 - Smooth(0.45, 0.65, Stony(X, Y))) * (1.0 - Smooth(5.0, 10.0, Green)) * (1.0 - Smooth(0.75, 0.95, Slope)) * (1.0 - Smooth(1850.0, 2000.0, Alt));
				if (Hide <= 0.0) { continue; }
				const double FX = std::clamp((X - Wide / 2) / static_cast<double>(Wide), 0.0, GX - 1.001), FY = std::clamp((Y - Wide / 2) / static_cast<double>(Wide), 0.0, GY - 1.001);
				const int IX = static_cast<int>(FX), IY = static_cast<int>(FY);
				std::array<double, 4> G{};
				for (int I = 0; I < 2; ++I) { for (int J = 0; J < 2; ++J) { const double Part = (I ? FX - IX : 1.0 - FX + IX) * (J ? FY - IY : 1.0 - FY + IY); for (int K = 0; K < 4; ++K) { G[K] += Part * Grass[static_cast<size_t>(IX + I) * GY + IY + J][K]; } } }
				if (G[3] < 4.0) { continue; }
				Hidden[At(X, Y)] = Hide > 0.5;
				const double Shade = 0.88 + 0.24 * noise::Fbm(X / 6.0, Y / 6.0, 3);
				for (int K = 0; K < 3; ++K) { std::uint8_t& C = Tint[At(X, Y) * 3 + K]; C = static_cast<std::uint8_t>(std::clamp(Lerp(C, G[K] / G[3] * Shade, 0.92 * Hide), 0.0, 255.0)); }
			}
		});
	}

	// --- Le pourtour : des montagnes inventees qui descendent jusqu'a la mer, et le Cervin ---

	// Une pyramide a quatre faces, un peu penchee, comme vue depuis Zinal.
	double Matterhorn(double X, double Y)
	{
		const double Top = 4478.0 - World::GarageAltM;
		const double DX = X - World::SouthOf(1091700.0), DY = Y - World::WestOf(2617000.0);
		const double Rough = noise::Ridges(X / 620.0, Y / 620.0, 4) - 0.5;
		double Best = -1.0e9;
		// Le sommet penche : on decale le haut par rapport a la base.
		for (int Round = 0; Round < 2; ++Round)
		{
			const double High = Round == 0 ? 0.6 : std::clamp((Best - World::SeaM) / (Top - World::SeaM), 0.0, 1.0);
			const double U = DX + 90.0 * High * High, V = DY + 130.0 * High * High;
			const double A = std::abs(U * 0.93 + V * 0.37), B = std::abs(V * 0.93 - U * 0.37);
			// Entre une pyramide et un cone : les aretes ressortent, les faces se creusent.
			const double R = std::max(A, B) * 0.72 + std::hypot(A, B) * 0.28 + 0.10 * std::min(A, B);
			const double Fall = R < 620.0 ? 1.62 * R : R < 1500.0 ? 1004.0 + 0.95 * (R - 620.0) : 1840.0 + 0.66 * (R - 1500.0);
			Best = Top - Fall + Rough * std::min(260.0, 0.16 * R);
		}
		return Best;
	}

	void MakeOuter()
	{
		W.Outer.assign(static_cast<size_t>(World::OuterX) * World::OuterY, 0.0f);
		const auto Edge = [](double X, double Y) { return Bilinear(std::clamp(X, World::MinX, World::MaxX), std::clamp(Y, World::MinY, World::MaxY)); };
		Parallel(World::OuterX, [&](int I)
		{
			for (int J = 0; J < World::OuterY; ++J)
			{
				const double X = World::OuterMinX + I * World::OuterStepM, Y = World::OuterMinY + J * World::OuterStepM, Out = World::OutsideM(X, Y);
				double H = Edge(X, Y);
				if (Out > 0.0)
				{
					// Plus on s'eloigne, plus on regarde large le long du bord : les cretes et les vallees continuent en s'adoucissant.
					double Sum = 0.0, Weight = 0.0;
					for (int K = -6; K <= 6; ++K)
					{
						const double Along = K * (6.0 + 0.10 * Out), Part = 1.0 - std::abs(K) / 7.0;
						const bool bSide = Y < World::MinY || Y > World::MaxY, bEnd = X < World::MinX || X > World::MaxX;
						Sum += Part * Edge(X + (bSide ? Along : 0.0), Y + (bEnd && !bSide ? Along : 0.0));
						Weight += Part;
					}
					const double High = std::max(2.0, Sum / Weight - World::SeaM);
					const double Wide = noise::Fbm(X / 1700.0, Y / 1700.0, 3), Crest = noise::Ridges(X / 1300.0, Y / 1300.0, 5);
					const double Reach = (90.0 + 1.12 * High) * (0.62 + 0.70 * Wide);
					// Le relief continue un peu avant de descendre, plus ou moins loin : le bord ne se voit pas.
					const double Shelf = std::min(1500.0, 40.0 + 1.2 * High) * Smooth(0.28, 0.70, Wide);
					const double T = std::max(0.0, Out - Shelf) / Reach;
					const double Free = Smooth(0.0, 700.0, Out);
					if (T < 1.0) { H = World::SeaM + High * std::pow(1.0 - T, 1.15) * Lerp(1.0, 0.62 + 0.85 * Crest, Free) - 3.0 * T; }
					else { H = World::SeaM - 3.0 - std::min(45.0, 0.25 * (Out - Shelf - Reach)); }
					H = std::max(H, Matterhorn(X, Y));
					// La grille s'arrete en pleine mer.
					const double Rim = std::min({ X - World::OuterMinX, Y - World::OuterMinY, World::OuterMinX + (World::OuterX - 1) * World::OuterStepM - X, World::OuterMinY + (World::OuterY - 1) * World::OuterStepM - Y });
					H = Lerp(World::SeaM - 48.0, H, Smooth(100.0, 1200.0, Rim));
					H = std::max(H, World::SeaM - 60.0);
				}
				W.Outer[static_cast<size_t>(I) * World::OuterY + J] = static_cast<float>(H);
			}
		});
		double Low = 1.0e9;
		for (int X = 0; X < SX; ++X) { for (const int Y : { 0, SY - 1 }) { Low = std::min<double>(Low, W.Heights[At(X, Y)]); } }
		for (int Y = 0; Y < SY; ++Y) { for (const int X : { 0, SX - 1 }) { Low = std::min<double>(Low, W.Heights[At(X, Y)]); } }
		std::printf("   point le plus bas du bord : %.0f m, mer a %.0f m\n", Low + World::GarageAltM, World::SeaM + World::GarageAltM);
	}

	// Vue d'ensemble, pourtour et mer compris.
	void PreviewAll()
	{
		std::vector<std::uint8_t> Out(static_cast<size_t>(World::OuterX) * World::OuterY * 3);
		Parallel(World::OuterX, [&](int I)
		{
			for (int J = 0; J < World::OuterY; ++J)
			{
				const double X = World::OuterMinX + I * World::OuterStepM, Y = World::OuterMinY + (World::OuterY - 1 - J) * World::OuterStepM;
				const double H = W.PreparedM(X, Y), HX = (W.PreparedM(X + 32, Y) - W.PreparedM(X - 32, Y)) / 64, HY = (W.PreparedM(X, Y + 32) - W.PreparedM(X, Y - 32)) / 64;
				const double Light = std::clamp((0.55 * HX - 0.55 * HY + 0.75) / std::sqrt(HX * HX + HY * HY + 1.0), 0.0, 1.0) * 1.15 + 0.12;
				double C[3] = { 60, 105, 90 };
				switch (W.CoverAt(X, Y)) { case Cover::Rock: C[0] = 118; C[1] = 122; C[2] = 126; break; case Cover::Scree: C[0] = 128; C[1] = 140; C[2] = 146; break; case Cover::Snow: C[0] = 240; C[1] = 236; C[2] = 232; break; case Cover::Sand: C[0] = 130; C[1] = 175; C[2] = 200; break; default: break; }
				const double Trees = W.ForestAt(X, Y);
				C[0] = Lerp(C[0], 34, Trees); C[1] = Lerp(C[1], 58, Trees); C[2] = Lerp(C[2], 40, Trees);
				if (H < World::SeaM) { C[0] = 120; C[1] = 84; C[2] = 40; }
				for (int K = 0; K < 3; ++K) { Out[(static_cast<size_t>(I) * World::OuterY + J) * 3 + K] = static_cast<std::uint8_t>(std::min(255.0, C[K] * (H < World::SeaM ? 1.0 : Light))); }
			}
		});
		swiss::WriteBmp("Intermediate/Monde/monde.bmp", World::OuterY, World::OuterX, Out);
	}

	// --- Ce qui couvre le sol, d'apres les photos -------------------------------

	// La neige est blanche, un peu rosee ; les roches claires et les pierriers tirent sur le vert.
	// La glace grise ou bleutee leur ressemble trop : on ne la garde que si elle touche un vrai glacier.
	std::vector<std::uint8_t> FindSnow()
	{
		std::vector<std::uint8_t> Snow(W.Heights.size(), 0);      // 1 : peut-etre, 2 : franche
		Parallel(SX, [&](int X)
		{
			for (int Y = 0; Y < SY; ++Y)
			{
				if (W.Heights[At(X, Y)] + World::GarageAltM < 2350.0) { continue; }
				const double Slope = SlopeAt(X, Y);
				const Patch P = LookAt(RowOf(X), ColumnOf(Y), 3);
				const double Tilt = P.G - 0.5 * (P.R + P.B), Blue = P.B - P.R;
				if (Slope < (W.Heights[At(X, Y)] + World::GarageAltM < 3100.0 ? 0.62 : 1.3) && Blue > -7.0 && ((P.Light > 165.0 && Tilt < 1.5) || (P.Light > 212.0 && Tilt < 4.0))) { Snow[At(X, Y)] = 2; }
				else if ((Slope < 0.5 && Blue > 6.0 && P.Light > 120.0) || (Slope < 0.9 && Blue > 18.0 && P.Light > 58.0)) { Snow[At(X, Y)] = 1; }
			}
		});
		std::vector<std::uint8_t> Seen(Snow.size(), 0);
		std::vector<size_t> Patch, Next;
		for (size_t From = 0; From < Snow.size(); ++From)
		{
			if (!Snow[From] || Seen[From]) { continue; }
			Patch.clear();
			Next.assign(1, From);
			Seen[From] = 1;
			size_t Sure = 0;
			while (!Next.empty())
			{
				const size_t I = Next.back();
				Next.pop_back();
				Patch.push_back(I);
				Sure += Snow[I] == 2;
				const int X = static_cast<int>(I / SY), Y = static_cast<int>(I % SY);
				for (const auto& [DX, DY] : { std::pair{ 1, 0 }, std::pair{ -1, 0 }, std::pair{ 0, 1 }, std::pair{ 0, -1 } })
				{
					if (X + DX < 0 || Y + DY < 0 || X + DX >= SX || Y + DY >= SY) { continue; }
					const size_t N = At(X + DX, Y + DY);
					if (Snow[N] && !Seen[N]) { Seen[N] = 1; Next.push_back(N); }
				}
			}
			// Au moins 0,2 hectare de neige franche, et un quart de la tache.
			if (Sure < 125 || Sure * 4 < Patch.size()) { for (const size_t I : Patch) { Snow[I] = 0; } }
		}
		return Snow;
	}

	void Classify()
	{
		W.Covers.assign(W.Heights.size(), 0);
		W.Forest.assign(static_cast<size_t>(MX) * MY, 0);
		W.Wetness.assign(static_cast<size_t>(MX) * MY, 0);
		// Les arbres d'abord : des cimes sombres et vertes, avec leurs ombres entre elles.
		// Un pre a l'ombre est sombre aussi, mais lisse. Une falaise a l'ombre est bleutee.
		Parallel(MX, [](int X)
		{
			for (int Y = 0; Y < MY; ++Y)
			{
				const int Row = RowOf(std::min(X * 2, SX - 1)), Column = ColumnOf(std::min(Y * 2, SY - 1));
				const Patch Wide = LookAt(Row, Column, 6);
				const double Rough = Smooth(8.0, 14.0, Wide.Grain);
				int Dark = 0, Pale = 0;
				for (int I = -2; I < 2; ++I)
				{
					for (int J = -2; J < 2; ++J)
					{
						const std::uint8_t* C = &Photo[(static_cast<size_t>(std::clamp(Row + I, 0, swiss::High - 1)) * swiss::Wide + std::clamp(Column + J, 0, swiss::Wide - 1)) * 3];
						const double Light = (C[0] + C[1] + C[2]) / 3.0, Green = (C[1] - C[0]) + 0.5 * (C[2] - C[0]);
						const bool bGreen = C[1] + 3 >= C[2] && C[1] >= C[0];
						if (Light < 92.0 && bGreen && Green > 0.10 * Light) { ++Dark; }
						// Les feuillus sont plus clairs que les sapins.
						else if (Light < 116.0 && bGreen && Green > 0.28 * Light && Wide.Grain > 19.0 && Wide.Light < 100.0) { ++Pale; }
					}
				}
				const double Alt = Coarse[MapAt(X, Y)] + World::GarageAltM;
				double Trees = (Dark + 0.8 * Pale) / 16.0 * Rough * (1.0 - Smooth(2280.0, 2420.0, Alt));
				if (Wet[MapAt(X, Y)] || Concrete[At(std::min(X * 2, SX - 1), std::min(Y * 2, SY - 1))]) { Trees = 0.0; }
				W.Forest[MapAt(X, Y)] = static_cast<std::uint8_t>(std::clamp(Trees, 0.0, 1.0) * 255.0);
				// Humide pres de l'eau et la ou la pente en rassemble.
				double M = 0.20 + 0.05 * std::clamp(std::log10(std::max(1.0e-4f, Area[MapAt(X, Y)]) / 1.0e-3), 0.0, 3.0);
				if (Wet[MapAt(X, Y)]) { M = 0.6; }
				W.Wetness[MapAt(X, Y)] = static_cast<std::uint8_t>(std::clamp(M, 0.0, 1.0) * 255.0);
			}
		});
		// Puis le sol : pierrier, rocher, neige ou herbe.
		const std::vector<std::uint8_t> White = FindSnow();
		Parallel(SX, [&White](int X)
		{
			for (int Y = 0; Y < SY; ++Y)
			{
				const double Slope = SlopeAt(X, Y), Alt = W.Heights[At(X, Y)] + World::GarageAltM;
				const double PX = World::MinX + X * 4.0, PY = World::MinY + Y * 4.0;
				const double Trees = W.Forest[MapAt(std::min(X / 2, MX - 1), std::min(Y / 2, MY - 1))] / 255.0;
				const Patch P = LookAt(RowOf(X), ColumnOf(Y), 3);
				// Tout en haut, la neige tient aussi la ou la photo de fin d'ete n'en montre plus.
				const double Line = 3260.0 + 420.0 * (noise::Fbm(PX / 260.0, PY / 260.0, 4) - 0.5) + 150.0 * (noise::Value(PX / 23.0, PY / 23.0) - 0.5);
				const bool bGrey = P.Green < 0.21;
				Cover Kind = Cover::Grass;
				if (White[At(X, Y)] || (Alt > Line && Slope < 0.9)) { Kind = Cover::Snow; }
				else if (Hidden[At(X, Y)]) { Kind = Cover::Grass; }
				else if (Trees > 0.35) { Kind = Slope > 1.15 ? Cover::Rock : Cover::Grass; }
				// Trop sombre pour que la couleur dise quelque chose : la pente et l'altitude decident.
				else if (P.Light < 48.0) { Kind = Slope > 0.80 ? Cover::Rock : Alt > 2500.0 ? Cover::Scree : Cover::Grass; }
				else if (Slope > (bGrey ? 0.86 : 1.25)) { Kind = Cover::Rock; }
				else if (bGrey && Slope > 0.62 && P.Grain > 24.0) { Kind = Cover::Rock; }
				else if (bGrey && (Alt > 1500.0 || Slope > 0.42 || Bed[MapAt(X / 2, Y / 2)])) { Kind = Cover::Scree; }
				W.Covers[At(X, Y)] = static_cast<std::uint8_t>(Kind);
			}
		});
		// Un point isole suit ses voisins.
		for (int Round = 0; Round < 2; ++Round)
		{
			const std::vector<std::uint8_t> Before = W.Covers;
			Parallel(SX - 2, [&](int I)
			{
				const int X = I + 1;
				for (int Y = 1; Y + 1 < SY; ++Y)
				{
					int Votes[static_cast<int>(Cover::Count)] = {};
					for (int DX = -1; DX <= 1; ++DX) { for (int DY = -1; DY <= 1; ++DY) { ++Votes[Before[At(X + DX, Y + DY)]]; } }
					const int Best = static_cast<int>(std::max_element(Votes, Votes + static_cast<int>(Cover::Count)) - Votes);
					if (Votes[Best] >= 5) { W.Covers[At(X, Y)] = static_cast<std::uint8_t>(Best); }
				}
			});
		}
		for (size_t I = 0; I < W.Covers.size(); ++I) { if (Concrete[I]) { W.Covers[I] = static_cast<std::uint8_t>(Cover::Concrete); } }
		size_t Kinds[static_cast<int>(Cover::Count)] = {}, Trees = 0;
		for (const std::uint8_t C : W.Covers) { ++Kinds[C]; }
		for (const std::uint8_t T : W.Forest) { Trees += T > 100; }
		std::printf("   herbe %.0f %%, rocher %.0f %%, eboulis %.0f %%, neige et glace %.0f %%, foret %.0f %%\n", 100.0 * Kinds[0] / W.Covers.size(), 100.0 * Kinds[1] / W.Covers.size(), 100.0 * Kinds[5] / W.Covers.size(), 100.0 * Kinds[4] / W.Covers.size(), 100.0 * Trees / W.Forest.size());
	}

	// Les pistes, les eaux et la cour du garage, peintes sur l'image vue de loin.
	void Paint()
	{
		Parallel(SX, [](int X)
		{
			for (int Y = 0; Y < SY; ++Y)
			{
				const double PX = World::MinX + X * 4.0, PY = World::MinY + Y * 4.0, Away = yard::Outside(PX, PY);
				std::uint8_t* C = &Tint[At(X, Y) * 3];
				const auto Mix = [&](double R, double G, double B, double T) { C[0] = static_cast<std::uint8_t>(Lerp(C[0], B, T)); C[1] = static_cast<std::uint8_t>(Lerp(C[1], G, T)); C[2] = static_cast<std::uint8_t>(Lerp(C[2], R, T)); };
				if (Away < 6.0) { Mix(150, 138, 118, 1.0 - Smooth(0.0, 6.0, Away)); }
				if (W.Covers[At(X, Y)] == static_cast<std::uint8_t>(Cover::Snow)) { const double Shade = 10.0 * noise::Fbm(PX / 40.0, PY / 40.0, 3); Mix(222 + Shade, 230 + Shade, 240 + Shade, 0.82); }
				if (Concrete[At(X, Y)]) { const double Shade = 8.0 * noise::Value(PX / 21.0, PY / 21.0); Mix(156 + Shade, 153 + Shade, 146 + Shade, 1.0); }
				const TrailSpot Piste = W.NearPiste(PX, PY);
				if (Piste.Off < 6.0 && !Concrete[At(X, Y)]) { Mix(Lerp(164, 96, Piste.Mud), Lerp(152, 78, Piste.Mud), Lerp(130, 56, Piste.Mud), 0.85 * (1.0 - Smooth(2.0, 6.0, Piste.Off))); }
				const WaterSpot Water = W.WaterAt(PX, PY);
				if (Water.Found && W.HeightM(PX, PY) < Water.LevelM) { Mix(44, 74, 78, 0.8); }
			}
		});
	}

	void Preview(const char* Name, double X0, double Y0, double X1, double Y1, double Step, bool bLevels)
	{
		// Nord en haut, est a droite.
		const int High = static_cast<int>((X1 - X0) / Step), Wide = static_cast<int>((Y1 - Y0) / Step);
		std::vector<std::uint8_t> Out(static_cast<size_t>(High) * Wide * 3);
		Parallel(High, [&](int I)
		{
			for (int J = 0; J < Wide; ++J)
			{
				const double X = X0 + I * Step, Y = Y1 - J * Step, E = std::max(Step, 1.0);
				const double HX = (W.HeightM(X + E, Y) - W.HeightM(X - E, Y)) / (2 * E), HY = (W.HeightM(X, Y + E) - W.HeightM(X, Y - E)) / (2 * E);
				const double Light = std::clamp((0.55 * HX + -0.55 * HY + 0.75) / std::sqrt(HX * HX + HY * HY + 1.0), 0.0, 1.0) * 1.15 + 0.12;
				const std::uint8_t* C = &Tint[At(std::clamp(static_cast<int>((X - World::MinX) / 4 + 0.5), 0, SX - 1), std::clamp(static_cast<int>((Y - World::MinY) / 4 + 0.5), 0, SY - 1)) * 3];
				double B = C[0] * Light, G = C[1] * Light, R = C[2] * Light;
				if (bLevels)
				{
					const TrailSpot P = W.NearPiste(X, Y);
					if (P.Trail >= 0 && P.Off < std::max(3.0, Step * 1.3)) { constexpr int Ink[6][3] = { {}, { 60, 200, 60 }, { 255, 220, 40 }, { 255, 130, 30 }, { 235, 40, 40 }, { 190, 60, 255 } }; const auto& K = Ink[Levels[P.Trail]]; R = K[0]; G = K[1]; B = K[2]; }
				}
				std::uint8_t* O = &Out[(static_cast<size_t>(I) * Wide + J) * 3];
				O[0] = static_cast<std::uint8_t>(std::min(B, 255.0)); O[1] = static_cast<std::uint8_t>(std::min(G, 255.0)); O[2] = static_cast<std::uint8_t>(std::min(R, 255.0));
			}
		});
		swiss::WriteBmp(std::string("Intermediate/Monde/") + Name + ".bmp", Wide, High, Out);
	}
}

int main()
{
	if (!swiss::ReadRelief("Monde/Source/relief", Real)) { std::printf("RELIEF INCOMPLET : lancer Tools/download-relief.sh\n"); return 1; }
	Photo = swiss::ReadAll("Intermediate/Monde/photo.raw");
	if (Photo.size() != static_cast<size_t>(swiss::Wide) * swiss::High * 3) { std::printf("PHOTOS ABSENTES : lancer Tools/make-world.sh\n"); return 1; }
	for (const float H : Real) { if (H < 100.0f || H > 5000.0f) { std::printf("ALTITUDE IMPOSSIBLE : %.0f m\n", H); return 1; } }
	Say("relief et photos lus");
	BuildGrid();
	FindLakes();
	PlaceYard();
	Say("cour du garage aplanie, lacs creuses");
	FlowWater();
	FindRivers();
	Say("rivieres");
	BuildDam();
	Shrink();
	TracePistes();
	Shrink();
	MakeOuter();
	HideBuildings();
	Classify();
	Say("sols et forets");
	Paint();
	const std::vector<std::uint8_t> File = W.Save();
	std::ofstream("Monde/anniviers.bin", std::ios::binary).write(reinterpret_cast<const char*>(File.data()), static_cast<std::streamsize>(File.size()));
	// L'image des couleurs : lignes selon X, colonnes selon Y.
	swiss::WriteBmp("Intermediate/Monde/couleurs.bmp", SY, SX, Tint);
	Say("fichiers ecrits");
	World Again;
	if (!Again.Load(File.data(), File.size())) { std::printf("RELECTURE IMPOSSIBLE\n"); return 1; }
	double Worst = 0.0;
	for (size_t I = 0; I < W.Heights.size(); ++I) { Worst = std::max(Worst, static_cast<double>(std::abs(W.Heights[I] - Again.Heights[I]))); }
	std::printf("   %.1f Mo, relecture a %.1f mm pres\n", File.size() / 1048576.0, Worst * 1000.0);
	PreviewAll();
	Preview("carte", World::MinX, World::MinY, World::MaxX, World::MaxY, 16.0, true);
	Preview("barrage", World::SouthOf(1110300.0), World::WestOf(2610900.0), World::SouthOf(1109200.0), World::WestOf(2609700.0), 1.5, false);
	Preview("depart", -500.0, -900.0, 1100.0, 700.0, 2.0, true);
	Preview("cour", -60.0, -70.0, 100.0, 90.0, 0.25, false);
	Say("apercus");
	return 0;
}
