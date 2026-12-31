#pragma once

#include "OffroadSim/Link.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// La sauvegarde : des morceaux nommes, avec un controle a la fin. Un morceau inconnu est ignore,
// un fichier coupe ou abime est refuse en entier.
namespace offroad
{
	struct OFFROADSIM_API SaveFile
	{
		static constexpr int Version = 1;
		std::vector<std::pair<std::string, Bytes>> Parts;

		void Put(const char* Name, Bytes Data) { Parts.push_back({ Name, std::move(Data) }); }
		const Bytes* Find(const char* Name) const;
		void Write(Bytes& Out) const;
		bool Read(const Bytes& In);
	};

	// Copie du sol, carre par carre, un petit temps par image : le jeu ne se fige pas, meme apres des heures de piste.
	// Seuls les carres qui ont change depuis la derniere fois sont reecrits.
	class OFFROADSIM_API GroundCopy
	{
	public:
		using Piece = std::shared_ptr<const Bytes>;
		void Begin(const GroundField& Field);
		// Vrai une fois fini. BudgetMs negatif : tout, tout de suite.
		bool Continue(const GroundField& Field, double BudgetMs);
		std::vector<Piece> Take() const;
		double Clock() const { return ClockS; }
		size_t Rewritten() const { return Fresh; }
		// Le meme format que SharedGround::WriteAll.
		static void Join(double Clock, const std::vector<Piece>& Pieces, Bytes& Out);

	private:
		struct Known { std::uint32_t Version = 0, Nudges = 0; bool Flowing = false; double LastPass = 0.0; Piece Data; };
		std::unordered_map<std::uint64_t, Known> Pieces;
		std::vector<std::uint64_t> Left;
		double ClockS = 0.0;
		size_t Fresh = 0;
	};
}
