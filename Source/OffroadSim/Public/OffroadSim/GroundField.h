#pragma once

#include "OffroadSim/Jeep.h"
#include "OffroadSim/Soil.h"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace offroad
{
	// Un point du sol. Profondeur positive = creux, negative = bourrelet.
	struct GroundNode
	{
		float DepthM = 0.0f;
		float AlongM = 0.0f;       // distance roulee, pour dessiner les crampons
		std::int8_t Lateral = 0;   // -127 a 127 : d'un bord du pneu a l'autre
		std::uint8_t Tread = 0;    // nettete du dessin des crampons
	};

	// Empreinte d'une roue, d'une chaussure ou d'une piece qui racle.
	struct Print
	{
		double X = 0.0, Y = 0.0;         // metres
		double DirX = 1.0, DirY = 0.0;   // sens de roulage, longueur 1
		double HalfWidthM = 0.10;
		double RadiusM = 0.37;
		double DepthM = 0.0;             // sous la surface d'origine
		double TrailM = 0.0;             // chemin parcouru depuis l'empreinte precedente
		double AlongM = 0.0;
		double Tread = 1.0;
		double ThrownBack = 0.0;         // -1 a 1 : matiere jetee derriere (ou devant) par une roue qui patine
	};

	// Memoire du sol : ce que chaque passage a creuse, pousse et tasse. Rien ne s'efface tout seul.
	// Grille de 5 cm, creee seulement la ou l'on passe. Loin et vieux, elle est gardee a 10 cm.
	class OFFROADSIM_API GroundField
	{
	public:
		static constexpr double NodeM = 0.05;
		static constexpr int TileNodes = 80;
		static constexpr double TileM = NodeM * TileNodes;
		static constexpr int CoarseStep = 2;
		static constexpr int CoarseNodes = TileNodes / CoarseStep;

		using SoilAt = std::function<Soil(double X, double Y)>;

		struct Tile
		{
			int X = 0, Y = 0;
			bool Fine = true;
			bool Flowing = false;
			double LastPass = 0.0;
			std::uint32_t Version = 1;            // change a chaque modification
			std::uint32_t Nudges = 0;             // un voisin a pousse le bord d'un rien : invisible, mais pas identique
			std::vector<GroundNode> Nodes;        // detail complet
			std::vector<float> Coarse;            // seulement la forme
		};

		double DepthAt(double X, double Y) const;
		// Profondeur ou une roue ronde se pose sur le sol deja deforme.
		double SupportDepth(double X, double Y, double DirX, double DirY, double RadiusM) const;

		// Faux si l'empreinte ne change rien (roue immobile dans son creux).
		bool Press(const Print& Mark, const Soil& Ground);
		// La boue coule : les bords trop raides s'affaissent.
		void Flow(double Dt, const SoilAt& Ground);
		// Garde le detail pres de (X, Y) ou sur les traces fraiches, simplifie le reste.
		void Simplify(const std::vector<std::pair<double, double>>& Near, double KeepWithinM, double KeepForS, int MaxFine);
		void Advance(double Dt) { Clock += Dt; }
		// Le sol vient de se mouiller : tout peut recommencer a couler.
		void Wake() { for (auto& Pair : Tiles) { Pair.second.Flowing = Pair.second.Fine; } }

		const Tile* FindTile(int TX, int TY) const;
		// Toujours dans le meme ordre, quelle que soit l'histoire de la table : deux jeux doivent calculer pareil.
		std::vector<const Tile*> SortedTiles() const;
		double Now() const { return Clock; }
		void Replace(std::vector<Tile>&& All, double InClock);
		// Copie les noeuds de (0..Count) avec un noeud de marge de chaque cote, un sur Step.
		void CopyTile(int TX, int TY, int Step, std::vector<GroundNode>& Out) const;
		const std::unordered_map<std::uint64_t, Tile>& AllTiles() const { return Tiles; }
		size_t MemoryBytes() const;

		static std::uint64_t Key(int TX, int TY)
		{
			return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(TX)) << 32) | static_cast<std::uint32_t>(TY);
		}

	private:
		Tile& Touch(int TX, int TY);
		GroundNode ReadNode(int NX, int NY) const;

		std::unordered_map<std::uint64_t, Tile> Tiles;
		std::vector<float> Moves;
		double Clock = 0.0;
	};

	// Ce que la roue trouve sous elle, devant et sur les cotes.
	OFFROADSIM_API void ReadGround(const GroundField& Field, double X, double Y, double DirX, double DirY,
		double RadiusM, double WidthM, double SinkM, WheelContact& Contact);
}
