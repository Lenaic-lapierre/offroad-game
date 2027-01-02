#include "OffroadSim/World.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace offroad
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		double Lerp(double A, double B, double T) { return A + (B - A) * T; }
		double Square(double V) { return V * V; }
	}

	namespace noise
	{
		double Smooth(double A, double B, double X)
		{
			const double T = std::clamp((X - A) / (B - A), 0.0, 1.0);
			return T * T * (3.0 - 2.0 * T);
		}

		double Lattice(std::int64_t X, std::int64_t Y)
		{
			std::uint64_t H = static_cast<std::uint64_t>(X) * 0x9E3779B97F4A7C15ull ^ static_cast<std::uint64_t>(Y) * 0xC2B2AE3D27D4EB4Full;
			H ^= H >> 29;
			H *= 0xBF58476D1CE4E5B9ull;
			H ^= H >> 32;
			return static_cast<double>(H & 0xFFFFFF) / 16777215.0;
		}

		double Value(double X, double Y)
		{
			const double FX = std::floor(X), FY = std::floor(Y);
			const std::int64_t IX = static_cast<std::int64_t>(FX), IY = static_cast<std::int64_t>(FY);
			const double U = Smooth(0, 1, X - FX), V = Smooth(0, 1, Y - FY);
			return Lerp(Lerp(Lattice(IX, IY), Lattice(IX + 1, IY), U), Lerp(Lattice(IX, IY + 1), Lattice(IX + 1, IY + 1), U), V);
		}

		double Fbm(double X, double Y, int Octaves)
		{
			double Total = 0.0, Result = 0.0, Size = 0.5;
			for (int I = 0; I < Octaves; ++I)
			{
				Result += Size * Value(X, Y);
				Total += Size;
				Size *= 0.5;
				const double NX = 1.62 * X + 1.18 * Y + 13.7;   // tourne a chaque octave : pas d'alignements
				Y = -1.18 * X + 1.62 * Y + 5.1;
				X = NX;
			}
			return Result / Total;
		}

		// Des cretes : la ou le bruit passe par le milieu.
		double Ridges(double X, double Y, int Octaves)
		{
			double Result = 0.0, Size = 0.55, Keep = 1.0;
			for (int I = 0; I < Octaves; ++I)
			{
				const double R = 1.0 - std::abs(2.0 * Value(X, Y) - 1.0);
				Result += Size * R * R * Keep;
				Keep = std::clamp(R * 1.4, 0.0, 1.0);
				Size *= 0.48;
				const double NX = 1.62 * X + 1.18 * Y + 3.3;
				Y = -1.18 * X + 1.62 * Y + 9.4;
				X = NX;
			}
			return Result;
		}
	}

	using noise::Smooth;

	// --- La vallee ------------------------------------------------------------

	double yard::Outside(double X, double Y)
	{
		if (valley::OnTestGround) { return 1.0e9; }
		return std::min(std::hypot(std::max({ MinX - X, X - MaxX, 0.0 }), std::max(std::abs(Y) - HalfY, 0.0)), show::Outside(X, Y));
	}

	double show::Outside(double X, double Y)
	{
		if (valley::OnTestGround) { return 1.0e9; }
		return std::hypot(std::max({ MinX - X, X - MaxX, 0.0 }), std::max({ MinY - Y, Y - MaxY, 0.0 }));
	}

	namespace valley
	{
		bool OnTestGround = false;

		namespace
		{
			// 1 a l'interieur de [A, B], 0 au-dela de Edge metres.
			double Band(double A, double B, double Edge, double X) { return Smooth(A - Edge, A, X) * (1.0 - Smooth(B, B + Edge, X)); }

			double Rolling(double X, double Y)
			{
				return 1.4 * std::sin(0.047 * X + 0.6) * std::cos(0.041 * Y) + 0.6 * std::sin(0.11 * X + 1.1) * std::sin(0.093 * Y + 0.4);
			}

			double RockGarden(double X, double Y) { return 1.0 - Smooth(10.0, 15.0, std::sqrt(Square(X - 72.0) + Square(Y - 34.0))); }
		}

		double Outside(double X, double Y)
		{
			if (!OnTestGround) { return 1.0e9; }
			const double DX = std::max({ MinX - X, X - MaxX, 0.0 }), DY = std::max({ MinY - Y, Y - MaxY, 0.0 });
			return std::sqrt(DX * DX + DY * DY);
		}

		double RiverX(double Y) { return 39.0 + 5.0 * std::sin(0.045 * (Y - 11.0)); }
		double RiverLevelM(double Y) { return -0.42 - 0.003 * (Y - 11.0); }
		double TrackY(double X) { return 16.0 * std::sin(X * 0.028) * Smooth(18.0, 50.0, X); }

		double FordY()
		{
			static const double Y = [] { double At = 11.0; for (int I = 0; I < 8; ++I) { At = TrackY(RiverX(At)); } return At; }();
			return Y;
		}

		double ToWreckPath(double X, double Y)
		{
			static constexpr double Path[][2] = { { 57, 16 }, { 66, -6 }, { 74, -22 }, { 82, -38 }, { 90, -49 } };
			double Best = 1.0e9;
			for (int I = 0; I + 1 < 5; ++I)
			{
				const double SX = Path[I + 1][0] - Path[I][0], SY = Path[I + 1][1] - Path[I][1];
				const double TX = X - Path[I][0], TY = Y - Path[I][1];
				const double T = std::clamp((TX * SX + TY * SY) / (SX * SX + SY * SY), 0.0, 1.0);
				Best = std::min(Best, std::sqrt(Square(TX - SX * T) + Square(TY - SY * T)));
			}
			return Best;
		}

		double HeightM(double X, double Y)
		{
			const double Away = Smooth(20.0, 48.0, std::sqrt(X * X + Y * Y));
			const double ToTrack = std::abs(Y - TrackY(X));
			const double OnTrack = 1.0 - Smooth(2.5, 7.0, ToTrack);

			// La piste suit le relief, sans devers.
			double H = Lerp(Rolling(X, Y), Rolling(X, TrackY(X)), OnTrack);
			H += 0.05 * std::sin(1.1 * X) * std::sin(1.3 * Y) * (1.0 - OnTrack);
			H *= Away;

			// Cuvette de boue, puis champ de sable. Ils barrent toute la vallee.
			H = Lerp(H, -0.7, Band(112.0, 159.0, 14.0, X));
			H = Lerp(H, 0.25 * std::sin(0.25 * X) * std::cos(0.2 * Y), Band(173.0, 199.0, 12.0, X));

			// Jardin de rochers, a cote de la piste.
			H += RockGarden(X, Y) * 0.20 * std::abs(std::sin(1.7 * X) * std::sin(1.5 * Y));

			// Montee finale vers le point de vue, et la falaise juste apres la barriere.
			H += 20.0 * Smooth(209.0, 269.0, X);
			H -= 8.0 * Smooth(306.0, 312.0, X);

			// Croisements de ponts : la bosse passe d'un cote a l'autre, une roue se souleve.
			// Un sur les rochers de la piste, un plus doux au milieu de la montee.
			const double Across = std::clamp(Y - TrackY(X), -1.0, 1.0) * OnTrack;
			H += Across * std::sin(X * 2.0 * Pi / 4.8) * (0.17 * Band(79.0, 97.0, 2.0, X) + 0.10 * Band(226.0, 246.0, 3.0, X));

			// Bords de la vallee.
			H += 16.0 * Smooth(92.0, 122.0, std::abs(Y));
			H += 12.0 * Smooth(-22.0, -42.0, X);

			// La riviere coupe la vallee. Un gue de galets sur la piste, profond ailleurs.
			const double Off = std::abs(X - RiverX(Y));
			const double NearFord = 1.0 - Smooth(5.0, 13.0, std::abs(Y - FordY()));
			const double Level = RiverLevelM(Y);
			const double Bank = Lerp(6.0, 9.0, NearFord) + 8.0 * Smooth(92.0, 122.0, std::abs(Y));
			if (Off < RiverHalfWidth)
			{
				const double Deep = Lerp(1.10 + 0.20 * std::sin(0.13 * Y), 0.36, NearFord);
				return Level - Deep * (1.0 - std::pow(Off / RiverHalfWidth, 4.0));
			}
			if (Off < RiverHalfWidth + Bank) { H = Lerp(Level, std::max(H, Level + 0.55), Smooth(0.0, 1.0, (Off - RiverHalfWidth) / Bank)); }
			return H;
		}

		double BaseMoisture(double X, double Y)
		{
			const double Patches = 0.5 * std::sin(0.21 * X + 0.13 * Y) + 0.5 * std::sin(0.17 * Y - 0.09 * X + 1.3);
			double M = 0.17 + 0.07 * Patches;
			// La cuvette : grasse au bord, presque liquide au milieu.
			M = Lerp(M, 0.80 + 0.03 * Patches, Band(114.0, 157.0, 5.0, X));
			M = std::max(M, (0.91 + 0.04 * Patches) * Band(126.0, 146.0, 7.0, X));
			// Berges detrempees.
			const double Off = std::abs(X - RiverX(Y)) - RiverHalfWidth;
			return std::max(M, 0.88 * (1.0 - Smooth(0.5, 5.0, Off)));
		}

		Ground GroundAt(double X, double Y)
		{
			if (X * X + Y * Y < 13.0 * 13.0) { return Ground::Gravel; }
			if (std::abs(X - RiverX(Y)) < RiverHalfWidth + 2.0 && std::abs(Y - FordY()) < 7.0) { return Ground::Gravel; }
			if (X > 113.0 && X < 158.0) { return Ground::Mud; }
			if (X > 173.0 && X < 199.0) { return Ground::Sand; }
			if (RockGarden(X, Y) > 0.5) { return Ground::Rock; }
			if (ToWreckPath(X, Y) < 1.7) { return Ground::Gravel; }
			if (X > 77.0 && X < 99.0 && std::abs(Y - TrackY(X)) < 3.0) { return Ground::Rock; }
			if (std::abs(Y - TrackY(X)) < 3.0 && X > 0.0 && X < 289.0) { return Ground::Gravel; }
			return BaseMoisture(X, Y) > 0.6 ? Ground::Mud : Ground::Dirt;
		}
	}

	// --- La carte ---------------------------------------------------------------

	World& World::Get()
	{
		static World Only;
		return Only;
	}

	void World::Fill(std::vector<Trail>& Trails, Cells& Out, double Reach)
	{
		Out.assign(static_cast<size_t>(CellsX) * CellsY, {});
		for (size_t T = 0; T < Trails.size(); ++T)
		{
			Trail& Way = Trails[T];
			for (size_t I = 0; I < Way.size(); ++I)
			{
				Way[I].S = I == 0 ? 0.0f : Way[I - 1].S + std::hypot(Way[I].X - Way[I - 1].X, Way[I].Y - Way[I - 1].Y);
				if (I == 0) { continue; }
				const auto Cell = [](double V, double From, int Count) { return std::clamp(static_cast<int>(std::floor((V - From) / CellM)), 0, Count - 1); };
				const int X0 = Cell(std::min(Way[I - 1].X, Way[I].X) - Reach, MinX, CellsX), X1 = Cell(std::max(Way[I - 1].X, Way[I].X) + Reach, MinX, CellsX);
				const int Y0 = Cell(std::min(Way[I - 1].Y, Way[I].Y) - Reach, MinY, CellsY), Y1 = Cell(std::max(Way[I - 1].Y, Way[I].Y) + Reach, MinY, CellsY);
				for (int X = X0; X <= X1; ++X)
				{
					for (int Y = Y0; Y <= Y1; ++Y) { Out[static_cast<size_t>(X) * CellsY + Y].push_back({ static_cast<std::uint32_t>(T), static_cast<std::uint32_t>(I - 1) }); }
				}
			}
		}
	}

	void World::Index()
	{
		Fill(Pistes, PisteCells);
		Fill(Rivers, RiverCells);
	}

	TrailSpot World::Nearest(const std::vector<Trail>& Trails, const Cells& In, double X, double Y, double Reach)
	{
		TrailSpot Best;
		const int CX = static_cast<int>(std::floor((X - MinX) / CellM)), CY = static_cast<int>(std::floor((Y - MinY) / CellM));
		if (In.empty() || CX < 0 || CY < 0 || CX >= CellsX || CY >= CellsY) { return Best; }
		// Le terrain d'essai couvre des pistes et des rivieres : elles s'arretent avant.
		if (valley::OnTestGround && valley::Outside(X, Y) < 100.0) { return Best; }
		double Least = Reach * Reach;
		for (const Segment& Part : In[static_cast<size_t>(CX) * CellsY + CY])
		{
			const TrailPoint& A = Trails[Part.Trail][Part.Point];
			const TrailPoint& B = Trails[Part.Trail][Part.Point + 1];
			const double SX = static_cast<double>(B.X) - A.X, SY = static_cast<double>(B.Y) - A.Y, TX = X - A.X, TY = Y - A.Y;
			const double Long = SX * SX + SY * SY;
			if (Long < 1.0e-9) { continue; }
			const double T = std::clamp((TX * SX + TY * SY) / Long, 0.0, 1.0);
			const double D = Square(TX - SX * T) + Square(TY - SY * T);
			if (D >= Least) { continue; }
			Least = D;
			const double Size = std::sqrt(Long);
			Best.Trail = static_cast<int>(Part.Trail);
			Best.Off = std::sqrt(D);
			Best.DirX = SX / Size;
			Best.DirY = SY / Size;
			Best.Across = Best.DirX * TY - Best.DirY * TX;
			Best.Z = Lerp(A.Z, B.Z, T);
			Best.S = Lerp(A.S, B.S, T);
			Best.Rock = Lerp(A.Rock, B.Rock, T);
			Best.Mud = Lerp(A.Mud, B.Mud, T);
			Best.Half = Lerp(A.Half, B.Half, T);
			Best.Bend = Lerp(A.Bend, B.Bend, T);
			Best.Steep = Lerp(A.Steep, B.Steep, T);
		}
		return Best;
	}

	double World::JoinedZ(double X, double Y, const TrailSpot& Best) const
	{
		const int CX = static_cast<int>(std::floor((X - MinX) / CellM)), CY = static_cast<int>(std::floor((Y - MinY) / CellM));
		if (Best.Trail < 0 || PisteCells.empty() || CX < 0 || CY < 0 || CX >= CellsX || CY >= CellsY) { return Best.Z - MudM * Best.Mud; }
		// Chaque piste proche compte selon son ecart avec la plus proche : a egale distance de deux pistes, elles pesent autant.
		struct Other { std::uint32_t Trail; double Least, Z; };
		std::array<Other, 6> Near;
		size_t Count = 0;
		for (const Segment& Part : PisteCells[static_cast<size_t>(CX) * CellsY + CY])
		{
			if (static_cast<int>(Part.Trail) == Best.Trail) { continue; }
			const TrailPoint& A = Pistes[Part.Trail][Part.Point];
			const TrailPoint& B = Pistes[Part.Trail][Part.Point + 1];
			const double SX = static_cast<double>(B.X) - A.X, SY = static_cast<double>(B.Y) - A.Y, TX = X - A.X, TY = Y - A.Y;
			const double Long = SX * SX + SY * SY;
			if (Long < 1.0e-9) { continue; }
			const double T = std::clamp((TX * SX + TY * SY) / Long, 0.0, 1.0);
			const double D = Square(TX - SX * T) + Square(TY - SY * T);
			if (D >= Square(Best.Off + JoinM)) { continue; }
			size_t I = 0;
			while (I < Count && Near[I].Trail != Part.Trail) { ++I; }
			if (I == Near.size()) { continue; }
			if (I == Count) { Near[Count++] = { Part.Trail, 1.0e18, 0.0 }; }
			if (D < Near[I].Least) { Near[I].Least = D; Near[I].Z = Lerp(A.Z, B.Z, T) - MudM * Lerp(A.Mud, B.Mud, T); }
		}
		double Total = Best.Z - MudM * Best.Mud, Weight = 1.0;
		const double Away = noise::Smooth(0.0, 6.0, yard::Outside(X, Y));   // la cour du garage reste a plat
		for (size_t I = 0; I < Count; ++I)
		{
			const double Share = Away * (1.0 - noise::Smooth(0.0, JoinM, std::sqrt(Near[I].Least) - Best.Off));
			Total += Share * Near[I].Z;
			Weight += Share;
		}
		return Total / Weight;
	}

	std::vector<World::Segment> World::PathsIn(double X0, double Y0, double SizeM, double Around) const
	{
		std::vector<Segment> Out;
		if (PathCells.empty()) { return Out; }
		const auto Cell = [](double V, double From, int Count) { return std::clamp(static_cast<int>(std::floor((V - From) / CellM)), 0, Count - 1); };
		const int X1 = Cell(X0 + SizeM + Around, MinX, CellsX), Y1 = Cell(Y0 + SizeM + Around, MinY, CellsY);
		for (int I = Cell(X0 - Around, MinX, CellsX); I <= X1; ++I)
		{
			for (int J = Cell(Y0 - Around, MinY, CellsY); J <= Y1; ++J) { const std::vector<Segment>& Here = PathCells[static_cast<size_t>(I) * CellsY + J]; Out.insert(Out.end(), Here.begin(), Here.end()); }
		}
		const auto Before = [](const Segment& A, const Segment& B) { return A.Trail != B.Trail ? A.Trail < B.Trail : A.Point < B.Point; };
		std::sort(Out.begin(), Out.end(), Before);
		Out.erase(std::unique(Out.begin(), Out.end(), [](const Segment& A, const Segment& B) { return A.Trail == B.Trail && A.Point == B.Point; }), Out.end());
		return Out;
	}

	BisseSpot World::NearBisse(double X, double Y) const
	{
		BisseSpot Spot;
		if (BisseCells.empty()) { return Spot; }
		const TrailSpot P = Nearest(BisseWays, BisseCells, X, Y, BisseReachM);
		if (P.Trail < 0) { return Spot; }
		Spot.Which = P.Trail;
		Spot.Off = P.Off;
		Spot.Down = P.Rock < 0.0 ? -P.Across : P.Across;
		Spot.Z = P.Z; Spot.S = P.S; Spot.DirX = P.DirX; Spot.DirY = P.DirY;
		Spot.Open = Smooth(0.35, 0.85, P.Mud);
		return Spot;
	}

	// --- Le petit relief ---------------------------------------------------------

	namespace
	{
		constexpr double RutHalfTrackM = 0.72;   // la voie de la jeep

		// Une valeur de 0 a 1 qui change doucement le long de la piste.
		double Along(const TrailSpot& P, double EveryM, int Kind) { return noise::Value(P.S / EveryM + Kind * 17.3, P.Trail * 7.7 + Kind * 3.1); }
		double Dice(const TrailSpot& P, std::int64_t Place, int Kind) { return noise::Lattice(Place * 13 + Kind, P.Trail * 101 + Kind * 7); }
		// 1 au fond, 0 a partir du bord.
		double Bowl(double From, double To, double Away) { return 1.0 - noise::Smooth(From, To, std::abs(Away)); }
	}

	double World::RoughOf(int Trail) const
	{
		// Pour l'instant, seulement la piste d'essai de Vissoie a Mission, et les sentiers. Le reste suivra quand elle plaira.
		return Trail == 6 || KindOf(Trail) != PathKind::Track ? 1.0 : 0.0;
	}

	double World::OwnShare(int Trail, double S) const
	{
		// Lisse aux deux bouts : elle y rejoint d'autres pistes. Un sentier commence tout de suite.
		const bool bPath = KindOf(Trail) != PathKind::Track;
		const double End = Pistes[Trail].back().S, From = bPath ? 4.0 : 15.0, To = bPath ? 12.0 : 45.0;
		return noise::Smooth(From, To, S) * (1.0 - noise::Smooth(End - To, End - From, S));
	}

	TrailSpot World::NearPiste(double X, double Y) const
	{
		const TrailSpot P = NearRoad(X, Y);
		if (!PathCells.empty())
		{
			// Un vrai sentier passe avant la piste s'il est plus pres de son bord. Au milieu d'une piste, c'est elle qui gagne.
			TrailSpot Q = Nearest(Paths, PathCells, X, Y, PathReachM);
			if (Q.Trail >= 0 && (P.Trail < 0 || (P.Off > P.Half && Q.Off - Q.Half < P.Off - P.Half)))
			{
				Q.Trail += FirstPath;
				Q.Kind = PathKind::Hike;
				Q.Rough = Q.Own = 1.0;
				return Q;
			}
		}
		return P;
	}

	TrailSpot World::NearRoad(double X, double Y) const
	{
		TrailSpot P = Nearest(Pistes, PisteCells, X, Y);
		if (P.Trail < 0) { return P; }
		P.Kind = KindOf(P.Trail);
		const double Rough = RoughOf(P.Trail);
		if (Rough > 0.0) { const double Share = OwnShare(P.Trail, P.S); P.Rough = Rough * Share; P.Own = P.Kind == PathKind::Track ? 0.0 : Share; }
		if (IsPaved(P.Trail, P.S)) { P.Kind = PathKind::Concrete; P.Rough = P.Own = 1.0; P.Wear = WearAt(X, Y); }
		return P;
	}

	namespace
	{
		// Demi-largeur le long d'un chemin. D'un pneu a l'autre, la jeep fait 1,65 m.
		// Tantot deux voitures se croisent, tantot le chemin est un peu plus etroit qu'elle : une roue mord sur le bord.
		double WidthM(PathKind Kind, const TrailSpot& P)
		{
			const double Wander = noise::Smooth(0.15, 0.85, Along(P, 34.0, 71));
			if (Kind == PathKind::Scree) { return 1.6 + 0.8 * Wander; }
			double Half = Kind == PathKind::Forest ? 1.05 + 1.05 * Wander : 1.30 + 1.35 * Wander;
			constexpr double Every = 56.0;
			const std::int64_t Cell = static_cast<std::int64_t>(std::floor(P.S / Every));
			for (std::int64_t K = Cell - 1; K <= Cell + 1; ++K)
			{
				if (Dice(P, K, 72) > (Kind == PathKind::Forest ? 0.62 : 0.50)) { continue; }
				const double At = (K + 0.2 + 0.6 * Dice(P, K, 73)) * Every, Long = 5.0 + 8.0 * Dice(P, K, 74), Thin = 0.74 + 0.24 * Dice(P, K, 75);
				Half = Lerp(Half, std::min(Half, Thin), Bowl(Long - 1.0, Long + 6.0, P.S - At));
			}
			return Half;
		}
	}

	// Dans un passage etroit, les ornieres restent au milieu.
	double World::RutShiftM(const TrailSpot& P) { return 0.5 * (Along(P, 14.0, 4) - 0.5) * noise::Smooth(0.7, 1.7, P.Half); }

	double World::HollowM(const TrailSpot& P)
	{
		if (P.Rough <= 0.0 || P.Kind == PathKind::Scree || P.Kind == PathKind::Concrete || P.Kind == PathKind::Hike) { return 0.0; }
		constexpr double Every = 15.0;
		const std::int64_t Cell = static_cast<std::int64_t>(std::floor(P.S / Every));
		double Most = 0.0;
		for (std::int64_t K = Cell - 1; K <= Cell + 1; ++K)
		{
			if (Dice(P, K, 81) > 0.74) { continue; }
			const double At = (K + 0.15 + 0.7 * Dice(P, K, 82)) * Every, Side = 1.5 * (Dice(P, K, 83) - 0.5);
			const double Long = 1.2 + 1.7 * Dice(P, K, 84), Wide = 0.80 + 0.70 * Dice(P, K, 85), Deep = 0.08 + 0.08 * Dice(P, K, 86);
			const double Away = std::hypot((P.S - At) / Long, (P.Across - Side) / Wide);
			if (Away > 1.4) { continue; }
			// Un contour irregulier : pas d'ovale parfait.
			const double Edge = Away + 0.45 * (noise::Value(P.S / 0.8 + 5.1 * static_cast<double>(K), P.Across / 0.7 + P.Trail) - 0.5);
			Most = std::max(Most, Deep * Bowl(0.35, 1.0, Edge));
		}
		return Most;
	}

	namespace
	{
		// Est, nord, et jusqu'ou la rue est en beton. Un hameau en a un peu devant ses maisons, mais n'entretient pas la route plus loin.
		struct Village { double East, North, PavedM; bool Hamlet; };
		constexpr Village Villages[] = {
			{ 2611465, 1118147, 180, false }, { 2612138, 1118790, 230, false }, { 2612653, 1114268, 200, false }, { 2610540, 1114400, 280, false }, { 2614529, 1109439, 380, false },   // Vissoie, St-Luc, Ayer, Grimentz, Zinal
			{ 2611101, 1117715, 90, true }, { 2611281, 1116154, 90, true }, { 2610197, 1118720, 90, true }, { 2611892, 1115458, 90, true } };                                       // Mayoux, St-Jean, Pinsec, Mission
	}

	double World::WearAt(double X, double Y)
	{
		double Wear = 1.0;
		for (const Village& V : Villages)
		{
			const double Away = std::hypot(X - SouthOf(V.North), Y - WestOf(V.East));
			Wear = std::min(Wear, V.Hamlet ? noise::Smooth(80.0, 480.0, Away) : noise::Smooth(300.0, 1500.0, Away));
		}
		return Wear;
	}

	bool World::IsPaved(int Trail, double S) const
	{
		if (Trail < 0 || Trail >= static_cast<int>(Paved.size())) { return false; }
		for (const auto& Part : Paved[Trail]) { if (S >= Part.first && S < Part.second) { return true; } }
		return false;
	}

	void World::PavePistes()
	{
		Paved.assign(Pistes.size(), {});
		for (size_t T = 0; T < Pistes.size(); ++T)
		{
			const Trail& Way = Pistes[T];
			if (KindOf(static_cast<int>(T)) != PathKind::Track || Way.empty()) { continue; }
			const float End = Way.back().S + 100.0f;
			// La route d'essai : du garage a Mayoux, puis jusqu'a Grimentz.
			if (T == 1 || T == 10) { Paved[T].push_back({ -1.0f, End }); continue; }
			bool Open = false;
			for (const TrailPoint& P : Way)
			{
				bool Near = false;
				for (const Village& V : Villages) { Near = Near || std::hypot(P.X - SouthOf(V.North), P.Y - WestOf(V.East)) < V.PavedM; }
				if (Near == Open) { continue; }
				// Le beton commence et finit sur un joint.
				const float Joint = static_cast<float>(std::floor(P.S / SlabLongM) * SlabLongM);
				if (Near) { Paved[T].push_back({ P.S < 8.0f ? -1.0f : Joint, End }); }
				else { Paved[T].back().second = Joint; }
				Open = Near;
			}
		}
	}

	World::Slab World::SlabOf(const TrailSpot& P, double X, double Y)
	{
		if (P.Kind != PathKind::Concrete || yard::Outside(X, Y) < 0.5) { return {}; }
		const double W = P.Wear, A = P.Across;
		// Les bords s'effritent par endroits.
		const double Gone = W * 0.60 * std::max(0.0, noise::Value(P.S / 1.3, (A < 0.0 ? 3.1 : 9.7) + P.Trail * 5.0) - 0.50) / 0.50 + 0.10 * W * noise::Value(X / 0.24, Y / 0.24);
		if (P.Off > P.Half - Gone) { return {}; }
		const std::int64_t N = static_cast<std::int64_t>(std::floor(P.S / SlabLongM));
		const double In = P.S / SlabLongM - static_cast<double>(N) - 0.5;
		// Chaque dalle a un peu bouge : une marche au joint, une legere pente.
		double Up = 0.045 + W * (0.026 * (Dice(P, N, 91) - 0.5) + 0.050 * (Dice(P, N, 92) - 0.5) * In + 0.045 * (Dice(P, N, 93) - 0.5) * A / P.Half);
		// Loin de tout, une dalle est parfois partie en morceaux, sur toute la largeur ou d'un seul cote.
		if (Dice(P, N, 94) < 0.13 * W * W)
		{
			const double Which = Dice(P, N, 95), Ragged = 0.5 * (noise::Value(X / 0.45, Y / 0.45) - 0.5);
			if ((Which < 0.35 || (Which < 0.67 ? A : -A) > Ragged) && std::abs(In) < 0.47 + 0.10 * Ragged) { return { -0.035 + 0.06 * (noise::Value(X / 0.42, Y / 0.42) - 0.5), 0.0 }; }
		}
		// Les nids-de-poule : un bord franc, un fond de gravier. Un par 100 m au village, vingt loin de tout.
		constexpr double Every = 2.6;
		const std::int64_t Cell = static_cast<std::int64_t>(std::floor(P.S / Every));
		double Hole = 0.0;
		for (std::int64_t K = Cell - 1; K <= Cell + 1; ++K)
		{
			if (Dice(P, K, 96) > 0.02 + 0.52 * W * std::sqrt(W)) { continue; }
			const double At = (static_cast<double>(K) + 0.1 + 0.8 * Dice(P, K, 97)) * Every, Large = Dice(P, K, 98);
			// Souvent la ou passent les roues.
			const double Side = Dice(P, K, 99) < 0.65 ? (Dice(P, K, 100) < 0.5 ? -0.72 : 0.72) + 0.5 * (Dice(P, K, 101) - 0.5) : (2.0 * Dice(P, K, 101) - 1.0) * (P.Half - 0.3);
			const double Radius = 0.20 + 0.14 * Large + W * 0.34 * Large * Large, Stretch = 0.8 + 0.7 * Dice(P, K, 102);
			const double Q = std::hypot((P.S - At) / (Radius * Stretch), (A - Side) / Radius) + 0.45 * (noise::Value(X / 0.19, Y / 0.19) - 0.5);
			Hole = std::max(Hole, (0.045 + 0.045 * Dice(P, K, 103) + 0.055 * W * Large) * Bowl(0.62, 1.0, Q));
		}
		if (Hole > 0.012) { return { Up - Hole + 0.012 * (noise::Value(X / 0.13, Y / 0.13) - 0.5), 0.0 }; }
		return { Up - Hole, 1.0 };
	}

	double World::HoldsAt(double X, double Y) const
	{
		const TrailSpot P = NearPiste(X, Y);
		if (P.Rough <= 0.0 || P.Off > 3.5) { return 0.0; }
		if (P.Kind == PathKind::Concrete) { return P.Off < P.Half && SlabOf(P, X, Y).Whole < 0.5 ? 0.7 : 0.0; }
		return std::clamp(std::max((RutM(P) - 0.02) / 0.06, HollowM(P) / 0.05), 0.0, 1.0);
	}

	double World::RutM(const TrailSpot& P)
	{
		if (P.Rough <= 0.0) { return 0.0; }
		const double Soft = SoftM(P);
		if (Soft <= 0.0) { return 0.0; }
		const double A = P.Across - RutShiftM(P);
		const int Side = A < 0.0 ? 0 : 1;
		// Chaque orniere vit sa vie : elle s'ecarte un peu de l'autre, et s'efface parfois toute seule.
		const double Alone = noise::Smooth(0.12, 0.28, Along(P, 21.0, 33 + Side)), Drift = 0.16 * (Along(P, 9.0, 41 + Side) - 0.5);
		// L'eau creuse les montees et les creux humides. Dans les virages, les roues passent partout : c'est plus large.
		const double Deep = (0.025 + 0.12 * noise::Smooth(0.35, 0.75, Along(P, 11.0, 5 + Side))) * (1.0 + 0.7 * noise::Smooth(0.06, 0.16, P.Steep) + 0.4 * noise::Smooth(0.1, 0.5, P.Mud));
		// La terre noire de la foret se creuse bien plus.
		return Soft * Alone * (P.Kind == PathKind::Forest ? std::min(0.25, 1.35 * Deep) : std::min(0.20, Deep)) * Bowl(0.09 + 0.05 * Along(P, 7.0, 45 + Side) + 0.20 * P.Bend, 0.32 + 0.10 * Along(P, 7.0, 45 + Side) + 0.26 * P.Bend, std::abs(A) - RutHalfTrackM - Drift);
	}

	double World::SoftM(const TrailSpot& P)
	{
		if (P.Kind == PathKind::Scree || P.Kind == PathKind::Concrete || P.Kind == PathKind::Hike) { return 0.0; }
		if (P.Kind == PathKind::Forest) { return 0.55 + 0.45 * noise::Smooth(0.30, 0.60, Along(P, 26.0, 31) + 0.5 * P.Mud); }
		return noise::Smooth(0.34, 0.54, Along(P, 34.0, 31) + 0.25 * noise::Smooth(0.08, 0.18, P.Steep) + 0.5 * P.Mud);
	}

	double World::BisseUpM(double X, double Y, double Now) const
	{
		if (BisseCells.empty()) { return 0.0; }
		const BisseSpot B = NearBisse(X, Y);
		if (B.Off > 2.4 || B.Open <= 0.0) { return 0.0; }
		// Le bord ondule un peu, comme tout ce qui est creuse a la main.
		const double Wander = 0.09 * (noise::Value(B.S / 1.7, B.Which * 3.7 + (B.Down > 0.0 ? 5.0 : 0.0)) - 0.5), Half = Bisse::HalfM + Wander;
		// Les mottes du pre s'effacent la ou l'on a creuse.
		double H = -Now * (1.0 - noise::Smooth(1.5, 2.3, B.Off));
		H -= Bisse::DeepM * Bowl(0.55 * Half, Half + 0.10, B.Off);
		// La bosse, cote vallee, faite avec la terre du canal.
		H += Bisse::BankM * (0.80 + 0.40 * noise::Value(B.S / 2.3, B.Which * 1.9)) * Bowl(0.05, 0.52, B.Down - 1.02);
		// Cote montagne, le talus remonte tout de suite.
		if (B.Down < 0.0) { H += 0.22 * noise::Smooth(Half + 0.05, 1.3, B.Off) * (1.0 - noise::Smooth(1.3, 2.4, B.Off)); }
		return H * B.Open;
	}

	double World::GrainM(double X, double Y) const
	{
		if (!IsLoaded()) { return 0.0; }
		const double Home = noise::Smooth(2.0, 12.0, std::min(yard::Outside(X, Y), valley::Outside(X, Y)));
		if (Home <= 0.0) { return 0.0; }
		const TrailSpot P = NearPiste(X, Y);
		const double OnTrack = 1.0 - noise::Smooth(P.Half - 0.2, P.Half + 1.6, P.Off);
		double H = 0.0;
		if (OnTrack < 1.0)
		{
			switch (CoverAt(X, Y))
			{
			case Cover::Concrete: break;
			case Cover::Rock: H = 0.10 * (noise::Fbm(X / 1.3, Y / 1.3, 2) - 0.5); break;
			case Cover::Scree: H = 0.13 * (noise::Fbm(X / 0.9, Y / 0.9, 2) - 0.5); break;
			case Cover::Snow: H = 0.05 * (noise::Value(X / 2.6, Y / 2.6) - 0.5); break;
			// Un pre : de petites bosses, et des mottes que l'herbe cache a moitie.
			default: H = 0.18 * (noise::Value(X / 2.4, Y / 2.4) - 0.5) + 0.17 * (noise::Value(X / 1.35 + 4.0, Y / 1.35) - 0.5) + 0.16 * std::max(0.0, noise::Value(X / 0.85 + 9.0, Y / 0.85) - 0.60); break;
			}
			H *= 1.0 - OnTrack;
		}
		if (P.Kind == PathKind::Concrete)
		{
			// A cote de la dalle, un accotement de gravier tasse.
			const Slab Here = SlabOf(P, X, Y);
			if (Here.Whole > 0.0 || P.Off < P.Half) { H = Here.UpM; }
			else { H += (1.0 - noise::Smooth(P.Half + 0.3, P.Half + 1.2, P.Off)) * 0.03 * (noise::Value(X / 0.4, Y / 0.4) - 0.5); }
			return H * Home;
		}
		if (P.Kind == PathKind::Hike)
		{
			if (OnTrack > 0.0)
			{
				// Use au milieu par les marcheurs, un peu bossu. Dans les raidillons, des pierres en travers retiennent la terre.
				double T = -0.05 * Bowl(0.0, P.Half, P.Off) + 0.07 * (Along(P, 5.0, 2) - 0.5) + P.Across * 0.10 * (Along(P, 13.0, 1) - 0.5);
				if (P.Steep > 0.16)
				{
					constexpr double Every = 2.4;
					const std::int64_t K = static_cast<std::int64_t>(std::floor(P.S / Every));
					if (Dice(P, K, 21) < 0.75) { T += (0.05 + 0.05 * Dice(P, K, 22)) * std::min(1.0, 6.0 * (P.Steep - 0.16)) * Bowl(0.05, 0.17, P.S - (static_cast<double>(K) + 0.25 + 0.5 * Dice(P, K, 23)) * Every + 0.18 * P.Across * (Dice(P, K, 24) - 0.5)); }
				}
				T += 0.030 * (noise::Value(X / 0.62, Y / 0.62) - 0.5) + 0.016 * (noise::Value(X / 0.27, Y / 0.27 + 5.0) - 0.5);
				H += OnTrack * T;
			}
			return (H + BisseUpM(X, Y, H)) * Home;
		}
		if (OnTrack > 0.0 && P.Rough > 0.0)
		{
			const double A = P.Across, S = P.S;
			const bool bWoods = P.Kind == PathKind::Forest;
			double T = 0.0;
			if (P.Kind == PathKind::Scree)
			{
				// Le lit de pierres n'est jamais plat. Les pierres elles-memes viennent en plus : StonesIn.
				T += A * 0.20 * (Along(P, 11.0, 1) - 0.5) + 0.32 * (Along(P, 3.6, 2) - 0.5) + 0.26 * std::clamp(A / RutHalfTrackM, -1.8, 1.8) * (Along(P, 2.9, 3) - 0.5) + 0.10 * (noise::Fbm(X / 0.7, Y / 0.7, 2) - 0.5);
				return (H + OnTrack * P.Rough * T) * Home;
			}
			// Devers : la piste penche d'un cote puis de l'autre. Ondulations, differentes sous chaque roue.
			T += A * 0.24 * (Along(P, 24.0, 1) - 0.5);
			T += 0.20 * (Along(P, 6.5, 2) - 0.5) + 0.33 * std::clamp(A / RutHalfTrackM, -1.5, 1.5) * (Along(P, 5.2, 3) - 0.5);
			// Ornieres, avec un petit bourrelet au bord.
			T -= RutM(P);
			T += 0.025 * SoftM(P) * Bowl(0.05, 0.22, std::abs(std::abs(A - RutShiftM(P)) - RutHalfTrackM) - 0.42 - 0.24 * P.Bend);
			T -= HollowM(P);
			// Trous, d'un cote ou de l'autre : une seule roue y tombe.
			constexpr double HoleEvery = 8.0;
			const std::int64_t Cell = static_cast<std::int64_t>(std::floor(S / HoleEvery));
			for (std::int64_t K = Cell - 1; K <= Cell + 1; ++K)
			{
				if (Dice(P, K, 1) > 0.68) { continue; }
				const double At = (K + 0.2 + 0.6 * Dice(P, K, 2)) * HoleEvery, Side = (Dice(P, K, 3) < 0.5 ? -1.0 : 1.0) * (0.45 + 0.75 * Dice(P, K, 4));
				const double Q = std::hypot((S - At) / (0.55 + 0.60 * Dice(P, K, 5)), (A - Side) / (0.42 + 0.40 * Dice(P, K, 6)));
				T -= (0.06 + 0.11 * Dice(P, K, 7)) * Bowl(0.25, 1.0, Q + 0.25 * (noise::Value(X / 0.35, Y / 0.35) - 0.5));
			}
			// Saignees : l'eau a traverse la piste en biais. Une roue apres l'autre y descend.
			constexpr double DitchEvery = 52.0;
			const std::int64_t Reach = static_cast<std::int64_t>(std::floor(S / DitchEvery));
			for (std::int64_t K = Reach - 1; K <= Reach + 1; ++K)
			{
				if (Dice(P, K, 11) > 0.80) { continue; }
				const double At = (K + 0.2 + 0.6 * Dice(P, K, 12)) * DitchEvery, Slant = (Dice(P, K, 13) < 0.5 ? -1.0 : 1.0) * (0.45 + 0.35 * Dice(P, K, 14));
				const double D = S - At - Slant * A, Deep = 0.09 + 0.07 * Dice(P, K, 15);
				T -= Deep * Bowl(0.12, 0.46, D);
				T += 0.55 * Deep * Bowl(0.10, 0.62, std::abs(D) - 0.95);
			}
			// Le grain du sol : la jeep vibre un peu partout.
			T += (bWoods ? 0.6 : 1.0) * (0.026 * (noise::Value(X / 0.62, Y / 0.62) - 0.5) + 0.014 * (noise::Value(X / 0.27, Y / 0.27 + 5.0) - 0.5));
			// Dans un gue, l'eau a deja lisse le fond.
			const TrailSpot River = Nearest(Rivers, RiverCells, X, Y);
			H += OnTrack * P.Rough * T * (0.3 + 0.7 * noise::Smooth(0.0, 4.0, River.Off - River.Half));
		}
		// Un passage etroit : d'un cote le talus, de l'autre le bord qui s'affaisse. La roue qui deborde monte, ou descend.
		const double Edge = P.Off - P.Half;
		if (P.Rough > 0.0 && P.Kind != PathKind::Scree && P.Half < 1.6 && Edge > -0.05 && Edge < 2.4)
		{
			const double NX = -P.DirY, NY = P.DirX, CX = X - P.Across * NX, CY = Y - P.Across * NY;
			const double Rise = std::clamp(PreparedM(CX + 4.0 * NX, CY + 4.0 * NY) - PreparedM(CX - 4.0 * NX, CY - 4.0 * NY), -1.0, 1.0) * (P.Across < 0.0 ? -1.0 : 1.0);
			H += P.Rough * (1.0 - noise::Smooth(1.0, 1.6, P.Half)) * (0.08 + (Rise > 0.0 ? 0.24 : 0.30) * Rise) * noise::Smooth(-0.05, 0.50, Edge) * (1.0 - noise::Smooth(0.9, 2.4, Edge));
		}
		return (H + BisseUpM(X, Y, H)) * Home;
	}

	void World::StonesIn(double X0, double Y0, double SizeM, double Around, std::vector<BedStone>& Out) const
	{
		constexpr double Every = 0.8;
		bool bScree = false, bSmall = false;
		for (size_t T = 0; T < Pistes.size(); ++T)
		{
			if (RoughOf(static_cast<int>(T)) <= 0.0) { continue; }
			const Trail& Way = Pistes[T];
			const PathKind Kind = KindOf(static_cast<int>(T));
			const bool bWoods = Kind == PathKind::Forest;
			for (size_t I = 0; I + 1 < Way.size(); ++I)
			{
				const TrailPoint& A = Way[I];
				const TrailPoint& B = Way[I + 1];
				if (A.X < X0 - 12.0 || A.Y < Y0 - 12.0 || A.X > X0 + SizeM + 12.0 || A.Y > Y0 + SizeM + 12.0) { continue; }
				if (Kind == PathKind::Scree) { bScree = true; break; }
				bSmall = true;
				const double Long = std::max(1.0e-3, static_cast<double>(B.S) - A.S), DX = (B.X - A.X) / Long, DY = (B.Y - A.Y) / Long;
				for (std::int64_t K = static_cast<std::int64_t>(std::ceil(A.S / Every)); K * Every < B.S; ++K)
				{
					TrailSpot P;
					P.Trail = static_cast<int>(T);
					P.S = K * Every;
					// Elles viennent par passages, surtout la ou le sol est trop dur pour les ornieres.
					P.Steep = A.Steep;
					P.Mud = A.Mud;
					P.Kind = Kind;
					// En foret : peu de pierres, mais des moyennes et des grosses.
					if (bWoods && Dice(P, K, 21) > 0.13 + 0.34 * noise::Smooth(0.45, 0.70, Along(P, 13.0, 9))) { continue; }
					if (!bWoods && Dice(P, K, 21) > 0.10 + 0.30 * noise::Smooth(0.48, 0.72, Along(P, 17.0, 9)) + 0.45 * (1.0 - SoftM(P))) { continue; }
					const double Off = (2.0 * Dice(P, K, 22) - 1.0) * (A.Half + 0.3), U = P.S - A.S;
					BedStone Stone;
					Stone.X = A.X + DX * U - DY * Off;
					Stone.Y = A.Y + DY * U + DX * Off;
					if (Stone.X < X0 - Around || Stone.Y < Y0 - Around || Stone.X >= X0 + SizeM + Around || Stone.Y >= Y0 + SizeM + Around) { continue; }
					const TrailSpot Here = NearPiste(Stone.X, Stone.Y);
					const TrailSpot River = Nearest(Rivers, RiverCells, Stone.X, Stone.Y);
					if (Here.Trail != P.Trail || Here.Kind == PathKind::Concrete || Here.Rough < 0.5 || Here.Mud > 0.3 || River.Off < River.Half + 1.0 || valley::Outside(Stone.X, Stone.Y) < 12.0) { continue; }
					const double Large = Dice(P, K, 23);
					Stone.RadiusM = bWoods ? 0.13 + 0.27 * Large * Large : 0.09 + 0.17 * Large * Large * Large;
					Stone.HeightM = Stone.RadiusM * (0.30 + 0.28 * Dice(P, K, 24));
					Stone.Turn = 360.0 * Dice(P, K, 25);
					Out.push_back(Stone);
				}
			}
		}
		// Un vrai sentier passe-t-il par ici ?
		bSmall = bSmall || !PathsIn(X0, Y0, SizeM, Around).empty();
		if (bSmall)
		{
			// Les cailloux de 10 a 30 cm : nombreux la ou le sol est dur, pousses vers les bords, rares au fond des ornieres.
			constexpr double Step = 0.42;
			const std::int64_t I0 = static_cast<std::int64_t>(std::floor((X0 - Around) / Step)), I1 = static_cast<std::int64_t>(std::floor((X0 + SizeM + Around) / Step));
			const std::int64_t J0 = static_cast<std::int64_t>(std::floor((Y0 - Around) / Step)), J1 = static_cast<std::int64_t>(std::floor((Y0 + SizeM + Around) / Step));
			for (std::int64_t I = I0; I <= I1; ++I)
			{
				for (std::int64_t J = J0; J <= J1; ++J)
				{
					const auto Luck = [&](int K) { return noise::Lattice(I * 47 + K * 9 + 77, J * 53 - K * 13); };
					if (Luck(1) > 0.62) { continue; }
					BedStone Stone;
					Stone.X = (static_cast<double>(I) + 0.08 + 0.84 * Luck(2)) * Step;
					Stone.Y = (static_cast<double>(J) + 0.08 + 0.84 * Luck(3)) * Step;
					if (Stone.X < X0 - Around || Stone.Y < Y0 - Around || Stone.X >= X0 + SizeM + Around || Stone.Y >= Y0 + SizeM + Around) { continue; }
					const TrailSpot P = NearPiste(Stone.X, Stone.Y);
					const bool bHike = P.Kind == PathKind::Hike;
					if ((P.Kind != PathKind::Track && P.Kind != PathKind::Forest && !bHike) || P.Rough < 0.5 || P.Off > P.Half + (bHike ? 0.2 : 0.5) || P.Mud > 0.3) { continue; }
					const TrailSpot River = Nearest(Rivers, RiverCells, Stone.X, Stone.Y);
					if (River.Off < River.Half + 1.0 || valley::Outside(Stone.X, Stone.Y) < 12.0) { continue; }
					const bool bWoods = P.Kind == PathKind::Forest || (bHike && ForestAt(Stone.X, Stone.Y) > 0.35);
					if (bHike && NearBisse(Stone.X, Stone.Y).Off < 1.7) { continue; }
					const double Patch = noise::Smooth(0.38, 0.64, noise::Fbm(Stone.X / 2.7 + 31.0, Stone.Y / 2.7, 2)), InRut = std::min(1.0, 9.0 * RutM(P) + 5.0 * HollowM(P)), Edge = noise::Smooth(P.Half - 0.8, P.Half, P.Off);
					const double Share = (bWoods ? 0.02 + 0.10 * Patch : 0.08 + 0.44 * Patch * (1.0 - 0.5 * SoftM(P)) + 0.10 * Edge) * (1.0 - 0.8 * InRut) * (bHike && !bWoods ? 0.40 + 0.45 * noise::Smooth(0.10, 0.35, P.Steep) : 1.0);
					if (Luck(1) > Share) { continue; }
					const double Large = Luck(4);
					Stone.RadiusM = bWoods ? 0.06 + 0.09 * Large : 0.05 + 0.10 * Large * Large;
					Stone.HeightM = Stone.RadiusM * (0.50 + 0.30 * Luck(5));
					Stone.Turn = 360.0 * Luck(6);
					Out.push_back(Stone);
				}
			}
		}
		if (!bScree) { return; }
		// Un passage tout en pierres : de gros blocs, et les trous remplis de plus petits.
		struct Layer { double Every, Share, Least, More, Low, High; };
		for (const Layer& L : { Layer{ 0.88, 0.80, 0.28, 0.24, 0.42, 0.62 }, Layer{ 0.38, 0.95, 0.13, 0.13, 0.45, 0.70 } })
		{
			const std::int64_t I0 = static_cast<std::int64_t>(std::floor((X0 - Around) / L.Every)) - 1, I1 = static_cast<std::int64_t>(std::floor((X0 + SizeM + Around) / L.Every)) + 1;
			const std::int64_t J0 = static_cast<std::int64_t>(std::floor((Y0 - Around) / L.Every)) - 1, J1 = static_cast<std::int64_t>(std::floor((Y0 + SizeM + Around) / L.Every)) + 1;
			const std::int64_t Salt = static_cast<std::int64_t>(L.Every * 1000.0);
			for (std::int64_t I = I0; I <= I1; ++I)
			{
				for (std::int64_t J = J0; J <= J1; ++J)
				{
					const auto Luck = [&](int K) { return noise::Lattice(I * 41 + K * 7 + Salt, J * 43 - K * 11); };
					if (Luck(1) > L.Share) { continue; }
					BedStone Stone;
					Stone.X = (static_cast<double>(I) + 0.12 + 0.76 * Luck(2)) * L.Every;
					Stone.Y = (static_cast<double>(J) + 0.12 + 0.76 * Luck(3)) * L.Every;
					if (Stone.X < X0 - Around || Stone.Y < Y0 - Around || Stone.X >= X0 + SizeM + Around || Stone.Y >= Y0 + SizeM + Around) { continue; }
					const TrailSpot P = NearPiste(Stone.X, Stone.Y);
					// Au milieu, rien que des pierres. Sur les cotes, elles se clairsement jusqu'au reste du pierrier.
					if (P.Kind != PathKind::Scree || P.Own < 0.35 + 0.5 * Luck(4) || Luck(8) < noise::Smooth(P.Half + 1.0, P.Half + 7.0, P.Off)) { continue; }
					const double Large = Luck(5);
					// Dans la remontee, les pierres sont plus petites : la pente suffit.
					Stone.RadiusM = (L.Least + L.More * Large * Large) * (1.0 - 0.38 * noise::Smooth(0.08, 0.18, P.Steep));
					Stone.HeightM = Stone.RadiusM * (L.Low + (L.High - L.Low) * Luck(6));
					Stone.Turn = 360.0 * Luck(7);
					Out.push_back(Stone);
				}
			}
		}
	}

	void World::RootsIn(double X0, double Y0, double SizeM, double Around, std::vector<Root>& Out) const
	{
		constexpr double Every = 1.5;
		const auto Along1 = [&](int Number, const TrailPoint& A, const TrailPoint& B, bool bHike)
		{
			{
				if (A.X < X0 - 12.0 || A.Y < Y0 - 12.0 || A.X > X0 + SizeM + 12.0 || A.Y > Y0 + SizeM + 12.0) { return; }
				const double Long = std::max(1.0e-3, static_cast<double>(B.S) - A.S), DX = (B.X - A.X) / Long, DY = (B.Y - A.Y) / Long;
				for (std::int64_t K = static_cast<std::int64_t>(std::ceil(A.S / Every)); K * Every < B.S; ++K)
				{
					TrailSpot P;
					P.Trail = Number;
					P.S = K * Every;
					// Par passages : sous les gros arbres, puis plus rien. Jamais la ou il n'y a pas d'arbres.
					if (Dice(P, K, 61) > (0.06 + 0.62 * noise::Smooth(0.46, 0.66, Along(P, 15.0, 61))) * (bHike ? 0.6 : 1.0)) { continue; }
					const double Off = (2.0 * Dice(P, K, 62) - 1.0) * A.Half, U = P.S - A.S + Every * (Dice(P, K, 63) - 0.5), Turn = Pi * (0.5 + 0.38 * (Dice(P, K, 64) - 0.5) + (Dice(P, K, 65) < 0.5 ? 0.0 : 1.0));
					Root One;
					One.X = A.X + DX * U - DY * Off;
					One.Y = A.Y + DY * U + DX * Off;
					if (One.X < X0 - Around || One.Y < Y0 - Around || One.X >= X0 + SizeM + Around || One.Y >= Y0 + SizeM + Around) { continue; }
					if (ForestAt(One.X, One.Y) < (bHike ? 0.35 : 0.2) || (!bHike && OwnShare(P.Trail, P.S) < 0.7) || (bHike && NearBisse(One.X, One.Y).Off < 2.6) || A.Mud > 0.3) { continue; }
					if (bHike) { const TrailSpot Road = NearRoad(One.X, One.Y); if (Road.Trail >= 0 && Road.Off < Road.Half + 1.3) { continue; } }
					One.DirX = DX * std::cos(Turn) - DY * std::sin(Turn);
					One.DirY = DX * std::sin(Turn) + DY * std::cos(Turn);
					One.Scale = 0.65 + 0.65 * Dice(P, K, 66) * Dice(P, K, 67);
					One.Shape = static_cast<int>(3.0 * Dice(P, K, 68)) % 3;
					Out.push_back(One);
				}
			}
		};
		for (size_t T = 0; T < Pistes.size(); ++T)
		{
			if (KindOf(static_cast<int>(T)) != PathKind::Forest) { continue; }
			for (size_t I = 0; I + 1 < Pistes[T].size(); ++I) { Along1(static_cast<int>(T), Pistes[T][I], Pistes[T][I + 1], false); }
		}
		for (const Segment& Part : PathsIn(X0, Y0, SizeM, Around)) { Along1(static_cast<int>(Part.Trail) + FirstPath, Paths[Part.Trail][Part.Point], Paths[Part.Trail][Part.Point + 1], true); }
	}

	void World::AddPaths()
	{
		Kinds.assign(Pistes.size(), PathKind::Track);
		struct Stop { double East, North; };
		const auto Add = [this](PathKind Kind, double Half, double Most, const std::vector<Stop>& Stops)
		{
			// Une courbe douce par tous les points, un point tous les 4 m.
			Trail Way;
			double Left = 0.0, LastX = 0.0, LastY = 0.0;
			for (size_t I = 0; I + 1 < Stops.size(); ++I)
			{
				const Stop& A = Stops[I > 0 ? I - 1 : 0];
				const Stop& B = Stops[I];
				const Stop& C = Stops[I + 1];
				const Stop& D = Stops[std::min(I + 2, Stops.size() - 1)];
				for (int K = 0; K <= 200; ++K)
				{
					const double T = K / 200.0;
					const auto At = [T](double PA, double PB, double PC, double PD) { return 0.5 * (2.0 * PB + (PC - PA) * T + (2.0 * PA - 5.0 * PB + 4.0 * PC - PD) * T * T + (3.0 * PB - PA - 3.0 * PC + PD) * T * T * T); };
					const double X = SouthOf(At(A.North, B.North, C.North, D.North)), Y = WestOf(At(A.East, B.East, C.East, D.East));
					if (!Way.empty()) { Left += std::hypot(X - LastX, Y - LastY); }
					LastX = X;
					LastY = Y;
					if (!Way.empty() && Left < 4.0) { continue; }
					Left = 0.0;
					TrailPoint P;
					P.X = static_cast<float>(X);
					P.Y = static_cast<float>(Y);
					P.Half = static_cast<float>(Half);
					Way.push_back(P);
				}
			}
			// La hauteur suit le terrain, adoucie. La ou le sentier touche une piste, il est a sa hauteur.
			const size_t Count = Way.size();
			std::vector<double> Z(Count);
			std::vector<std::uint8_t> Held(Count, 0);
			for (size_t I = 0; I < Count; ++I)
			{
				const TrailSpot Near = Nearest(Pistes, PisteCells, Way[I].X, Way[I].Y);
				Held[I] = Near.Trail >= 0 && Near.Off < Near.Half + 2.0;
				Z[I] = Held[I] ? Near.Z : PreparedM(Way[I].X, Way[I].Y);
			}
			for (int Round = 0; Round < 14; ++Round)
			{
				const std::vector<double> Old = Z;
				for (size_t I = 1; I + 1 < Count; ++I) { if (!Held[I]) { Z[I] = 0.3 * Old[I - 1] + 0.4 * Old[I] + 0.3 * Old[I + 1]; } }
			}
			for (size_t I = 1; I < Count; ++I) { if (!Held[I]) { Z[I] = std::clamp(Z[I], Z[I - 1] - 4.0 * Most, Z[I - 1] + 4.0 * Most); } }
			for (size_t I = Count - 1; I-- > 0;) { if (!Held[I]) { Z[I] = std::clamp(Z[I], Z[I + 1] - 4.0 * Most, Z[I + 1] + 4.0 * Most); } }
			for (size_t I = 0; I < Count; ++I)
			{
				Way[I].Z = static_cast<float>(Z[I]);
				if (Kind != PathKind::Scree || I < 2) { continue; }
				// Des pierres tout autour aussi, sauf sur les pistes voisines.
				const int Reach = static_cast<int>((Half + 9.0) / StepM) + 1;
				const int CX = static_cast<int>(std::lround((Way[I].X - MinX) / StepM)), CY = static_cast<int>(std::lround((Way[I].Y - MinY) / StepM));
				for (int DX = -Reach; DX <= Reach; ++DX)
				{
					for (int DY = -Reach; DY <= Reach; ++DY)
					{
						const double X = MinX + (CX + DX) * StepM, Y = MinY + (CY + DY) * StepM;
						if (std::hypot(X - Way[I].X, Y - Way[I].Y) > Half + 8.0 || Nearest(Pistes, PisteCells, X, Y).Off < 6.0) { continue; }
						Covers[static_cast<size_t>(CX + DX) * SideY + CY + DY] = static_cast<std::uint8_t>(Cover::Scree);
					}
				}
			}
			// Un sentier de foret traverse une vraie foret : la photo y montre des trouees, on les referme au bord du chemin.
			for (size_t I = 3; Kind == PathKind::Forest && I + 3 < Count; ++I)
			{
				const int CX = static_cast<int>(std::lround((Way[I].X - MinX) / MapStepM)), CY = static_cast<int>(std::lround((Way[I].Y - MinY) / MapStepM));
				for (int DX = -4; DX <= 4; ++DX)
				{
					for (int DY = -4; DY <= 4; ++DY)
					{
						const double X = MinX + (CX + DX) * MapStepM, Y = MinY + (CY + DY) * MapStepM;
						std::uint8_t& Here = Forest[static_cast<size_t>(CX + DX) * MapY + CY + DY];
						Here = std::max(Here, static_cast<std::uint8_t>(225.0 * (1.0 - noise::Smooth(14.0, 30.0, std::hypot(X - Way[I].X, Y - Way[I].Y)))));
					}
				}
			}
			Pistes.push_back(std::move(Way));
			Kinds.push_back(Kind);
			Fill(Pistes, PisteCells);
		};
		// La zone d'essai, au sud de Mission : une boucle, le pierrier du bord de la Navisence puis la foret.
		Add(PathKind::Forest, 1.6, 0.24, { { 2611819, 1115289 }, { 2611832, 1115256 }, { 2611833, 1115212 }, { 2611848, 1115168 }, { 2611856, 1115112 }, { 2611858, 1115064 }, { 2611874, 1115024 }, { 2611896, 1114994 }, { 2611914, 1114955 }, { 2611930, 1114892 }, { 2611936, 1114836 }, { 2611944, 1114766 }, { 2611968, 1114738 }, { 2611996, 1114711 }, { 2612036, 1114710 }, { 2612076, 1114730 }, { 2612090, 1114774 }, { 2612098, 1114826 }, { 2612111, 1114870 }, { 2612122, 1114918 } });
		Add(PathKind::Scree, 2.0, 0.26, { { 2611755, 1115194 }, { 2611746, 1115160 }, { 2611764, 1115112 }, { 2611766, 1115064 }, { 2611772, 1115020 }, { 2611777, 1114990 }, { 2611785, 1114976 }, { 2611796, 1114982 }, { 2611803, 1115002 }, { 2611813, 1115030 }, { 2611823, 1115058 }, { 2611834, 1115084 }, { 2611857, 1115098 } });
	}

	void World::DamLakes()
	{
		if (LakeMap.empty()) { return; }
		// Le plus grand lac est Moiry : son mur de beton le retient deja.
		std::vector<int> Cells(LakeLevels.size() + 1, 0);
		for (const std::uint8_t Lake : LakeMap) { ++Cells[Lake]; }
		Moiry = LakeLevels.empty() ? 0 : static_cast<int>(std::max_element(Cells.begin() + 1, Cells.end()) - Cells.begin());
		constexpr int Side = static_cast<int>(MapStepM / StepM);   // points de relief par carre de lac
		static_assert(Side == 2);
		// La carte marque aussi comme lac des cases de l'autre cote de la rive : l'eau y flottait dans la pente. On part du point le plus
		// profond, et on ne garde que ce qu'il atteint sans passer au-dessus de l'eau, plus un rang de cases pour la rive.
		LakeHeart.assign(LakeMap.size(), 0);
		for (int K = 1; K < static_cast<int>(Cells.size()); ++K)
		{
			if (K == Moiry) { for (size_t At = 0; At < LakeMap.size(); ++At) { LakeHeart[At] = LakeHeart[At] || LakeMap[At] == K; } continue; }
			const auto High = [&](int I, int J) { return Heights[static_cast<size_t>(I) * SideY + J]; };
			std::pair<int, int> Deepest{ -1, -1 };
			for (int I = 0; I < MapX; ++I) { for (int J = 0; J < MapY; ++J) { if (LakeMap[static_cast<size_t>(I) * MapY + J] == K && (Deepest.first < 0 || High(I * 2, J * 2) < High(Deepest.first * 2, Deepest.second * 2))) { Deepest = { I, J }; } } }
			if (Deepest.first < 0) { continue; }
			std::vector<std::pair<int, int>> Next{ Deepest };
			LakeHeart[static_cast<size_t>(Deepest.first) * MapY + Deepest.second] = 1;
			while (!Next.empty())
			{
				const auto [I, J] = Next.back();
				Next.pop_back();
				for (const auto& [A, B] : { std::pair{ 1, 0 }, std::pair{ -1, 0 }, std::pair{ 0, 1 }, std::pair{ 0, -1 } })
				{
					const int X = I + A, Y = J + B;
					if (X < 0 || Y < 0 || X >= MapX || Y >= MapY) { continue; }
					const size_t At = static_cast<size_t>(X) * MapY + Y;
					if (LakeMap[At] != K || LakeHeart[At] || High(X * 2, Y * 2) > LakeLevels[K - 1] || High(I * 2 + A, J * 2 + B) > LakeLevels[K - 1]) { continue; }
					LakeHeart[At] = 1;
					Next.push_back({ X, Y });
				}
			}
		}
		for (int I = 0; I < MapX; ++I)
		{
			for (int J = 0; J < MapY; ++J)
			{
				std::uint8_t& Lake = LakeMap[static_cast<size_t>(I) * MapY + J];
				if (Lake == 0) { continue; }
				bool Near = false;
				for (int A = std::max(0, I - 1); A <= std::min(MapX - 1, I + 1) && !Near; ++A) { for (int B = std::max(0, J - 1); B <= std::min(MapY - 1, J + 1); ++B) { Near = Near || LakeHeart[static_cast<size_t>(A) * MapY + B]; } }
				if (!Near) { Lake = 0; }
			}
		}
		constexpr int Reach = 9;
		constexpr double Crest = 6.5, Fall = 1.5;                   // largeur du replat, et pente du dos
		const auto LakeAt = [&](int I, int J) { return I < 0 || J < 0 || I >= MapX || J >= MapY ? 0 : static_cast<int>(LakeMap[static_cast<size_t>(I) * MapY + J]); };
		std::unordered_map<size_t, float> Dyke, Held;               // la digue brute, et les points juste au bord de l'eau
		for (int I = 0; I < MapX; ++I)
		{
			for (int J = 0; J < MapY; ++J)
			{
				const int Lake = LakeAt(I, J);
				if (Lake == 0 || Lake == Moiry || !LakeHeart[static_cast<size_t>(I) * MapY + J]) { continue; }
				for (int A = -1; A <= 1; ++A)
				{
					for (int B = -1; B <= 1; ++B)
					{
						if (LakeAt(I + A, J + B) == Lake && LakeAt(I + A, J) == Lake && LakeAt(I, J + B) == Lake) { continue; }
						// Le point du relief juste au bord du carre d'eau.
						const int PX = I * Side + A, PY = J * Side + B;
						if (PX < Reach || PY < Reach || PX >= SideX - Reach || PY >= SideY - Reach) { continue; }
						const double Top = LakeLevels[Lake - 1] + 0.60 + 0.35 * noise::Value(PX / 5.3, PY / 5.3);
						if (Heights[static_cast<size_t>(PX) * SideY + PY] >= LakeLevels[Lake - 1] + 0.30) { continue; }
						Held[static_cast<size_t>(PX) * SideY + PY] = LakeLevels[Lake - 1] + 0.40f;
						for (int DX = -Reach; DX <= Reach; ++DX)
						{
							for (int DY = -Reach; DY <= Reach; ++DY)
							{
								// Vers le large, on ne touche a rien : seul le bord monte.
								if ((DX || DY) && DX * A + DY * B <= 0) { continue; }
								const float High = static_cast<float>(Top - std::max(0.0, std::hypot(DX, DY) * StepM - Crest) / Fall);
								const auto [Here, New] = Dyke.try_emplace(static_cast<size_t>(PX + DX) * SideY + PY + DY, High);
								if (!New) { Here->second = std::max(Here->second, High); }
							}
						}
					}
				}
			}
		}
		// Adoucie : sinon elle garde les marches des carres d'eau. Le fond des lacs ne monte jamais.
		for (const auto& [At, High] : Dyke)
		{
			const int PX = static_cast<int>(At / SideY), PY = static_cast<int>(At % SideY);
			if (PX % Side == 0 && PY % Side == 0 && LakeAt(PX / Side, PY / Side) > 0) { continue; }
			double Total = 0.0;
			int Count = 0;
			for (int DX = -2; DX <= 2; ++DX) { for (int DY = -2; DY <= 2; ++DY) { if (const auto Near = Dyke.find(At + DX * static_cast<std::ptrdiff_t>(SideY) + DY); Near != Dyke.end()) { Total += Near->second; ++Count; } } }
			Heights[At] = std::max(Heights[At], static_cast<float>(Total / Count));
		}
		for (const auto& [At, High] : Held) { Heights[At] = std::max(Heights[At], High); }
	}

	double World::StreamZ(int River, double S, double Across, double White) const
	{
		const Trail& Way = Rivers[static_cast<size_t>(River)];
		S += 4.4 * (noise::Fbm(Across / 2.3 + 40.0, S / 9.0 + 13.0 * River, 2) - 0.48) * Smooth(0.10, 0.35, White);
		const auto Next = std::upper_bound(Way.begin() + 1, Way.end() - 1, S, [](double V, const TrailPoint& P) { return V < P.S; });
		const TrailPoint& A = *(Next - 1);
		const TrailPoint& B = *Next;
		return Lerp(A.Z, B.Z, std::clamp((S - A.S) / std::max(1.0e-6, static_cast<double>(B.S) - A.S), 0.0, 1.0));
	}

	void World::StepRivers()
	{
		constexpr double Quiet = 26.0;       // loin des bouts : l'eau y rejoint un lac ou une autre riviere
		for (size_t R = 0; R < Rivers.size(); ++R)
		{
			const Trail Old = Rivers[R];
			if (Old.size() < 12) { continue; }
			const double End = Old.back().S;
			// Calme la ou une piste passe ou longe l'eau de tres pres.
			std::vector<std::uint8_t> Calm(Old.size(), 0);
			for (size_t I = 0; I < Old.size(); ++I)
			{
				const TrailSpot Road = NearRoad(Old[I].X, Old[I].Y);
				bool Near = Road.Trail >= 0 && Road.Off < Road.Half + Old[I].Half + 3.0;
				for (const TrailPoint& F : Fords) { Near = Near || std::hypot(Old[I].X - F.X, Old[I].Y - F.Y) < 13.0; }
				if (!Near) { continue; }
				for (size_t J = I - std::min<size_t>(I, 4); J <= std::min(I + 4, Old.size() - 1); ++J) { Calm[J] = 1; }
			}
			size_t Hint = 1;
			const auto At = [&](double S)
			{
				S = std::clamp(S, 0.0, End);
				while (Hint > 1 && Old[Hint - 1].S > S) { --Hint; }
				while (Hint + 1 < Old.size() && Old[Hint].S < S) { ++Hint; }
				const TrailPoint& A = Old[Hint - 1];
				const TrailPoint& B = Old[Hint];
				const float T = static_cast<float>(std::clamp((S - A.S) / std::max(1.0e-6, static_cast<double>(B.S) - A.S), 0.0, 1.0));
				TrailPoint P = A;
				P.X = A.X + (B.X - A.X) * T; P.Y = A.Y + (B.Y - A.Y) * T; P.Z = A.Z + (B.Z - A.Z) * T; P.Half = A.Half + (B.Half - A.Half) * T;
				P.Rock = P.Mud = 0.0f;
				return P;
			};
			const auto IsCalm = [&](double S) { At(S); return Calm[Hint] || Calm[Hint - 1]; };
			const auto SlopeAt = [&](double S) { const double A = std::max(0.0, S - 10.0), B = std::min(End, S + 10.0); return std::max(0.0, (At(A).Z - At(B).Z) / std::max(1.0, B - A)); };
			Trail New;
			New.push_back(Old.front());
			const double Bottom = Old.back().Z;
			double S = 0.0, Z = Old.front().Z, Last = 0.0;   // Last : hauteur de la derniere chute
			const auto Put = [&](double Where, double Level, double White, double Pit)
			{
				TrailPoint P = At(Where);
				Z = std::max(Bottom, std::min(Z - 0.0005, Level));
				P.Z = static_cast<float>(Z);
				P.Rock = static_cast<float>(std::clamp(White, 0.0, 1.0));
				P.Mud = static_cast<float>(Pit);
				New.push_back(P);
			};
			while (S < End - 0.01)
			{
				const double Slope = SlopeAt(S + 5.0);
				const auto Dice = [&](int K) { return noise::Lattice(static_cast<std::int64_t>(S * 8.0) + K, static_cast<std::int64_t>(R) * 131 + K * 17); };
				const double Steep = Smooth(0.05, 0.50, Slope), Foam = 0.34 * Smooth(0.03, 0.22, Slope) + 0.30 * Smooth(0.28, 0.60, Slope);
				if (Slope > 0.055 && S > Quiet && S < End - Quiet && !IsCalm(S))
				{
					// Une marche : un bassin en pente douce, puis la chute.
					const double Run = 0.20 * Slope + 0.01, Drop = Lerp(0.30, 2.30, Steep) * (0.55 + 0.90 * Dice(1));
					const double Long = std::round(std::clamp(Drop / (Slope - Run), 4.0, 15.0)), Fall = Drop > 1.4 ? 2.0 : 1.0;
					// Le pied de la chute passe un peu sous l'ancien niveau, sa crete un peu au-dessus.
					const double Foot = At(S + Long).Z - 0.60 * Drop, Lip = Z - Run * (Long - Fall), High = Lip - Foot;
					if (High > 0.14 && High < 4.5 && S + Long < End - Quiet && !IsCalm(S + Long) && !IsCalm(S + 0.5 * Long))
					{
						const double From = Z, Begin = S;
						for (double X = 1.0; X <= Long + 0.01; X += 1.0)
						{
							const double Into = X - (Long - Fall), T = std::clamp(Into / Fall, 0.0, 1.0);
							const double Pit = std::min(0.9, 0.42 * Last) * std::exp(-Square((X - 1.2) / 1.6)), Boil = Smooth(0.15, 1.3, Last) * std::exp(-X / 2.2);
							const double Level = Into <= 0.0 ? From - Run * X : Lip - High * std::pow(T, 1.35);
							Put(Begin + X, Level, Into > -1.0 ? std::max(Foam, 0.30 + 0.70 * Smooth(0.15, 1.10, High)) : std::max(Foam * 0.85, Boil), Pit);
						}
						S = Begin + Long;
						Last = High;
						continue;
					}
				}
				// Sinon, l'eau court : elle rejoint l'ancien niveau.
				const double Next = std::min(End, S + 2.0);
				const double Rough = std::max(Foam * (0.4 + 1.2 * noise::Value(S / 7.0, static_cast<double>(R))), Smooth(0.15, 1.3, Last) * 0.7);
				Put(Next, At(Next).Z, IsCalm(Next) ? std::min(Rough, 0.10) : Rough, 0.0);
				S = Next;
				Last = 0.0;
			}
			New.back().Z = static_cast<float>(std::min<double>(New.back().Z, New[New.size() - 2].Z));
			// Une riviere sous un lac de retenue : sa berge reste etroite, pour ne pas entamer la digue. Bend est la largeur de la berge.
			for (TrailPoint& P : New)
			{
				double Bank = 4.0 + 1.6 * P.Half;
				const int CX = static_cast<int>((P.X - MinX) / MapStepM + 0.5), CY = static_cast<int>((P.Y - MinY) / MapStepM + 0.5);
				for (int I = std::max(0, CX - 4); I <= std::min(MapX - 1, CX + 4); ++I)
				{
					for (int J = std::max(0, CY - 4); J <= std::min(MapY - 1, CY + 4); ++J)
					{
						const int Lake = LakeMap.empty() ? 0 : LakeMap[static_cast<size_t>(I) * MapY + J];
						if (Lake == 0 || LakeLevels[Lake - 1] < P.Z + 0.3) { continue; }
						const double Away = std::hypot(std::max(0.0, std::abs(MinX + I * MapStepM - P.X) - 4.0), std::max(0.0, std::abs(MinY + J * MapStepM - P.Y) - 4.0));
						if (Away > P.Half) { Bank = std::min(Bank, std::max(1.2, Away - P.Half - 3.0)); }
					}
				}
				P.Bend = static_cast<float>(Bank);
			}
			Rivers[R] = std::move(New);
		}
		Fill(Rivers, RiverCells);
	}

	// Une piste abimee est plus etroite, et garde des flaques de boue dans ses creux plats.
	void World::WearPistes()
	{
		for (size_t T = 0; T < Pistes.size(); ++T)
		{
			const double Rough = RoughOf(static_cast<int>(T));
			Trail& Way = Pistes[T];
			for (TrailPoint& P : Way)
			{
				if (!IsPaved(static_cast<int>(T), P.S)) { continue; }
				P.Half = 1.9f;
				P.Rock = P.Mud = 0.0f;
			}
			if (Rough <= 0.0) { continue; }
			const double End = Way.back().S;
			for (size_t I = 0; I < Way.size(); ++I)
			{
				const PathKind Kind = KindOf(static_cast<int>(T));
				const double Here = Rough * noise::Smooth(15.0, 45.0, Way[I].S) * (1.0 - noise::Smooth(End - 45.0, End - 15.0, Way[I].S));
				TrailSpot Spot;
				Spot.Trail = static_cast<int>(T);
				Spot.S = Way[I].S;
				double Half = WidthM(Kind, Spot);
				// La riviere se passe toujours au large.
				for (const TrailPoint& F : Fords) { if (std::hypot(Way[I].X - F.X, Way[I].Y - F.Y) < 22.0) { Half = std::max(Half, 2.0); } }
				if (!IsPaved(static_cast<int>(T), Way[I].S)) { Way[I].Half = static_cast<float>(Lerp(Way[I].Half, Half, std::min(1.0, Here))); }
				if (I >= 3 && I + 3 < Way.size())
				{
					const TrailPoint& Back = Way[I - 3];
					const TrailPoint& Fore = Way[I + 3];
					const double InX = Way[I].X - Back.X, InY = Way[I].Y - Back.Y, OutX = Fore.X - Way[I].X, OutY = Fore.Y - Way[I].Y;
					Way[I].Bend = static_cast<float>(noise::Smooth(0.18, 0.80, std::abs(std::atan2(InX * OutY - InY * OutX, InX * OutX + InY * OutY))));
					Way[I].Steep = static_cast<float>(std::abs(Fore.Z - Back.Z) / std::max(1.0f, Fore.S - Back.S));
				}
				if (IsPaved(static_cast<int>(T), Way[I].S)) { continue; }
				if (Kind == PathKind::Scree || Here < 0.9 || I < 4 || I + 4 >= Way.size()) { continue; }
				const double Grade = std::abs(Way[I + 3].Z - Way[I - 3].Z) / std::max(1.0f, Way[I + 3].S - Way[I - 3].S);
				if (Grade < 0.05 && noise::Lattice(static_cast<std::int64_t>(I / 3), static_cast<std::int64_t>(T) * 31 + 3) < (Kind == PathKind::Forest ? 0.12 : 0.07)) { Way[I].Mud = std::max(Way[I].Mud, 0.72f); }
			}
		}
	}

	namespace
	{
		// Courbe douce entre les points d'une grille : pas de facettes.
		double Curve(const std::vector<float>& Grid, int Wide, int High, double GX, double GY)
		{
			GX = std::clamp(GX, 0.0, Wide - 1.001);
			GY = std::clamp(GY, 0.0, High - 1.001);
			const int IX = static_cast<int>(GX), IY = static_cast<int>(GY);
			const double U = GX - IX, V = GY - IY;
			const auto Weights = [](double T)
			{
				return std::array<double, 4>{ ((-0.5 * T + 1.0) * T - 0.5) * T, (1.5 * T - 2.5) * T * T + 1.0, ((-1.5 * T + 2.0) * T + 0.5) * T, (0.5 * T - 0.5) * T * T };
			};
			const auto WX = Weights(U), WY = Weights(V);
			double H = 0.0;
			for (int I = 0; I < 4; ++I)
			{
				const float* Row = &Grid[static_cast<size_t>(std::clamp(IX + I - 1, 0, Wide - 1)) * High];
				double Line = 0.0;
				for (int J = 0; J < 4; ++J) { Line += WY[J] * Row[std::clamp(IY + J - 1, 0, High - 1)]; }
				H += WX[I] * Line;
			}
			return H;
		}
	}

	double World::OutsideM(double X, double Y)
	{
		const double DX = std::max({ MinX - X, X - MaxX, 0.0 }), DY = std::max({ MinY - Y, Y - MaxY, 0.0 });
		return DX <= 0.0 ? DY : DY <= 0.0 ? DX : std::sqrt(DX * DX + DY * DY);
	}

	double World::PreparedM(double X, double Y) const
	{
		if (Heights.empty()) { return 0.0; }
		const double EX = std::clamp(X, MinX, MaxX), EY = std::clamp(Y, MinY, MaxY);
		const double Inside = Curve(Heights, SideX, SideY, (EX - MinX) / StepM, (EY - MinY) / StepM);
		const double Out = OutsideM(X, Y);
		if (Out <= 0.0 || Outer.empty()) { return Inside; }
		const auto Far = [this](double PX, double PY) { return Curve(Outer, OuterX, OuterY, (PX - OuterMinX) / OuterStepM, (PY - OuterMinY) / OuterStepM); };
		// Pres du bord, le pourtour grossier rejoint exactement le relief precis.
		const double Near = 1.0 - Smooth(0.0, 200.0, Out);
		return Far(X, Y) + (Near > 0.0 ? Near * (Inside - Far(EX, EY)) : 0.0);
	}

	Cover World::CoverAt(double X, double Y) const
	{
		if (Covers.empty()) { return Cover::Grass; }
		if (OutsideM(X, Y) > 0.0)
		{
			// Le pourtour n'a pas de photo : la pente et l'altitude decident.
			const double H = PreparedM(X, Y), Slope = std::hypot(PreparedM(X + 20.0, Y) - H, PreparedM(X, Y + 20.0) - H) / 20.0;
			const double Alt = H + GarageAltM + 160.0 * (noise::Fbm(X / 260.0, Y / 260.0, 3) - 0.5);
			if (H < SeaM + 5.0 && Slope < 0.5) { return Cover::Sand; }
			// Dans les parois, la neige ne tient que par plaques.
			if (Alt > 2830.0 && Slope < 1.0 + 1.5 * (noise::Fbm(X / 150.0 + 9.0, Y / 150.0, 3) - 0.40)) { return Cover::Snow; }
			if (Slope > 0.95) { return Cover::Rock; }
			return Alt > 2450.0 || Slope > 0.75 ? Cover::Scree : Cover::Grass;
		}
		const int IX = std::clamp(static_cast<int>(std::lround((X - MinX) / StepM)), 0, SideX - 1), IY = std::clamp(static_cast<int>(std::lround((Y - MinY) / StepM)), 0, SideY - 1);
		return static_cast<Cover>(Covers[static_cast<size_t>(IX) * SideY + IY]);
	}

	double World::Blur(const std::vector<std::uint8_t>& Map, double X, double Y) const
	{
		if (Map.empty()) { return 0.0; }
		const double GX = std::clamp((X - MinX) / MapStepM, 0.0, MapX - 1.001), GY = std::clamp((Y - MinY) / MapStepM, 0.0, MapY - 1.001);
		const int IX = static_cast<int>(GX), IY = static_cast<int>(GY);
		const auto At = [&](int I, int J) { return Map[static_cast<size_t>(IX + I) * MapY + IY + J] / 255.0; };
		return Lerp(Lerp(At(0, 0), At(0, 1), GY - IY), Lerp(At(1, 0), At(1, 1), GY - IY), GX - IX);
	}

	double World::ForestAt(double X, double Y) const
	{
		const double Out = OutsideM(X, Y);
		if (Out <= 0.0 || Forest.empty()) { return Blur(Forest, X, Y) * Smooth(7.0, 22.0, yard::Outside(X, Y)); }
		const double H = PreparedM(X, Y), Slope = std::hypot(PreparedM(X + 20.0, Y) - H, PreparedM(X, Y + 20.0) - H) / 20.0;
		if (H < SeaM + 6.0) { return 0.0; }
		const double Wild = Smooth(0.42, 0.56, noise::Fbm(X / 420.0, Y / 420.0, 3)) * (1.0 - Smooth(1950.0, 2200.0, H + GarageAltM)) * (1.0 - Smooth(0.8, 1.0, Slope));
		return Lerp(Blur(Forest, X, Y), Wild, Smooth(0.0, 150.0, Out));
	}

	double World::HeightM(double X, double Y, bool bPaths) const
	{
		const double Away = valley::Outside(X, Y);
		const double Width = Lerp(90.0, 24.0, Smooth(240.0, 312.0, X));
		const double Wild = IsLoaded() ? Smooth(0.0, Width, Away) : 0.0;
		double H = Wild < 1.0 ? valley::HeightM(X, Y) : 0.0;
		const TrailSpot Piste = bPaths ? NearPiste(X, Y) : NearRoad(X, Y);
		const bool bHike = Piste.Kind == PathKind::Hike;
		const double OnTrack = bHike ? 1.0 - Smooth(Piste.Half + 0.1, Piste.Half + 2.4, Piste.Off) : 1.0 - Smooth(Piste.Half - 0.5, Piste.Half + 4.0, Piste.Off);
		if (Wild > 0.0)
		{
			// Petites bosses que le relief prepare, trop grossier, ne peut pas contenir.
			double Small = 0.0;
			if (OnTrack < 1.0)
			{
				switch (CoverAt(X, Y))
				{
				case Cover::Concrete: break;
				case Cover::Rock: Small = 0.75 * (noise::Ridges(X / 9.0, Y / 9.0, 3) - 0.45); break;
				case Cover::Scree: Small = 0.34 * (noise::Fbm(X / 3.0, Y / 3.0, 2) - 0.5); break;
				case Cover::Sand: Small = 0.10 * (noise::Value(X / 6.0, Y / 2.2) - 0.5); break;
				case Cover::Snow: Small = 0.16 * (noise::Value(X / 7.0, Y / 7.0) - 0.5); break;
				default: Small = 0.42 * (noise::Fbm(X / 9.0, Y / 9.0, 3) - 0.5); break;
				}
			}
			const double Raw = PreparedM(X, Y) + Small * (1.0 - OnTrack) * Smooth(0.0, 12.0, yard::Outside(X, Y));
			H = Wild < 1.0 ? Lerp(H, Raw, Wild) : Raw;
			const double Show = show::Outside(X, Y);
			if (Show < show::BankM) { H *= Smooth(0.0, show::BankM, Show); }   // a plat, puis un talus
		}
		if (OnTrack > 0.0)
		{
			// Rochers : la bosse passe d'un cote a l'autre, une roue se souleve. Bourbier : un creux.
			const double Side1 = std::clamp(Piste.Across, -1.0, 1.0);
			const double Bumps = Side1 * std::sin(Piste.S * 2.0 * Pi / 4.8) * 0.15 * Piste.Rock + (Piste.Kind == PathKind::Concrete || bHike ? 0.0 : 0.03) * std::sin(Piste.S * 0.9) * std::sin(Piste.Across * 1.3 + Piste.S * 0.31);
			H = Lerp(H, (bHike ? Piste.Z - MudM * Piste.Mud : JoinedZ(X, Y, Piste)) + Bumps, OnTrack);
		}
		if (Wild > 0.0 && bPaths && !BisseCells.empty())
		{
			// Le bisse est a plat dans la pente : un replat etroit, sauf la ou il passe sous terre.
			const BisseSpot B = NearBisse(X, Y);
			if (B.Off < 4.0 && B.Open > 0.0 && (Piste.Off > Piste.Half || bHike)) { H = Lerp(H, B.Z, B.Open * (B.Down < 0.0 ? 1.0 - Smooth(0.8, 2.6, B.Off) : 1.0 - Smooth(1.6, 3.6, B.Off)) * (bHike ? 1.0 - OnTrack : 1.0)); }
		}
		if (Wild > 0.0)
		{
			TrailSpot River = Nearest(Rivers, RiverCells, X, Y);
			if (River.Trail >= 0)
			{
				if (River.Rock > 0.10) { River.Z = StreamZ(River.Trail, River.S, River.Across, River.Rock); }
				const double Half = River.Half, Bank = River.Bend > 0.0 ? River.Bend : 4.0 + 1.6 * Half;
				double Deep = 0.30 + 0.17 * Half;
				if (River.Off < Half)
				{
					for (const TrailPoint& F : Fords) { Deep = Lerp(Deep, F.Rock, 1.0 - Smooth(5.0, 13.0, std::hypot(X - F.X, Y - F.Y))); }
					Deep += River.Mud;
					H = Lerp(H, River.Z - Deep * (1.0 - std::pow(River.Off / Half, 4.0)), Wild);
				}
				else if (River.Off < Half + Bank) { const double T = (River.Off - Half) / Bank; H = Lerp(H, Lerp(River.Z, std::max(H, River.Z + 0.8), T * (2.0 - T)), Wild); }
			}
		}
		return H;
	}

	WaterSpot World::WaterAt(double X, double Y) const
	{
		WaterSpot Spot;
		const double Away = valley::Outside(X, Y);
		if (Away <= 0.0)
		{
			const double Off = std::abs(X - valley::RiverX(Y));
			if (Off >= valley::RiverHalfWidth + 5.0) { return Spot; }
			const double Turn = valley::RiverX(Y + 0.5) - valley::RiverX(Y - 0.5), Size = std::sqrt(Turn * Turn + 1.0);
			return { true, false, valley::RiverLevelM(Y), Off, valley::RiverHalfWidth, Turn / Size, 1.0 / Size };
		}
		if (IsLoaded() && PreparedM(X, Y) < SeaM + 1.5)
		{
			Spot.Found = Spot.Lake = true;
			Spot.LevelM = SeaM;
			return Spot;
		}
		const TrailSpot River = Nearest(Rivers, RiverCells, X, Y);
		if (!LakeMap.empty() && X > MinX && Y > MinY && X < MaxX && Y < MaxY)
		{
			const int Lake = LakeMap[static_cast<size_t>((X - MinX) / MapStepM + 0.5) * MapY + static_cast<size_t>((Y - MinY) / MapStepM + 0.5)];
			if (Lake > 0 && PreparedM(X, Y) < LakeLevels[Lake - 1] + 1.5)
			{
				Spot.Found = Spot.Lake = true;
				Spot.LevelM = LakeLevels[Lake - 1];
				return Spot;
			}
		}
		if (River.Trail >= 0 && River.Off < River.Half + 5.0) { return { true, false, StreamZ(River.Trail, River.S, River.Across, River.Rock), River.Off, River.Half, River.DirX, River.DirY }; }
		if (!BisseCells.empty())
		{
			const BisseSpot B = NearBisse(X, Y);
			if (B.Off < 1.6 && B.Open > 0.5) { return { true, false, B.Z - Bisse::WaterM, B.Off, Bisse::HalfM, B.DirX, B.DirY, true }; }
		}
		return Spot;
	}

	double World::BaseMoisture(double X, double Y) const
	{
		const double Away = valley::Outside(X, Y);
		const double Wild = IsLoaded() ? Smooth(0.0, 40.0, Away) : 0.0;
		double M = Wild < 1.0 ? valley::BaseMoisture(X, Y) : 0.0;
		if (Wild > 0.0) { M = Lerp(M, Blur(Wetness, X, Y) + 0.10 * (noise::Value(X / 13.0, Y / 13.0) - 0.5), Wild); }
		M = Lerp(0.18, M, Smooth(0.0, 8.0, yard::Outside(X, Y)));
		const TrailSpot Piste = NearPiste(X, Y);
		const double OnTrack = Piste.Kind == PathKind::Hike ? 1.0 - Smooth(Piste.Half, Piste.Half + 0.8, Piste.Off) : 1.0 - Smooth(2.5, 5.0, Piste.Off);
		if (OnTrack > 0.0) { M = Lerp(M, Lerp(Piste.Kind == PathKind::Forest ? 0.18 + 0.14 * Piste.Own : 0.18, 0.84, Smooth(0.15, 0.75, Piste.Mud)), OnTrack); }
		if (Away > 0.0)
		{
			const TrailSpot River = Nearest(Rivers, RiverCells, X, Y);
			M = std::max(M, 0.88 * (1.0 - Smooth(0.5, 5.0, River.Off - River.Half)));
			if (!BisseCells.empty()) { const BisseSpot B = NearBisse(X, Y); M = std::max(M, 0.88 * B.Open * (1.0 - Smooth(0.45, 0.95, B.Off))); }
		}
		return std::clamp(M, 0.0, 1.0);
	}

	Ground World::GroundAt(double X, double Y) const
	{
		const double Away = valley::Outside(X, Y);
		const TrailSpot Piste = NearPiste(X, Y);
		const Cover Here = CoverAt(X, Y);
		if (Piste.Off < Piste.Half)
		{
			if (Piste.Kind == PathKind::Scree && Piste.Own > 0.5) { return Ground::Rock; }
			if (Piste.Kind == PathKind::Concrete) { return SlabOf(Piste, X, Y).Whole > 0.5 ? Ground::Rock : Ground::Gravel; }
			if (Piste.Kind == PathKind::Forest && Piste.Own > 0.5) { return Piste.Mud > 0.45 ? Ground::Mud : Ground::Dirt; }
			if (Piste.Kind == PathKind::Hike && (Here == Cover::Grass || ForestAt(X, Y) > 0.35)) { return Ground::Dirt; }
			if (Piste.Kind == PathKind::Hike && Here == Cover::Rock) { return Ground::Rock; }
			if (Piste.Mud > 0.45) { return Ground::Mud; }
			if (Piste.Rock > 0.45) { return Ground::Rock; }
			if (Away > 60.0 && Here == Cover::Sand) { return Ground::Sand; }
			if (Away > 60.0 && Here == Cover::Snow) { return Ground::Snow; }
			return Ground::Gravel;
		}
		if (Away <= 0.0) { return valley::GroundAt(X, Y); }
		if (Piste.Kind == PathKind::Concrete && Piste.Off < Piste.Half + 0.5) { return Ground::Gravel; }
		if (yard::Outside(X, Y) <= 0.0) { return Ground::Gravel; }
		if (Away > 25.0 && IsLoaded())
		{
			switch (Here)
			{
			case Cover::Rock: case Cover::Concrete: return Ground::Rock;
			case Cover::Scree: return Ground::Gravel;
			case Cover::Sand: return Ground::Sand;
			case Cover::Snow: return Ground::Snow;
			default: break;
			}
		}
		return BaseMoisture(X, Y) > 0.6 ? Ground::Mud : Ground::Dirt;
	}

	// --- Fichier --------------------------------------------------------------

	namespace
	{
		constexpr std::uint32_t Magic = 0x324E4E41;   // ANN2

		constexpr int BlockSide = 64;
		template <typename F> void EachIn(int BX, int BY, const F& Do)
		{
			for (int X = BX; X < std::min(BX + BlockSide, World::SideX); ++X)
			{
				for (int Y = BY; Y < std::min(BY + BlockSide, World::SideY); ++Y) { Do(static_cast<size_t>(X) * World::SideY + Y); }
			}
		}

		template <typename T> void Put(std::vector<std::uint8_t>& Out, const T& Value)
		{
			const size_t At = Out.size();
			Out.resize(At + sizeof(T));
			std::memcpy(Out.data() + At, &Value, sizeof(T));
		}

		struct Reader
		{
			const std::uint8_t* At;
			size_t Left;
			bool Good = true;
			bool Bytes(void* To, size_t Count)
			{
				if (!Good || Left < Count) { Good = false; return false; }
				if (Count > 0) { std::memcpy(To, At, Count); }
				At += Count;
				Left -= Count;
				return true;
			}
			std::uint32_t Whole() { std::uint32_t V = 0; Bytes(&V, 4); return V; }
		};

		void PutTrail(std::vector<std::uint8_t>& Out, const Trail& Way)
		{
			Put(Out, static_cast<std::uint32_t>(Way.size()));
			for (const TrailPoint& P : Way) { for (const float V : { P.X, P.Y, P.Z, P.Rock, P.Mud, P.Half }) { Put(Out, V); } }
		}

		bool GetTrail(Reader& In, Trail& Way)
		{
			const std::uint32_t Count = In.Whole();
			if (!In.Good || Count > In.Left / 24) { return false; }
			Way.resize(Count);
			for (TrailPoint& P : Way) { for (float* V : { &P.X, &P.Y, &P.Z, &P.Rock, &P.Mud, &P.Half }) { In.Bytes(V, 4); } }
			return In.Good;
		}
	}

	std::vector<std::uint8_t> World::Save() const
	{
		std::vector<std::uint8_t> Out;
		Put(Out, Magic);
		Put(Out, static_cast<std::uint32_t>(SideX));
		Put(Out, static_cast<std::uint32_t>(SideY));
		// Par blocs de 64 x 64 points, chacun avec son point bas et son pas : quelques millimetres de precision.
		for (int BX = 0; BX < SideX; BX += BlockSide)
		{
			for (int BY = 0; BY < SideY; BY += BlockSide)
			{
				float Low = 1.0e9f, High = -1.0e9f;
				EachIn(BX, BY, [&](size_t At) { Low = std::min(Low, Heights[At]); High = std::max(High, Heights[At]); });
				const float Step = std::max((High - Low) / 65535.0f, 1.0e-6f);
				Put(Out, Low);
				Put(Out, Step);
				EachIn(BX, BY, [&](size_t At) { Put(Out, static_cast<std::uint16_t>(std::clamp((Heights[At] - Low) / Step + 0.5f, 0.0f, 65535.0f))); });
			}
		}
		for (const float H : Outer) { Put(Out, static_cast<std::uint16_t>(std::clamp((H + 600.0f) * 12.0f + 0.5f, 0.0f, 65535.0f))); }
		Out.insert(Out.end(), Covers.begin(), Covers.end());
		Out.insert(Out.end(), Forest.begin(), Forest.end());
		Out.insert(Out.end(), Wetness.begin(), Wetness.end());
		Out.insert(Out.end(), LakeMap.begin(), LakeMap.end());
		Put(Out, static_cast<std::uint32_t>(LakeLevels.size()));
		for (const float Level : LakeLevels) { Put(Out, Level); }
		for (const std::vector<Trail>* Set : { &Pistes, &Rivers })
		{
			// Les sentiers sont traces au chargement : ils ne vont pas dans le fichier.
			std::vector<const Trail*> Kept;
			for (size_t T = 0; T < Set->size(); ++T) { if (Set != &Pistes || KindOf(static_cast<int>(T)) == PathKind::Track) { Kept.push_back(&(*Set)[T]); } }
			Put(Out, static_cast<std::uint32_t>(Kept.size()));
			for (const Trail* Way : Kept) { PutTrail(Out, *Way); }
		}
		PutTrail(Out, Fords);
		return Out;
	}

	bool World::Load(const std::uint8_t* Data, size_t Size)
	{
		World Fresh;
		Reader In{ Data, Size };
		if (In.Whole() != Magic || In.Whole() != static_cast<std::uint32_t>(SideX) || In.Whole() != static_cast<std::uint32_t>(SideY)) { return false; }
		constexpr size_t All = static_cast<size_t>(SideX) * SideY, Half = static_cast<size_t>(MapX) * MapY;
		if (In.Left < All * 2) { return false; }
		Fresh.Heights.resize(All);
		std::uint16_t Packed[BlockSide * BlockSide];
		for (int BX = 0; BX < SideX; BX += BlockSide)
		{
			for (int BY = 0; BY < SideY; BY += BlockSide)
			{
				float Low = 0.0f, Step = 0.0f;
				In.Bytes(&Low, 4);
				In.Bytes(&Step, 4);
				size_t Count = 0;
				EachIn(BX, BY, [&Count](size_t) { ++Count; });
				if (!In.Bytes(Packed, Count * 2)) { return false; }
				Count = 0;
				EachIn(BX, BY, [&](size_t At) { Fresh.Heights[At] = Low + Step * Packed[Count++]; });
			}
		}
		std::vector<std::uint16_t> Far(static_cast<size_t>(OuterX) * OuterY);
		if (!In.Bytes(Far.data(), Far.size() * 2)) { return false; }
		Fresh.Outer.resize(Far.size());
		for (size_t I = 0; I < Far.size(); ++I) { Fresh.Outer[I] = Far[I] / 12.0f - 600.0f; }
		Fresh.Covers.resize(All);
		Fresh.Forest.resize(Half);
		Fresh.Wetness.resize(Half);
		Fresh.LakeMap.resize(Half);
		In.Bytes(Fresh.Covers.data(), All);
		In.Bytes(Fresh.Forest.data(), Half);
		In.Bytes(Fresh.Wetness.data(), Half);
		In.Bytes(Fresh.LakeMap.data(), Half);
		Fresh.LakeLevels.resize(std::min<std::uint32_t>(In.Whole(), 255));
		for (float& Level : Fresh.LakeLevels) { In.Bytes(&Level, 4); }
		for (const std::uint8_t Lake : Fresh.LakeMap) { if (Lake > Fresh.LakeLevels.size()) { return false; } }
		for (std::vector<Trail>* Set : { &Fresh.Pistes, &Fresh.Rivers })
		{
			const std::uint32_t Count = In.Whole();
			if (!In.Good || Count > 1000) { return false; }
			Set->resize(Count);
			for (Trail& Way : *Set) { if (!GetTrail(In, Way)) { return false; } }
		}
		if (!GetTrail(In, Fresh.Fords) || In.Left != 0) { return false; }
		std::uint32_t H = 2166136261u;
		for (size_t I = 0; I < Size; ++I) { H = (H ^ Data[I]) * 16777619u; }
		Fresh.Sum = H;
		Fresh.DamLakes();
		Fresh.Index();
		Fresh.AddPaths();
		Fresh.PavePistes();
		Fresh.WearPistes();
		Fresh.StepRivers();
		*this = std::move(Fresh);
		return true;
	}

	bool World::LoadPaths(const std::uint8_t* Data, size_t Size, const std::vector<std::array<double, 3>>& Keep)
	{
		Reader In{ Data, Size };
		constexpr std::uint32_t Mark = 0x31454843;   // CHE1
		if (!IsLoaded() || In.Whole() != Mark) { return false; }
		const auto Real = [&In] { float V = 0.0f; In.Bytes(&V, 4); return V; };
		const auto Small = [&In] { std::uint16_t V = 0; In.Bytes(&V, 2); return V; };
		const auto Byte = [&In] { std::uint8_t V = 0; In.Bytes(&V, 1); return V; };
		const auto Clear = [&Keep](const TrailPoint& P) { for (const auto& One : Keep) { if (std::hypot(P.X - One[0], P.Y - One[1]) < One[2]) { return true; } } return false; };
		std::vector<Trail> Ways;
		std::vector<Bisse> Canals;
		const std::uint32_t Count = In.Whole();
		if (!In.Good || Count > 100000) { return false; }
		Ways.reserve(Count);
		for (std::uint32_t T = 0; T < Count; ++T)
		{
			// A peu pres la largeur de la jeep (1,65 m d'un pneu a l'autre), ou un peu moins.
			constexpr float Halves[] = { 0.75f, 0.90f, 1.20f };
			const float Half = Halves[std::min<int>(Byte(), 2)];
			const int Points = Small();
			if (!In.Good || In.Left < static_cast<size_t>(Points) * 12) { return false; }
			Trail Way(static_cast<size_t>(Points));
			for (TrailPoint& P : Way) { P.X = Real(); P.Y = Real(); P.Z = Real(); P.Half = Half; }
			for (size_t I = 0; I < Way.size(); ++I)
			{
				const TrailPoint& A = Way[I > 0 ? I - 1 : 0];
				const TrailPoint& B = Way[std::min(I + 1, Way.size() - 1)];
				Way[I].Steep = std::abs(B.Z - A.Z) / std::max(1.0f, std::hypot(B.X - A.X, B.Y - A.Y));
			}
			// Coupe la ou il traverserait un chalet.
			Trail Part;
			for (const TrailPoint& P : Way)
			{
				const TrailSpot Road = NearRoad(P.X, P.Y);
				// Tools/PathPrep.cpp l'a deja coupe au ras des routes.
				if (!Clear(P) && (Road.Trail < 0 || Road.Off > Road.Half)) { Part.push_back(P); continue; }
				if (Part.size() > 1) { Ways.push_back(Part); }
				Part.clear();
			}
			if (Part.size() > 1) { Ways.push_back(std::move(Part)); }
		}
		const std::uint32_t Channels = In.Whole();
		if (!In.Good || Channels > 10000) { return false; }
		for (std::uint32_t T = 0; T < Channels; ++T)
		{
			Bisse One;
			One.Name.resize(Byte());
			In.Bytes(One.Name.data(), One.Name.size());
			const int Points = Small();
			if (!In.Good || In.Left < static_cast<size_t>(Points) * 13) { return false; }
			One.Way.resize(static_cast<size_t>(Points));
			One.Path.resize(static_cast<size_t>(Points));
			for (size_t I = 0; I < One.Way.size(); ++I)
			{
				TrailPoint& P = One.Way[I];
				P.X = Real(); P.Y = Real(); P.Z = Real(); P.Half = static_cast<float>(Bisse::HalfM);
				const std::uint8_t Notes = Byte();
				P.Rock = (Notes & 1) ? 1.0f : -1.0f;
				P.Mud = (Notes & 2) && !Clear(P) ? 1.0f : 0.0f;
				One.Path[I] = (Notes & 4) != 0;
			}
			Canals.push_back(std::move(One));
		}
		if (!In.Good || In.Left != 0) { return false; }
		std::uint32_t H = 2166136261u;
		for (size_t I = 0; I < Size; ++I) { H = (H ^ Data[I]) * 16777619u; }
		PathSum = H;
		Paths = std::move(Ways);
		Bisses = std::move(Canals);
		BisseWays.clear();
		for (const Bisse& One : Bisses) { BisseWays.push_back(One.Way); }
		Fill(Paths, PathCells, PathReachM);
		Fill(BisseWays, BisseCells, BisseReachM);
		for (size_t T = 0; T < Bisses.size(); ++T) { Bisses[T].Way = BisseWays[T]; }
		return true;
	}
}
