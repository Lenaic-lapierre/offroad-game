#include "OffroadSim/Spray.h"

#include <algorithm>
#include <cmath>

namespace offroad
{
	namespace
	{
		// De 0 a 1 quand V va de From a To. From peut etre le plus grand.
		double Ramp(double From, double To, double V)
		{
			const double T = std::clamp((V - From) / (To - From), 0.0, 1.0);
			return T * T * (3.0 - 2.0 * T);
		}
	}

	WheelSpray WheelSpray::Of(const WheelTouch& T)
	{
		WheelSpray Out;
		const double Speed = std::abs(T.SpeedMs), Slip = std::min(std::abs(T.SlipMs), 9.0);
		if (T.WaterM > 0.05)
		{
			const double Fast = std::min(Speed, 8.0);
			Out.Drops = Speed > 0.8 ? 14.0 * Fast : 0.0;
			Out.Mist = 0.8 * Ramp(1.2, 6.0, Speed);
			return Out;
		}
		const double Wet = std::clamp(T.Moisture, 0.0, 1.0);
		const double Dry = (1.0 - Ramp(0.30, 0.50, Wet)) * (1.0 - Ramp(0.0, 0.15, T.Rain));
		// Rouler souleve la poussiere, patiner la souffle derriere la roue.
		const double Stir = std::min(1.0, Ramp(1.5, 13.0, Speed) + 0.8 * Ramp(0.8, 6.0, Slip));
		const double Dig = Slip > 0.7 ? Slip : 0.0;
		// Une route mouillee fume aussi, d'eau.
		const double Soaked = Ramp(0.35, 0.8, std::max(Wet, T.Rain));
		switch (T.Ground)
		{
		case GroundKind::Gravel:
			Out.Dust = 0.85 * Dry * Stir;
			Out.Stones = 3.6 * Dig + 0.5 * std::max(0.0, Speed - 3.0);
			Out.Mist = 0.35 * Soaked * Ramp(6.0, 15.0, Speed);
			break;
		case GroundKind::Earth:
			Out.Dust = Dry * Stir * (0.10 + 0.90 * T.Bare) * (1.0 - 0.60 * T.Woods);
			Out.Clods = (1.0 - Ramp(0.28, 0.45, Wet)) * 4.0 * Dig;
			Out.Mud = Ramp(0.28, 0.45, Wet) * ((Slip > 0.8 ? 11.0 * Slip * Wet : 0.0) + Ramp(0.45, 0.65, Wet) * 1.2 * std::max(0.0, Speed - 2.0));
			break;
		case GroundKind::Sand:
			Out.Dust = 0.75 * Dry * Stir;
			Out.Clods = 5.0 * Dig * Dry;
			break;
		case GroundKind::Rock:
			// La pierre nue ne garde qu'un peu de farine.
			Out.Dust = 0.30 * Dry * Stir;
			Out.Stones = 1.6 * Dig + 0.15 * std::max(0.0, Speed - 3.0);
			Out.Mist = 0.25 * Soaked * Ramp(6.0, 15.0, Speed);
			break;
		case GroundKind::Snow:
			Out.Powder = (0.35 + 0.65 * (1.0 - Ramp(0.3, 0.7, Wet))) * std::min(1.0, Ramp(1.5, 10.0, Speed) + Ramp(0.6, 4.0, Slip));
			Out.Lumps = 5.0 * Dig;
			break;
		case GroundKind::Wood: break;
		}
		return Out;
	}

	EngineSmoke EngineSmoke::Of(const Jeep& Car, const Controls& Input)
	{
		EngineSmoke Out;
		const EngineBuild& Motor = Car.Motor;
		// La vapeur sort du capot meme moteur coupe, tant qu'il est brulant.
		Out.Steam = Ramp(112.0, 130.0, Car.EngineTempC());
		if (Car.EngineRpm() < 300.0 || !Motor.HasBlock()) { return Out; }
		const double Gas = std::clamp(Input.Throttle, 0.0, 1.0), Rpm = Car.EngineRpm();
		Out.HasPipe = Motor.Part(EngineSlot::Exhaust).has_value();
		Out.Flow = std::min(1.0, (0.10 + 0.90 * std::min(1.0, Rpm / 4500.0)) * (0.35 + 0.65 * Gas));
		Out.Vapor = 0.55 * (1.0 - Ramp(35.0, 65.0, Car.EngineTempC()));

		// A fond et trop bas dans les tours, il etouffe : trop d'essence pour l'air qu'il avale. Une admission bouchee aussi.
		const auto& Intake = Motor.Part(EngineSlot::Intake);
		const double Choked = Intake ? Ramp(0.45, 0.10, Intake->Condition) : 0.0;
		Out.Black = std::min(1.0, Ramp(0.70, 1.0, Gas) * (0.14 + 0.60 * Ramp(3800.0, 1800.0, Rpm)) + 0.9 * Choked * (0.25 + 0.75 * Gas));

		double Worst = Motor.Block()->Condition;
		for (int C = 0; C < Motor.Cylinders(); ++C) { if (Motor.Piston(C)) { Worst = std::min(Worst, Motor.Piston(C)->Condition); } }
		Out.Blue = Ramp(0.50, 0.12, Worst) * (0.45 + 0.55 * Gas);

		const auto& Head = Motor.Part(EngineSlot::Head);
		Out.White = Head ? Ramp(0.45, 0.10, Head->Condition) * (0.6 + 0.4 * Gas) : 0.0;
		return Out;
	}
}
