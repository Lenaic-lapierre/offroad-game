#pragma once

// Tous les reglages de la jeep au meme endroit.

#include <algorithm>
#include <cmath>

namespace offroad::tuning
{
	// Chassis
	constexpr double BodyMassKg = 905.0;
	// Hauteur du poids de la caisse. Plus haut, la jeep se couche dans les virages (partie d'essai « tonneaux ») :
	// a 0,75 m, 2 retournements sur 42 et 25 degres de devers en moyenne ; a 0,55 m, aucun et 21 degres.
	constexpr double BodyUpM = 0.55;
	constexpr double TrackM = 1.45;

	// Suspension
	constexpr double FreeStrutM = 0.545;
	constexpr double TravelM = 0.245;            // moitie pour descendre dans un trou, moitie pour encaisser une bosse
	constexpr double BumpStopRate = 180000.0;
	// Un amortisseur freine surtout la detente : la roue avale la bosse, puis la caisse redescend sans rebondir.
	constexpr double DampCompress = 0.75, DampExtend = 1.25;

	// Moteur et transmission
	constexpr double IdleRpm = 750.0;
	constexpr double BasePressureBar = 10.3;     // pression moyenne d'un cylindre bien rempli
	constexpr double FillBestRpm = 2200.0;
	constexpr double FillSpreadRpm = 4200.0;
	constexpr double BoostGain = 0.75;           // l'air comprime chauffe, on n'en garde qu'une partie
	constexpr double TurboLagS = 0.5;
	constexpr double PistonWearPerBar = 0.0004;  // par seconde et par bar de trop
	constexpr double GearRatios[] = { 4.0, 2.35, 1.45, 1.0 };
	constexpr double ReverseRatio = 4.0;
	constexpr double LowRangeRatio = 2.7;
	constexpr double FinalRatio = 4.1;
	constexpr double DrivelineEfficiency = 0.88;

	// Roues
	constexpr double WheelInertia = 1.6;
	constexpr double BrakeTorqueNm = 1700.0;
	constexpr double HandbrakeTorqueNm = 1500.0;
	constexpr double TyreStiffnessPerN = 45.0;   // raideur au sol, par newton de charge
	constexpr double TyreDampingPerN = 1.2;
	constexpr double TyreRelaxationM = 0.35;
	constexpr double RollingResistance = 0.015;

	// Temperature moteur
	constexpr double AmbientC = 20.0;
	constexpr double ThermostatC = 88.0;
	constexpr double OverheatC = 118.0;
	constexpr double ThermalMass = 45000.0;      // J/K
	constexpr double FanConductance = 520.0;     // W/K, radiateur neuf
	constexpr double AirConductance = 25.0;      // W/K par m/s
	constexpr double BoilC = 135.0;              // l'eau bout : la temperature ne monte plus
	constexpr double OverheatWearPerDegree = 0.00012; // par seconde et par degre de trop

	// Degats. En dessous des seuils, il n'y a aucune usure.
	constexpr double TyreHurtSpeed = 3.0;
	constexpr double TyrePunctureSpeed = 5.5;
	constexpr double TyreWearPerMs = 0.12;
	constexpr double SuspensionHurtSpeed = 4.0;
	constexpr double SuspensionWearPerMs = 0.06;
	constexpr double ScrapeMinForceN = 400.0;
	constexpr double ScrapeWorkToDestroyJ = 60000.0;

	// Effet de l'etat des pieces. Au-dessus de 85 %, une piece marche comme neuve.
	constexpr double NoEffectAbove = 0.85;

	inline double Fade(double Condition, double AtZero)
	{
		const double T = std::clamp(Condition / NoEffectAbove, 0.0, 1.0);
		return AtZero + (1.0 - AtZero) * T;
	}
	inline double ShaftEfficiency(double C) { return C <= 0.0 ? 0.0 : Fade(C, 0.45); }
	inline double BlockHealth(double C) { return C <= 0.0 ? 0.0 : Fade(C, 0.60); }
	inline double HeadHealth(double C) { return C <= 0.0 ? 0.0 : Fade(C, 0.50); }
	inline double PistonHealth(double C) { return C <= 0.0 ? 0.0 : Fade(C, 0.35); }
	inline double TurboHealth(double C) { return Fade(C, 0.0); }
	inline double FilterHealth(double C) { return Fade(C, 0.40); }
	inline double RadiatorHealth(double C) { return Fade(C, 0.10); }
	inline double DamperHealth(double C) { return Fade(C, 0.15); }
	inline double SpringSag(double C) { return 0.07 * (1.0 - Fade(C, 0.0)); }
}
