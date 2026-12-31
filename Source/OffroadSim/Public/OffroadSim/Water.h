#pragma once

#include "OffroadSim/Items.h"

#include <array>

namespace offroad
{
	// La coque est decoupee en colonnes : 4 dans la longueur, 2 dans la largeur, plus une par roue.
	constexpr int HullColumns = 8;

	struct HullPoint { double Forward = 0.0, Right = 0.0; };
	OFFROADSIM_API HullPoint HullColumn(int Index);

	struct WaterForce { double UpN = 0.0, ForwardN = 0.0, RightN = 0.0; };

	// Une colonne de caisse. ImmersedM : hauteur d'eau au-dessus du bas de caisse.
	// Les vitesses sont celles de la caisse par rapport a l'eau, dans le repere de la jeep.
	// Leak : 0 = etanche, 1 = pleine d'eau. L'eau entre peu a peu, la jeep flotte donc de moins en moins.
	OFFROADSIM_API WaterForce HullWaterForce(double ImmersedM, double Leak, double ForwardMs, double RightMs, double UpMs);
	// Une roue. DepthM : hauteur d'eau au-dessus du bas de la roue.
	OFFROADSIM_API WaterForce WheelWaterForce(double DepthM, double RadiusM, double WidthM, double ForwardMs, double RightMs);

	// Vague poussee devant la jeep : a pied c'est rien, trop vite elle atteint la prise d'air.
	OFFROADSIM_API double BowWave(double ForwardMs, double DepthM);

	// Prise d'air du moteur : avant, droite, hauteur au-dessus du sol, en metres.
	constexpr double IntakeForwardM = 1.15;
	constexpr double IntakeRightM = 0.35;
	constexpr double IntakeUpM = 0.98;
}
