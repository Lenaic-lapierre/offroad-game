#pragma once

#include "OffroadSim/Items.h"

#include <string>

namespace offroad
{
	// Un sol = quelques parametres. Sol dur : BearingModulus = 0, la roue ne s'enfonce pas.
	enum class GroundKind : std::uint8_t { Earth, Gravel, Rock, Sand, Wood, Snow };

	struct Soil
	{
		std::string Name;
		GroundKind Kind = GroundKind::Earth;
		double Wet = 0.2;             // 0 sec, 1 gorge d'eau
		double TanPhi = 0.9;          // frottement interne (ou adherence d'un sol dur)
		double CohesionPa = 0.0;      // "colle" du sol
		double BearingModulus = 0.0;  // k de Bekker : p = k * z^n
		double BearingExponent = 1.0; // n de Bekker
		double DigPerSlipMeter = 0.0; // enfoncement par metre de patinage
		double DigMaxSlipMs = 3.0;    // au-dela de ce patinage, la roue ne creuse pas plus vite
		double MaxSinkM = 0.0;
		double PassGain = 0.0;        // chaque passage retasse l'orniere de cette part
		double Sharpness = 0.0;       // 0 = doux, 1 = rocher coupant (crevaisons, frottements)

		// Ce que devient la matiere deplacee.
		double PushedShare = 0.4;     // part repoussee sur les bords, le reste est tasse
		double Repose = 1.4;          // pente que les bords tiennent sans couler
		double FlowM2S = 0.0;         // vitesse d'ecoulement au-dela de cette pente
		double PrintM = 0.0;          // trace visible sur un sol trop dur pour s'enfoncer
	};

	// Le meme sol change avec l'eau. Humidite : 0 = sec, 1 = gorge d'eau.
	// La terre va ainsi de la croute dure a la boue presque liquide.
	// L'eau du moment, de 0 a 1 : dans le sol, et celle qui stagne dans les creux.
	struct Wetness { double Water = 0.0, Pools = 0.0; };

	OFFROADSIM_API Soil MakeSoil(GroundKind Kind, double Moisture);

	// Ce que vaut un pneu, ou une chaine, sur ce sol. 1 = le pneu d'origine.
	OFFROADSIM_API double TreadOn(const ItemSpec& Spec, const Soil& Ground);

	OFFROADSIM_API Soil MakeRock();
	OFFROADSIM_API Soil MakeGravel();
	OFFROADSIM_API Soil MakeDirt();
	OFFROADSIM_API Soil MakeSand();
	OFFROADSIM_API Soil MakeMud();

	// Enfoncement et resistance a l'avancement d'une roue qui porte LoadN, sur un sol intact.
	struct SinkResult
	{
		double SinkM = 0.0;
		double ContactAreaM2 = 0.0;
		double ResistanceN = 0.0;
	};
	OFFROADSIM_API SinkResult ComputeSink(const Soil& Ground, double LoadN, double WheelRadiusM,
		double WheelWidthM, double PressureBar);

	// Effort pour tasser le sol de FromM a ToM de profondeur, sur la largeur du pneu.
	OFFROADSIM_API double CompactionForce(const Soil& Ground, double WheelWidthM, double FromM, double ToM);
	// Effort qu'un bord d'orniere de cette hauteur oppose a une roue qui le pousse de cote.
	OFFROADSIM_API double WallForce(const Soil& Ground, double HeightM, double LengthM);
	// Enfoncement d'une chaussure.
	OFFROADSIM_API double FootSink(const Soil& Ground);
}
