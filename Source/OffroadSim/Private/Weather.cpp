#include "OffroadSim/Weather.h"

#include <algorithm>
#include <cmath>

namespace offroad
{
	void Weather::SetRaining(bool Want)
	{
		Wanted = Want ? 1.0 : 0.0;
		// Averse de 3 a 6 minutes, puis 6 a 12 minutes de repit.
		Seed = Seed * 1103515245u + 12345u;
		const double Random = ((Seed >> 16) & 0x7fff) / 32767.0;
		NextChange = Want ? 180.0 + 180.0 * Random : 360.0 + 360.0 * Random;
	}

	void Weather::Step(double Dt)
	{
		NextChange -= Dt;
		if (NextChange <= 0.0) { SetRaining(!IsRaining()); }
		Rain += std::clamp(Wanted - Rain, -Dt / 12.0, Dt / 12.0);
		Water = std::clamp(Water + Dt * (Rain / SoakSeconds - (1.0 - Rain) / DrySeconds), 0.0, 1.0);
		Pools = std::clamp(Pools + Dt * (Rain / PoolSoakSeconds - (1.0 - Rain) / PoolDrySeconds), 0.0, 1.0);
	}

	Mist MistAt(double Hour, double Water, double Rain)
	{
		const auto Rise = [](double A, double B, double X) { const double T = std::clamp((X - A) / (B - A), 0.0, 1.0); return T * T * (3.0 - 2.0 * T); };
		Mist Now;
		// L'air froid de la nuit coule au fond des vallees. Le soleil le chauffe : les nappes sont parties vers 11 h.
		const double Dawn = Rise(3.5, 6.4, Hour) * (1.0 - Rise(8.4, 11.0, Hour));
		const double Late = 0.45 * std::max(Rise(19.2, 21.5, Hour), 1.0 - Rise(3.5, 6.4, Hour));
		const double Damp = std::clamp(Water, 0.0, 1.0);
		Now.Valley = std::max(std::max(Dawn, Late), 0.40 * Rise(0.10, 0.60, Damp) + 0.20 * Rain);
		// Juste apres l'averse, la foret fume. Pendant, la pluie rabat la vapeur au sol.
		Now.Woods = std::max(0.30 * Dawn, Rise(0.08, 0.45, Damp) * (1.0 - 0.45 * Rain));
		return Now;
	}

	double WetMoisture(double Base, double Water)
	{
		const double T = std::clamp((Base - 0.30) / 0.35, 0.0, 1.0);
		const double Keeps = 0.42 + 0.20 * T * T * (3.0 - 2.0 * T);
		return std::clamp(Base + Water * Keeps * (1.0 - Base), 0.0, 1.0);
	}

	double HeldMoisture(double Moisture, double Holds, double Pools)
	{
		constexpr double Greasy = 0.62;   // « terre grasse » : on glisse et on s'enfonce un peu, sans s'embourber
		return Moisture + std::max(0.0, Greasy - Moisture) * Holds * std::sqrt(std::clamp(Pools, 0.0, 1.0));
	}
}
