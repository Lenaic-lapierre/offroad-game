// Pieces de la jeep : montage, masse, degats et diagnostic.
#include "OffroadSim/Jeep.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "JeepTuning.h"

namespace offroad
{
	namespace
	{
		// Hand : a la main, n'importe ou. Wheel : cric ou pont. Corner : pareil, avec les outils. Under : par-dessous, sur le pont. Hoist : a la chaine, jeep au sol.
		enum class Access { Hand, Wheel, Corner, Toolbox, Under, Hoist };

		struct SlotRule
		{
			const char* Name;
			ItemKind Kind;
			Access Needs;
			// Emplacement dans la jeep, pour le centre de gravite.
			double ForwardM;
			double UpM;
			std::vector<Slot> BlockedBy;
		};

		const SlotRule& RuleOf(Slot Where)
		{
			static const std::array<SlotRule, SlotCount> Rules = { {
				{ "Moteur", ItemKind::EngineBlock, Access::Hoist, 1.05, 0.80, { Slot::Radiator, Slot::Gearbox } },
				{ "Radiateur", ItemKind::Radiator, Access::Toolbox, 1.60, 0.85, {} },
				{ "Boîte de vitesses", ItemKind::Gearbox, Access::Under, 0.40, 0.60, { Slot::TransferCase } },
				{ "Boîte de transfert", ItemKind::TransferCase, Access::Under, 0.00, 0.55, { Slot::FrontShaft, Slot::RearShaft } },
				{ "Arbre avant", ItemKind::FrontShaft, Access::Under, 0.60, 0.45, {} },
				{ "Arbre arrière", ItemKind::RearShaft, Access::Under, -0.60, 0.45, {} },
				{ "Pont avant", ItemKind::FrontAxle, Access::Under, 1.20, 0.37, { Slot::FrontShaft, Slot::WheelFL, Slot::WheelFR } },
				{ "Pont arrière", ItemKind::RearAxle, Access::Under, -1.20, 0.37, { Slot::RearShaft, Slot::WheelRL, Slot::WheelRR } },
				{ "Ressort avant gauche", ItemKind::Spring, Access::Under, 1.20, 0.60, { Slot::WheelFL, Slot::DamperFL } },
				{ "Ressort avant droit", ItemKind::Spring, Access::Under, 1.20, 0.60, { Slot::WheelFR, Slot::DamperFR } },
				{ "Ressort arrière gauche", ItemKind::Spring, Access::Under, -1.20, 0.60, { Slot::WheelRL, Slot::DamperRL } },
				{ "Ressort arrière droit", ItemKind::Spring, Access::Under, -1.20, 0.60, { Slot::WheelRR, Slot::DamperRR } },
				{ "Amortisseur avant gauche", ItemKind::Damper, Access::Under, 1.20, 0.60, { Slot::WheelFL } },
				{ "Amortisseur avant droit", ItemKind::Damper, Access::Under, 1.20, 0.60, { Slot::WheelFR } },
				{ "Amortisseur arrière gauche", ItemKind::Damper, Access::Under, -1.20, 0.60, { Slot::WheelRL } },
				{ "Amortisseur arrière droit", ItemKind::Damper, Access::Under, -1.20, 0.60, { Slot::WheelRR } },
				{ "Roue avant gauche", ItemKind::Wheel, Access::Wheel, 1.20, 0.37, { Slot::ChainFL } },
				{ "Roue avant droite", ItemKind::Wheel, Access::Wheel, 1.20, 0.37, { Slot::ChainFR } },
				{ "Roue arrière gauche", ItemKind::Wheel, Access::Wheel, -1.20, 0.37, { Slot::ChainRL } },
				{ "Roue arrière droite", ItemKind::Wheel, Access::Wheel, -1.20, 0.37, { Slot::ChainRR } },
				{ "Frein avant gauche", ItemKind::Brake, Access::Corner, 1.20, 0.37, { Slot::WheelFL } },
				{ "Frein avant droit", ItemKind::Brake, Access::Corner, 1.20, 0.37, { Slot::WheelFR } },
				{ "Frein arrière gauche", ItemKind::Brake, Access::Corner, -1.20, 0.37, { Slot::WheelRL } },
				{ "Frein arrière droit", ItemKind::Brake, Access::Corner, -1.20, 0.37, { Slot::WheelRR } },
				{ "Chaîne avant gauche", ItemKind::Chain, Access::Hand, 1.20, 0.37, {} },
				{ "Chaîne avant droite", ItemKind::Chain, Access::Hand, 1.20, 0.37, {} },
				{ "Chaîne arrière gauche", ItemKind::Chain, Access::Hand, -1.20, 0.37, {} },
				{ "Chaîne arrière droite", ItemKind::Chain, Access::Hand, -1.20, 0.37, {} },
			} };
			return Rules[static_cast<int>(Where)];
		}

		int Percent(double Ratio)
		{
			return static_cast<int>(std::lround(Ratio * 100.0));
		}

		std::string WithPercent(const char* Text, double Ratio)
		{
			return std::string(Text) + std::to_string(Percent(Ratio)) + " %";
		}
	}

	SlotPoint SlotPosition(Slot Where)
	{
		const SlotRule& Rule = RuleOf(Where);
		// Tout ce qui est a un coin : pairs a gauche, impairs a droite.
		const int I = static_cast<int>(Where);
		const bool Corner = I >= static_cast<int>(Slot::SpringFL);
		return { Rule.ForwardM, Corner ? (I % 2 == 0 ? -0.5 : 0.5) * tuning::TrackM : 0.0, Rule.UpM };
	}

	const char* SlotName(Slot Where)
	{
		return RuleOf(Where).Name;
	}

	const char* Describe(WorkResult Result)
	{
		switch (Result)
		{
		case WorkResult::Ok: return "C'est fait";
		case WorkResult::NothingToInstall: return "Rien dans les mains";
		case WorkResult::WrongPart: return "Cette pièce ne va pas ici";
		case WorkResult::SlotTaken: return "Il y a déjà une pièce";
		case WorkResult::SlotEmpty: return "Il n'y a pas de pièce ici";
		case WorkResult::HandsFull: return "Il faut avoir les mains libres";
		case WorkResult::NeedsToolbox: return "Il faut la boîte à outils";
		case WorkResult::NeedsJack: return "Il faut d'abord lever cette roue au cric";
		case WorkResult::NeedsGarage: return "Il faut être dans un garage";
		case WorkResult::NeedsLift: return "Il faut lever la jeep sur le pont pour travailler dessous";
		case WorkResult::NeedsLowered: return "Repose la jeep au sol : le moteur sort par le haut";
		case WorkResult::NeedsEngineOut: return "Il faut d'abord sortir le moteur";
		case WorkResult::DoesNotFit: return "Cette pièce ne correspond pas à ce moteur";
		case WorkResult::NeedsWheel: return "Une chaîne se met sur une roue, et il n'y en a pas ici";
		case WorkResult::Blocked: return "Une autre pièce bloque l'accès";
		}
		return "";
	}

	const char* ConditionLabel(double Condition)
	{
		if (Condition <= 0.0) { return "Hors service"; }
		if (Condition < 0.40) { return "Abîmé"; }
		if (Condition < 0.70) { return "Usé"; }
		if (Condition < 0.85) { return "Bon état"; }
		return "Comme neuf";
	}

	Jeep Jeep::MakeStarter()
	{
		Jeep Car = MakeFrontDrive();
		Car.Parts[static_cast<int>(Slot::RearShaft)] = MakeItem("arbre_arriere");
		// Un peu sous le seuil ou l'usure commence a se sentir : elle roule presque comme neuve, mais une meilleure piece se remarque.
		for (int I = 0; I < SlotCount; ++I) { if (Car.Parts[I]) { Car.Parts[I]->Condition = 0.80 + 0.01 * (I * 7 % 5); } }
		Car.Motor = EngineBuild::MakeStock(0.81);
		return Car;
	}

	Jeep Jeep::MakeFrontDrive()
	{
		Jeep Car;
		const auto Put = [&Car](Slot Where, const char* Id)
		{
			Car.Parts[static_cast<int>(Where)] = MakeItem(Id);
		};
		Car.Motor = EngineBuild::MakeStock();
		Put(Slot::Radiator, "radiateur_origine");
		Put(Slot::Gearbox, "boite_origine");
		Put(Slot::TransferCase, "transfert_origine");
		Put(Slot::FrontShaft, "arbre_avant");
		Put(Slot::FrontAxle, "pont_avant");
		Put(Slot::RearAxle, "pont_arriere");
		for (int W = 0; W < WheelCount; ++W)
		{
			Put(SpringSlot(W), "ressort_origine");
			Put(DamperSlot(W), "amortisseur_origine");
			Put(WheelSlot(W), "roue_origine");
			Put(BrakeSlot(W), "frein_origine");
		}
		return Car;
	}

	namespace
	{
		WorkResult CheckAccess(Slot Where, const WorkContext& Context,
			const std::array<std::optional<Item>, SlotCount>& Parts)
		{
			const SlotRule& Rule = RuleOf(Where);
			if ((Rule.Needs == Access::Wheel || Rule.Needs == Access::Corner) && !Context.OnLift && Context.JackedWheel != WheelOf(Where))
			{
				return WorkResult::NeedsJack;
			}
			if ((Rule.Needs == Access::Toolbox || Rule.Needs == Access::Corner) && !Context.HasToolbox && !Context.InGarage)
			{
				return WorkResult::NeedsToolbox;
			}
			if ((Rule.Needs == Access::Under || Rule.Needs == Access::Hoist) && !Context.InGarage)
			{
				return WorkResult::NeedsGarage;
			}
			if (Rule.Needs == Access::Under && !Context.OnLift)
			{
				return WorkResult::NeedsLift;
			}
			if (Rule.Needs == Access::Hoist && Context.OnLift)
			{
				return WorkResult::NeedsLowered;
			}
			for (const Slot Other : Rule.BlockedBy)
			{
				if (Parts[static_cast<int>(Other)])
				{
					return WorkResult::Blocked;
				}
			}
			return WorkResult::Ok;
		}
	}

	WorkResult Jeep::Install(Slot Where, std::optional<Item>& Hand, const WorkContext& Context)
	{
		if (!Hand)
		{
			return WorkResult::NothingToInstall;
		}
		if (Where == Slot::Engine || Hand->Spec->Kind != RuleOf(Where).Kind)
		{
			return WorkResult::WrongPart;
		}
		std::optional<Item>& Target = Parts[static_cast<int>(Where)];
		if (Target)
		{
			return WorkResult::SlotTaken;
		}
		if (Hand->Spec->Kind == ItemKind::Chain && !Part(WheelSlot(WheelOf(Where))))
		{
			return WorkResult::NeedsWheel;
		}
		const WorkResult AccessResult = CheckAccess(Where, Context, Parts);
		if (AccessResult == WorkResult::Ok)
		{
			Target = Hand;
			Hand.reset();
		}
		return AccessResult;
	}

	WorkResult Jeep::Remove(Slot Where, std::optional<Item>& Hand, const WorkContext& Context)
	{
		std::optional<Item>& Source = Parts[static_cast<int>(Where)];
		if (!Source)
		{
			return WorkResult::SlotEmpty;
		}
		if (Hand)
		{
			return WorkResult::HandsFull;
		}
		const WorkResult AccessResult = CheckAccess(Where, Context, Parts);
		if (AccessResult == WorkResult::Ok)
		{
			Hand = Source;
			Source.reset();
		}
		return AccessResult;
	}

	WorkResult Jeep::RemoveEngine(EngineBuild& Stand, const WorkContext& Context)
	{
		if (!Motor.HasBlock()) { return WorkResult::SlotEmpty; }
		if (Stand.HasBlock()) { return WorkResult::HandsFull; }
		const WorkResult Result = CheckAccess(Slot::Engine, Context, Parts);
		if (Result == WorkResult::Ok) { std::swap(Motor, Stand); }
		return Result;
	}

	WorkResult Jeep::InstallEngine(EngineBuild& Stand, const WorkContext& Context)
	{
		if (!Stand.HasBlock()) { return WorkResult::NothingToInstall; }
		if (Motor.HasBlock()) { return WorkResult::SlotTaken; }
		const WorkResult Result = CheckAccess(Slot::Engine, Context, Parts);
		if (Result == WorkResult::Ok) { std::swap(Motor, Stand); }
		return Result;
	}

	WorkResult Jeep::ExchangeEngines(EngineBuild& Stand, const WorkContext& Context)
	{
		if (!Stand.HasBlock() || !Stand.BuildMap().Runs) { return WorkResult::NothingToInstall; }
		if (!Motor.HasBlock()) { return WorkResult::SlotEmpty; }
		const WorkResult Result = CheckAccess(Slot::Engine, Context, Parts);
		if (Result == WorkResult::Ok) { std::swap(Motor, Stand); }
		return Result;
	}

	void Jeep::SetCondition(Slot Where,
 double Condition)
	{
		if (auto& Object = Parts[static_cast<int>(Where)])
		{
			Object->Condition = std::clamp(Condition, 0.0, 1.0);
		}
	}

	double Jeep::ConditionOf(Slot Where) const
	{
		const auto& Object = Parts[static_cast<int>(Where)];
		return Object ? Object->Condition : 0.0;
	}

	double MassProperties::RolloverDeg() const
	{
		// Du cote le plus charge.
		return std::atan((0.5 * tuning::TrackM - std::abs(RightM)) / UpM) * 180.0 / 3.14159265358979;
	}

	MassProperties Jeep::ComputeMass() const
	{
		struct Load { double Mass, Forward, Right, Up; };
		std::vector<Load> Loads;
		Loads.reserve(SlotCount + 5);

		Loads.push_back({ tuning::BodyMassKg, -0.10, 0.0, tuning::BodyUpM });
		for (int I = 0; I < SlotCount; ++I)
		{
			if (Parts[I])
			{
				const SlotPoint P = SlotPosition(static_cast<Slot>(I));
				Loads.push_back({ Parts[I]->Spec->MassKg, P.Forward, P.Right, P.Up });
			}
		}
		const SlotRule& EngineBay = RuleOf(Slot::Engine);
		Loads.push_back({ Motor.MassKg(), EngineBay.ForwardM, 0.0, EngineBay.UpM });
		// Coffre : 1,1 m de large sur 0,7 m de profondeur, le haut de la grille vers l'avant.
		Loads.push_back({ Trunk.MassKg(), -1.05 - 0.70 * Trunk.CenterY(), 1.1 * (Trunk.CenterX() - 0.5), 0.90 });
		Loads.push_back({ GloveBox.MassKg(), 0.60, 0.40, 1.10 });
		Loads.push_back({ Roof.MassKg(), 0.55 - Roof.CenterCm() * 0.01, 0.0, 1.85 });

		MassProperties M;
		for (const Load& L : Loads)
		{
			M.MassKg += L.Mass;
			M.ForwardM += L.Mass * L.Forward;
			M.RightM += L.Mass * L.Right;
			M.UpM += L.Mass * L.Up;
		}
		M.ForwardM /= M.MassKg;
		M.RightM /= M.MassKg;
		M.UpM /= M.MassKg;

		// La caisse est une boite de 3,5 x 1,5 x 1,1 m, le reste des masses ponctuelles.
		M.RollInertia = tuning::BodyMassKg * (1.5 * 1.5 + 1.1 * 1.1) / 12.0;
		M.PitchInertia = tuning::BodyMassKg * (3.5 * 3.5 + 1.1 * 1.1) / 12.0;
		M.YawInertia = tuning::BodyMassKg * (3.5 * 3.5 + 1.5 * 1.5) / 12.0;
		for (const Load& L : Loads)
		{
			const double F = L.Forward - M.ForwardM;
			const double R = L.Right - M.RightM;
			const double U = L.Up - M.UpM;
			M.RollInertia += L.Mass * (R * R + U * U);
			M.PitchInertia += L.Mass * (F * F + U * U);
			M.YawInertia += L.Mass * (F * F + R * R);
		}
		return M;
	}

	// --- Degats -------------------------------------------------------------

	void Jeep::OnWheelImpact(int Wheel, double SpeedMs, const Soil& Ground)
	{
		auto& Tyre = Parts[static_cast<int>(WheelSlot(Wheel))];
		if (!Tyre)
		{
			return;
		}

		// Un pneu degonfle talonne plus facilement contre la jante.
		const double PressureFactor = std::clamp(1.8 / std::max(TyrePressureBar, 0.1), 1.0, 1.8);
		const double TyreHit = SpeedMs * Ground.Sharpness * PressureFactor;
		if (TyreHit > tuning::TyreHurtSpeed && !Tyre->Punctured)
		{
			Tyre->Condition = std::max(0.0, Tyre->Condition - (TyreHit - tuning::TyreHurtSpeed) * tuning::TyreWearPerMs);
			Tyre->Punctured = TyreHit > tuning::TyrePunctureSpeed || Tyre->Condition <= 0.0;
		}

		if (SpeedMs > tuning::SuspensionHurtSpeed)
		{
			const double Wear = (SpeedMs - tuning::SuspensionHurtSpeed) * tuning::SuspensionWearPerMs;
			const auto Hurt = [this](Slot Where, double Amount) { if (const auto& Object = Part(Where)) { SetCondition(Where, Object->Condition - Amount / Object->Spec->Toughness); } };
			Hurt(DamperSlot(Wheel), Wear);
			Hurt(SpringSlot(Wheel), Wear * 0.5);
		}
	}

	void Jeep::OnScrape(Slot Where, double ForceN, double DistanceM, const Soil& Ground)
	{
		if (ForceN < tuning::ScrapeMinForceN || !Part(Where))
		{
			return;
		}
		const double WorkJ = ForceN * DistanceM * Ground.Sharpness;
		SetCondition(Where, ConditionOf(Where) - WorkJ / (tuning::ScrapeWorkToDestroyJ * Part(Where)->Spec->Toughness));
	}

	// --- Atelier ------------------------------------------------------------

	namespace
	{
		std::vector<PartReport> InspectEngine(const EngineBuild& Motor)
		{
			std::vector<PartReport> Reports;
			const auto Add = [&Reports](const std::string& Name, const std::optional<Item>& Object,
				bool Optional, const char* WhenMissing, double Loss, const char* LossText)
			{
				if (!Object && Optional)
				{
					return;
				}
				PartReport Report;
				Report.Where = Slot::Engine;
				Report.Name = Name;
				Report.Missing = !Object;
				Report.Condition = Object ? Object->Condition : 0.0;
				Report.State = Object ? ConditionLabel(Object->Condition) : "Absent";
				if (!Object)
				{
					Report.Effects.push_back(WhenMissing);
				}
				else if (Object->Condition < tuning::NoEffectAbove)
				{
					Report.Effects.push_back(WithPercent(LossText, Loss));
				}
				Reports.push_back(Report);
			};
			const auto State = [](const std::optional<Item>& Object) { return Object ? Object->Condition : 0.0; };

			const auto& Block = Motor.Block();
			Add(Block ? Block->Spec->Name : "Bloc moteur", Block, false, "Pas de moteur",
				1.0 - tuning::BlockHealth(State(Block)), "Puissance moteur perdue : ");
			if (!Block)
			{
				return Reports;
			}
			const auto& Head = Motor.Part(EngineSlot::Head);
			Add(EngineSlotName(EngineSlot::Head), Head, false, "Le moteur ne démarre pas",
				1.0 - tuning::HeadHealth(State(Head)), "Compression perdue : ");
			const auto& Intake = Motor.Part(EngineSlot::Intake);
			Add(EngineSlotName(EngineSlot::Intake), Intake, false, "Le moteur ne démarre pas",
				1.0 - tuning::FilterHealth(State(Intake)), "Arrivée d'air réduite de ");
			const auto& Exhaust = Motor.Part(EngineSlot::Exhaust);
			Add(EngineSlotName(EngineSlot::Exhaust), Exhaust, false, "Très bruyant", 0.0, "Perte : ");
			const auto& Turbo = Motor.Part(EngineSlot::Turbo);
			Add(EngineSlotName(EngineSlot::Turbo), Turbo, true, "",
				1.0 - tuning::TurboHealth(State(Turbo)), "Pression du turbo perdue : ");
			for (int C = 0; C < Motor.Cylinders(); ++C)
			{
				const auto& Piston = Motor.Piston(C);
				Add("Piston " + std::to_string(C + 1), Piston, false, "Ce cylindre ne travaille pas",
					1.0 - tuning::PistonHealth(State(Piston)), "Puissance perdue sur ce cylindre : ");
			}
			return Reports;
		}
	}

	std::vector<PartReport> Jeep::Inspect() const

	{
		std::vector<PartReport> Reports = InspectEngine(Motor);
		for (int I = static_cast<int>(Slot::Engine) + 1; I < SlotCount; ++I)
		{
			const Slot Where = static_cast<Slot>(I);
			PartReport Report;
			Report.Where = Where;
			Report.Name = SlotName(Where);

			const std::optional<Item>& Object = Parts[I];
			if (!Object)
			{
				if (Where >= Slot::ChainFL) { continue; }   // sans chaine, tout va bien
				Report.Missing = true;
				Report.State = "Absent";
				if (Where >= Slot::BrakeFL) { Report.Effects.push_back("Cette roue ne freine plus"); }
				if (Where == Slot::RearShaft) { Report.Effects.push_back("Roues arrière sans puissance : simple traction"); }
				if (Where == Slot::FrontShaft) { Report.Effects.push_back("Roues avant sans puissance"); }
				Reports.push_back(Report);
				continue;
			}

			const double C = Object->Condition;
			Report.Condition = C;
			Report.State = Object->Punctured ? "Crevé" : ConditionLabel(C);

			const ItemKind Kind = Object->Spec->Kind;
			if (Object->Punctured)
			{
				Report.Effects.push_back("Adhérence réduite, la roue freine la jeep");
			}
			else if (C < tuning::NoEffectAbove)
			{
				if (Kind == ItemKind::FrontShaft || Kind == ItemKind::RearShaft)
				{
					Report.Effects.push_back(C <= 0.0 ? std::string("Ne transmet plus rien")
						: WithPercent("Puissance perdue sur cet essieu : ", 1.0 - tuning::ShaftEfficiency(C)));
				}
				else if (Kind == ItemKind::Radiator)
				{
					Report.Effects.push_back(WithPercent("Refroidissement perdu : ", 1.0 - tuning::RadiatorHealth(C)));
				}
				else if (Kind == ItemKind::Damper)
				{
					Report.Effects.push_back(WithPercent("Amortissement perdu : ", 1.0 - tuning::DamperHealth(C)));
				}
				else if (Kind == ItemKind::Spring)
				{
					char Text[64];
					std::snprintf(Text, sizeof(Text), "Caisse affaissée de %.0f mm", tuning::SpringSag(C) * 1000.0);
					Report.Effects.push_back(Text);
				}
				else if (Kind == ItemKind::Wheel)
				{
					Report.Effects.push_back(WithPercent("Adhérence perdue : ", 1.0 - tuning::TyreHealth(C)));
				}
				else if (Kind == ItemKind::Brake)
				{
					Report.Effects.push_back(WithPercent("Freinage perdu : ", 1.0 - tuning::BrakeHealth(C)));
				}
				else if (Kind == ItemKind::Chain)
				{
					Report.Effects.push_back(C <= 0.0 ? std::string("Cassée : elle ne sert plus à rien") : WithPercent("Elle mord moins : ", 1.0 - tuning::ChainHealth(C)));
				}
				else if (Kind == ItemKind::Gearbox || Kind == ItemKind::FrontAxle || Kind == ItemKind::RearAxle)
				{
					Report.Effects.push_back(WithPercent("Puissance perdue en frottements : ", 1.0 - tuning::GearHealth(C)));
				}
			}
			Reports.push_back(Report);
		}
		return Reports;
	}
}
