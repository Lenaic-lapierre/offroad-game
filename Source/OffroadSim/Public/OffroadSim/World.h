#pragma once

#include "OffroadSim/Items.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace offroad
{
	// Dans le meme ordre que EGround, cote Unreal.
	enum class Ground : std::uint8_t { Dirt, Gravel, Rock, Mud, Sand, Wood, Snow, Count };
	// Ce qui couvre la montagne, hors des pistes.
	enum class Cover : std::uint8_t { Grass, Rock, Concrete, Sand, Snow, Scree, Count };

	namespace noise
	{
		OFFROADSIM_API double Smooth(double A, double B, double X);
		// Toujours la meme valeur, de 0 a 1, pour un meme point.
		OFFROADSIM_API double Lattice(std::int64_t X, std::int64_t Y);
		OFFROADSIM_API double Value(double X, double Y);
		OFFROADSIM_API double Fbm(double X, double Y, int Octaves);
		OFFROADSIM_API double Ridges(double X, double Y, int Octaves = 5);
	}

	// Le terrain d'essai, dessine a la main : boue, sable, gue, rochers. Positions en metres, garage en (0, 0).
	// Le jeu ne s'en sert pas, seuls les essais : la conduite s'y mesure toujours de la meme facon.
	// Allume par -OffroadTerrainEssai, il remplace alors le vieux Vissoie.
	namespace valley
	{
		OFFROADSIM_API extern bool OnTestGround;             // a choisir avant de lire la carte
		constexpr double MinX = -45.0, MaxX = 312.0, MinY = -125.0, MaxY = 125.0;
		constexpr double RiverHalfWidth = 4.0;
		OFFROADSIM_API double Outside(double X, double Y);   // distance au bord, 0 dedans. Immense dans le jeu
		OFFROADSIM_API double TrackY(double X);
		OFFROADSIM_API double ToWreckPath(double X, double Y);
		OFFROADSIM_API double RiverX(double Y);
		OFFROADSIM_API double RiverLevelM(double Y);
		OFFROADSIM_API double FordY();
		OFFROADSIM_API double HeightM(double X, double Y);
		OFFROADSIM_API double BaseMoisture(double X, double Y);
		OFFROADSIM_API Ground GroundAt(double X, double Y);
	}

	// La cour du garage, au milieu du vieux Vissoie : plate, en gravier, ouverte vers le sud.
	namespace yard
	{
		constexpr double MinX = -8.0, MaxX = 30.0, HalfY = 9.0;
		OFFROADSIM_API double Outside(double X, double Y);   // distance au bord, 0 dedans, place des pieces comprise. Immense sur le terrain d'essai
	}

	// La place des pieces : contre la cour, au meme niveau. Elle est aplanie ici, la carte preparee ne la connait pas.
	namespace show
	{
		constexpr double MinX = -2.0, MaxX = 30.0, MinY = -22.0, MaxY = -yard::HalfY, BankM = 18.0;
		OFFROADSIM_API double Outside(double X, double Y);
	}

	// Un point de piste ou de riviere. Z : hauteur de la piste, ou surface de l'eau.
	struct TrailPoint
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		float Rock = 0.0f, Mud = 0.0f;      // passage de rochers, bourbier. Pour un gue : Rock est la profondeur
		float Half = 3.0f;                  // demi-largeur
		float S = 0.0f;                     // distance depuis le debut, calculee au chargement
		float Bend = 0.0f, Steep = 0.0f;    // virage de 0 a 1, et pente. Calcules au chargement, pour les pistes abimees
	};
	using Trail = std::vector<TrailPoint>;

	// Le point le plus proche sur un trace.
	// Une piste pour rouler, un sentier de terre dans la foret, un passage tout en pierres, une route en beton, ou un vrai sentier de randonnee.
	enum class PathKind : std::uint8_t { Track, Forest, Scree, Concrete, Hike };

	// Une racine en travers d'un sentier de foret. La meme courbe sert aux roues et au dessin.
	struct Root
	{
		static constexpr double HalfM = 1.3, RadiusM = 0.065;
		double X = 0.0, Y = 0.0, DirX = 1.0, DirY = 0.0, Scale = 1.0;
		int Shape = 0;
		// U va de -1 a 1 le long de la racine : ecart de cote, epaisseur, hauteur du coeur. Elle plonge dans le sol aux deux bouts.
		static double SideM(double U, int Shape) { return 0.21 * std::sin(2.6 * U + 2.1 * Shape) + 0.075 * std::sin(6.3 * U + 1.7 * Shape); }
		static double ThickM(double U) { return RadiusM * (1.0 - 0.30 * (U + 1.0)); }
		static double RiseM(double U) { return RadiusM * (0.10 - 1.5 * U * U * U * U); }
		double TopM(double PX, double PY) const
		{
			const double DX = (PX - X) / Scale, DY = (PY - Y) / Scale, U = (DX * DirX + DY * DirY) / HalfM;
			if (U <= -1.0 || U >= 1.0) { return 0.0; }
			const double Q = (DirX * DY - DirY * DX - SideM(U, Shape)) / ThickM(U);
			return Q * Q < 1.0 ? std::max(0.0, Scale * (RiseM(U) + ThickM(U) * std::sqrt(1.0 - Q * Q))) : 0.0;
		}
	};

	struct TrailSpot
	{
		PathKind Kind = PathKind::Track;
		double Own = 0.0;                   // pour un sentier : 0 au bout, ou il touche une piste, puis 1
		int Trail = -1;
		double Off = 1.0e9, Across = 0.0;   // distance, et avec son signe
		double Z = 0.0, S = 0.0, Rock = 0.0, Mud = 0.0, Half = 3.0;
		double DirX = 1.0, DirY = 0.0;
		double Bend = 0.0, Steep = 0.0;
		double Rough = 0.0;                 // piste abimee : ornieres, trous, pierres. 0 = lisse
		double Wear = 0.0;                  // route en beton : 0 bien entretenue, pres d'un village, a 1, loin de tout
	};

	// Une pierre prise dans la piste : une bosse ronde pour les roues, un vrai caillou pour les yeux.
	struct BedStone
	{
		double X = 0.0, Y = 0.0, RadiusM = 0.1, HeightM = 0.05, Turn = 0.0;
		double TopM(double PX, double PY) const
		{
			const double Q = ((PX - X) * (PX - X) + (PY - Y) * (PY - Y)) / (RadiusM * RadiusM);
			return Q < 1.0 ? HeightM * (1.0 - Q) : 0.0;
		}
	};

	// Un bisse : le canal d'irrigation du Valais. Du cote montagne vers la vallee : le talus, l'eau, la bosse, puis souvent le sentier.
	struct Bisse
	{
		static constexpr double HalfM = 0.45, DeepM = 0.42, BankM = 0.46, WaterM = 0.12;   // demi-largeur, fond, bosse, et l'eau sous le bord
		std::string Name;
		Trail Way;                          // Z : le bord du canal. Rock : cote vallee, +1 ou -1. Mud : 1 a l'air libre, 0 dans un tuyau
		std::vector<bool> Path;             // le sentier le longe-t-il ici ?
	};
	struct BisseSpot
	{
		int Which = -1;
		double Off = 1.0e9, Down = 0.0;     // distance, et avec son signe : positive cote vallee
		double Z = 0.0, S = 0.0, Open = 0.0, DirX = 1.0, DirY = 0.0;
	};

	struct WaterSpot
	{
		bool Found = false, Lake = false;
		double LevelM = 0.0;                // par temps sec
		double Off = 0.0, HalfWidth = 0.0;
		double DirX = 0.0, DirY = 1.0;
		bool Bisse = false;                 // LevelM est alors l'eau du canal : la crue n'y change rien
	};

	// Le val d'Anniviers revisite : 23 km du nord au sud, 18 km d'est en ouest, Zinal au centre.
	// Autour, invente : les montagnes descendent jusqu'a la mer, qui empeche d'aller plus loin. Le Cervin est au sud.
	// X va vers le sud, Y vers l'ouest, Z = 0 au garage, sur la terrasse du vieux Vissoie (1196 m).
	// Le relief est prepare d'avance par Tools/WorldPrep.cpp et lu dans Monde/anniviers.bin.
	// Tout se lit de n'importe ou, meme depuis le calcul physique : rien ne change apres le chargement.
	class World
	{
	public:
		static constexpr double GarageEast = 2611332.0, GarageNorth = 1118380.0, GarageAltM = 1196.0;   // coordonnees suisses
		static constexpr double MinX = -1620.0, MinY = -11668.0, StepM = 4.0, MapStepM = 8.0;
		static constexpr int SideX = 5751, SideY = 4501, MapX = 2876, MapY = 2251;
		static constexpr double MaxX = MinX + (SideX - 1) * StepM, MaxY = MinY + (SideY - 1) * StepM;
		// Le pourtour, bien plus grossier. SeaM : la mer entre un peu dans la gorge au nord.
		static constexpr double SeaM = -281.0, OuterStepM = 32.0, OuterMinX = -9300.0, OuterMinY = -19348.0;
		static constexpr int OuterX = 1280, OuterY = 1044;
		OFFROADSIM_API static double OutsideM(double X, double Y);     // distance au bord du relief precis, 0 dedans
		static double SouthOf(double North) { return GarageNorth - North; }
		static double WestOf(double East) { return GarageEast - East; }

		OFFROADSIM_API static World& Get();
		OFFROADSIM_API bool Load(const std::uint8_t* Data, size_t Size);
		OFFROADSIM_API std::vector<std::uint8_t> Save() const;
		// Les vrais sentiers et les bisses, prepares par Tools/PathPrep.cpp. Apres Load. Sans eux, la carte marche quand meme.
		// Keep : des ronds (X, Y, rayon) ou aucun sentier ne passe, autour des chalets.
		OFFROADSIM_API bool LoadPaths(const std::uint8_t* Data, size_t Size, const std::vector<std::array<double, 3>>& Keep = {});
		bool IsLoaded() const { return !Heights.empty(); }
		std::uint32_t Checksum() const { return Sum; }
		// Le petit relief et les sentiers sont calcules, pas lus dans le fichier. A deux, il faut aussi les memes :
		// augmenter ce numero des que leur forme change. Les parties enregistrees, elles, restent valables.
		static constexpr std::uint32_t ReliefVersion = 9;
		std::uint32_t SharedSum() const { return Sum ^ (ReliefVersion * 0x9E3779B1u) ^ (PathSum * 0x85EBCA6Bu); }

		// --- Lecture
		OFFROADSIM_API double HeightM(double X, double Y, bool bPaths = true) const;   // bPaths : avec les vrais sentiers et les bisses
		OFFROADSIM_API Ground GroundAt(double X, double Y) const;
		OFFROADSIM_API Cover CoverAt(double X, double Y) const;
		OFFROADSIM_API double BaseMoisture(double X, double Y) const;
		OFFROADSIM_API double ForestAt(double X, double Y) const;     // 0 a 1
		OFFROADSIM_API WaterSpot WaterAt(double X, double Y) const;
		OFFROADSIM_API TrailSpot NearPiste(double X, double Y) const;   // piste ou sentier
		// La hauteur du sol la ou plusieurs pistes se rejoignent : leurs pentes se fondent, sans marche au carrefour.
		static constexpr double JoinM = 7.0, MudM = 0.32;   // MudM : un bourbier est creux
		double JoinedZ(double X, double Y, const TrailSpot& Best) const;
		OFFROADSIM_API TrailSpot NearRoad(double X, double Y) const;    // sans les vrais sentiers : pour choisir ou poser les alpages et les objets
		TrailSpot NearRiver(double X, double Y) const { return Nearest(Rivers, RiverCells, X, Y); }
		// Le niveau de l'eau a cet endroit d'une riviere. Une chute n'est pas droite : d'un cote a l'autre du lit, elle avance ou recule.
		OFFROADSIM_API double StreamZ(int River, double S, double Across, double White) const;
		OFFROADSIM_API BisseSpot NearBisse(double X, double Y) const;   // jusqu'a 20 m
		OFFROADSIM_API double PreparedM(double X, double Y) const;    // relief prepare seul, sans les petits details

		// --- Le petit relief : trop fin pour les points de 1 m du sol, il s'ajoute a HeightM.
		// Sur les pistes abimees : ornieres, trous, devers, saignees. Hors piste : mottes et petites bosses.
		OFFROADSIM_API double GrainM(double X, double Y) const;
		// Les pierres prises dans les pistes abimees, dans un carre et un peu autour.
		OFFROADSIM_API void StonesIn(double X0, double Y0, double SizeM, double Around, std::vector<BedStone>& Out) const;
		// Le sol est-il assez tendre pour garder des ornieres ? 0 : dur et caillouteux, aucune. 1 : bien marquees.
		OFFROADSIM_API static double SoftM(const TrailSpot& Piste);
		// De combien les deux ornieres s'ecartent du milieu de la piste, et leur profondeur a cet endroit.
		OFFROADSIM_API static double RutShiftM(const TrailSpot& Piste);
		OFFROADSIM_API static double RutM(const TrailSpot& Piste);
		// Les creux larges et peu profonds, au fond presque plat : l'eau y reste.
		OFFROADSIM_API static double HollowM(const TrailSpot& Piste);
		// A quel point cet endroit retient l'eau : ornieres et creux. 0 : elle file, 1 : elle stagne.
		OFFROADSIM_API double HoldsAt(double X, double Y) const;
		// Une route en beton, faite de dalles de 5 m. Pres d'un village, elle est presque neuve. Plus loin, les dalles ont bouge,
		// les bords sont ronges et les nids-de-poule se multiplient. Whole : 1 sur le beton, 0 dans un trou ou a cote.
		struct Slab { double UpM = 0.0, Whole = 0.0; };
		static constexpr double SlabLongM = 5.0;
		OFFROADSIM_API static Slab SlabOf(const TrailSpot& Piste, double X, double Y);
		// Usure du beton ici : 0 dans un village, 1 loin de tout.
		OFFROADSIM_API static double WearAt(double X, double Y);
		// Le beton : la route d'essai entiere, et la traversee de chaque village sur toutes les pistes.
		OFFROADSIM_API bool IsPaved(int Trail, double S) const;
		OFFROADSIM_API void RootsIn(double X0, double Y0, double SizeM, double Around, std::vector<Root>& Out) const;
		// Etat de chaque piste, de 0 (roulante) a 2 (tres cassante).
		OFFROADSIM_API double RoughOf(int Trail) const;
		PathKind KindOf(int Trail) const { return Trail >= 0 && Trail < static_cast<int>(Kinds.size()) ? Kinds[Trail] : PathKind::Track; }
		// Numero du premier sentier de cette sorte, -1 sans carte.
		int PathOf(PathKind Kind) const { for (size_t I = 0; I < Kinds.size(); ++I) { if (Kinds[I] == Kind) { return static_cast<int>(I); } } return -1; }

		// --- Remplis par l'outil, ou par Load
		std::vector<float> Heights;            // SideX x SideY, Y varie le plus vite
		std::vector<std::uint8_t> Covers;      // SideX x SideY
		std::vector<std::uint8_t> Forest, Wetness, LakeMap;   // MapX x MapY. LakeMap : numero du lac, 0 sans lac
		std::vector<float> Outer;              // OuterX x OuterY
		std::vector<std::uint8_t> LakeHeart;   // meme grille : 1 la ou l'eau communique vraiment avec le milieu du lac
		int Moiry = 0;                         // le lac du grand barrage : le plus grand
		std::vector<float> LakeLevels;         // surface du lac numero I + 1
		// Pour une riviere, Rock est la part d'eau blanche, de 0 a 1, et Mud le creux au pied d'une chute, en metres.
		std::vector<Trail> Pistes, Rivers;
		std::vector<Trail> Paths;              // les vrais sentiers. Dans TrailSpot, leur numero commence a FirstPath
		std::vector<Bisse> Bisses;
		static constexpr int FirstPath = 1000;
		std::vector<TrailPoint> Fords;         // la ou une piste passe la riviere
		OFFROADSIM_API void Index();                          // a rappeler apres avoir change un trace

	private:
		struct Segment { std::uint32_t Trail, Point; };
		using Cells = std::vector<std::vector<Segment>>;
		static constexpr double CellM = 32.0, ReachM = 28.0, PathReachM = 9.0, BisseReachM = 20.0;
		static constexpr int CellsX = 719, CellsY = 563;
		static void Fill(std::vector<Trail>& Trails, Cells& Out, double Reach = ReachM);
		OFFROADSIM_API static TrailSpot Nearest(const std::vector<Trail>& Trails, const Cells& In, double X, double Y, double Reach = ReachM);
		double Blur(const std::vector<std::uint8_t>& Map, double X, double Y) const;
		void WearPistes();
		void AddPaths();                    // les sentiers de la zone d'essai, traces au chargement
		double OwnShare(int Trail, double S) const;
		std::vector<Segment> PathsIn(double X0, double Y0, double SizeM, double Around) const;   // les bouts de sentiers proches d'un carre
		double BisseUpM(double X, double Y, double Now) const;   // la forme du canal et de sa bosse
		void PavePistes();
		// Dans les pentes, l'eau ne glisse pas : elle va de bassin en petite chute. Rien ne change aux gues et sous les pistes.
		void StepRivers();
		// Un lac ne deborde pas : la ou son bord est plus bas que l'eau, une petite digue de terre le retient. Rien ne change au barrage de Moiry.
		void DamLakes();

		std::vector<PathKind> Kinds;        // une par piste
		std::vector<std::vector<std::pair<float, float>>> Paved;   // par piste : du beton de telle a telle distance
		std::vector<Trail> BisseWays;       // les memes traces que dans Bisses, pour chercher le plus proche
		std::uint32_t PathSum = 0;
		Cells PisteCells, RiverCells, PathCells, BisseCells;
		std::uint32_t Sum = 0;
	};

	// Le grand barrage : points de l'arc (est, nord), de la rive ouest a la rive est, et niveau de la crete.
	namespace dam
	{
		inline constexpr double Arc[][2] = { { 2609935, 1109665 }, { 2609978, 1109606 }, { 2610050, 1109536 }, { 2610120, 1109497 }, { 2610195, 1109478 }, { 2610265, 1109503 }, { 2610300, 1109525 }, { 2610370, 1109580 }, { 2610440, 1109645 }, { 2610478, 1109690 } };
		inline constexpr double TopM = 2252.0 - World::GarageAltM;
	}
}
