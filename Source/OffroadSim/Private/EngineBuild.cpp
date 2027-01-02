#include "OffroadSim/EngineBuild.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "JeepTuning.h"

namespace offroad
{
	namespace
	{
		ItemKind KindOf(EngineSlot Where)
		{
			switch (Where)
			{
			case EngineSlot::Head: return ItemKind::CylinderHead;
			case EngineSlot::Intake: return ItemKind::Intake;
			case EngineSlot::Exhaust: return ItemKind::Exhaust;
			case EngineSlot::Turbo: return ItemKind::Turbo;
			case EngineSlot::Count: break;
			}
			return ItemKind::Misc;
		}
	}

	const char* EngineSlotName(EngineSlot Where)
	{
		switch (Where)
		{
		case EngineSlot::Head: return "Culasse";
		case EngineSlot::Intake: return "Admission d'air";
		case EngineSlot::Exhaust: return "Échappement";
		case EngineSlot::Turbo: return "Turbo";
		case EngineSlot::Count: break;
		}
		return "";
	}

	// --- Courbes ------------------------------------------------------------

	double EngineMap::CylinderPressureBar(double Rpm, double BoostBar) const
	{
		// Remplissage : bon au milieu, moins bon aux extremes.
		const double X = (Rpm - BestRpm) / SpreadRpm;
		const double Fill = std::max(0.0, 1.0 - X * X);
		// L'air comprime est aussi plus chaud : on n'en gagne qu'une partie.
		const double Density = 1.0 + BoostBar * tuning::BoostGain;
		// Au-dela de ce que l'admission et l'echappement laissent passer, ca plafonne.
		const double Load = AirDemandLps(Rpm) * Density / BreathingLps;
		const double Choke = 1.0 / std::sqrt(std::sqrt(1.0 + Load * Load * Load * Load));
		return tuning::BasePressureBar * Compression * Fill * Density * Choke;
	}

	double EngineMap::Torque(double Rpm, double BoostBar) const
	{
		if (!Runs)
		{
			return 0.0;
		}
		const double PressurePa = CylinderPressureBar(Rpm, BoostBar) * 1.0e5;
		const double FullTorque = PressurePa * DisplacementL * 0.001 / (4.0 * 3.14159265358979);
		return FullTorque * Health * CylinderSum / Cylinders;
	}

	double EngineMap::TargetBoost(double Rpm, double Throttle) const
	{
		if (MaxBoostBar <= 0.0 || !Runs)
		{
			return 0.0;
		}
		// Un gros turbo a besoin de beaucoup d'air pour se lancer.
		const double T = std::clamp((AirDemandLps(Rpm) / SpoolLps - 0.4) / 0.6, 0.0, 1.0);
		return MaxBoostBar * T * T * (3.0 - 2.0 * T) * Throttle;
	}

	// --- Moteur -------------------------------------------------------------

	EngineBuild EngineBuild::MakeStock(double Condition)
	{
		EngineBuild Engine;
		Engine.BlockItem = MakeItem("bloc_4", Condition);
		Engine.Parts[static_cast<int>(EngineSlot::Head)] = MakeItem("culasse_4", Condition);
		Engine.Parts[static_cast<int>(EngineSlot::Intake)] = MakeItem("admission_origine", Condition);
		Engine.Parts[static_cast<int>(EngineSlot::Exhaust)] = MakeItem("echappement_origine", Condition);
		for (int C = 0; C < Engine.Cylinders(); ++C)
		{
			Engine.Pistons[C] = MakeItem("piston_98", Condition);
		}
		return Engine;
	}

	WorkResult EngineBuild::InstallBlock(std::optional<Item>& Hand, const WorkContext& Context)
	{
		if (!Hand) { return WorkResult::NothingToInstall; }
		if (Hand->Spec->Kind != ItemKind::EngineBlock) { return WorkResult::WrongPart; }
		if (BlockItem) { return WorkResult::SlotTaken; }
		if (!Context.InGarage) { return WorkResult::NeedsGarage; }
		BlockItem = std::exchange(Hand, std::nullopt);
		return WorkResult::Ok;
	}

	WorkResult EngineBuild::RemoveBlock(std::optional<Item>& Hand, const WorkContext& Context)
	{
		if (!BlockItem) { return WorkResult::SlotEmpty; }
		if (Hand) { return WorkResult::HandsFull; }
		if (!Context.InGarage) { return WorkResult::NeedsGarage; }
		for (const auto& Object : Parts) { if (Object) { return WorkResult::Blocked; } }
		for (const auto& Object : Pistons) { if (Object) { return WorkResult::Blocked; } }
		Hand = std::exchange(BlockItem, std::nullopt);
		return WorkResult::Ok;
	}

	namespace
	{
		WorkResult CheckEngineAccess(EngineSlot Where, const WorkContext& Context,
			const std::array<std::optional<Item>, EngineSlotCount>& Parts)
		{
			const auto Has = [&Parts](EngineSlot Other) { return Parts[static_cast<int>(Other)].has_value(); };
			if (Where == EngineSlot::Head)
			{
				if (!Context.InGarage) { return WorkResult::NeedsGarage; }
				if (Has(EngineSlot::Intake) || Has(EngineSlot::Exhaust) || Has(EngineSlot::Turbo))
				{
					return WorkResult::Blocked;
				}
				return WorkResult::Ok;
			}
			// Le reste est accessible depuis le haut du moteur.
			if (!Context.HasToolbox && !Context.InGarage) { return WorkResult::NeedsToolbox; }
			// Le turbo est fixe sur l'echappement.
			if (Where == EngineSlot::Exhaust && Has(EngineSlot::Turbo)) { return WorkResult::Blocked; }
			return WorkResult::Ok;
		}
	}

	WorkResult EngineBuild::Install(EngineSlot Where, std::optional<Item>& Hand, const WorkContext& Context)
	{
		if (!Hand) { return WorkResult::NothingToInstall; }
		if (Hand->Spec->Kind != KindOf(Where)) { return WorkResult::WrongPart; }
		std::optional<Item>& Target = Parts[static_cast<int>(Where)];
		if (Target) { return WorkResult::SlotTaken; }
		if (!BlockItem || (!Hand->Spec->Fits.empty() && Hand->Spec->Fits != BlockItem->Spec->Fits))
		{
			return WorkResult::DoesNotFit;
		}
		// Rien ne se fixe sans culasse, et le turbo se fixe sur l'echappement.
		if (Where != EngineSlot::Head && !Part(EngineSlot::Head)) { return WorkResult::Blocked; }
		if (Where == EngineSlot::Turbo && !Part(EngineSlot::Exhaust)) { return WorkResult::Blocked; }

		const WorkResult Result = CheckEngineAccess(Where, Context, Parts);
		if (Result == WorkResult::Ok)
		{
			Target = std::exchange(Hand, std::nullopt);
		}
		return Result;
	}

	WorkResult EngineBuild::Remove(EngineSlot Where, std::optional<Item>& Hand, const WorkContext& Context)
	{
		std::optional<Item>& Source = Parts[static_cast<int>(Where)];
		if (!Source) { return WorkResult::SlotEmpty; }
		if (Hand) { return WorkResult::HandsFull; }
		const WorkResult Result = CheckEngineAccess(Where, Context, Parts);
		if (Result == WorkResult::Ok)
		{
			Hand = std::exchange(Source, std::nullopt);
		}
		return Result;
	}

	WorkResult EngineBuild::InstallPiston(int Cylinder, std::optional<Item>& Hand, const WorkContext& Context, bool InCar)
	{
		if (!Hand) { return WorkResult::NothingToInstall; }
		if (Hand->Spec->Kind != ItemKind::Piston) { return WorkResult::WrongPart; }
		if (Cylinder < 0 || Cylinder >= Cylinders() || Hand->Spec->Bore != BlockItem->Spec->Bore)
		{
			return WorkResult::DoesNotFit;
		}
		if (Pistons[Cylinder]) { return WorkResult::SlotTaken; }
		if (!Context.InGarage) { return WorkResult::NeedsGarage; }
		if (InCar) { return WorkResult::NeedsEngineOut; }
		if (Part(EngineSlot::Head)) { return WorkResult::Blocked; }
		Pistons[Cylinder] = std::exchange(Hand, std::nullopt);
		return WorkResult::Ok;
	}

	WorkResult EngineBuild::RemovePiston(int Cylinder, std::optional<Item>& Hand, const WorkContext& Context, bool InCar)
	{
		if (Cylinder < 0 || Cylinder >= Cylinders() || !Pistons[Cylinder]) { return WorkResult::SlotEmpty; }
		if (Hand) { return WorkResult::HandsFull; }
		if (!Context.InGarage) { return WorkResult::NeedsGarage; }
		if (InCar) { return WorkResult::NeedsEngineOut; }
		if (Part(EngineSlot::Head)) { return WorkResult::Blocked; }
		Hand = std::exchange(Pistons[Cylinder], std::nullopt);
		return WorkResult::Ok;
	}

	double EngineBuild::MassKg() const
	{
		double Total = BlockItem ? BlockItem->Spec->MassKg : 0.0;
		for (const auto& Object : Parts) { Total += Object ? Object->Spec->MassKg : 0.0; }
		for (const auto& Object : Pistons) { Total += Object ? Object->Spec->MassKg : 0.0; }
		return Total;
	}

	double EngineBuild::PistonOutput(int Cylinder) const
	{
		const auto& Object = Pistons[Cylinder];
		return Object ? Object->Spec->Quality * tuning::PistonHealth(Object->Condition) : 0.0;
	}

	EngineMap EngineBuild::BuildMap() const
	{
		EngineMap Map;
		if (!BlockItem)
		{
			return Map;
		}
		const ItemSpec& Base = *BlockItem->Spec;
		Map.DisplacementL = Base.DisplacementL;
		Map.MaxRpm = Base.MaxRpm;
		Map.Inertia = Base.Inertia;
		Map.BestRpm = Base.BestRpm;
		Map.SpreadRpm = Base.SpreadRpm;
		Map.Cylinders = Base.Cylinders;

		int Firing = 0;
		for (int C = 0; C < Base.Cylinders; ++C)
		{
			const double Output = PistonOutput(C);
			Map.CylinderSum += Output;
			Firing += Output > 0.0 ? 1 : 0;
		}

		const auto& Head = Part(EngineSlot::Head);
		const auto& Intake = Part(EngineSlot::Intake);
		const auto& Exhaust = Part(EngineSlot::Exhaust);
		const auto& Turbo = Part(EngineSlot::Turbo);
		Map.Health = Head ? tuning::BlockHealth(BlockItem->Condition) * tuning::HeadHealth(Head->Condition) : 0.0;

		if (Head) { Map.Compression = Head->Spec->Quality; }

		if (Intake)
		{
			const double In = Intake->Spec->FlowLps * tuning::FilterHealth(Intake->Condition);
			const double Out = Exhaust ? Exhaust->Spec->FlowLps : 400.0;   // sans ligne : bruyant mais libre
			Map.BreathingLps = 1.0 / std::sqrt(1.0 / (In * In) + 1.0 / (Out * Out));
		}
		if (Turbo && Turbo->Condition > 0.0)
		{
			Map.MaxBoostBar = Turbo->Spec->BoostBar * tuning::TurboHealth(Turbo->Condition);
			Map.SpoolLps = Turbo->Spec->SpoolLps;
			Map.LagS = Turbo->Spec->LagS;
		}
		// Il faut une admission et au moins la moitie des cylindres.
		Map.Runs = Map.Health > 0.0 && Intake && Firing * 2 >= Base.Cylinders;
		return Map;
	}

	EnginePeak EngineBuild::Peak() const
	{
		const EngineMap Map = BuildMap();
		EnginePeak Best;
		for (double Rpm = 800.0; Rpm <= Map.MaxRpm; Rpm += 50.0)
		{
			const double Torque = Map.Torque(Rpm, Map.TargetBoost(Rpm, 1.0));
			const double Hp = Torque * Rpm * 2.0 * 3.14159265358979 / 60.0 / 735.5;
			if (Torque > Best.TorqueNm) { Best.TorqueNm = Torque; Best.TorqueRpm = Rpm; }
			if (Hp > Best.PowerHp) { Best.PowerHp = Hp; Best.PowerRpm = Rpm; }
		}
		return Best;
	}

	double EngineBuild::Roughness() const
	{
		const int N = Cylinders();
		double Low = 10.0, High = 0.0;
		for (int C = 0; C < N; ++C)
		{
			Low = std::min(Low, PistonOutput(C));
			High = std::max(High, PistonOutput(C));
		}
		return High > 0.0 ? 1.0 - Low / High : 0.0;
	}

	void EngineBuild::SetCondition(EngineSlot Where, double Condition)
	{
		if (auto& Object = Parts[static_cast<int>(Where)])
		{
			Object->Condition = std::clamp(Condition, 0.0, 1.0);
		}
	}

	void EngineBuild::SetPistonCondition(int Cylinder, double Condition)
	{
		if (Cylinder >= 0 && Cylinder < MaxCylinders && Pistons[Cylinder])
		{
			Pistons[Cylinder]->Condition = std::clamp(Condition, 0.0, 1.0);
		}
	}

	void EngineBuild::WearFromPressure(double PressureBar, double Seconds)
	{
		for (auto& Object : Pistons)
		{
			if (Object && PressureBar > Object->Spec->MaxPressureBar)
			{
				Object->Condition = std::max(0.0, Object->Condition
					- (PressureBar - Object->Spec->MaxPressureBar) * tuning::PistonWearPerBar * Seconds);
			}
		}
	}

	void EngineBuild::WearFromHeat(double Amount)
	{
		// La surchauffe voile surtout la culasse, et fatigue un peu les pistons.
		if (const auto& Head = Part(EngineSlot::Head))
		{
			SetCondition(EngineSlot::Head, Head->Condition - Amount);
		}
		for (int C = 0; C < Cylinders(); ++C)
		{
			if (Pistons[C]) { SetPistonCondition(C, Pistons[C]->Condition - Amount * 0.3); }
		}
	}
}
