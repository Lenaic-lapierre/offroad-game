#include "OffroadSim/Save.h"

#include <algorithm>
#include <chrono>

namespace offroad
{
	namespace { constexpr std::int64_t Magic = 0x5650464f; }   // "OFPV"

	const Bytes* SaveFile::Find(const char* Name) const
	{
		for (const auto& [Known, Data] : Parts) { if (Known == Name) { return &Data; } }
		return nullptr;
	}

	void SaveFile::Write(Bytes& Out) const
	{
		Out.clear();
		size_t Size = 32;
		for (const auto& [Name, Data] : Parts) { Size += Name.size() + Data.size() + 16; }
		Out.reserve(Size);
		ByteWriter W(Out);
		W.Whole(Magic, 4);
		W.Whole(Version, 2);
		W.Whole(static_cast<std::int64_t>(Parts.size()), 2);
		for (const auto& [Name, Data] : Parts)
		{
			W.Whole(static_cast<std::int64_t>(Name.size()), 1);
			for (const char C : Name) { W.Whole(C, 1); }
			W.Whole(static_cast<std::int64_t>(Data.size()), 8);
			Out.insert(Out.end(), Data.begin(), Data.end());
		}
		const std::uint64_t Sum = StateIO::Print(Out);
		W.Whole(static_cast<std::int64_t>(Sum), 8);
	}

	bool SaveFile::Read(const Bytes& In)
	{
		Parts.clear();
		if (In.size() < 16) { return false; }
		const size_t Body = In.size() - 8;
		ByteReader Tail(In.data() + Body, 8);
		if (static_cast<std::uint64_t>(Tail.Whole(8, false)) != StateIO::Print(Bytes(In.begin(), In.begin() + static_cast<std::ptrdiff_t>(Body)))) { return false; }
		ByteReader R(In.data(), Body);
		if (R.Whole(4, false) != Magic || R.Whole(2, false) != Version) { return false; }
		size_t At = 8;
		const std::int64_t Count = R.Whole(2, false);
		for (std::int64_t I = 0; I < Count; ++I)
		{
			ByteReader Head(In.data() + At, Body - At);
			const size_t Long = static_cast<size_t>(Head.Whole(1, false));
			std::string Name;
			for (size_t K = 0; K < Long; ++K) { Name.push_back(static_cast<char>(Head.Whole(1, true))); }
			const std::uint64_t Size = static_cast<std::uint64_t>(Head.Whole(8, false));
			At += 9 + Long;
			if (!Head.Good() || At > Body || Size > Body - At) { Parts.clear(); return false; }
			Parts.push_back({ Name, Bytes(In.begin() + static_cast<std::ptrdiff_t>(At), In.begin() + static_cast<std::ptrdiff_t>(At + Size)) });
			At += static_cast<size_t>(Size);
		}
		return At == Body;
	}

	void GroundCopy::Begin(const GroundField& Field)
	{
		Left.clear();
		Fresh = 0;
		std::erase_if(Pieces, [&Field](const auto& Pair) { return Field.AllTiles().find(Pair.first) == Field.AllTiles().end(); });
		Left.reserve(Field.AllTiles().size());
		for (const auto& Pair : Field.AllTiles()) { Left.push_back(Pair.first); }
	}

	bool GroundCopy::Continue(const GroundField& Field, double BudgetMs)
	{
		const auto Start = std::chrono::steady_clock::now();
		while (!Left.empty())
		{
			const std::uint64_t Key = Left.back();
			Left.pop_back();
			const auto Found = Field.AllTiles().find(Key);
			if (Found == Field.AllTiles().end()) { continue; }
			Known& K = Pieces[Key];
			// Une boue peut finir de couler sans changer de forme.
			const GroundField::Tile& T = Found->second;
			if (K.Data && K.Version == T.Version && K.Nudges == T.Nudges && K.Flowing == T.Flowing && K.LastPass == T.LastPass) { continue; }
			auto Data = std::make_shared<Bytes>();
			ByteWriter W(*Data);
			SharedGround::WriteTile(W, T);
			K = { T.Version, T.Nudges, T.Flowing, T.LastPass, Data };
			++Fresh;
			if (BudgetMs >= 0.0 && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count() > BudgetMs) { break; }
		}
		ClockS = Field.Now();
		return Left.empty();
	}

	std::vector<GroundCopy::Piece> GroundCopy::Take() const
	{
		// Toujours dans le meme ordre : la meme partie donne le meme fichier.
		std::vector<std::pair<std::uint64_t, Piece>> Sorted;
		Sorted.reserve(Pieces.size());
		for (const auto& Pair : Pieces) { Sorted.push_back({ Pair.first, Pair.second.Data }); }
		std::sort(Sorted.begin(), Sorted.end(), [](const auto& A, const auto& B) { return A.first < B.first; });
		std::vector<Piece> Out;
		Out.reserve(Sorted.size());
		for (auto& Pair : Sorted) { Out.push_back(std::move(Pair.second)); }
		return Out;
	}

	void GroundCopy::Join(double Clock, const std::vector<Piece>& Pieces, Bytes& Out)
	{
		size_t Size = 12;
		for (const Piece& P : Pieces) { Size += P->size(); }
		Out.clear();
		Out.reserve(Size);
		ByteWriter W(Out);
		W.F64(Clock);
		W.Whole(static_cast<std::int64_t>(Pieces.size()), 4);
		for (const Piece& P : Pieces) { Out.insert(Out.end(), P->begin(), P->end()); }
	}
}
