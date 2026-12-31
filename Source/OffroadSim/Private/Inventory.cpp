#include "OffroadSim/Inventory.h"

#include <algorithm>
#include <utility>

namespace offroad
{
	const char* Describe(PlaceResult Result)
	{
		switch (Result)
		{
		case PlaceResult::Ok: return "Rangé";
		case PlaceResult::NothingToPlace: return "Rien dans les mains";
		case PlaceResult::NoRoom: return "Pas assez de place";
		case PlaceResult::TooShortForRails: return "Trop court pour s'attacher des deux côtés du toit";
		case PlaceResult::TooLongForRoof: return "Trop long pour le toit";
		case PlaceResult::TooHeavy: return "Trop lourd pour le toit";
		case PlaceResult::SlotTaken: return "Emplacement déjà occupé";
		case PlaceResult::WrongSlot: return "Cet objet ne va pas ici";
		}
		return "";
	}

	// --- Grille -------------------------------------------------------------

	bool Grid::CanPlace(const Item& Object, int X, int Y, bool Rotated, std::uint32_t Ignore) const
	{
		if (!Object.IsValid())
		{
			return false;
		}
		const int ObjW = Rotated ? Object.Spec->GridH : Object.Spec->GridW;
		const int ObjH = Rotated ? Object.Spec->GridW : Object.Spec->GridH;
		if (X < 0 || Y < 0 || X + ObjW > W || Y + ObjH > H)
		{
			return false;
		}
		return std::none_of(Contents.begin(), Contents.end(), [&](const Entry& E)
		{
			return !(Ignore != 0 && E.Object.Uid == Ignore) && X < E.X + E.Width() && E.X < X + ObjW && Y < E.Y + E.Height() && E.Y < Y + ObjH;
		});
	}

	PlaceResult Grid::Place(std::optional<Item>& Hand, int X, int Y, bool Rotated)
	{
		if (!Hand)
		{
			return PlaceResult::NothingToPlace;
		}
		if (!CanPlace(*Hand, X, Y, Rotated))
		{
			return PlaceResult::NoRoom;
		}
		Contents.push_back({ *Hand, X, Y, Rotated });
		Hand.reset();
		return PlaceResult::Ok;
	}

	PlaceResult Grid::PlaceAnywhere(std::optional<Item>& Hand)
	{
		if (!Hand)
		{
			return PlaceResult::NothingToPlace;
		}
		for (const bool Rotated : { false, true })
		{
			for (int Y = 0; Y < H; ++Y)
			{
				for (int X = 0; X < W; ++X)
				{
					if (CanPlace(*Hand, X, Y, Rotated))
					{
						return Place(Hand, X, Y, Rotated);
					}
				}
			}
		}
		return PlaceResult::NoRoom;
	}

	std::optional<Item> Grid::TakeAt(int X, int Y)
	{
		const auto It = std::find_if(Contents.begin(), Contents.end(), [&](const Entry& E)
		{
			return X >= E.X && X < E.X + E.Width() && Y >= E.Y && Y < E.Y + E.Height();
		});
		if (It == Contents.end())
		{
			return std::nullopt;
		}
		Item Object = It->Object;
		Contents.erase(It);
		return Object;
	}

	std::optional<Grid::Entry> Grid::TakeUid(std::uint32_t Uid)
	{
		const auto It = std::find_if(Contents.begin(), Contents.end(), [&](const Entry& E) { return E.Object.Uid == Uid; });
		if (It == Contents.end()) { return std::nullopt; }
		Entry Found = *It;
		Contents.erase(It);
		return Found;
	}

	double Grid::MassKg() const
	{
		double Total = 0.0;
		for (const Entry& E : Contents)
		{
			Total += E.Object.Spec->MassKg;
		}
		return Total;
	}

	double Grid::CenterX() const
	{
		double Sum = 0.0;
		for (const Entry& E : Contents) { Sum += E.Object.Spec->MassKg * (E.X + 0.5 * E.Width()); }
		return Contents.empty() ? 0.5 : Sum / MassKg() / W;
	}

	double Grid::CenterY() const
	{
		double Sum = 0.0;
		for (const Entry& E : Contents) { Sum += E.Object.Spec->MassKg * (E.Y + 0.5 * E.Height()); }
		return Contents.empty() ? 0.5 : Sum / MassKg() / H;
	}

	// --- Toit ---------------------------------------------------------------

	std::optional<double> RoofRack::FindOffset(double WidthCm) const
	{
		// Contents est trie de l'avant vers l'arriere.
		double Cursor = 0.0;
		for (const Entry& E : Contents)
		{
			if (E.OffsetCm - Cursor >= WidthCm)
			{
				return Cursor;
			}
			Cursor = E.OffsetCm + E.Object.Spec->WidthCm;
		}
		if (RoofLengthCm - Cursor >= WidthCm)
		{
			return Cursor;
		}
		return std::nullopt;
	}

	PlaceResult RoofRack::Check(const Item& Object) const
	{
		if (!Object.IsValid())
		{
			return PlaceResult::NothingToPlace;
		}
		if (Object.Spec->LengthCm < RailSpacingCm)
		{
			return PlaceResult::TooShortForRails;
		}
		if (Object.Spec->LengthCm > MaxItemLengthCm)
		{
			return PlaceResult::TooLongForRoof;
		}
		if (MassKg() + Object.Spec->MassKg > MaxLoadKg)
		{
			return PlaceResult::TooHeavy;
		}
		return FindOffset(Object.Spec->WidthCm) ? PlaceResult::Ok : PlaceResult::NoRoom;
	}

	PlaceResult RoofRack::Place(std::optional<Item>& Hand)
	{
		if (!Hand)
		{
			return PlaceResult::NothingToPlace;
		}
		const PlaceResult Result = Check(*Hand);
		if (Result != PlaceResult::Ok)
		{
			return Result;
		}
		const Entry NewEntry{ *Hand, *FindOffset(Hand->Spec->WidthCm) };
		const auto It = std::find_if(Contents.begin(), Contents.end(), [&](const Entry& E)
		{
			return E.OffsetCm > NewEntry.OffsetCm;
		});
		Contents.insert(It, NewEntry);
		Hand.reset();
		return PlaceResult::Ok;
	}

	std::optional<Item> RoofRack::Take(std::uint32_t Uid)
	{
		const auto It = std::find_if(Contents.begin(), Contents.end(), [&](const Entry& E)
		{
			return E.Object.Uid == Uid;
		});
		if (It == Contents.end())
		{
			return std::nullopt;
		}
		Item Object = It->Object;
		Contents.erase(It);
		return Object;
	}

	double RoofRack::MassKg() const
	{
		double Total = 0.0;
		for (const Entry& E : Contents)
		{
			Total += E.Object.Spec->MassKg;
		}
		return Total;
	}

	double RoofRack::CenterCm() const
	{
		double Sum = 0.0;
		for (const Entry& E : Contents) { Sum += E.Object.Spec->MassKg * (E.OffsetCm + 0.5 * E.Object.Spec->WidthCm); }
		return Contents.empty() ? 0.5 * RoofLengthCm : Sum / MassKg();
	}

	// --- Joueur -------------------------------------------------------------

	double LiftLimitKg(int Carriers)
	{
		return 40.0 * std::max(1, Carriers);
	}

	double PlayerInventory::WalkSpeedFactor() const
	{
		// Rien jusqu'a 12 kg, puis de plus en plus lent.
		return std::clamp(1.0 - (MassKg() - 12.0) * 0.012, 0.35, 1.0);
	}

	bool PlayerInventory::PickUp(const Item& Object, int Carriers)
	{
		if (Hands || !Object.IsValid() || Object.Spec->MassKg > LiftLimitKg(Carriers))
		{
			return false;
		}
		Hands = Object;
		return true;
	}

	PlaceResult PlayerInventory::HandsToPocket(int Index)
	{
		if (!Hands)
		{
			return PlaceResult::NothingToPlace;
		}
		if (Index < 0 || Index >= PocketCount || Hands->Spec->GridW != 1 || Hands->Spec->GridH != 1)
		{
			return PlaceResult::WrongSlot;
		}
		if (Pockets[Index])
		{
			return PlaceResult::SlotTaken;
		}
		Pockets[Index] = std::exchange(Hands, std::nullopt);
		return PlaceResult::Ok;
	}

	PlaceResult PlayerInventory::HandsToBelt(int Index)
	{
		if (!Hands)
		{
			return PlaceResult::NothingToPlace;
		}
		if (Index < 0 || Index >= BeltCount || !Hands->Spec->FitsBelt)
		{
			return PlaceResult::WrongSlot;
		}
		if (BeltSlots[Index])
		{
			return PlaceResult::SlotTaken;
		}
		BeltSlots[Index] = std::exchange(Hands, std::nullopt);
		return PlaceResult::Ok;
	}

	bool PlayerInventory::PocketToHands(int Index)
	{
		if (Hands || Index < 0 || Index >= PocketCount || !Pockets[Index])
		{
			return false;
		}
		Hands = std::exchange(Pockets[Index], std::nullopt);
		return true;
	}

	bool PlayerInventory::BeltToHands(int Index)
	{
		if (Hands || Index < 0 || Index >= BeltCount || !BeltSlots[Index])
		{
			return false;
		}
		Hands = std::exchange(BeltSlots[Index], std::nullopt);
		return true;
	}

	bool PlayerInventory::BackpackToHands(int X, int Y)
	{
		if (Hands)
		{
			return false;
		}
		Hands = Backpack.TakeAt(X, Y);
		return Hands.has_value();
	}

	PlaceResult PlayerInventory::Move(Grid& Trunk, const MoveOrder& Order, double HandsLimitKg)
	{
		using Place = MoveOrder::Place;
		const auto Is = [&](const std::optional<Item>& One) { return One && One->Uid == Order.Uid; };
		Grid* const FromGrid = Order.From == Place::Trunk ? &Trunk : Order.From == Place::Backpack ? &Backpack : nullptr;
		std::optional<Item>* Slot = nullptr;
		if (Order.From == Place::Hands && Is(Hands)) { Slot = &Hands; }
		if (Order.From == Place::Pocket) { for (auto& One : Pockets) { if (Is(One)) { Slot = &One; } } }
		if (Order.From == Place::Belt) { for (auto& One : BeltSlots) { if (Is(One)) { Slot = &One; } } }

		std::optional<Item> Moving;
		std::optional<Grid::Entry> Was;
		if (FromGrid)
		{
			Was = FromGrid->TakeUid(Order.Uid);
			if (Was) { Moving = Was->Object; }
		}
		else if (Slot) { std::swap(Moving, *Slot); }
		if (!Moving) { return PlaceResult::NothingToPlace; }

		PlaceResult Result = PlaceResult::WrongSlot;
		// Les poches et la ceinture ne parlent qu'aux mains : on leur prete l'objet.
		std::optional<Item> Held;
		switch (Order.To)
		{
		case Place::Hands:
			if (Order.From != Place::Hands && Moving->Spec->MassKg > HandsLimitKg) { Result = PlaceResult::TooHeavy; }
			else if (Hands) { Result = PlaceResult::SlotTaken; }
			else { std::swap(Moving, Hands); Result = PlaceResult::Ok; }
			break;
		case Place::Pocket:
		case Place::Belt:
			std::swap(Held, Hands);
			std::swap(Moving, Hands);
			Result = Order.To == Place::Pocket ? HandsToPocket(Order.X) : HandsToBelt(Order.X);
			std::swap(Moving, Hands);
			std::swap(Held, Hands);
			break;
		case Place::Backpack: Result = Backpack.Place(Moving, Order.X, Order.Y, Order.Rotated); break;
		case Place::Trunk: Result = Trunk.Place(Moving, Order.X, Order.Y, Order.Rotated); break;
		default: break;
		}
		if (Moving)
		{
			// Refuse : il retourne exactement d'ou il vient.
			if (Was) { FromGrid->Contents.push_back(*Was); }
			else { std::swap(Moving, *Slot); }
		}
		return Result;
	}

	std::vector<Item> PlayerInventory::Everything() const
	{
		std::vector<Item> All;
		if (Hands) { All.push_back(*Hands); }
		for (const auto& One : Pockets) { if (One) { All.push_back(*One); } }
		for (const auto& One : BeltSlots) { if (One) { All.push_back(*One); } }
		for (const Grid::Entry& E : Backpack.Entries()) { All.push_back(E.Object); }
		return All;
	}

	double PlayerInventory::MassKg() const
	{
		double Total = Backpack.MassKg();
		if (Hands)
		{
			Total += Hands->Spec->MassKg;
		}
		for (const auto& Slot : Pockets)
		{
			Total += Slot ? Slot->Spec->MassKg : 0.0;
		}
		for (const auto& Slot : BeltSlots)
		{
			Total += Slot ? Slot->Spec->MassKg : 0.0;
		}
		return Total;
	}
}
