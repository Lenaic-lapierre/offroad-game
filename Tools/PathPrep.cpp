// Prepare les vrais sentiers et les bisses du val d'Anniviers : Monde/chemins.bin.
// Entree : Intermediate/Monde/chemins.txt (Tools/chemins-en-texte.pl) et la carte, Monde/anniviers.bin.
// Un bisse suit la pente vers le bas. Cote vallee : la bosse, puis le sentier. Cote montagne : le talus.
#include "OffroadSim/World.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>
using namespace offroad;

namespace
{
	struct Pt { double X = 0.0, Y = 0.0; };
	struct Line { std::string Kind, Name; int Cover = 0; std::vector<Pt> P; };
	struct Way { int Kind = 0; std::vector<Pt> P; std::vector<double> Z, Tied; };
	struct Canal { std::string Name; std::vector<Pt> P; std::vector<double> Z; std::vector<int> Side; std::vector<char> Open, Path; };

	double Far(const Pt& A, const Pt& B) { return std::hypot(A.X - B.X, A.Y - B.Y); }

	std::vector<Pt> Even(const std::vector<Pt>& In, double Step)
	{
		std::vector<Pt> Out;
		double Long = 0.0;
		for (size_t I = 1; I < In.size(); ++I) { Long += Far(In[I - 1], In[I]); }
		if (Long < 1.0) { return Out; }
		const int Count = std::max(1, static_cast<int>(std::lround(Long / Step)));
		const double Each = Long / Count;
		Out.push_back(In[0]);
		double Done = 0.0;
		for (size_t I = 1; I < In.size(); ++I)
		{
			const double L = Far(In[I - 1], In[I]);
			while (L > 0.0 && Out.size() * Each <= Done + L + 1.0e-6 && static_cast<int>(Out.size()) < Count) { const double T = (Out.size() * Each - Done) / L; Out.push_back({ In[I - 1].X + (In[I].X - In[I - 1].X) * T, In[I - 1].Y + (In[I].Y - In[I - 1].Y) * T }); }
			Done += L;
		}
		Out.push_back(In.back());
		return Out;
	}
	void Soften(std::vector<Pt>& P)
	{
		const std::vector<Pt> O = P;
		for (size_t I = 1; I + 1 < P.size(); ++I) { P[I] = { 0.2 * O[I - 1].X + 0.6 * O[I].X + 0.2 * O[I + 1].X, 0.2 * O[I - 1].Y + 0.6 * O[I].Y + 0.2 * O[I + 1].Y }; }
	}

	// Des points ranges par cases, pour trouver le plus proche.
	struct Bins
	{
		double Size; struct Item { Pt P; int A, B; };
		std::unordered_map<long long, std::vector<Item>> Map;
		explicit Bins(double InSize) : Size(InSize) {}
		long long Key(int I, int J) const { return static_cast<long long>(I) * 1000003 + J; }
		void Add(const Pt& P, int A, int B) { Map[Key(static_cast<int>(std::floor(P.X / Size)), static_cast<int>(std::floor(P.Y / Size)))].push_back({ P, A, B }); }
		const Item* Near(const Pt& P, double& Away) const
		{
			const int I = static_cast<int>(std::floor(P.X / Size)), J = static_cast<int>(std::floor(P.Y / Size));
			const Item* Best = nullptr;
			for (int DI = -1; DI <= 1; ++DI) { for (int DJ = -1; DJ <= 1; ++DJ) { const auto Found = Map.find(Key(I + DI, J + DJ)); if (Found == Map.end()) { continue; } for (const Item& One : Found->second) { const double D = Far(P, One.P); if (D < Away) { Away = D; Best = &One; } } } }
			return Best;
		}
	};

	World& Map = World::Get();

	bool Allowed(const Pt& P)
	{
		if (P.X < World::MinX + 40.0 || P.Y < World::MinY + 40.0 || P.X > World::MaxX - 40.0 || P.Y > World::MaxY - 40.0) { return false; }
		if (yard::Outside(P.X, P.Y) < 8.0 || Map.CoverAt(P.X, P.Y) == Cover::Concrete) { return false; }
		const WaterSpot Water = Map.WaterAt(P.X, P.Y);
		return !(Water.Found && Water.Lake);
	}
	// Coupe un trace la ou il sort de la carte ou traverse un lac.
	std::vector<std::vector<Pt>> Pieces(const std::vector<Pt>& In, double Step, size_t Least)
	{
		std::vector<std::vector<Pt>> Out;
		std::vector<Pt> Now;
		for (const Pt& P : Even(In, Step)) { if (Allowed(P)) { Now.push_back(P); continue; } if (Now.size() >= Least) { Out.push_back(Now); } Now.clear(); }
		if (Now.size() >= Least) { Out.push_back(Now); }
		return Out;
	}

	// --- Le reseau : carrefours, routes, culs-de-sac -------------------------------
	// Un sentier qui part de rien et s'arrete au bout de quelques metres ne sert a personne. Un cul-de-sac est permis,
	// s'il part de quelque part et s'il est assez long pour etre une promenade.
	constexpr double LeastDeadEndM = 60.0, LeastAloneM = 500.0, JoinM = 5.0;

	bool OnRoad(const Pt& P, double More = 0.2)
	{
		const TrailSpot Road = Map.NearRoad(P.X, P.Y);
		return Road.Trail >= 0 && Road.Off < Road.Half + More;
	}

	struct Net
	{
		struct Edge { size_t Way = 0, From = 0, To = 0; int A = 0, B = 0; double Long = 0.0, Tied = 0.0; bool Kept = true; };
		std::vector<Edge> Edges;
		std::vector<std::vector<int>> At;      // les troncons de chaque noeud
		std::vector<char> Anchor;              // une route, un bisse ou le bord de la carte : pas un cul-de-sac

		explicit Net(const std::vector<Way>& Ways)
		{
			Bins All(JoinM);
			for (size_t W = 0; W < Ways.size(); ++W) { for (size_t I = 0; I < Ways[W].P.size(); ++I) { All.Add(Ways[W].P[I], static_cast<int>(W), static_cast<int>(I)); } }
			// Ou chaque sentier est coupe en troncons : ses deux bouts, et partout ou un autre vient s'y attacher.
			std::vector<std::vector<int>> Cuts(Ways.size());
			std::map<std::pair<int, int>, std::pair<int, int>> Meets;
			for (size_t W = 0; W < Ways.size(); ++W)
			{
				const int Last = static_cast<int>(Ways[W].P.size()) - 1;
				for (const int I : { 0, Last })
				{
					Cuts[W].push_back(I);
					const Pt& P = Ways[W].P[I];
					const int CI = static_cast<int>(std::floor(P.X / JoinM)), CJ = static_cast<int>(std::floor(P.Y / JoinM));
					double Best = JoinM;
					std::pair<int, int> Other{ -1, -1 };
					for (int DI = -1; DI <= 1; ++DI) { for (int DJ = -1; DJ <= 1; ++DJ)
					{
						const auto Found = All.Map.find(All.Key(CI + DI, CJ + DJ));
						if (Found == All.Map.end()) { continue; }
						for (const Bins::Item& One : Found->second) { const double D = Far(One.P, P); if (One.A != static_cast<int>(W) && D < Best) { Best = D; Other = { One.A, One.B }; } }
					} }
					if (Other.first >= 0) { Cuts[Other.first].push_back(Other.second); Meets[{ static_cast<int>(W), I }] = Other; }
				}
			}
			// Un numero par endroit, en reunissant ceux qui se touchent.
			std::map<std::pair<int, int>, int> Number;
			std::vector<int> Same;
			const auto Of = [&](int W, int I) { const auto [It, bNew] = Number.try_emplace({ W, I }, static_cast<int>(Same.size())); if (bNew) { Same.push_back(It->second); } return It->second; };
			const auto Root = [&](int N) { while (Same[N] != N) { N = Same[N]; } return N; };
			for (const auto& [From, To] : Meets) { const int A = Root(Of(From.first, From.second)), B = Root(Of(To.first, To.second)); Same[A] = B; }
			for (size_t W = 0; W < Ways.size(); ++W)
			{
				std::vector<int>& C = Cuts[W];
				std::sort(C.begin(), C.end());
				C.erase(std::unique(C.begin(), C.end()), C.end());
				for (size_t K = 0; K + 1 < C.size(); ++K)
				{
					Edge One;
					One.Way = W; One.From = static_cast<size_t>(C[K]); One.To = static_cast<size_t>(C[K + 1]);
					One.A = Of(static_cast<int>(W), C[K]); One.B = Of(static_cast<int>(W), C[K + 1]);
					for (size_t I = One.From; I < One.To; ++I) { const double L = Far(Ways[W].P[I], Ways[W].P[I + 1]); One.Long += L; One.Tied += Ways[W].Tied[I] > 0.5 ? L : 0.0; }
					Edges.push_back(One);
				}
			}
			for (Edge& One : Edges) { One.A = Root(One.A); One.B = Root(One.B); }
			At.resize(Same.size());
			Anchor.assign(Same.size(), 0);
			for (size_t E = 0; E < Edges.size(); ++E) { At[Edges[E].A].push_back(static_cast<int>(E)); At[Edges[E].B].push_back(static_cast<int>(E)); }
			for (const auto& [Where, N] : Number)
			{
				const Pt& P = Ways[Where.first].P[Where.second];
				const bool bEdge = P.X < World::MinX + 60.0 || P.Y < World::MinY + 60.0 || P.X > World::MaxX - 60.0 || P.Y > World::MaxY - 60.0;
				if (bEdge || OnRoad(P, 1.5) || Ways[Where.first].Tied[Where.second] > 0.5) { Anchor[Root(N)] = 1; }
			}
		}
		int Degree(int N) const { int D = 0; for (const int E : At[N]) { D += Edges[E].Kept ? 1 : 0; } return D; }

		// Les culs-de-sac trop courts et les bouts isoles. bCut : les enleve, jusqu'a ce qu'il n'en reste plus.
		int Stubs(bool bCut, double& Metres)
		{
			int Found = 0;
			for (bool bMore = true; bMore;)
			{
				bMore = false;
				for (size_t N = 0; N < At.size(); ++N)
				{
					if (Anchor[N] || Degree(static_cast<int>(N)) != 1) { continue; }
					// Depuis le bout libre, jusqu'au premier carrefour ou a la premiere route.
					std::vector<int> Chain;
					double Long = 0.0, Tied = 0.0;
					int Here = static_cast<int>(N), Before = -1;
					while (true)
					{
						int Next = -1;
						for (const int E : At[Here]) { if (Edges[E].Kept && E != Before) { Next = E; break; } }
						if (Next < 0 || std::find(Chain.begin(), Chain.end(), Next) != Chain.end()) { break; }
						Chain.push_back(Next);
						Long += Edges[Next].Long; Tied += Edges[Next].Tied;
						Here = Edges[Next].A == Here ? Edges[Next].B : Edges[Next].A;
						Before = Next;
						if (Anchor[Here] || Degree(Here) != 2 || Long > LeastAloneM) { break; }
					}
					if (Long >= LeastDeadEndM || Tied > 0.5 * Long) { continue; }
					++Found; Metres += Long;
					if (bCut) { for (const int E : Chain) { Edges[E].Kept = false; } bMore = true; }
				}
			}
			// Les morceaux que rien ne relie a une route.
			std::vector<char> Seen(At.size(), 0);
			for (size_t N = 0; N < At.size(); ++N)
			{
				if (Seen[N] || Degree(static_cast<int>(N)) == 0) { continue; }
				std::vector<int> Queue{ static_cast<int>(N) }, Group;
				Seen[N] = 1;
				bool bHeld = false;
				double Long = 0.0;
				for (size_t Q = 0; Q < Queue.size(); ++Q)
				{
					bHeld |= Anchor[Queue[Q]] != 0;
					for (const int E : At[Queue[Q]])
					{
						if (!Edges[E].Kept) { continue; }
						Long += 0.5 * Edges[E].Long;
						Group.push_back(E);
						for (const int Other : { Edges[E].A, Edges[E].B }) { if (!Seen[Other]) { Seen[Other] = 1; Queue.push_back(Other); } }
					}
				}
				if (bHeld || Long >= LeastAloneM) { continue; }
				++Found; Metres += Long;
				if (bCut) { for (const int E : Group) { Edges[E].Kept = false; } }
			}
			return Found;
		}
	};

	// Coupe chaque sentier au ras des routes : il les rejoint, sans passer dessus.
	std::vector<Way> MeetRoads(const std::vector<Way>& Ways)
	{
		std::vector<Way> Out;
		for (const Way& One : Ways)
		{
			Way Part;
			Part.Kind = One.Kind;
			const auto Add = [&](const Pt& P, double Z, double Tied) { Part.P.push_back(P); Part.Z.push_back(Z); Part.Tied.push_back(Tied); };
			const auto Close = [&] { if (Part.P.size() > 1) { Out.push_back(Part); } Part.P.clear(); Part.Z.clear(); Part.Tied.clear(); };
			// Un pas de 1 m : une route etroite entre deux points de 4 m se voit aussi.
			for (size_t I = 0; I < One.P.size(); ++I)
			{
				const bool bIn = OnRoad(One.P[I]);
				if (!bIn) { Add(One.P[I], One.Z[I], One.Tied[I]); }
				if (I + 1 == One.P.size()) { break; }
				const auto Mix = [&](double T) { return Pt{ One.P[I].X + (One.P[I + 1].X - One.P[I].X) * T, One.P[I].Y + (One.P[I + 1].Y - One.P[I].Y) * T }; };
				const int Steps = std::max(1, static_cast<int>(std::ceil(Far(One.P[I], One.P[I + 1]))));
				bool bWas = bIn;
				for (int K = 1; K <= Steps; ++K)
				{
					const bool bNow = OnRoad(Mix(static_cast<double>(K) / Steps));
					if (bNow == bWas) { continue; }
					double Low = static_cast<double>(K - 1) / Steps, High = static_cast<double>(K) / Steps;
					for (int Round = 0; Round < 12; ++Round) { const double T = 0.5 * (Low + High); (OnRoad(Mix(T)) == bWas ? Low : High) = T; }
					const double T = bNow ? Low : High;
					const Pt Edge = Mix(T);
					if (Part.P.empty() || Far(Part.P.back(), Edge) > 0.4) { Add(Edge, One.Z[I] + (One.Z[I + 1] - One.Z[I]) * T, One.Tied[I] + (One.Tied[I + 1] - One.Tied[I]) * T); }
					if (bNow) { Close(); }
					bWas = bNow;
				}
			}
			Close();
		}
		return Out;
	}

	template <typename T> void Put(std::vector<std::uint8_t>& Out, const T& V)
 { const size_t At = Out.size(); Out.resize(At + sizeof(T)); std::memcpy(Out.data() + At, &V, sizeof(T)); }
}

int main()
{
	{
		std::ifstream In("Monde/anniviers.bin", std::ios::binary);
		const std::vector<std::uint8_t> Data((std::istreambuf_iterator<char>(In)), {});
		if (!Map.Load(Data.data(), Data.size())) { std::printf("carte illisible\n"); return 1; }
	}
	std::vector<Line> Lines;
	{
		std::ifstream In("Intermediate/Monde/chemins.txt");
		for (std::string Row; std::getline(In, Row);)
		{
			std::stringstream Cells(Row);
			Line L;
			std::string Cover, Pair;
			std::getline(Cells, L.Kind, ';'); std::getline(Cells, Cover, ';'); std::getline(Cells, L.Name, ';');
			L.Cover = std::atoi(Cover.c_str());
			while (std::getline(Cells, Pair, ';')) { std::stringstream Two(Pair); double E = 0.0, N = 0.0; if (Two >> E >> N) { L.P.push_back({ World::SouthOf(N), World::WestOf(E) }); } }
			if (L.P.size() > 1) { Lines.push_back(std::move(L)); }
		}
	}
	if (Lines.empty()) { std::printf("Intermediate/Monde/chemins.txt absent : sh Tools/make-chemins.sh\n"); return 1; }

	// --- Les bisses : morceaux du meme nom mis bout a bout ------------------------
	std::vector<Canal> Bisses;
	{
		std::vector<Line> Parts;
		for (const Line& L : Lines) { if (L.Kind == "B") { Parts.push_back(L); } }
		for (bool Again = true; Again;)
		{
			Again = false;
			for (size_t A = 0; A < Parts.size() && !Again; ++A)
			{
				for (size_t B = 0; B < Parts.size() && !Again; ++B)
				{
					if (A == B || Parts[A].Name != Parts[B].Name) { continue; }
					for (int Turn = 0; Turn < 4 && !Again; ++Turn)
					{
						std::vector<Pt> P = Parts[A].P, Q = Parts[B].P;
						if (Turn & 1) { std::reverse(P.begin(), P.end()); }
						if (Turn & 2) { std::reverse(Q.begin(), Q.end()); }
						if (Far(P.back(), Q.front()) > 2.5) { continue; }
						P.insert(P.end(), Q.begin() + 1, Q.end());
						Parts[A].P = P;
						Parts.erase(Parts.begin() + static_cast<std::ptrdiff_t>(B));
						Again = true;
					}
				}
			}
		}
		for (const Line& L : Parts)
		{
			for (std::vector<Pt>& P : Pieces(L.P, 2.5, 12))
			{
				Canal One;
				One.Name = L.Name;
				Soften(P);
				if (Map.PreparedM(P.front().X, P.front().Y) < Map.PreparedM(P.back().X, P.back().Y)) { std::reverse(P.begin(), P.end()); }
				One.P = P;
				Bisses.push_back(One);
			}
		}
	}
	double WorstDig = 0.0, BisseKm = 0.0, PipeM = 0.0;
	Bins OnBisse(16.0);
	for (size_t B = 0; B < Bisses.size(); ++B)
	{
		Canal& One = Bisses[B];
		const int Count = static_cast<int>(One.P.size());
		std::vector<double> Ground(Count);
		for (int I = 0; I < Count; ++I) { Ground[I] = Map.PreparedM(One.P[I].X, One.P[I].Y); }
		std::vector<double> Z = Ground;
		for (int Round = 0; Round < 24; ++Round) { const std::vector<double> O = Z; for (int I = 1; I + 1 < Count; ++I) { Z[I] = 0.3 * O[I - 1] + 0.4 * O[I] + 0.3 * O[I + 1]; } }
		// L'eau ne remonte jamais.
		std::vector<double> Low = Z, High = Z;
		for (int I = 1; I < Count; ++I) { Low[I] = std::min(Low[I], Low[I - 1]); }
		for (int I = Count - 1; I-- > 0;) { High[I] = std::max(High[I], High[I + 1]); }
		for (int I = 0; I < Count; ++I) { Z[I] = 0.5 * (Low[I] + High[I]); }
		One.Z = Z;
		One.Side.assign(Count, 1);
		One.Open.assign(Count, 1);
		One.Path.assign(Count, 0);
		std::vector<double> Fall(Count);
		double All = 0.0;
		const auto Normal = [&](int I) { const Pt& A = One.P[std::max(0, I - 1)]; const Pt& C = One.P[std::min(Count - 1, I + 1)]; const double L = std::max(1.0e-6, Far(A, C)); return Pt{ -(C.Y - A.Y) / L, (C.X - A.X) / L }; };
		for (int I = 0; I < Count; ++I) { const Pt N = Normal(I); Fall[I] = (Map.PreparedM(One.P[I].X - 5.0 * N.X, One.P[I].Y - 5.0 * N.Y) - Map.PreparedM(One.P[I].X + 5.0 * N.X, One.P[I].Y + 5.0 * N.Y)) / 10.0; All += Fall[I]; }
		int Side = All >= 0.0 ? 1 : -1;
		for (int I = 0; I < Count; ++I)
		{
			double Mean = 0.0; int N = 0;
			for (int J = std::max(0, I - 10); J <= std::min(Count - 1, I + 10); ++J) { Mean += Fall[J]; ++N; }
			Mean /= N;
			if (Mean * Side < -0.15) { Side = -Side; for (int J = std::max(0, I - 2); J <= std::min(Count - 1, I + 2); ++J) { One.Open[J] = 0; } }
			One.Side[I] = Side;
		}
		for (int I = 0; I < Count; ++I)
		{
			const double Dig = std::abs(Z[I] - Ground[I]);
			if (Dig > 2.5) { One.Open[I] = 0; One.Z[I] = Ground[I]; }   // une bosse ou un creux du terrain : le bisse passe dans un tuyau
			else { WorstDig = std::max(WorstDig, Dig); }
			const TrailSpot Road = Map.NearPiste(One.P[I].X, One.P[I].Y), River = Map.NearRiver(One.P[I].X, One.P[I].Y);
			if (Road.Off < Road.Half + 1.4 || River.Off < River.Half + 1.6) { One.Open[I] = 0; }
			OnBisse.Add(One.P[I], static_cast<int>(B), I);
		}
		BisseKm += 0.0025 * Count;
	}

	// --- Les sentiers -------------------------------------------------------------
	Bins Hiked(8.0);
	for (const Line& L : Lines) { if (L.Kind == "W") { for (const Pt& P : Even(L.P, 3.0)) { Hiked.Add(P, 0, 0); } } }
	std::vector<Way> Ways;
	double Km[3] = {}, TiedKm = 0.0;
	for (const Line& L : Lines)
	{
		int Kind = L.Kind == "S1" ? 0 : L.Kind == "S2" ? 1 : L.Kind == "R" ? 2 : -1;
		if (Kind < 0) { continue; }
		if (Kind == 2 && L.Cover == 100)
		{
			// Une vraie route en dur : gardee seulement si un itineraire de randonnee l'emprunte. Sinon le reseau serait coupe.
			int On = 0, Of = 0;
			for (const Pt& P : Even(L.P, 6.0)) { double Away = 5.0; On += Hiked.Near(P, Away) ? 1 : 0; ++Of; }
			if (On < 0.7 * Of) { continue; }
		}
		for (std::vector<Pt>& P : Pieces(L.P, 4.0, 2))
		{
			Soften(P);
			Way One;
			One.Kind = Kind;
			const int Count = static_cast<int>(P.size());
			std::vector<double> Tied(Count, 0.0), Level(Count, 0.0);
			std::vector<Pt> Beside(Count);
			std::vector<const Bins::Item*> Which(Count, nullptr);
			for (int I = 0; I < Count; ++I)
			{
				double Away = 14.0;
				const Bins::Item* Near = OnBisse.Near(P[I], Away);
				if (!Near) { continue; }
				const Canal& B = Bisses[Near->A];
				const int K = Near->B, Last = static_cast<int>(B.P.size()) - 1;
				const Pt& U = B.P[std::max(0, K - 1)]; const Pt& V = B.P[std::min(Last, K + 1)];
				const Pt& F = P[std::max(0, I - 1)]; const Pt& G = P[std::min(Count - 1, I + 1)];
				const double LB = std::max(1.0e-6, Far(U, V)), LW = std::max(1.0e-6, Far(F, G)), DX = (V.X - U.X) / LB, DY = (V.Y - U.Y) / LB;
				if (std::abs(DX * (G.X - F.X) + DY * (G.Y - F.Y)) / LW < 0.75) { continue; }
				const double T = (P[I].X - B.P[K].X) * DX + (P[I].Y - B.P[K].Y) * DY;
				if ((K == 0 && T < -2.0) || (K == Last && T > 2.0)) { continue; }
				Tied[I] = 1.0 - noise::Smooth(7.0, 13.0, Away);
				Beside[I] = { B.P[K].X + DX * T - DY * B.Side[K] * 2.45, B.P[K].Y + DY * T + DX * B.Side[K] * 2.45 };
				Level[I] = B.Z[K];
				Which[I] = Near;
			}
			// Un sentier qui ne fait que croiser le bisse n'est pas deplace.
			for (int I = 0; I < Count;)
			{
				if (Tied[I] <= 0.0) { ++I; continue; }
				int J = I; double Most = 0.0;
				while (J < Count && Tied[J] > 0.0) { Most = std::max(Most, Tied[J]); ++J; }
				if (J - I < 5 || Most < 0.9) { for (int K = I; K < J; ++K) { Tied[K] = 0.0; } }
				I = J;
			}
			std::vector<double> Ground;
			std::vector<char> Held;
			for (int I = 0; I < Count; ++I)
			{
				Pt Q = P[I];
				if (Tied[I] > 0.0) { Q = { Q.X + (Beside[I].X - Q.X) * Tied[I], Q.Y + (Beside[I].Y - Q.Y) * Tied[I] }; }
				if (!One.P.empty() && Far(One.P.back(), Q) < 1.0 && I + 1 < Count) { continue; }
				One.P.push_back(Q);
				One.Tied.push_back(Tied[I]);
				const TrailSpot Road = Map.NearPiste(Q.X, Q.Y);
				const bool bRoad = Road.Trail >= 0 && Road.Off < Road.Half + 1.5;
				Held.push_back(bRoad);
				Ground.push_back(bRoad ? Road.Z : Map.PreparedM(Q.X, Q.Y));
				if (Tied[I] > 0.0) { Ground.back() += (Level[I] - Ground.back()) * Tied[I]; }
				if (Tied[I] > 0.6 && Which[I])
				{
					Canal& B = Bisses[Which[I]->A];
					for (int K = std::max(0, Which[I]->B - 2); K <= std::min(static_cast<int>(B.P.size()) - 1, Which[I]->B + 2); ++K) { B.Path[K] = 1; }
					TiedKm += 0.004;
				}
			}
			for (int Round = 0; Round < 4; ++Round)
			{
				const std::vector<double> O = Ground;
				for (size_t I = 1; I + 1 < Ground.size(); ++I) { if (!Held[I] && One.Tied[I] < 0.5) { Ground[I] = 0.3 * O[I - 1] + 0.4 * O[I] + 0.3 * O[I + 1]; } }
			}
			One.Z = Ground;
			if (One.P.size() > 1) { Km[Kind] += 0.004 * One.P.size(); Ways.push_back(std::move(One)); }
		}
	}
	// Un petit trou dans le chemin d'un bisse : on le referme.
	double Closed = 0.0;
	for (Canal& B : Bisses)
	{
		const int Count = static_cast<int>(B.P.size());
		for (int I = 0; I < Count;)
		{
			if (B.Path[I]) { ++I; continue; }
			int J = I;
			while (J < Count && !B.Path[J]) { ++J; }
			if (I > 0 && J < Count && J - I <= 48)
			{
				Way One;
				One.Kind = 0;
				for (int K = I - 2; K <= J + 1; K += 2)
				{
					const int Q = std::clamp(K, 0, Count - 1);
					const Pt& U = B.P[std::max(0, Q - 1)]; const Pt& V = B.P[std::min(Count - 1, Q + 1)];
					const double L = std::max(1.0e-6, Far(U, V)), DX = (V.X - U.X) / L, DY = (V.Y - U.Y) / L;
					One.P.push_back({ B.P[Q].X - DY * B.Side[Q] * 2.45, B.P[Q].Y + DX * B.Side[Q] * 2.45 });
					One.Z.push_back(B.Z[Q]);
					One.Tied.push_back(1.0);
				}
				for (int K = I; K < J; ++K) { B.Path[K] = 1; }
				Closed += 2.5 * (J - I);
				if (One.P.size() > 1) { Ways.push_back(One); }
			}
			I = J;
		}
	}
	// Le reseau : au ras des routes, puis sans les bouts qui ne menent nulle part.
	Ways = MeetRoads(Ways);
	{
		double Metres = 0.0;
		Net All(Ways);
		const int Cut = All.Stubs(true, Metres);
		std::vector<Way> Kept;
		if (std::ofstream List("Intermediate/Monde/bouts-enleves.txt"); List)
		{
			for (const Net::Edge& One : All.Edges) { if (!One.Kept) { const Pt& P = Ways[One.Way].P[(One.From + One.To) / 2]; List << static_cast<int>(World::GarageEast - P.Y) << ' ' << static_cast<int>(World::GarageNorth - P.X) << ' ' << static_cast<int>(One.Long) << '\n'; } }
		}
		for (size_t E = 0; E < All.Edges.size();)
		{
			// Les troncons d'un meme sentier qui se suivent restent d'un seul tenant.
			const Net::Edge& First = All.Edges[E];
			if (!First.Kept) { ++E; continue; }
			size_t Last = E;
			while (Last + 1 < All.Edges.size() && All.Edges[Last + 1].Kept && All.Edges[Last + 1].Way == First.Way && All.Edges[Last + 1].From == All.Edges[Last].To) { ++Last; }
			const Way& From = Ways[First.Way];
			const auto Part = [&](const auto& In) { return std::remove_cvref_t<decltype(In)>(In.begin() + static_cast<std::ptrdiff_t>(First.From), In.begin() + static_cast<std::ptrdiff_t>(All.Edges[Last].To) + 1); };
			Way One;
			One.Kind = From.Kind; One.P = Part(From.P); One.Z = Part(From.Z); One.Tied = Part(From.Tied);
			Kept.push_back(std::move(One));
			E = Last + 1;
		}
		Ways = std::move(Kept);
		std::fill(std::begin(Km), std::end(Km), 0.0);
		for (const Way& One : Ways) { for (size_t I = 1; I < One.P.size(); ++I) { Km[One.Kind] += Far(One.P[I - 1], One.P[I]) / 1000.0; } }
		// Recompte sur le resultat, comme si on ne savait rien.
		double Left = 0.0;
		Net Again(Ways);
		const int Still = Again.Stubs(false, Left);
		int Dead = 0, Joined = 0;
		for (size_t N = 0; N < Again.At.size(); ++N) { const int D = Again.Degree(static_cast<int>(N)); Joined += Again.Anchor[N] && D > 0 ? 1 : 0; Dead += !Again.Anchor[N] && D == 1 ? 1 : 0; }
		std::printf("reseau : %d bouts inutiles enleves (%.1f km), il en reste %d ; %d arrivees sur une route, %d culs-de-sac de plus de %.0f m\n", Cut, Metres / 1000.0, Still, Joined, Dead, LeastDeadEndM);
		if (Still > 0) { return 1; }
	}
	// La ou un sentier traverse le bisse, l'eau passe dessous, dans un tuyau.
	Bins Walked(6.0);
	for (const Way& One : Ways)
	{
		const double Half = One.Kind == 0 ? 0.75 : One.Kind == 1 ? 0.90 : 1.20;
		for (size_t I = 0; I + 1 < One.P.size(); ++I)
		{
			const int Steps = std::max(1, static_cast<int>(Far(One.P[I], One.P[I + 1]) / 0.8));
			for (int K = 0; K < Steps; ++K) { const double T = static_cast<double>(K) / Steps; Walked.Add({ One.P[I].X + (One.P[I + 1].X - One.P[I].X) * T, One.P[I].Y + (One.P[I + 1].Y - One.P[I].Y) * T }, static_cast<int>(Half * 100.0), 0); }
		}
	}
	double WithPath = 0.0;
	for (Canal& B : Bisses)
	{
		for (size_t I = 0; I < B.P.size(); ++I)
		{
			double Away = 1.75;
			if (Walked.Near(B.P[I], Away)) { B.Open[I] = 0; }
			PipeM += B.Open[I] ? 0.0 : 2.5;
			WithPath += B.Path[I] ? 2.5 : 0.0;
		}
	}

	std::vector<std::uint8_t> Out;
	Put(Out, std::uint32_t{ 0x31454843 });   // CHE1
	Put(Out, static_cast<std::uint32_t>(Ways.size()));
	size_t Points = 0;
	for (const Way& One : Ways)
	{
		Put(Out, static_cast<std::uint8_t>(One.Kind));
		Put(Out, static_cast<std::uint16_t>(One.P.size()));
		for (size_t I = 0; I < One.P.size(); ++I) { Put(Out, static_cast<float>(One.P[I].X)); Put(Out, static_cast<float>(One.P[I].Y)); Put(Out, static_cast<float>(One.Z[I])); }
		Points += One.P.size();
	}
	Put(Out, static_cast<std::uint32_t>(Bisses.size()));
	for (const Canal& B : Bisses)
	{
		Put(Out, static_cast<std::uint8_t>(B.Name.size()));
		Out.insert(Out.end(), B.Name.begin(), B.Name.end());
		Put(Out, static_cast<std::uint16_t>(B.P.size()));
		for (size_t I = 0; I < B.P.size(); ++I)
		{
			Put(Out, static_cast<float>(B.P[I].X)); Put(Out, static_cast<float>(B.P[I].Y)); Put(Out, static_cast<float>(B.Z[I]));
			Put(Out, static_cast<std::uint8_t>((B.Side[I] > 0 ? 1 : 0) | (B.Open[I] ? 2 : 0) | (B.Path[I] ? 4 : 0)));
		}
	}
	std::ofstream("Monde/chemins.bin", std::ios::binary).write(reinterpret_cast<const char*>(Out.data()), static_cast<std::streamsize>(Out.size()));

	std::printf("sentiers : %.0f km de 1 m, %.0f km de 2 m, %.0f km de routes de randonnee, %zu morceaux, %zu points\n", Km[0], Km[1], Km[2], Ways.size(), Points);
	std::printf("bisses : %.1f km en %zu morceaux, %.1f km avec leur chemin (%.0f m de trous refermes), %.1f km sous terre, au plus %.1f m d'ecart avec le terrain\n", BisseKm, Bisses.size(), WithPath / 1000.0, Closed, PipeM / 1000.0, WorstDig);
	std::map<std::string, std::array<double, 5>> Named;
	for (const Canal& B : Bisses) { auto& N = Named[B.Name.empty() ? "(sans nom)" : B.Name]; for (size_t I = 0; I < B.P.size(); ++I) { N[0] += 2.5; N[1] += B.Path[I] ? 2.5 : 0.0; N[2] += B.Open[I] ? 2.5 : 0.0; } N[3] = std::max(N[3], B.Z.front() + World::GarageAltM); N[4] = N[4] == 0.0 ? B.Z.back() + World::GarageAltM : std::min(N[4], B.Z.back() + World::GarageAltM); }
	for (const auto& [Name, N] : Named) { std::printf("  %-28s %6.0f m, chemin %5.0f m, a l'air libre %5.0f m, de %4.0f a %4.0f m d'altitude\n", Name.c_str(), N[0], N[1], N[2], N[3], N[4]); }
	std::printf("Monde/chemins.bin : %.1f Mo\n", Out.size() / 1048576.0);
}
