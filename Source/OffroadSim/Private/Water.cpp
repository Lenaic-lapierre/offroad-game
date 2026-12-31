#include "OffroadSim/Water.h"

#include <algorithm>
#include <cmath>

namespace offroad
{
	namespace
	{
		constexpr double Density = 1000.0;
		constexpr double Gravity = 9.81;
		constexpr double HullLengthM = 3.2;
		constexpr double HullWidthM = 1.32;
		constexpr double HullHeightM = 0.62;

		double Drag(double Cd, double AreaM2, double SpeedMs) { return -0.5 * Density * Cd * AreaM2 * SpeedMs * std::abs(SpeedMs); }
	}

	HullPoint HullColumn(int Index)
	{
		return { (1.5 - Index / 2) * HullLengthM / 4.0, (Index % 2 == 0 ? -0.25 : 0.25) * HullWidthM };
	}

	WaterForce HullWaterForce(double ImmersedM, double Leak, double ForwardMs, double RightMs, double UpMs)
	{
		WaterForce F;
		const double H = std::clamp(ImmersedM, 0.0, HullHeightM);
		if (H <= 0.0) { return F; }
		const double Area = HullLengthM * HullWidthM / HullColumns;
		// Une jeep n'est pas un bateau : portieres et plancher laissent passer l'eau.
		const double Float = 0.50 - 0.35 * std::clamp(Leak, 0.0, 1.0);
		F.UpN = Density * Gravity * Area * H * Float - 900.0 * Area * H * UpMs;
		F.ForwardN = Drag(1.0, HullWidthM * H / HullColumns, ForwardMs);
		F.RightN = Drag(1.2, HullLengthM * H / HullColumns, RightMs);
		return F;
	}

	WaterForce WheelWaterForce(double DepthM, double RadiusM, double WidthM, double ForwardMs, double RightMs)
	{
		WaterForce F;
		const double H = std::clamp(DepthM, 0.0, 2.0 * RadiusM);
		if (H <= 0.0) { return F; }
		const double Angle = std::acos(std::clamp(1.0 - H / RadiusM, -1.0, 1.0));
		const double Side = RadiusM * RadiusM * (Angle - std::sin(Angle) * std::cos(Angle));   // surface mouillee du disque
		F.UpN = Density * Gravity * Side * WidthM * 0.8;
		F.ForwardN = Drag(0.9, WidthM * H, ForwardMs);
		F.RightN = Drag(1.1, Side, RightMs);
		return F;
	}

	double BowWave(double ForwardMs, double DepthM)
	{
		const double V = std::max(0.0, ForwardMs);
		return std::min({ 0.6 * V * V / (2.0 * Gravity), 0.45, 0.8 * std::max(0.0, DepthM) });
	}
}
