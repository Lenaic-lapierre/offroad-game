#pragma once

#include "OffroadSim/Items.h"
#include "OffroadSim/Soil.h"

namespace offroad
{
	// Pluie et eau dans le sol. La pluie mouille en quelques minutes, le soleil seche plus lentement.
	class OFFROADSIM_API Weather
	{
	public:
		void Step(double Dt);
		void SetRaining(bool Want);
		bool IsRaining() const { return Wanted > 0.5; }

		double Rain = 0.0;    // intensite actuelle, 0 a 1
		double Water = 0.0;   // eau accumulee dans le sol, 0 a 1
		// Eau qui stagne dans les creux et les ornieres. Elle part deux a trois fois moins vite que l'humidite du sol.
		// Une partie commence avec quelques flaques d'une pluie d'avant.
		double Pools = StartPools;
		Wetness Now() const { return { Water, Pools }; }

		static constexpr double SoakSeconds = 150.0;
		static constexpr double DrySeconds = 900.0;
		static constexpr double PoolSoakSeconds = 210.0;
		static constexpr double PoolDrySeconds = 2300.0;
		static constexpr double StartPools = 0.45;

	private:
		double Wanted = 0.0;
		double NextChange = 480.0;
		unsigned Seed = 7;
	};

	// La brume, de 0 a 1. Valley : les nappes au fond des vallees et sur l'eau. Woods : la foret qui fume apres la pluie.
	struct Mist { double Valley = 0.0, Woods = 0.0; };
	OFFROADSIM_API Mist MistAt(double Hour, double Water, double Rain);

	// Humidite d'un endroit : les creux deja boueux gardent presque toute l'eau, la terre haute en laisse filer.
	OFFROADSIM_API double WetMoisture(double Base, double Water);
	// Le meme endroit, s'il retient l'eau (World::HoldsAt) : il reste gras tant que les flaques sont la.
	OFFROADSIM_API double HeldMoisture(double Moisture, double Holds, double Pools);
}
