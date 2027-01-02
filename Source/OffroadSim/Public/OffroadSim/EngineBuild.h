#pragma once

#include "OffroadSim/Items.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace offroad
{
	// Ce dont on dispose au moment de demonter ou monter une piece.
	struct WorkContext
	{
		bool HasToolbox = false;
		bool InGarage = false;     // outils, chaine et etabli a portee
		bool OnLift = false;       // jeep levee sur le pont : on travaille dessous
		int JackedWheel = -1;      // roue levee au cric, n'importe ou. -1 : aucune
	};

	enum class WorkResult : std::uint8_t
	{
		Ok, NothingToInstall, WrongPart, SlotTaken, SlotEmpty, HandsFull,
		NeedsToolbox, NeedsJack, NeedsGarage, NeedsLift, NeedsLowered, NeedsEngineOut, DoesNotFit, NeedsWheel, Blocked
	};
	OFFROADSIM_API const char* Describe(WorkResult Result);

	enum class EngineSlot : std::uint8_t { Head, Intake, Exhaust, Turbo, Count };
	constexpr int EngineSlotCount = static_cast<int>(EngineSlot::Count);
	OFFROADSIM_API const char* EngineSlotName(EngineSlot Where);

	// Resume chiffre d'un moteur, calcule une fois puis utilise a chaque pas de physique.
	struct EngineMap
	{
		bool Runs = false;
		double DisplacementL = 0.0;
		double MaxRpm = 4600.0;
		double Inertia = 0.18;
		double CylinderSum = 0.0;     // somme des cylindres, 1 par cylindre parfait
		int Cylinders = 0;
		double Health = 0.0;          // bloc et culasse
		double Compression = 1.0;     // culasse
		double BestRpm = 2200.0, SpreadRpm = 4200.0;
		double LagS = 0.5;
		double BreathingLps = 1.0;    // debit d'air possible, admission + echappement
		double MaxBoostBar = 0.0;
		double SpoolLps = 1.0;

		double AirDemandLps(double Rpm) const { return DisplacementL * Rpm / 120.0; }
		OFFROADSIM_API double CylinderPressureBar(double Rpm, double BoostBar) const;
		OFFROADSIM_API double Torque(double Rpm, double BoostBar) const;
		OFFROADSIM_API double TargetBoost(double Rpm, double Throttle) const;
		double Friction(double Rpm) const { return 18.0 * DisplacementL * Rpm / MaxRpm; }
	};

	struct EnginePeak
	{
		double TorqueNm = 0.0;
		double TorqueRpm = 0.0;
		double PowerHp = 0.0;
		double PowerRpm = 0.0;
	};

	// Un moteur en pieces detachees : un bloc, et tout ce qui se monte dessus.
	// Le bloc fixe le nombre de cylindres, donc le nombre de pistons.
	class OFFROADSIM_API EngineBuild
	{
	public:
		static constexpr int MaxCylinders = 8;

		EngineBuild() = default;
		// Moteur d'origine de la jeep, complet : 4 cylindres.
		static EngineBuild MakeStock(double Condition = 1.0);

		bool HasBlock() const { return BlockItem.has_value(); }
		const std::optional<Item>& Block() const { return BlockItem; }
		int Cylinders() const { return BlockItem ? BlockItem->Spec->Cylinders : 0; }
		const std::optional<Item>& Part(EngineSlot Where) const { return Parts[static_cast<int>(Where)]; }
		const std::optional<Item>& Piston(int Cylinder) const { return Pistons[Cylinder]; }

		// InCar : le moteur est encore dans la jeep. Turbo, admission et echappement
		// restent alors accessibles. Les pistons, non.
		WorkResult InstallBlock(std::optional<Item>& Hand, const WorkContext& Context);
		// Seulement quand le bloc est nu : ni culasse, ni pistons.
		WorkResult RemoveBlock(std::optional<Item>& Hand, const WorkContext& Context);
		WorkResult Install(EngineSlot Where, std::optional<Item>& Hand, const WorkContext& Context);
		WorkResult Remove(EngineSlot Where, std::optional<Item>& Hand, const WorkContext& Context);
		WorkResult InstallPiston(int Cylinder, std::optional<Item>& Hand, const WorkContext& Context, bool InCar);
		WorkResult RemovePiston(int Cylinder, std::optional<Item>& Hand, const WorkContext& Context, bool InCar);

		double MassKg() const;
		EngineMap BuildMap() const;
		EnginePeak Peak() const;
		// 0 = tourne rond. Monte quand les cylindres sont inegaux (bruit, vibrations).
		double Roughness() const;
		// 1 : cylindre parfait, 0 : piston absent ou mort.
		double CylinderOutput(int Cylinder) const { return PistonOutput(Cylinder); }

		void SetCondition(EngineSlot Where, double Condition);
		void SetPistonCondition(int Cylinder, double Condition);
		// Pression trop forte pour les pistons (gros turbo sur pistons d'origine).
		void WearFromPressure(double PressureBar, double Seconds);
		void WearFromHeat(double Amount);

	private:
		friend struct StateIO;
		double PistonOutput(int Cylinder) const;

		std::optional<Item> BlockItem;
		std::array<std::optional<Item>, EngineSlotCount> Parts;
		std::array<std::optional<Item>, MaxCylinders> Pistons;
	};
}
