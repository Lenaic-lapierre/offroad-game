#pragma once

#include "OffroadSim/Soil.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace offroad
{
	// Les enregistrements prepares par Tools/SoundPrep.cpp.
	enum class Clip : std::uint8_t
	{
		Rain, RoofRain, River, Wind, Birds, Evening, GravelRoll, EarthRoll, Hoist,
		StepGravel, StepGrass, StepMud, StepWater, Ratchet, Impact,
		HandbrakeOn, HandbrakeOff, DoorOpen, DoorClose, Chain, Hood, Splash,
		Engine, EngineStart, EngineStop, WetStart, Count
	};
	OFFROADSIM_API const char* ClipName(Clip Which);   // nom du fichier, sans .wav

	class OFFROADSIM_API SoundBank
	{
	public:
		struct Take { std::uint32_t From = 0, Long = 0; };
		struct Recording
		{
			std::vector<std::int16_t> Data;   // 48 kHz, entrelace
			int Channels = 1;
			std::vector<Take> Takes;
			std::uint32_t Frames() const { return static_cast<std::uint32_t>(Data.size() / static_cast<size_t>(Channels)); }
		};
		// Un cycle du moteur enregistre : quatre allumages.
		struct Cycle { float At = 0.0f, Hz = 0.0f, Slope = 0.0f, Loud = 0.0f, Clean = 0.0f; };

		// ReadFile rend les octets d'un fichier du dossier Sons/Prets. Rend faux et explique si la banque est incomplete.
		bool Load(const std::function<bool(const std::string&, std::vector<std::uint8_t>&)>& ReadFile, std::string& Problem);

		const Recording& Get(Clip Which) const { return Clips[static_cast<size_t>(Which)]; }
		const std::vector<Cycle>& EngineCycles() const { return Cycles; }
		size_t Bytes() const;

	private:
		std::array<Recording, static_cast<size_t>(Clip::Count)> Clips;
		std::vector<Cycle> Cycles;
	};
}
