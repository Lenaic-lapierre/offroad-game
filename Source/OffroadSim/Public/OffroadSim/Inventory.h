#pragma once

#include "OffroadSim/Items.h"

#include <optional>
#include <vector>

namespace offroad
{
	// Raison d'un refus, pour que l'interface puisse l'expliquer au joueur.
	enum class PlaceResult : std::uint8_t
	{
		Ok,
		NothingToPlace,
		NoRoom,
		TooShortForRails,
		TooLongForRoof,
		TooHeavy,
		SlotTaken,
		WrongSlot
	};

	OFFROADSIM_API const char* Describe(PlaceResult Result);

	// Grille facon Tarkov : sac a dos, coffre, boite a gants.
	class OFFROADSIM_API Grid
	{
	public:
		struct Entry
		{
			Item Object;
			int X = 0;
			int Y = 0;
			bool Rotated = false;

			int Width() const { return Rotated ? Object.Spec->GridH : Object.Spec->GridW; }
			int Height() const { return Rotated ? Object.Spec->GridW : Object.Spec->GridH; }
		};

		Grid(int InWidth, int InHeight) : W(InWidth), H(InHeight) {}

		int Width() const { return W; }
		int Height() const { return H; }
		const std::vector<Entry>& Entries() const { return Contents; }

		// Ignore : numero d'un objet a compter comme absent, celui qu'on est en train de deplacer.
		bool CanPlace(const Item& Object, int X, int Y, bool Rotated, std::uint32_t Ignore = 0) const;
		// En cas de succes, l'objet quitte Hand. Sinon, rien ne change.
		PlaceResult Place(std::optional<Item>& Hand, int X, int Y, bool Rotated);
		// Cherche la premiere place libre, en tournant l'objet si besoin.
		PlaceResult PlaceAnywhere(std::optional<Item>& Hand);
		std::optional<Item> TakeAt(int X, int Y);
		std::optional<Entry> TakeUid(std::uint32_t Uid);
		double MassKg() const;
		// Position du poids dans la grille, de 0 a 1. 0,5 si elle est vide.
		double CenterX() const;
		double CenterY() const;

	private:
		friend struct StateIO;
		friend class PlayerInventory;
		int W;
		int H;
		std::vector<Entry> Contents;
	};

	// Le toit : deux barres, a gauche et a droite. Un objet doit etre assez long
	// pour s'attacher aux deux. Il se pose en travers et occupe sa largeur.
	class OFFROADSIM_API RoofRack
	{
	public:
		struct Entry
		{
			Item Object;
			double OffsetCm = 0.0;   // depuis l'avant du toit
		};

		double RailSpacingCm = 125.0;
		double MaxItemLengthCm = 220.0;
		double RoofLengthCm = 150.0;
		double MaxLoadKg = 90.0;

		const std::vector<Entry>& Entries() const { return Contents; }

		PlaceResult Check(const Item& Object) const;
		PlaceResult Place(std::optional<Item>& Hand);
		std::optional<Item> Take(std::uint32_t Uid);
		double MassKg() const;
		// Position du poids, en cm depuis l'avant du toit.
		double CenterCm() const;

	private:
		friend struct StateIO;
		std::optional<double> FindOffset(double WidthCm) const;
		std::vector<Entry> Contents;
	};

	// Poids maximal qu'on peut soulever a la main, seul ou a plusieurs.
	// Au-dela, il faut un palan.
	OFFROADSIM_API double LiftLimitKg(int Carriers);

	// Un deplacement d'objet, decrit en entier : il se fait en une fois ou pas du tout.
	// A deux, l'objet n'est donc jamais a moitie parti, et le premier arrive le prend.
	struct MoveOrder
	{
		enum class Place : std::uint8_t { None, Hands, Pocket, Belt, Backpack, Trunk };
		std::uint32_t Uid = 0;
		Place From = Place::None, To = Place::None;
		int X = 0, Y = 0;            // case d'arrivee, ou numero de poche
		bool Rotated = false;

		bool UsesTrunk() const { return From == Place::Trunk || To == Place::Trunk; }
	};

	// Ce que le joueur porte sur lui. Un seul objet dans les mains.
	class OFFROADSIM_API PlayerInventory
	{
	public:
		static constexpr int PocketCount = 4;
		static constexpr int BeltCount = 3;

		std::optional<Item> Hands;
		Grid Backpack{ 6, 7 };

		const std::optional<Item>& Pocket(int Index) const { return Pockets[Index]; }
		const std::optional<Item>& Belt(int Index) const { return BeltSlots[Index]; }

		bool PickUp(const Item& Object, int Carriers = 1);
		PlaceResult HandsToPocket(int Index);
		PlaceResult HandsToBelt(int Index);
		bool PocketToHands(int Index);
		bool BeltToHands(int Index);
		bool BackpackToHands(int X, int Y);
		// NothingToPlace : l'objet n'est plus la. TooHeavy : trop lourd pour les mains.
		PlaceResult Move(Grid& Trunk, const MoveOrder& Order, double HandsLimitKg);
		std::vector<Item> Everything() const;
		double MassKg() const;
		// 1 = marche normale. Baisse avec le poids porte.
		double WalkSpeedFactor() const;

	private:
		friend struct StateIO;
		std::optional<Item> Pockets[PocketCount];
		std::optional<Item> BeltSlots[BeltCount];
	};
}
