#pragma once

#include "OffroadSim/Soil.h"

#include <array>
#include <cstdint>
#include <string>

namespace offroad
{
	enum class Hit : std::uint8_t;
	struct SoundState;

	// Un curseur du panneau de reglages par son qu'on peut distinguer a l'oreille.
	enum class Fader : std::uint8_t
	{
		General,
		Engine, Starter, Turbo, Gears, Shocks, Scrapes, AirRush,
		WheelGravel, WheelEarth, WheelMud, WheelWater, WheelRock, WheelSand, WheelWood,
		StepEarth, StepGravel, StepRock, StepMud, StepWater,
		Rain, RoofRain, River, Wind, Birds, Summit,
		Door, Hood, Handbrake, Lever, Tool, Chain, Hoist, Objects, Splash,
		Count
	};
	inline constexpr int FaderCount = static_cast<int>(Fader::Count);

	struct OFFROADSIM_API FaderInfo
	{
		const char* Key;     // dans le fichier de reglages
		const char* Label;   // a l'ecran
		const char* Group;
	};
	OFFROADSIM_API const FaderInfo& InfoOf(Fader Which);
	OFFROADSIM_API Fader FaderOf(Hit Kind);

	struct OFFROADSIM_API SoundLevels
	{
		static constexpr float Most = 4.0f;   // quatre fois plus fort : +12 dB
		std::array<float, FaderCount> Gain;

		SoundLevels() { Gain.fill(1.0f); }
		float Of(Fader Which) const { return Gain[static_cast<size_t>(Which)]; }
		void Set(Fader Which, float Value);
		// Un seul son audible, au niveau choisi.
		SoundLevels Solo(Fader Which) const;

		// Une ligne par son : "moteur = 120", en pourcentage. Ce qui est inconnu ou illisible est ignore.
		std::string Write() const;
		int Read(const std::string& Text);   // nombre de lignes comprises
	};

	// Une situation ou ce son s'entend bien, pour l'ecouter seul. Rend le bruit bref a rejouer, ou Hit::Count.
	OFFROADSIM_API Hit SceneOf(Fader Which, SoundState& State);
}
