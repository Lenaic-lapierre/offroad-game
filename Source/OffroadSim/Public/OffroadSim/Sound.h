#pragma once

#include "OffroadSim/Soil.h"
#include "OffroadSim/SoundBank.h"
#include "OffroadSim/SoundLevels.h"

#include <array>
#include <cstdint>
#include <memory>

namespace offroad
{
	// Le melange sonore du jeu. Les enregistrements (SoundBank) donnent la matiere ; le calcul suit ce qu'ils
	// ne savent pas faire : regime exact, nombre de cylindres, piston mort, turbo. Sans banque, tout est calcule.
	// Le jeu decrit ce qui se passe (SoundState) et signale les bruits brefs (Hit).

	enum class Hit : std::uint8_t
	{
		StepEarth, StepGravel, StepRock, StepMud, StepWater,
		Gear, Door, Hood, Tool, Chain, Thump, Clunk, Scrape, Splash, EngineDies,
		DoorOpen, HandbrakeOn, HandbrakeOff, EngineStart, EngineStop, WetStart, HoodOpen, Count
	};

	struct EngineSound
	{
		double Rpm = 0.0;
		double Load = 0.0;            // pied sur l'accelerateur, 0 a 1
		int Cylinders = 4;
		std::array<double, 8> Strength{ 1, 1, 1, 1, 1, 1, 1, 1 };   // 0 : cylindre mort
		double BoostBar = 0.0;
		double Wear = 0.0;            // 0 neuf, 1 use : cliquetis
		double GearHz = 0.0;          // chant des pignons
		bool Starter = false;         // le demarreur tourne
	};

	struct RollSound
	{
		double SpeedMs = 0.0;
		double SlipMs = 0.0;
		double Moisture = 0.0;
		double WaterM = 0.0;
		GroundKind Ground = GroundKind::Earth;
		bool Grounded = false;
	};

	struct SoundState
	{
		EngineSound Engine;
		std::array<RollSound, 4> Wheels;
		double JeepDistanceM = 0.0;
		double JeepPan = 0.0;         // -1 gauche, 1 droite
		double InCab = 0.0;           // 1 : on est assis dans la jeep
		double Covered = 0.0;         // 1 : un toit au-dessus de la tete
		double Room = 0.0;            // 1 : le garage resonne
		double AirMs = 0.0;           // vent de la vitesse
		double Wind = 0.2;
		double Rain = 0.0;
		double River = 0.0;           // 1 : au bord de l'eau
		double RiverPan = 0.0;
		double Flood = 0.0;           // crue, 0 a 1
		double Birds = 0.0;
		double Evening = 0.0;         // ambiance du point de vue
		double Hoist = 0.0;           // palan en marche
		double HoistPan = 0.0;
		double Volume = 1.0;
		SoundLevels Levels;           // les curseurs du joueur
	};

	class OFFROADSIM_API Soundscape
	{
	public:
		explicit Soundscape(double SampleRate = 48000.0);
		~Soundscape();
		Soundscape(const Soundscape&) = delete;
		Soundscape& operator=(const Soundscape&) = delete;

		// Graine : pour que deux parties ne sonnent pas pareil.
		void Use(std::shared_ptr<const SoundBank> Bank, std::uint32_t Seed);
		void Set(const SoundState& State);
		void Play(Hit Kind, double Volume = 1.0, double Pan = 0.0);
		// Echantillons stereo entrelaces, entre -1 et 1. Aucune allocation.
		void Render(float* Out, int Frames);

		// Force actuelle de ce son avant son curseur, pour montrer lesquels jouent en ce moment.
		float ActivityOf(Fader Which) const;

		// Pour les essais : derniere prise tiree au hasard, et dernier cycle de moteur choisi.
		int LastTake(Clip Which) const;
		int LastCycle() const;

	private:
		struct Mixer;
		std::unique_ptr<Mixer> Inside;
	};
}
