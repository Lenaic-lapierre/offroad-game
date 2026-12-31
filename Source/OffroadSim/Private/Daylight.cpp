#include "OffroadSim/Items.h"
#include "OffroadSim/Daylight.h"

#include <algorithm>
#include <cmath>

namespace offroad
{
	namespace
	{
		constexpr double Degree = 3.14159265358979323846 / 180.0;
		// Heure d'ete, a 7,6 degres de longitude est.
		constexpr double Noon = 13.5;

		// Turn : angle parcouru depuis le plein sud. Tilt : hauteur de l'astre au-dessus de l'equateur du ciel.
		Heaven Find(double TurnDeg, double TiltDeg)
		{
			const double Turn = TurnDeg * Degree, Tilt = TiltDeg * Degree, Lat = LatitudeDeg * Degree;
			Heaven H;
			H.Dir[0] = std::sin(Lat) * std::cos(Tilt) * std::cos(Turn) - std::cos(Lat) * std::sin(Tilt);
			H.Dir[1] = std::cos(Tilt) * std::sin(Turn);
			H.Dir[2] = std::sin(Lat) * std::sin(Tilt) + std::cos(Lat) * std::cos(Tilt) * std::cos(Turn);
			H.HeightDeg = std::asin(std::clamp(H.Dir[2], -1.0, 1.0)) / Degree;
			return H;
		}
	}

	Heaven SunAt(double Hour) { return Find((Hour - Noon) * 15.0, 6.0); }

	Heaven MoonAt(double Hour) { return Find((Hour - Noon) * 15.0 - 165.0, 12.0); }

	double NightAt(double Hour)
	{
		const double T = std::clamp((1.0 - SunAt(Hour).HeightDeg) / 10.0, 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	double StarTurn(double Hour) { return (Hour - Noon) * 15.0 * Degree; }

	double DayClock::SecondsPerHour(double AtHour)
	{
		if (AtHour < 6.3 || AtHour >= 20.7) { return NightHourS; }
		return AtHour < 9.5 || AtHour >= 17.0 ? GoldenHourS : DayHourS;
	}

	void DayClock::Step(double Dt)
	{
		if (Pace > 0.0 && Dt > 0.0) { Set(Hour + Pace * Dt / SecondsPerHour(Hour)); }
	}

	void DayClock::SetPace(double NewPace)
	{
		if (std::isfinite(NewPace)) { Pace = std::clamp(NewPace, 0.0, FastPace); }
	}

	void DayClock::Follow(double HostHour, double HostPace)
	{
		if (!std::isfinite(HostHour)) { return; }
		SetPace(HostPace);
		const double Off = std::remainder(HostHour - Hour, 24.0);
		Set(std::abs(Off) > 0.02 + 0.01 * Pace || Pace == 0.0 ? HostHour : Hour + 0.2 * Off);
	}

	void DayClock::Set(double NewHour)
	{
		if (!std::isfinite(NewHour)) { return; }
		Hour = std::fmod(NewHour, 24.0);
		if (Hour < 0.0) { Hour += 24.0; }
		if (Hour >= 24.0) { Hour = 0.0; }
	}
}
