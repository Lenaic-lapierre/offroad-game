#include "OffroadSim/SoundBank.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace offroad
{
	const char* ClipName(Clip Which)
	{
		static const char* const Names[] = {
			"pluie", "pluie_toit", "riviere", "vent", "oiseaux", "soir", "roues_gravier", "roues_terre", "palan",
			"pas_gravier", "pas_herbe", "pas_boue", "pas_eau", "cle", "choc",
			"frein_serre", "frein_lache", "portiere_ouvre", "portiere_ferme", "chaine", "capot", "plouf",
			"moteur", "demarrage", "arret", "demarrage_noye" };
		static_assert(sizeof(Names) / sizeof(Names[0]) == static_cast<size_t>(Clip::Count));
		return Which < Clip::Count ? Names[static_cast<size_t>(Which)] : "";
	}

	// Les WAV ecrits par SoundPrep : 16 bits, 48 kHz, sans surprise.
	static bool Decode(const std::vector<std::uint8_t>& B, SoundBank::Recording& Out)
	{
		if (B.size() < 46 || std::memcmp(B.data(), "RIFF", 4) != 0 || std::memcmp(&B[36], "data", 4) != 0) { return false; }
		Out.Channels = B[22];
		const std::uint32_t Rate = B[24] | (B[25] << 8) | (B[26] << 16);
		if ((Out.Channels != 1 && Out.Channels != 2) || Rate != 48000 || B[34] != 16) { return false; }
		Out.Data.resize((B.size() - 44) / 2);
		std::memcpy(Out.Data.data(), &B[44], Out.Data.size() * 2);
		return Out.Frames() > 1;
	}

	bool SoundBank::Load(const std::function<bool(const std::string&, std::vector<std::uint8_t>&)>& ReadFile, std::string& Problem)
	{
		std::vector<std::uint8_t> Raw;
		if (!ReadFile("banque.txt", Raw)) { Problem = "banque.txt absent"; return false; }
		const std::string Text(Raw.begin(), Raw.end());
		for (size_t At = 0; At < Text.size();)
		{
			const size_t End = std::min(Text.find('\n', At), Text.size());
			const std::string Line = Text.substr(At, End - At);
			At = End + 1;
			if (Line.rfind("#cycles ", 0) == 0)
			{
				const char* P = Line.c_str() + 8;
				while (*P)
				{
					float V[5] = {};
					char* Next = nullptr;
					bool Good = true;
					for (float& Value : V) { Value = std::strtof(P, &Next); Good = Good && Next != P; P = Next; if (*P == ':') { ++P; } }
					if (!Good) { break; }
					Cycles.push_back({ V[0], V[1], V[2], V[3], V[4] });
					while (*P == ' ') { ++P; }
				}
				continue;
			}
			const size_t Space = Line.find(' ');
			if (Space == std::string::npos) { continue; }
			const std::string Name = Line.substr(0, Space);
			for (size_t I = 0; I < Clips.size(); ++I)
			{
				if (Name != ClipName(static_cast<Clip>(I))) { continue; }
				Recording& R = Clips[I];
				if (!ReadFile(Name + ".wav", Raw) || !Decode(Raw, R)) { Problem = Name + ".wav illisible"; return false; }
				const char* P = Line.c_str() + Space + 1;
				std::strtol(P, const_cast<char**>(&P), 10);
				while (*P == ' ')
				{
					Take T;
					T.From = static_cast<std::uint32_t>(std::strtoul(P, const_cast<char**>(&P), 10));
					if (*P == ':') { ++P; }
					T.Long = static_cast<std::uint32_t>(std::strtoul(P, const_cast<char**>(&P), 10));
					if (T.Long > 1 && T.From + T.Long <= R.Frames()) { R.Takes.push_back(T); }
				}
			}
		}
		for (size_t I = 0; I < Clips.size(); ++I)
		{
			if (Clips[I].Takes.empty()) { Problem = std::string(ClipName(static_cast<Clip>(I))) + " manque"; return false; }
		}
		if (Cycles.size() < 50) { Problem = "reperes du moteur absents"; return false; }
		return true;
	}

	size_t SoundBank::Bytes() const
	{
		size_t Sum = 0;
		for (const Recording& R : Clips) { Sum += R.Data.size() * 2; }
		return Sum;
	}
}
