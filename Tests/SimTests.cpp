// Tests du coeur de simulation, sans Unreal. Lancer Tests/run-tests.ps1.
#include "OffroadSim/Daylight.h"
#include "OffroadSim/GroundField.h"
#include "OffroadSim/Jeep.h"
#include "OffroadSim/Link.h"
#include "OffroadSim/Save.h"
#include "OffroadSim/Pools.h"
#include "OffroadSim/World.h"
#include "OffroadSim/Spray.h"
#include "OffroadSim/Water.h"
#include "OffroadSim/Weather.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <future>
#include <map>
#include <random>
#include <string>
#include <tuple>
#include <vector>

using namespace offroad;

namespace
{
	int Failures = 0;
	int Checks = 0;

	void Expect(bool Ok, const std::string& What)
	{
		++Checks;
		if (!Ok)
		{
			++Failures;
			std::printf("  ECHEC : %s\n", What.c_str());
		}
	}

	const WorkContext Field{ true, false, false, 0 };       // boite a outils, roue avant gauche au cric
	const WorkContext Garage{ true, true, true, -1 };      // jeep sur le pont
	const WorkContext GarageFloor{ true, true, false, -1 };

	Item TakeNew(const char* Id) { return MakeItem(Id); }

	void AddRearShaft(Jeep& Car, double Condition = 1.0)
	{
		std::optional<Item> Hand = MakeItem("arbre_arriere", Condition);
		Car.Install(Slot::RearShaft, Hand, Garage);
	}

	void SwapSprings(Jeep& Car, const char* Id)
	{
		for (int W = 0; W < WheelCount; ++W)
		{
			std::optional<Item> Wheel, Damper, Old, New = MakeItem(Id);
			Car.Remove(WheelSlot(W), Wheel, Garage);
			Car.Remove(DamperSlot(W), Damper, Garage);
			Car.Remove(SpringSlot(W), Old, Garage);
			Car.Install(SpringSlot(W), New, Garage);
			Car.Install(DamperSlot(W), Damper, Garage);
			Car.Install(WheelSlot(W), Wheel, Garage);
		}
	}

	// Jeep vue de profil sur une pente reguliere : avance, hauteur et tangage.
	struct Rig
	{
		Jeep Car;
		Soil Left, Right;
		double SlopeDeg = 0.0;
		double X = 0, Vx = 0, Z = 0, Vz = 0, Pitch = 0, W = 0;
		std::array<WheelForce, WheelCount> Last = {};
		GroundField Trail;   // ornieres laissees par la jeep

		Rig(const Jeep& InCar, const Soil& Ground, double Slope) : Car(InCar), Left(Ground), Right(Ground), SlopeDeg(Slope)
		{
			Z = Car.ComputeMass().UpM + 0.05;
		}

		void Step(double Dt, const Controls& Input)
		{
			const MassProperties M = Car.ComputeMass();
			const double Theta = SlopeDeg * 3.14159265358979 / 180.0;
			const double MountUp = 0.79 - M.UpM;
			std::array<WheelContact, WheelCount> C;
			std::array<double, WheelCount> Arm = {};
			for (int I = 0; I < WheelCount; ++I)
			{
				Arm[I] = (I < 2 ? 1.2 : -1.2) - M.ForwardM;
				const double Mount = Z + std::sin(Pitch) * Arm[I] + std::cos(Pitch) * MountUp;
				C[I].StrutLengthM = Mount - Car.WheelRadius(I);
				C[I].Grounded = C[I].StrutLengthM < Car.RestStrutLength(I);
				C[I].StrutSpeed = -(Vz + W * Arm[I]);
				C[I].ForwardSpeed = Vx + W * Z;
				C[I].Ground = I % 2 == 0 ? &Left : &Right;
				if (C[I].Ground->BearingModulus > 0.0)
				{
					ReadGround(Trail, X + Arm[I], I % 2 == 0 ? -0.725 : 0.725, 1.0, 0.0, Car.WheelRadius(I), Car.WheelWidth(I), Car.WheelSink(I), C[I]);
				}
			}
			Last = Car.Step(Dt, Input, C, Vx);
			for (int I = 0; I < WheelCount; ++I)
			{
				if (!C[I].Grounded || C[I].Ground->BearingModulus <= 0.0) { continue; }
				Print Mark;
				Mark.X = X + Arm[I];
				Mark.Y = I % 2 == 0 ? -0.725 : 0.725;
				Mark.HalfWidthM = 0.5 * Car.WheelWidth(I);
				Mark.RadiusM = Car.WheelRadius(I);
				Mark.DepthM = Last[I].SinkM;
				Mark.TrailM = std::abs(Vx) * Dt;
				Mark.ThrownBack = std::clamp(Last[I].Slip / 4.0, -0.8, 0.8);
				Trail.Press(Mark, *C[I].Ground);
			}

			double Fx = -M.MassKg * 9.81 * std::sin(Theta);
			double Fz = -M.MassKg * 9.81 * std::cos(Theta);
			double Torque = 0.0;
			for (int I = 0; I < WheelCount; ++I)
			{
				Fx += Last[I].ForwardN;
				Fz += Last[I].UpN;
				Torque += Last[I].UpN * Arm[I] + Last[I].ForwardN * Z;
			}
			Vx += Dt * Fx / M.MassKg;
			Vz += Dt * Fz / M.MassKg;
			W += Dt * Torque / (M.MassKg * 1.25);
			X += Dt * Vx;
			Z += Dt * Vz;
			Pitch += Dt * W;
		}

		void Settle(double Dt)
		{
			Controls Hold;
			Hold.Brake = 1.0;
			Hold.Gear = 0;
			for (double T = 0; T < 2.0; T += Dt) { Step(Dt, Hold); }
		}

		// Un conducteur raisonnable : vise une vitesse et leve le pied si ca patine.
		double Drive(double Dt, double Seconds, Controls Input, double TargetSpeed, double SlipLimit = 1.0)
		{
			const double Start = X;
			for (double T = 0; T < Seconds; T += Dt)
			{
				double Slip = 0.0;
				for (const WheelForce& F : Last) { Slip = std::max(Slip, F.Slip); }
				const double Want = std::clamp(0.5 + 0.8 * (TargetSpeed - Vx), 0.0, 1.0);
				Input.Throttle = Slip > SlipLimit ? std::max(0.0, Want - 0.5 * (Slip / SlipLimit - 1.0)) : Want;
				Step(Dt, Input);
			}
			return X - Start;
		}
	};

	Controls FourByFour(bool Rear, bool Lock = false)
	{
		Controls Input;
		Input.LowRange = true;
		Input.RearEngaged = Rear;
		Input.LockFront = Input.LockRear = Lock;
		return Input;
	}

	bool Climbs(const Jeep& Car, const Soil& Ground, double Slope, const Controls& Input, double Dt, double SlipLimit)
	{
		Rig R(Car, Ground, Slope);
		R.Settle(Dt);
		return R.Drive(Dt, 8.0, Input, 1.5, SlipLimit) > 4.0 && R.Vx > 0.2;
	}

	// Pente maximale franchie depuis l'arret, en degres. -1 : bloque meme a plat.
	int MaxSlope(const Jeep& Car, const Soil& Ground, const Controls& Input, double Dt = 1.0 / 120.0)
	{
		int Best = -1;
		for (int Slope = 0; Slope <= 50; ++Slope)
		{
			// Pied leger, normal ou lourd : on garde la meilleure facon de conduire.
			bool Passed = false;
			for (const double SlipLimit : { 0.2, 0.5, 1.0 })
			{
				Passed = Passed || Climbs(Car, Ground, Slope, Input, Dt, SlipLimit);
			}
			if (!Passed) { break; }
			Best = Slope;
		}
		return Best;
	}

	void TestInventory()
	{
		Jeep Car = Jeep::MakeFrontDrive();
		PlayerInventory Player;

		Expect(Player.PickUp(TakeNew("arbre_arriere")), "ramasser l'arbre");
		Expect(!Player.PickUp(TakeNew("lampe")), "un seul objet dans les mains");
		Expect(Player.Backpack.PlaceAnywhere(Player.Hands) == PlaceResult::NoRoom, "l'arbre ne rentre pas dans le sac");
		Expect(Car.Trunk.PlaceAnywhere(Player.Hands) == PlaceResult::NoRoom, "l'arbre ne rentre pas dans le coffre vide");
		Expect(Player.Hands.has_value(), "un refus laisse l'objet dans les mains");
		const std::uint32_t ShaftUid = Player.Hands->Uid;
		Expect(Car.Roof.Place(Player.Hands) == PlaceResult::Ok && !Player.Hands, "l'arbre va sur le toit");

		for (const char* Id : { "planche", "planche", "buche" })
		{
			Player.PickUp(TakeNew(Id));
			Expect(Car.Roof.Place(Player.Hands) == PlaceResult::Ok, std::string(Id) + " va sur le toit");
		}
		Player.PickUp(TakeNew("jerrican"));
		Expect(Car.Roof.Place(Player.Hands) == PlaceResult::TooShortForRails, "un jerrican est trop court pour le toit");
		Expect(Car.Trunk.PlaceAnywhere(Player.Hands) == PlaceResult::Ok, "le jerrican va dans le coffre");
		Player.Hands = Car.Roof.Take(ShaftUid);
		Expect(Player.Hands && Player.Hands->Uid == ShaftUid, "reprendre le meme arbre sur le toit");
		Player.Hands.reset();

		Player.PickUp(TakeNew("ressort_ferme"));
		Expect(Player.HandsToPocket(0) == PlaceResult::WrongSlot, "un ressort ne va pas dans une poche");
		Expect(Player.HandsToBelt(0) == PlaceResult::WrongSlot, "un ressort ne va pas a la ceinture");
		Expect(Player.Backpack.Place(Player.Hands, 5, 0, false) == PlaceResult::NoRoom, "refus en dehors de la grille");
		Expect(Player.Backpack.Place(Player.Hands, 4, 5, false) == PlaceResult::Ok, "un ressort va dans le sac");
		Player.PickUp(TakeNew("ressort_ferme"));
		Expect(Player.Backpack.Place(Player.Hands, 3, 4, false) == PlaceResult::NoRoom, "pas de chevauchement");
		Player.Hands.reset();
		Expect(Player.BackpackToHands(5, 6) && Player.Hands->Spec->Id == "ressort_ferme", "reprendre par n'importe quelle case");
		Player.Hands.reset();

		Player.PickUp(TakeNew("lampe"));
		Expect(Player.HandsToBelt(0) == PlaceResult::Ok, "la lampe va a la ceinture");
		Player.PickUp(TakeNew("carte"));
		Expect(Player.HandsToBelt(0) == PlaceResult::SlotTaken, "emplacement de ceinture occupe");
		Expect(Player.HandsToPocket(3) == PlaceResult::Ok, "la carte va dans une poche");

		std::optional<Item> V8 = TakeNew("bloc_v8");
		Expect(!Player.PickUp(*V8) && !Player.PickUp(*V8, 2), "un bloc moteur ne se porte pas a la main");
		Expect(Car.Roof.Place(V8) == PlaceResult::TooShortForRails, "un bloc ne va pas sur le toit");
		Jeep Empty = Jeep::MakeFrontDrive();
		Expect(Empty.Trunk.PlaceAnywhere(V8) == PlaceResult::Ok, "un bloc V8 nu rentre dans un coffre vide");
		std::optional<Item> Axle = TakeNew("pont_avant");
		Expect(!Player.PickUp(*Axle) && Player.PickUp(*Axle, 2), "un pont se porte a deux");
		Expect(Player.WalkSpeedFactor() < 0.5, "porter lourd ralentit");
		Player.Hands.reset();

		Grid Narrow(2, 4);
		std::optional<Item> Damper = TakeNew("amortisseur_origine");
		Expect(Narrow.PlaceAnywhere(Damper) == PlaceResult::Ok && Narrow.Entries()[0].Rotated, "rotation automatique");

		RoofRack Roof;
		int Logs = 0;
		std::optional<Item> Log = TakeNew("buche");
		while (Roof.Place(Log) == PlaceResult::Ok) { ++Logs; Log = TakeNew("buche"); }
		Expect(Logs == 3 && Roof.Check(*Log) == PlaceResult::TooHeavy, "charge maximale du toit");
	}

	void TestWorkshop()
	{
		Jeep Car = Jeep::MakeFrontDrive();
		Controls Lever;
		Lever.RearEngaged = true;
		Expect(Car.FrontDriven() && !Car.RearDriven(Lever), "sans arbre arriere, la jeep est une traction");

		std::optional<Item> Hand = TakeNew("arbre_arriere");
		Expect(Car.Install(Slot::RearShaft, Hand, Field) == WorkResult::NeedsGarage, "l'arbre se monte au garage");
		Expect(Hand.has_value(), "un refus de montage garde la piece en main");
		Expect(Car.Install(Slot::RearShaft, Hand, GarageFloor) == WorkResult::NeedsLift, "l'arbre se monte par-dessous, sur le pont");
		Expect(Car.Install(Slot::FrontShaft, Hand, Garage) == WorkResult::WrongPart, "l'arbre arriere ne va pas a l'avant");
		Expect(Car.Install(Slot::RearShaft, Hand, Garage) == WorkResult::Ok && !Hand, "montage de l'arbre");
		Expect(Car.RearDriven(Lever) && !Car.RearDriven(Controls{}), "avec l'arbre, le levier enclenche le 4x4");

		Expect(Car.Remove(Slot::TransferCase, Hand, Garage) == WorkResult::Blocked, "les arbres bloquent la boite de transfert");
		Expect(Car.Remove(Slot::SpringFL, Hand, Garage) == WorkResult::Blocked, "la roue bloque le ressort");
		Expect(Car.Remove(Slot::WheelFL, Hand, WorkContext{}) == WorkResult::NeedsJack, "changer une roue demande un cric");
		Expect(Car.Remove(Slot::Radiator, Hand, WorkContext{}) == WorkResult::NeedsToolbox, "le radiateur demande la boite a outils");
		Expect(Car.Remove(Slot::WheelRR, Hand, Field) == WorkResult::NeedsJack, "le cric ne leve qu'une roue");
		Expect(Car.Remove(Slot::WheelFL, Hand, Field) == WorkResult::Ok, "roue demontee sur place");

		const MassProperties Before = Car.ComputeMass();
		std::optional<Item> Load = TakeNew("buche");
		Car.Roof.Place(Load);
		Load = TakeNew("buche");
		Car.Roof.Place(Load);
		const MassProperties After = Car.ComputeMass();
		Expect(After.UpM > Before.UpM + 0.02, "charger le toit releve le centre de gravite");
	}

	// Sort le moteur, applique une modification sur l'etabli, puis le remet.
	void OnStand(Jeep& Car, const std::function<void(EngineBuild&)>& Work)
	{
		std::optional<Item> Radiator, Gearbox, Transfer, FrontShaft, RearShaft;
		Car.Remove(Slot::Radiator, Radiator, Garage);
		Car.Remove(Slot::RearShaft, RearShaft, Garage);
		Car.Remove(Slot::FrontShaft, FrontShaft, Garage);
		Car.Remove(Slot::TransferCase, Transfer, Garage);
		Car.Remove(Slot::Gearbox, Gearbox, Garage);
		EngineBuild Stand;
		Expect(Car.RemoveEngine(Stand, GarageFloor) == WorkResult::Ok, "sortir le moteur");
		Work(Stand);
		Expect(Car.InstallEngine(Stand, GarageFloor) == WorkResult::Ok, "remettre le moteur");
		Expect(Car.ExchangeEngines(Stand, GarageFloor) == WorkResult::NothingToInstall, "pas d'echange avec un etabli vide");
		{
			EngineBuild Bare, Spare = Car.Motor;
			const int Kept = Car.Motor.Cylinders();
			std::optional<Item> Block = MakeItem("bloc_6");
			Bare.InstallBlock(Block, GarageFloor);
			Expect(Car.ExchangeEngines(Bare, GarageFloor) == WorkResult::NothingToInstall && Car.Motor.Cylinders() == Kept, "pas d'echange avec un bloc nu");
			const double Before = Car.Motor.MassKg();
			Expect(Car.ExchangeEngines(Spare, GarageFloor) == WorkResult::Ok && Car.Motor.MassKg() == Before && Spare.HasBlock(), "echanger deux moteurs complets");
		}
		Car.Install(Slot::Gearbox, Gearbox, Garage);
		Car.Install(Slot::TransferCase, Transfer, Garage);
		Car.Install(Slot::FrontShaft, FrontShaft, Garage);
		Car.Install(Slot::RearShaft, RearShaft, Garage);
		Car.Install(Slot::Radiator, Radiator, Garage);
	}

	// Assemble un moteur complet a partir de pieces trouvees.
	EngineBuild Assemble(const char* Block, const char* Head, const char* Piston, const char* Intake,
		const char* Exhaust, const char* Turbo)
	{
		EngineBuild E;
		std::optional<Item> Hand = MakeItem(Block);
		bool Ok = E.InstallBlock(Hand, Garage) == WorkResult::Ok;
		for (int C = 0; C < E.Cylinders(); ++C)
		{
			Hand = MakeItem(Piston);
			Ok = Ok && E.InstallPiston(C, Hand, Garage, false) == WorkResult::Ok;
		}
		const std::pair<EngineSlot, const char*> Rest[] = { { EngineSlot::Head, Head }, { EngineSlot::Intake, Intake },
			{ EngineSlot::Exhaust, Exhaust }, { EngineSlot::Turbo, Turbo } };
		for (const auto& [Where, Id] : Rest)
		{
			if (!Id) { continue; }
			Hand = MakeItem(Id);
			Ok = Ok && E.Install(Where, Hand, Garage) == WorkResult::Ok;
		}
		Expect(Ok, std::string("assemblage ") + Block);
		return E;
	}

	void PrintEngine(const char* Name, const EngineBuild& E)
	{
		const EnginePeak P = E.Peak();
		std::printf("  %-44s%6.0f kg%6.0f Nm a %4.0f%6.0f ch a %4.0f\n", Name, E.MassKg(), P.TorqueNm, P.TorqueRpm, P.PowerHp, P.PowerRpm);
	}

	void TestEngine()
	{
		Jeep Car = Jeep::MakeFrontDrive();
		std::optional<Item> Hand;
		Expect(Car.Motor.RemovePiston(0, Hand, Garage, true) == WorkResult::NeedsEngineOut, "les pistons demandent de sortir le moteur");
		EngineBuild Lifted;
		Expect(Car.RemoveEngine(Lifted, Garage) == WorkResult::NeedsLowered, "le moteur sort par le haut, jeep au sol");
		EngineBuild Stand;
		Expect(Car.RemoveEngine(Stand, GarageFloor) == WorkResult::Blocked, "radiateur et boite bloquent le moteur");

		Hand = MakeItem("turbo_petit");
		Expect(Car.Motor.Install(EngineSlot::Turbo, Hand, WorkContext{}) == WorkResult::NeedsToolbox, "le turbo demande la boite a outils");
		const double StockHp = Car.Motor.Peak().PowerHp;
		Expect(Car.Motor.Install(EngineSlot::Turbo, Hand, Field) == WorkResult::Ok, "le turbo se monte sur place, sans garage");
		Expect(Car.Motor.Peak().PowerHp > StockHp * 1.2, "le turbo ajoute de la puissance");
		Expect(Car.Motor.Remove(EngineSlot::Exhaust, Hand, Field) == WorkResult::Blocked, "le turbo bloque l'echappement");

		// Un piston mort, puis remplace.
		Car = Jeep::MakeFrontDrive();
		Car.Motor.SetPistonCondition(2, 0.0);
		const double DeadHp = Car.Motor.Peak().PowerHp;
		Expect(std::abs(DeadHp / StockHp - 0.75) < 0.01 && Car.Motor.Roughness() == 1.0, "un piston mort sur quatre : un quart de puissance en moins");
		OnStand(Car, [](EngineBuild& E)
		{
			std::optional<Item> Intake, Exhaust, Head, Old, New = MakeItem("piston_101");
			Expect(E.RemovePiston(2, Old, Garage, false) == WorkResult::Blocked, "la culasse bloque les pistons");
			E.Remove(EngineSlot::Intake, Intake, Garage);
			E.Remove(EngineSlot::Exhaust, Exhaust, Garage);
			E.Remove(EngineSlot::Head, Head, Garage);
			Expect(E.RemovePiston(2, Old, Garage, false) == WorkResult::Ok, "piston retire");
			Expect(E.InstallPiston(2, New, Garage, false) == WorkResult::DoesNotFit, "un piston de V8 ne va pas dans le 4 cylindres");
			New = MakeItem("piston_98");
			Expect(E.InstallPiston(2, New, Garage, false) == WorkResult::Ok, "piston neuf monte");
			E.Install(EngineSlot::Head, Head, Garage);
			E.Install(EngineSlot::Intake, Intake, Garage);
			E.Install(EngineSlot::Exhaust, Exhaust, Garage);
		});
		Expect(std::abs(Car.Motor.Peak().PowerHp - StockHp) < 0.1 && Car.Motor.Roughness() == 0.0, "avec un piston neuf, la puissance revient");

		std::printf("  %-44s%9s%15s%15s\n", "Moteur", "Poids", "Couple", "Puissance");
		PrintEngine("4 cyl. d'origine", EngineBuild::MakeStock());
		const EngineBuild Four = Assemble("bloc_4", "culasse_4", "piston_98", "admission_origine", "echappement_origine", "turbo_petit");
		PrintEngine("4 cyl. + petit turbo", Four);
		PrintEngine("4 cyl. + gros turbo", Assemble("bloc_4", "culasse_4", "piston_98_forge", "admission_grand_debit", "echappement_libre", "turbo_gros"));
		const EngineBuild Six = Assemble("bloc_6", "culasse_6", "piston_98", "admission_origine", "echappement_origine", nullptr);
		PrintEngine("6 cyl., admission d'origine", Six);
		const EngineBuild SixFlow = Assemble("bloc_6", "culasse_6", "piston_98", "admission_grand_debit", "echappement_libre", nullptr);
		PrintEngine("6 cyl., admission grand debit", SixFlow);
		const EngineBuild Eight = Assemble("bloc_v8", "culasses_v8", "piston_101", "admission_grand_debit", "echappement_libre", nullptr);
		PrintEngine("V8, admission grand debit", Eight);
		const EngineBuild Monster = Assemble("bloc_v8", "culasses_v8", "piston_101_forge", "admission_grand_debit", "echappement_libre", "turbo_gros");
		PrintEngine("V8 + gros turbo, pistons forges", Monster);
		Expect(Six.Peak().PowerHp > StockHp * 1.2 && SixFlow.Peak().PowerHp > Six.Peak().PowerHp * 1.1, "une meilleure admission aide surtout les gros moteurs");
		Expect(Eight.Peak().PowerHp > SixFlow.Peak().PowerHp, "le V8 est plus puissant que le 6 cylindres");

		EngineBuild Bench = EngineBuild::MakeStock();
		Hand.reset();
		Expect(Bench.RemoveBlock(Hand, Garage) == WorkResult::Blocked, "un bloc se retire nu");
		std::optional<Item> Off;
		for (const EngineSlot Where : { EngineSlot::Intake, EngineSlot::Exhaust, EngineSlot::Head }) { Off.reset(); Bench.Remove(Where, Off, Garage); }
		for (int C = 0; C < 4; ++C) { Off.reset(); Bench.RemovePiston(C, Off, Garage, false); }
		Expect(Bench.RemoveBlock(Hand, Garage) == WorkResult::Ok && !Bench.HasBlock(), "bloc nu retire de l'etabli");

		// 10 minutes pied au plancher : les pistons d'origine tiennent-ils le turbo ?
		const auto Wear = [](EngineBuild E)
		{
			const EngineMap M = E.BuildMap();
			const EnginePeak P = E.Peak();
			for (int S = 0; S < 600; ++S) { E.WearFromPressure(M.CylinderPressureBar(P.TorqueRpm, M.TargetBoost(P.TorqueRpm, 1.0)), 1.0); }
			return E.Piston(0)->Condition;
		};
		const double Stock = Wear(EngineBuild::MakeStock());
		const double Cast = Wear(Assemble("bloc_v8", "culasses_v8", "piston_101", "admission_grand_debit", "echappement_libre", "turbo_gros"));
		const double Forged = Wear(Monster);
		std::printf("  Pistons apres 10 min a pleine charge : origine %.0f %%, V8 gros turbo %.0f %%, idem forges %.0f %%\n", Stock * 100, Cast * 100, Forged * 100);
		Expect(Stock == 1.0 && Cast < 0.7 && Forged == 1.0, "un gros turbo demande des pistons forges");
	}

	void TestWeight()
	{
		const auto Show = [](const char* Name, const Jeep& Car)
		{
			const MassProperties M = Car.ComputeMass();
			Rig R(Car, MakeRock(), 0);
			for (int I = 0; I < 3; ++I) { R.Settle(1.0 / 120.0); }
			const double FrontShare = (R.Last[0].UpN + R.Last[1].UpN) / (M.MassKg * 9.81);
			const double Nose = -std::sin(R.Pitch) * 2.4 * 1000;
			std::printf("  %-34s%6.0f kg, avant %2.0f %%, nez %+4.0f mm, bascule a %.1f degres\n", Name, M.MassKg, FrontShare * 100, -Nose, M.RolloverDeg());
			return std::array<double, 4>{ M.MassKg, FrontShare, -Nose, M.RolloverDeg() };
		};
		const auto Base = Show("Jeep d'origine", Jeep::MakeFrontDrive());

		Jeep Rear = Jeep::MakeFrontDrive();
		std::optional<Item> Load = MakeItem("bloc_v8");
		Rear.Trunk.Place(Load, 0, 0, false);
		const auto Trunk = Show("Bloc V8 dans le coffre", Rear);

		Jeep Top = Jeep::MakeFrontDrive();
		for (int I = 0; I < 3; ++I) { Load = MakeItem("buche"); Top.Roof.Place(Load); }
		const auto Roof = Show("Trois buches sur le toit", Top);

		Jeep Big = Jeep::MakeFrontDrive();
		OnStand(Big, [](EngineBuild& E) { E = Assemble("bloc_v8", "culasses_v8", "piston_101", "admission_grand_debit", "echappement_libre", nullptr); });
		const auto Eight = Show("Moteur V8 monte", Big);

		Expect(Trunk[0] > Base[0] + 174 && Trunk[1] < Base[1] - 0.04 && Trunk[2] > Base[2] + 25, "un bloc dans le coffre ecrase l'arriere et allege l'avant");
		Expect(Roof[3] < Base[3] - 1.0, "le toit charge fait basculer plus tot");
		Expect(Eight[1] > Base[1] + 0.01 && Eight[2] < Base[2] - 5, "un V8 alourdit le nez");
		Expect(std::abs(Rear.ComputeMass().RightM) > 0.005, "une charge mal centree deporte le poids");

		Rear.Motor = EngineBuild::MakeStock();
		const int Light = MaxSlope(Jeep::MakeFrontDrive(), MakeGravel(), FourByFour(false));
		const int Heavy = MaxSlope(Rear, MakeGravel(), FourByFour(false));
		std::printf("  Traction sur gravier : %d degres a vide, %d degres avec le bloc dans le coffre\n", Light, Heavy);
		Expect(Heavy < Light, "en traction, charger l'arriere fait perdre de l'adherence");
	}

	// La jeep de depart roule comme celle dont la conduite est reglee, avec une petite marge a gagner en changeant les pieces.
	void TestStarter()
	{
		Jeep Old = Jeep::MakeStarter(), New = Jeep::MakeFrontDrive();
		std::optional<Item> Shaft = MakeItem("arbre_arriere");
		New.Install(Slot::RearShaft, Shaft, Garage);
		int Missing = 0;
		for (int I = 0; I < SlotCount; ++I) { Missing += static_cast<Slot>(I) != Slot::Engine && I < static_cast<int>(Slot::ChainFL) && !Old.Part(static_cast<Slot>(I)) ? 1 : 0; }
		Expect(Missing == 0 && Old.Motor.HasBlock() && Old.Motor.Piston(3), "la jeep de depart est complete");
		const double OldHp = Old.Motor.Peak().PowerHp, NewHp = New.Motor.Peak().PowerHp;
		const int OldSlope = MaxSlope(Old, MakeGravel(), FourByFour(true)), NewSlope = MaxSlope(New, MakeGravel(), FourByFour(true));
		std::printf("  Jeep de depart : %.0f ch au lieu de %.0f, pente sur gravier %d degres au lieu de %d\n", OldHp, NewHp, OldSlope, NewSlope);
		Expect(OldHp < NewHp && OldHp > 0.90 * NewHp, "usee, elle perd moins d'un dixieme de sa puissance");
		Expect(OldSlope >= NewSlope - 1, "elle monte les memes pentes que neuve");
	}

	void TestDamage()
	{
		const auto Hit = [](double Speed, const Soil& Ground, double Pressure)
		{
			Jeep Car = Jeep::MakeFrontDrive();
			Car.TyrePressureBar = Pressure;
			Car.OnWheelImpact(0, Speed, Ground);
			return Car;
		};
		Expect(Hit(2.5, MakeRock(), 1.8).Part(Slot::WheelFL)->Condition == 1.0, "petit choc : aucune usure");
		Expect(Hit(6.0, MakeRock(), 1.8).Part(Slot::WheelFL)->Punctured, "gros choc sur rocher : crevaison");
		Expect(!Hit(6.0, MakeMud(), 1.8).Part(Slot::WheelFL)->Punctured, "gros choc dans la boue : pas de crevaison");
		Expect(!Hit(4.0, MakeRock(), 1.8).Part(Slot::WheelFL)->Punctured
			&& Hit(4.0, MakeRock(), 1.0).Part(Slot::WheelFL)->Punctured, "un pneu degonfle creve plus facilement");
		Expect(Hit(6.0, MakeRock(), 1.8).Part(Slot::DamperFL)->Condition < 1.0, "gros choc : l'amortisseur souffre");

		Jeep Car = Jeep::MakeFrontDrive();
		AddRearShaft(Car);
		Car.OnScrape(Slot::RearShaft, 200, 50, MakeRock());
		Expect(Car.Part(Slot::RearShaft)->Condition == 1.0, "un effleurement n'use pas l'arbre");
		Car.OnScrape(Slot::RearShaft, 4000, 6, MakeRock());
		const double C = Car.Part(Slot::RearShaft)->Condition;
		Expect(C > 0.5 && C < 0.7, "6 m de frottement appuye abiment l'arbre");
		bool Found = false;
		for (const PartReport& Report : Car.Inspect())
		{
			if (Report.Where == Slot::RearShaft)
			{
				Found = !Report.Effects.empty();
				std::printf("  Atelier : %s, %.0f %%, %s, %s\n", Report.Name.c_str(), Report.Condition * 100,
					Report.State.c_str(), Found ? Report.Effects[0].c_str() : "-");
			}
		}
		Expect(Found, "l'atelier explique l'effet d'un arbre abime");
	}

	double RideHeight(const Jeep& Car)
	{
		Rig R(Car, MakeRock(), 0);
		for (int I = 0; I < 3; ++I) { R.Settle(1.0 / 120.0); }
		return R.Z;
	}

	void TestSuspension()
	{
		Rig R(Jeep::MakeFrontDrive(), MakeRock(), 0);
		for (int I = 0; I < 3; ++I) { R.Settle(1.0 / 120.0); }
		double Up = 0.0;
		for (const WheelForce& F : R.Last) { Up += F.UpN; }
		const double Weight = R.Car.ComputeMass().MassKg * 9.81;
		Expect(std::abs(Up - Weight) < Weight * 0.01, "au repos, les ressorts portent exactement le poids");

		const double Stock = RideHeight(Jeep::MakeFrontDrive());
		std::printf("  Jeep : %.0f kg. Hauteur de caisse par rapport a l'origine :", R.Car.ComputeMass().MassKg);
		std::vector<double> Heights;
		for (const char* Id : { "ressort_souple", "ressort_ferme", "ressort_rehausse" })
		{
			Jeep Car = Jeep::MakeFrontDrive();
			SwapSprings(Car, Id);
			Heights.push_back(RideHeight(Car) - Stock);
			std::printf(" %s %+.0f mm", Id + 8, Heights.back() * 1000);
		}
		std::printf("\n");
		Expect(Heights[0] < 0 && Heights[1] > 0 && Heights[2] > 0.05, "les ressorts changent la hauteur");

		Rig Parked(Jeep::MakeFrontDrive(), MakeRock(), 25);
		Parked.Settle(1.0 / 120.0);
		const double Start = Parked.X;
		for (int I = 0; I < 30; ++I) { Parked.Settle(1.0 / 120.0); }
		Expect(std::abs(Parked.X - Start) < 0.01, "freinee une minute dans une pente de 25 degres, la jeep ne glisse pas");
	}

	void TestHeat()
	{
		const auto Climb = [](double RadiatorCondition, double Minutes)
		{
			Jeep Car = Jeep::MakeFrontDrive();
			AddRearShaft(Car);
			Car.SetCondition(Slot::Radiator, RadiatorCondition);
			Rig R(Car, MakeGravel(), 20);
			R.Settle(1.0 / 120.0);
			double Peak = 0.0;
			for (double T = 0; T < Minutes * 60; T += 5.0)
			{
				R.Drive(1.0 / 120.0, 5.0, FourByFour(true), 3.0);
				Peak = std::max(Peak, R.Car.EngineTempC());
			}
			return std::pair<double, double>(Peak, R.Car.Motor.Part(EngineSlot::Head)->Condition);
		};
		auto Good = std::async(std::launch::async, Climb, 1.0, 5.0);
		auto Bad = std::async(std::launch::async, Climb, 0.05, 5.0);
		const auto G = Good.get();
		const auto B = Bad.get();
		std::printf("  5 min de montee a 20 degres : radiateur neuf %.0f C, culasse %.0f %% ; radiateur presque mort %.0f C, culasse %.0f %%\n",
			G.first, G.second * 100, B.first, B.second * 100);
		Expect(G.second == 1.0, "radiateur neuf : le moteur ne s'use pas");
		Expect(B.first > 118.0 && B.second < 1.0, "radiateur presque mort : le moteur surchauffe et s'abime");
		Expect(B.second > 0.3, "la surchauffe laisse le temps de reagir");
	}

	void TestNormalDriving()
	{
		Jeep Car = Jeep::MakeFrontDrive();
		AddRearShaft(Car);
		Rig R(Car, MakeGravel(), 3);
		R.Settle(1.0 / 120.0);
		for (int Minute = 0; Minute < 60; ++Minute)
		{
			Controls Input;
			Input.Gear = 2;
			R.Drive(1.0 / 120.0, 60.0, Input, 7.0);
			for (int W = 0; W < WheelCount; ++W) { R.Car.OnWheelImpact(W, 2.0, R.Left); }
		}
		bool AllNew = true;
		for (const PartReport& Report : R.Car.Inspect()) { AllNew = AllNew && Report.Condition == 1.0; }
		std::printf("  1 h de piste (%.0f km) : %s\n", R.X / 1000, AllNew ? "aucune usure" : "USURE");
		Expect(AllNew && R.X > 10000, "une heure de conduite normale n'use rien");
	}

	void TestSlopes()
	{
		Jeep Front = Jeep::MakeFrontDrive();
		Jeep All = Front;
		AddRearShaft(All);
		Jeep Worn = Front;
		AddRearShaft(Worn, 0.2);
		Jeep Deflated = All;
		Deflated.TyrePressureBar = 0.6;

		struct Case { const char* Name; const Jeep* Car; Controls Input; };
		const std::vector<Case> Cases = {
			{ "Traction (sans arbre)", &Front, FourByFour(true) },
			{ "4x4", &All, FourByFour(true) },
			{ "4x4, arbre abime a 20 %", &Worn, FourByFour(true) },
			{ "4x4, pneus a 0,6 bar", &Deflated, FourByFour(true) },
		};
		const std::vector<Soil> Soils = { MakeRock(), MakeGravel(), MakeMud(), MakeSand() };

		std::vector<std::vector<std::future<int>>> Jobs;
		for (const Case& C : Cases)
		{
			Jobs.emplace_back();
			for (const Soil& G : Soils)
			{
				Jobs.back().push_back(std::async(std::launch::async, [&C, &G] { return MaxSlope(*C.Car, G, C.Input); }));
			}
		}
		std::printf("  Pente maximale depuis l'arret (degres, -1 = bloque a plat)\n  %-28s", "");
		for (const Soil& G : Soils) { std::printf("%10s", G.Name.c_str()); }
		std::printf("\n");
		std::vector<std::vector<int>> Slopes;
		for (size_t I = 0; I < Cases.size(); ++I)
		{
			std::printf("  %-28s", Cases[I].Name);
			Slopes.emplace_back();
			for (auto& Job : Jobs[I])
			{
				Slopes.back().push_back(Job.get());
				std::printf("%10d", Slopes.back().back());
			}
			std::printf("\n");
		}
		// Avec de l'elan, jusqu'ou va une traction sur un sol qui la bloque ?
		const auto Momentum = [&Front](const Soil& G, double Speed)
		{
			Rig R(Front, G, 0);
			R.Settle(1.0 / 120.0);
			R.Vx = Speed;
			return R.Drive(1.0 / 120.0, 25.0, FourByFour(true), 6.0, 0.5);
		};
		std::printf("  Traction lancee : boue %.0f m a 15 km/h, %.0f m a 35 km/h ; sable %.0f m a 15 km/h, %.0f m a 35 km/h\n",
			Momentum(MakeMud(), 4.2), Momentum(MakeMud(), 9.7), Momentum(MakeSand(), 4.2), Momentum(MakeSand(), 9.7));
		for (size_t G = 0; G < Soils.size(); ++G)
		{
			Expect(Slopes[1][G] > Slopes[0][G], "le 4x4 monte mieux que la traction : " + Soils[G].Name);
			Expect(Slopes[2][G] <= Slopes[1][G] + 1, "un arbre abime n'aide pas (a 1 degre pres) : " + Soils[G].Name);
		}

		// Gamme courte : beaucoup de couple, donc un arbre use se remarque surtout a la vitesse.
		const auto ClimbSpeed = [](const Jeep& Car)
		{
			Rig R(Car, MakeGravel(), 8);
			R.Settle(1.0 / 120.0);
			Controls Input;
			Input.RearEngaged = true;
			R.Drive(1.0 / 120.0, 10.0, Input, 20.0);
			Input.Gear = 2;
			R.Drive(1.0 / 120.0, 40.0, Input, 40.0);
			return R.Vx * 3.6;
		};
		const double Healthy = ClimbSpeed(All);
		const double Tired = ClimbSpeed(Worn);
		std::printf("  Vitesse en 2e dans une pente de 8 degres : arbre neuf %.0f km/h, arbre a 20 %% %.0f km/h\n", Healthy, Tired);
		Expect(Tired < Healthy * 0.95, "un arbre abime fait perdre de la vitesse en montee");
		Expect(Slopes[3][3] > Slopes[1][3], "degonfler aide dans le sable");
	}

	void TestDigging()
	{
		// Pied au plancher depuis l'arret : combien de temps avant d'etre plante dans le sable ?
		Jeep Front = Jeep::MakeFrontDrive();
		Rig R(Front, MakeSand(), 0);
		R.Settle(1.0 / 120.0);
		Controls Input;
		Input.Throttle = 1.0;
		double Stuck = -1.0;
		for (double T = 0.0; T < 30.0 && Stuck < 0.0; T += 1.0 / 120.0)
		{
			R.Step(1.0 / 120.0, Input);
			if (R.Last[0].SinkM > 0.24) { Stuck = T; }
		}
		std::printf("  Sable, traction, pied au plancher : roues avant plantees en %.1f s, apres %.1f m\n", Stuck, R.X);
		Expect(Stuck > 4.0 && Stuck < 15.0, "le sable laisse le temps de reagir, mais finit par bloquer");
	}

	void TestRestart()
	{
		std::printf("  Repartir de l'arret, 30 s a 3,5 m/s :   1,8 bar   0,6 bar   0,6 bar + blocages   traction\n");
		for (const double M : { 0.70, 0.78, 0.82, 0.86, 0.91, 0.96 })
		{
			const auto Go = [M](bool Rear, double Bar, bool Lock)
			{
				Jeep Car = Jeep::MakeFrontDrive();
				if (Rear) { AddRearShaft(Car); }
				Car.TyrePressureBar = Bar;
				Rig R(Car, MakeSoil(GroundKind::Earth, M), 0);
				R.Settle(1.0 / 60.0);
				return R.Drive(1.0 / 60.0, 30.0, FourByFour(Rear, Lock), 3.5, 0.6);
			};
			std::printf("  %-13s %3.0f%%                      %5.0f m   %5.0f m   %5.0f m             %5.0f m\n", MakeSoil(GroundKind::Earth, M).Name.c_str(), M * 100,
				Go(true, 1.8, false), Go(true, 0.6, false), Go(true, 0.6, true), Go(false, 1.8, false));
		}
	}

	struct WetRow {
 double Moisture, Sink, DigS, Coast, Front, Four, FourSoft, FourTyres; };

	// Tout ce que l'eau change, pour une jeep donnee.
	WetRow Measure(GroundKind Kind, double Moisture)
	{
		const Soil G = MakeSoil(Kind, Moisture);
		Jeep Front = Jeep::MakeFrontDrive(), All = Jeep::MakeFrontDrive();
		AddRearShaft(All);
		Jeep Soft = All;
		Soft.TyrePressureBar = 0.6;
		Jeep Lugs = Soft;
		for (int W = 0; W < WheelCount; ++W)
		{
			std::optional<Item> Old, New = MakeItem("roue_crampons");
			Lugs.Remove(WheelSlot(W), Old, Garage);
			Lugs.Install(WheelSlot(W), New, Garage);
		}
		WetRow Row{ Moisture, 0, -1, 0, 0, 0, 0, 0 };
		{
			// Pied au plancher sans avancer (la jeep est retenue) : temps pour creuser 10 cm.
			Rig R(Front, G, 0);
			R.Settle(1.0 / 60.0);
			Row.Sink = R.Last[0].SinkM;
			Controls Input;
			Input.Throttle = 1.0;
			for (double T = 0.0; T < 90.0 && Row.DigS < 0.0; T += 1.0 / 60.0)
			{
				R.Step(1.0 / 60.0, Input);
				R.Vx = 0.0;
				R.X = 0.0;
				if (R.Last[0].SinkM > std::min(Row.Sink + 0.10, G.MaxSinkM - 0.002)) { Row.DigS = T; }
			}
		}
		{
			Rig R(Front, G, 0);
			R.Settle(1.0 / 60.0);
			R.Vx = 6.0;
			Row.Coast = R.Drive(1.0 / 60.0, 20.0, FourByFour(true), 6.0, 0.5);
		}
		Row.Front = MaxSlope(Front, G, FourByFour(false), 1.0 / 60.0);
		Row.Four = MaxSlope(All, G, FourByFour(true), 1.0 / 60.0);
		Row.FourSoft = MaxSlope(Soft, G, FourByFour(true), 1.0 / 60.0);
		Row.FourTyres = MaxSlope(Lugs, G, FourByFour(true), 1.0 / 60.0);
		return Row;
	}

	void TestWater()
	{
		for (const GroundKind Kind : { GroundKind::Earth, GroundKind::Sand })
		{
			std::vector<std::future<WetRow>> Jobs;
			for (const double M : { 0.0, 0.2, 0.35, 0.5, 0.6, 0.7, 0.78, 0.85, 0.92, 1.0 })
			{
				if (Kind == GroundKind::Sand && M != 0.0 && M != 0.5 && M != 1.0) { continue; }
				Jobs.push_back(std::async(std::launch::async, [Kind, M] { return Measure(Kind, M); }));
			}
			std::printf("  %-14s eau  pose   +10 cm en  traction lancee   pente max : traction  4x4  4x4 a 0,6 bar  + crampons\n", Kind == GroundKind::Earth ? "Terre" : "Sable");
			std::vector<WetRow> Rows;
			for (auto& Job : Jobs)
			{
				const WetRow R = Job.get();
				std::printf("  %-14s %3.0f%% %4.0f mm %7.1f s %12.0f m %22.0f %8.0f %8.0f %8.0f\n", MakeSoil(Kind, R.Moisture).Name.c_str(), R.Moisture * 100, R.Sink * 1000,
					R.DigS, R.Coast, R.Front, R.Four, R.FourSoft, R.FourTyres);
				Rows.push_back(R);
			}
			if (Kind != GroundKind::Earth) { continue; }
			bool Steady = true;
			for (size_t I = 1; I < Rows.size(); ++I)
			{
				Steady = Steady && Rows[I].DigS < Rows[I - 1].DigS && Rows[I].Sink > Rows[I - 1].Sink && Rows[I].Four <= Rows[I - 1].Four;
			}
			Expect(Steady, "plus la terre est mouillee, plus elle creuse vite, enfonce et glisse");
			Expect(Rows.front().DigS > 8.0 * Rows.back().DigS, "la terre seche creuse bien plus lentement que la boue liquide");
		}
	}

	void TestTracks()
	{
		// Une roue passe a l'enfoncement normal de ce sol, puis le temps passe.
		const auto Roll = [](GroundField& Trail, const Soil& G)
		{
			for (double X = 0.0; X < 12.0; X += 0.03)
			{
				Print Mark;
				Mark.X = X;
				Mark.Y = 0.725;
				Mark.DepthM = ComputeSink(G, 3560.0, 0.37, 0.20, 1.8).SinkM;
				Mark.TrailM = 0.03;
				Trail.Press(Mark, G);
			}
		};
		const auto Volume = [](const GroundField& F)
		{
			double Sum = 0.0;
			for (const auto& Pair : F.AllTiles()) { for (const GroundNode& N : Pair.second.Nodes) { Sum += N.DepthM; } }
			return Sum * GroundField::NodeM * GroundField::NodeM;
		};
		const auto Rut = [](const GroundField& F)
		{
			double Sum = 0.0;
			for (int I = 0; I < 40; ++I) { Sum += F.DepthAt(4.0 + 0.1 * I, 0.725); }
			return Sum / 40.0;
		};
		const auto Berm = [](const GroundField& F)
		{
			double Most = 0.0;
			for (int I = 0; I < 14; ++I) { Most = std::max(Most, -F.DepthAt(6.0, 0.725 + 0.12 + 0.025 * I)); }
			return Most;
		};
		for (const double M : { 0.1, 0.5, 0.78, 1.0 })
		{
			struct { GroundField Trail; } R;
			Roll(R.Trail, MakeSoil(GroundKind::Earth, M));
			const Soil G = MakeSoil(GroundKind::Earth, M);
			const double Before = Rut(R.Trail), Edge = Berm(R.Trail), V0 = Volume(R.Trail);
			const auto T0 = std::chrono::steady_clock::now();
			for (int I = 0; I < 15 * 60; ++I) { R.Trail.Advance(1.0 / 15.0); R.Trail.Flow(1.0 / 15.0, [&G](double, double) { return G; }); }
			const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / (15 * 60);
			const double After = Rut(R.Trail), V1 = Volume(R.Trail);
			const size_t Fine = R.Trail.MemoryBytes();
			R.Trail.Simplify({ { 1000.0, 1000.0 } }, 14.0, 20.0, 60);
			const double Old = Rut(R.Trail);
			std::printf("  %-13s orniere %3.0f mm, bourrelet %3.0f mm ; apres 1 min %3.0f mm, simplifiee %3.0f mm (%zu ko puis %zu ko) ; ecoulement %.2f ms\n",
				G.Name.c_str(), Before * 1000, Edge * 1000, After * 1000, Old * 1000, Fine / 1024, R.Trail.MemoryBytes() / 1024, Ms);
			Expect(Before > 0.0 && Edge > 0.0, "la roue laisse une orniere et un bourrelet");
			Expect(std::abs(V1 - V0) < 0.02 * std::abs(V0) + 1.0e-4, "la boue qui coule ne se perd pas");
			if (M < 0.6) { Expect(After > Before * 0.97, "la terre ferme garde la trace intacte"); }
			if (M > 0.95) { Expect(After < Before * 0.75 && After > 0.01, "la boue liquide se referme, mais garde un creux"); }
			Expect(Old > After * 0.6, "une vieille trace simplifiee garde sa forme");
		}

		// Deuxieme passage dans la meme orniere : plus profond, mais on roule mieux.
		GroundField Trail;
		Roll(Trail, MakeSoil(GroundKind::Earth, 0.6));
		const double First = Rut(Trail);
		Jeep Car = Jeep::MakeFrontDrive();
		Rig Again(Car, MakeSoil(GroundKind::Earth, 0.6), 0);
		Again.Trail = Trail;
		Again.Settle(1.0 / 120.0);
		Again.Drive(1.0 / 120.0, 6.0, FourByFour(true), 3.0);
		std::printf("  Repasser dans la meme orniere : %.0f mm puis %.0f mm\n", First * 1000, Rut(Again.Trail) * 1000);
		Expect(Rut(Again.Trail) > First, "chaque passage approfondit l'orniere");
	}

	void TestFording()
	{
		// Jeep posee dans l'eau, en travers du courant.
		const auto InWater = [](double DepthM, double SpeedMs, double CurrentMs, double Leak)
		{
			WaterForce Sum;
			for (int I = 0; I < HullColumns; ++I)
			{
				const WaterForce F = HullWaterForce(DepthM - 0.58, Leak, SpeedMs, -CurrentMs, 0.0);
				Sum.UpN += F.UpN; Sum.ForwardN += F.ForwardN; Sum.RightN += F.RightN;
			}
			for (int W = 0; W < WheelCount; ++W)
			{
				const WaterForce F = WheelWaterForce(DepthM, 0.37, 0.20, SpeedMs, -CurrentMs);
				Sum.UpN += F.UpN; Sum.ForwardN += F.ForwardN; Sum.RightN += F.RightN;
			}
			return Sum;
		};
		const double Weight = Jeep::MakeFrontDrive().ComputeMass().MassKg * 9.81;
		std::printf("  Eau      allege de   courant 1,5 m/s pousse   part de l'adherence sur gravier\n");
		std::vector<double> Share;
		for (const double Depth : { 0.2, 0.4, 0.6, 0.8, 1.0, 1.2 })
		{
			const WaterForce F = InWater(Depth, 1.5, 1.5, 0.3);
			const double Grip = std::max(1.0, 0.6 * (Weight - F.UpN));
			Share.push_back(std::hypot(F.RightN, F.ForwardN) / Grip);
			std::printf("  %.1f m  %6.0f kg  %12.0f N  %20.0f %%\n", Depth, F.UpN / 9.81, F.RightN, Share.back() * 100);
		}
		Expect(Share[1] < 0.20, "un gue de 40 cm se passe sans souci");
		Expect(Share[3] > 0.35 && Share[3] < 0.85, "a 80 cm, le courant se fait vraiment sentir");
		Expect(Share[5] > 1.0, "a 1,2 m, le courant emporte la jeep");

		// Prise d'air a 98 cm : la vitesse souleve une vague.
		const auto Deepest = [](double SpeedMs)
		{
			double Depth = 0.0;
			while (Depth + BowWave(SpeedMs, Depth) < IntakeUpM) { Depth += 0.01; }
			return Depth;
		};
		std::printf("  Profondeur sans noyer le moteur : %.2f m a 5 km/h, %.2f m a 15 km/h, %.2f m a 25 km/h\n", Deepest(1.4), Deepest(4.2), Deepest(6.9));
		Expect(Deepest(1.4) > 0.85 && Deepest(6.9) < 0.65, "il faut entrer doucement dans l'eau");

		Jeep Car = Jeep::MakeFrontDrive();
		Rig R(Car, MakeGravel(), 0);
		R.Settle(1.0 / 120.0);
		R.Drive(1.0 / 120.0, 2.0, FourByFour(false), 3.0);
		for (int I = 0; I < 20; ++I) { R.Car.UpdateWater(1.0 / 120.0, 0.05, 1.0); }
		Expect(!R.Car.IsDrowned(), "une eclaboussure ne noie pas le moteur");
		for (int I = 0; I < 60; ++I) { R.Car.UpdateWater(1.0 / 120.0, 0.05, 1.0); }
		R.Drive(1.0 / 120.0, 0.5, FourByFour(false), 3.0);
		Expect(R.Car.IsDrowned() && R.Car.EngineRpm() == 0.0, "sous l'eau, le moteur s'arrete");
		for (int I = 0; I < 120 * 9; ++I) { R.Car.UpdateWater(1.0 / 120.0, -0.1, 0.0); }
		R.Drive(1.0 / 120.0, 0.5, FourByFour(false), 3.0);
		Expect(!R.Car.IsDrowned() && R.Car.EngineRpm() > 0.0, "une fois au sec, il redemarre");
	}

	void TestGearbox()
	{
		// En cote, rester en 4e fait perdre la vitesse. Retrograder la rend.
		Jeep Car = Jeep::MakeFrontDrive();
		AddRearShaft(Car);
		Rig R(Car, MakeGravel(), 9);
		R.Settle(1.0 / 120.0);
		Controls Input;
		Input.RearEngaged = true;
		Input.Throttle = 1.0;
		R.Vx = 14.0;
		Input.Gear = 4;
		for (double T = 0.0; T < 12.0; T += 1.0 / 120.0) { R.Step(1.0 / 120.0, Input); }
		const double Fourth = R.Vx * 3.6;
		const double Geared = R.Car.RpmInGear(Input, 4);
		Input.Gear = 2;
		for (double T = 0.0; T < 12.0; T += 1.0 / 120.0) { R.Step(1.0 / 120.0, Input); }
		std::printf("  Pente de 9 degres : %.0f km/h apres 12 s en 4e (%.0f tr/min aux roues), puis %.0f km/h en 2e\n", Fourth, Geared, R.Vx * 3.6);
		Expect(R.Vx * 3.6 > Fourth + 8.0, "retrograder redonne de la vitesse en montee");
		Expect(Geared < 1500.0, "en 4e dans une cote, le moteur peine");
		Expect(std::abs(R.Car.RpmInGear(Input, 1) / R.Car.RpmInGear(Input, 2) - 4.0 / 2.35) < 0.01, "le regime suit le rapport");
	}

	void TestDifferentials()
	{
		Jeep Car = Jeep::MakeFrontDrive();
		AddRearShaft(Car);
		Soil Ice = MakeGravel();
		Ice.TanPhi = 0.05;
		const auto Distance = [&](bool Lock)
		{
			Rig R(Car, MakeGravel(), 10);
			R.Left = Ice;
			R.Settle(1.0 / 120.0);
			return R.Drive(1.0 / 120.0, 8.0, FourByFour(true, Lock), 1.5);
		};
		const double Open = Distance(false);
		const double Locked = Distance(true);
		std::printf("  Cote gauche sur la glace, pente 10 degres, 8 s : differentiels libres %.1f m, bloques %.1f m\n", Open, Locked);
		Expect(Open < 1.0 && Locked > 5.0, "bloquer les differentiels sort la jeep d'un cote glissant");
	}

	void TestTimeStep()
	{
		Jeep Car = Jeep::MakeFrontDrive();
		AddRearShaft(Car);
		std::vector<std::future<int>> Jobs;
		for (const double Hz : { 60.0, 120.0, 240.0 })
		{
			Jobs.push_back(std::async(std::launch::async, [&Car, Hz] { return MaxSlope(Car, MakeGravel(), FourByFour(true), 1.0 / Hz); }));
		}
		std::vector<int> S;
		for (auto& Job : Jobs) { S.push_back(Job.get()); }
		std::printf("  Meme montee a 60, 120 et 240 Hz : %d, %d et %d degres\n", S[0], S[1], S[2]);
		Expect(std::abs(S[0] - S[1]) <= 1 && std::abs(S[1] - S[2]) <= 1, "resultat independant du pas de temps");
	}

	// Terre seche, puis boue, puis sable : la jeep traverse tout.
	Soil ValleySoil(double X, double Y, const Wetness& Wet)
	{
		const double Water = Wet.Water;
		if (X > 60.0) { return MakeSoil(GroundKind::Sand, Water); }
		return MakeSoil(GroundKind::Earth, WetMoisture((X > 25.0 ? 0.75 : 0.25) + 0.05 * std::sin(0.3 * Y), Water));
	}

	struct Machine
	{
		GroundField Trail;
		// Un autre processeur : ses sinus et ses puissances peuvent changer au dernier chiffre.
		double Drift = 0.0;
		SharedGround Shared{ Trail, [this](double X, double Y, const Wetness& Wet)
		{
			Soil G = ValleySoil(X, Y, Wet);
			G.Repose *= 1.0 + Drift;
			G.FlowM2S *= 1.0 - Drift;
			return G;
		} };
		Pipe Out;                       // vers l'autre machine
		std::multimap<double, Bytes> OnTheWay;
		double LastArrival = 0.0;
		double ReplayMs = 0.0;
	};
	enum Kind : std::uint8_t { KindJournal, KindAsked, KindHand, KindAll };

	// Une trace et une simplification du sol au bout de la carte : elles doivent tomber au meme endroit chez l'autre.
	void TestSharedGroundFar()
	{
		Machine A, B;
		B.Shared.SetHand(false);
		A.Shared.SetWatched(true);
		constexpr double X = 21000.25, Y = -11500.5;
		Print Mark;
		Mark.X = X; Mark.Y = Y; Mark.DirX = 1.0; Mark.HalfWidthM = 0.11; Mark.RadiusM = 0.38; Mark.DepthM = 0.05;
		Soil Ground = MakeSoil(GroundKind::Earth, 0.5);
		for (int I = 0; I < 20; ++I) { Mark.X = X + 0.05 * I; A.Shared.Press(Mark, Ground); }
		const std::vector<SharedGround::Spot> Near{ { X, Y } };
		A.Shared.Step(0.1, {}, true, &Near);
		Bytes Some;
		A.Shared.TakeJournal(Some);
		Expect(!Some.empty() && B.Shared.Apply(Some) && A.Shared.Digest() == B.Shared.Digest(), "au bout de la carte, l'autre joueur a les memes traces");
		Expect(A.Trail.DepthAt(X + 0.5, Y) > 0.01, "et elles sont au bon endroit");
	}

	void TestSharedGround()
	{
		TestSharedGroundFar();
		// Deux machines reliees par un reseau lent et irregulier. Unreal rend les messages dans l'ordre, ici aussi.
		std::mt19937 Dice(5);
		const auto Chance = [&Dice] { return std::uniform_real_distribution<double>(0.0, 1.0)(Dice); };
		Machine A, B, Direct;
		B.Drift = 4.0e-16;
		B.Shared.SetHand(false);
		A.Shared.SetWatched(true);
		B.Shared.SetWatched(true);
		std::uint64_t Presses = 0;
		size_t Snapshot = 0, MostWaiting = 0;
		int Refused = 0;

		const auto Flush = [](Machine& From)
		{
			Bytes Some;
			From.Shared.TakeJournal(Some);
			if (!Some.empty()) { From.Out.Send(KindJournal, Some); }
			From.Shared.TakeAsked(Some);
			if (!Some.empty()) { From.Out.Send(KindAsked, Some); }
		};
		const auto Travel = [&](Machine& From, Machine& To, double Now)
		{
			Bytes Packet;
			while (From.Out.NextPacket(Packet))
			{
				// 75 ms, et parfois un paquet perdu puis renvoye.
				const double At = Now + 0.060 + 0.030 * Chance() + (Chance() < 0.05 ? 0.20 : 0.0);
				To.LastArrival = std::max(To.LastArrival + 1.0e-6, At);
				To.OnTheWay.insert({ To.LastArrival, Packet });
			}
			while (!To.OnTheWay.empty() && To.OnTheWay.begin()->first <= Now)
			{
				const Bytes& Data = To.OnTheWay.begin()->second;
				To.Out.Receive(Data.data(), Data.size());
				To.OnTheWay.erase(To.OnTheWay.begin());
			}
			From.Out.OnReceived(To.Out.Received());
			std::uint8_t What = 0;
			Bytes Message;
			while (To.Out.NextMessage(What, Message))
			{
				const auto T0 = std::chrono::steady_clock::now();
				bool Ok = true;
				if (What == KindJournal) { Ok = To.Shared.Apply(Message); }
				else if (What == KindAsked) { Ok = To.Shared.ApplyAsked(Message); }
				else if (What == KindHand) { To.Shared.SetHand(true); }
				else if (What == KindAll) { Ok = To.Shared.ReadAll(Message); }
				Refused += Ok ? 0 : 1;
				To.ReplayMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			}
		};
		const auto GiveHand = [&](Machine& From) { Flush(From); From.Shared.SetHand(false); From.Out.Send(KindHand, {}); };

		const double Hz = 120.0, Length = 60.0;
		double Along = 0.0;
		for (int I = 0; I < static_cast<int>(Length * Hz); ++I)
		{
			const double Now = I / Hz, Water = std::clamp((Now - 10.0) / 40.0, 0.0, 0.8);
			if (I == static_cast<int>(20.0 * Hz)) { GiveHand(A); }
			if (I == static_cast<int>(45.0 * Hz)) { GiveHand(B); }
			Machine* Driver = A.Shared.HasHand() ? &A : B.Shared.HasHand() ? &B : nullptr;
			// La jeep avance, revient, repasse dans ses traces.
			if (Driver)
			{
				const double Swing = 0.5 * (1.0 - std::cos(Along * 0.035));
				const double X = 5.0 + 75.0 * Swing, Y = 6.0 * std::sin(0.09 * Along), Speed = 4.0;
				const double Heading = 0.4 * std::sin(0.09 * Along);
				Along += Speed / Hz;
				for (int W = 0; W < WheelCount; ++W)
				{
					const double Fwd = W < 2 ? 1.2 : -1.2, Side = W % 2 ? 0.725 : -0.725;
					Print Mark;
					Mark.DirX = std::cos(Heading);
					Mark.DirY = std::sin(Heading);
					Mark.X = X + Fwd * Mark.DirX - Side * Mark.DirY;
					Mark.Y = Y + Fwd * Mark.DirY + Side * Mark.DirX;
					const Soil G = ValleySoil(Mark.X, Mark.Y, { Water });
					Mark.DepthM = ComputeSink(G, 3560.0, 0.37, 0.20, 1.8).SinkM * (1.0 + 0.2 * Chance());
					Mark.TrailM = Speed / Hz;
					Mark.AlongM = Along;
					Mark.Tread = Chance();
					Mark.ThrownBack = Chance() - 0.3;
					Driver->Shared.Press(Mark, G);
					Direct.Trail.Press(Mark, G);
					++Presses;
				}
			}
			// Pendant ce temps, l'autre marche.
			for (Machine* M : { &A, &B })
			{
				if (I % 60 != 0) { continue; }
				Print Foot;
				Foot.X = (M == &A ? 30.0 : 50.0) + 0.6 * Now * 0.3;
				Foot.Y = M == &A ? -9.0 : 9.0;
				Foot.HalfWidthM = 0.02;
				Foot.RadiusM = 0.6;
				Foot.DepthM = 0.05;
				Foot.Tread = 0.0;
				M->Shared.Press(Foot, ValleySoil(Foot.X, Foot.Y, { Water }));
				Direct.Trail.Press(Foot, ValleySoil(Foot.X, Foot.Y, { Water }));
			}
			if (I % 8 == 0)
			{
				const std::vector<SharedGround::Spot> Near{ { 5.0 + 75.0 * 0.5 * (1.0 - std::cos(Along * 0.035)), 0.0 }, { 30.0, -9.0 } };
				for (Machine* M : { &A, &B }) { M->Shared.Step(8.0 / Hz, { Water, 1.0 - 0.5 * Water }, I % 600 == 0, I % 120 == 0 ? &Near : nullptr); }
				Direct.Shared.Step(8.0 / Hz, { Water, 1.0 - 0.5 * Water }, I % 600 == 0, I % 120 == 0 ? &Near : nullptr);
			}
			if (I % 600 == 599) { A.Shared.Compare(); B.Shared.Compare(); }
			if (I % 4 == 0) { Flush(A); Flush(B); Travel(A, B, Now); Travel(B, A, Now); MostWaiting = std::max(MostWaiting, std::max(A.Out.Waiting(), B.Out.Waiting())); }
		}
		for (int I = 0; I < 600; ++I) { Flush(A); Flush(B); Travel(A, B, Length + I / 60.0); Travel(B, A, Length + I / 60.0); }

		const double KBs = (A.Out.SentBytes() + B.Out.SentBytes()) / 1024.0 / Length;
		std::printf("  %llu passages de roue en %.0f s, 2 changements de main : %d comparaisons du sol entier, %d differente(s)\n",
			static_cast<unsigned long long>(Presses), Length, A.Shared.Compared + B.Shared.Compared, A.Shared.Different + B.Shared.Different);
		std::printf("  Debit moyen %.1f ko/s, file d'attente au plus %zu octets, rejouer le sol coute %.1f ms par seconde de jeu\n", KBs, MostWaiting, (A.ReplayMs + B.ReplayMs) / Length);
		Expect(Refused == 0, "tous les messages sont lisibles");
		Expect(A.Shared.Digest() == B.Shared.Digest(), "le sol est exactement le meme sur les deux machines, meme si leurs processeurs different");
		Expect(A.Shared.Compared + B.Shared.Compared >= 10 && A.Shared.Different + B.Shared.Different == 0, "il l'est aussi a chaque comparaison en route");
		Expect(KBs < 25.0, "le sol a deux tient dans une petite connexion");

		// Arrondir et partager ne change pas le relief : comparaison avec un sol calcule tout seul.
		double Most = 0.0, Sum = 0.0;
		int Count = 0;
		for (double X = 0.0; X < 85.0; X += 0.21) { for (double Y = -12.0; Y < 12.0; Y += 0.19) { const double D = std::abs(A.Trail.DepthAt(X, Y) - Direct.Trail.DepthAt(X, Y)); Most = std::max(Most, D); Sum += D; ++Count; } }
		std::printf("  Ecart avec un sol jamais partage : %.2f mm en moyenne, %.0f mm au pire\n", Sum / Count * 1000, Most * 1000);
		Expect(Sum / Count < 0.0015, "partager le sol ne change pas sa forme");

		// Quelqu'un arrive en cours de partie.
		Bytes All;
		A.Shared.WriteAll(All);
		Snapshot = All.size();
		Machine Late;
		Late.Drift = -6.0e-16;
		Late.Shared.SetHand(false);
		Expect(Late.Shared.ReadAll(All) && Late.Shared.Digest() == A.Shared.Digest(), "un joueur qui arrive recoit exactement le meme sol");
		std::printf("  Arriver en cours de partie : %zu ko pour %zu tuiles\n", Snapshot / 1024, A.Trail.AllTiles().size());
		// Et ce qui suit s'applique pareil, meme si sa memoire n'est pas rangee dans le meme ordre.
		for (int I = 0; I < 200; ++I)
		{
			Print Mark;
			Mark.X = 40.0 + 0.05 * I;
			Mark.DepthM = 0.12;
			A.Shared.Press(Mark, ValleySoil(Mark.X, 0.0, { 0.8 }));
			if (I % 4 == 0) { A.Shared.Step(1.0 / 15.0, { 0.8, 0.8 }, I == 100, nullptr); }
		}
		Bytes Rest;
		A.Shared.TakeJournal(Rest);
		Expect(Late.Shared.Apply(Rest) && Late.Shared.Digest() == A.Shared.Digest(), "la suite de la partie reste identique pour lui");

		// La comparaison doit voir la moindre difference, et l'envoi complet la reparer.
		Print Extra;
		Extra.X = 41.0;
		Extra.Y = 3.0;
		Extra.DepthM = 0.03;
		Late.Trail.Press(Extra, MakeSand());
		A.Shared.Compare();
		A.Shared.TakeJournal(Rest);
		Late.Shared.Apply(Rest);
		Expect(Late.Shared.Different == 1, "un sol different est repere");
		All.clear();
		A.Shared.WriteAll(All);
		Expect(Late.Shared.ReadAll(All) && Late.Shared.Digest() == A.Shared.Digest(), "et repare");
		// Des octets abimes ne font pas planter.
		int Survived = 0;
		for (int I = 0; I < 80; ++I)
		{
			Bytes Bad(All.begin(), All.begin() + static_cast<std::ptrdiff_t>(std::min<size_t>(All.size(), 4000)));
			Bad[Dice() % Bad.size()] = static_cast<std::uint8_t>(Dice());
			Machine Victim;
			Victim.Shared.ReadAll(Bad);
			Victim.Shared.Apply(Bad);
			Victim.Shared.ApplyAsked(Bad);
			++Survived;
		}
		Expect(Survived == 80, "des octets abimes sont refuses sans planter");

		// Une jeep garee ne doit rien envoyer.
		Machine Parked;
		Parked.Shared.SetWatched(true);
		Print Still;
		Still.DepthM = 0.05;
		Bytes First, Then;
		// Les bords retombent un peu dans le creux : quelques passages suffisent.
		for (int I = 0; I < 10; ++I) { Parked.Shared.Press(Still, MakeSand()); }
		Parked.Shared.TakeJournal(First);
		for (int I = 0; I < 100; ++I) { Parked.Shared.Press(Still, MakeSand()); }
		Parked.Shared.TakeJournal(Then);
		Expect(!First.empty() && Then.empty(), "une roue immobile n'envoie rien");
	}

	// Une jeep qui serpente et secoue, vue a travers une connexion.
	JeepMove Truth(double T)
	{
		JeepMove M;
		M.HoodOpen = true;
		M.Held = 1;
		M.LiftM = 0.87;
		M.TimeS = T;
		const double Go = 8.0 * T;
		M.Place[0] = Go;
		M.Place[1] = 5.0 * std::sin(0.12 * Go);
		M.Place[2] = 0.08 * std::sin(9.0 * T) + 0.03 * std::sin(25.0 * T);
		M.Speed[0] = 8.0;
		M.Speed[1] = 5.0 * 0.12 * 8.0 * std::cos(0.12 * Go);
		M.Speed[2] = 0.72 * std::cos(9.0 * T) + 0.75 * std::cos(25.0 * T);
		const double Yaw = std::atan2(M.Speed[1], M.Speed[0]);
		M.Turn[2] = std::sin(0.5 * Yaw);
		M.Turn[3] = std::cos(0.5 * Yaw);
		M.Rpm = 2000.0;
		return M;
	}

	void TestRemoteJeep()
	{
		Bytes One;
		Truth(3.0).Write(One);
		JeepMove Back;
		Expect(Back.Read(One) && std::abs(Back.Place[0] - 24.0) < 0.001 && std::abs(Back.TimeS - 3.0) < 1.0e-4, "la position voyage au millimetre pres");
		JeepMove Remote = Truth(3.0);
		Remote.Place[0] = 21476.123; Remote.Place[1] = -11700.456; Remote.Place[2] = 3308.789;
		One.clear();
		Remote.Write(One);
		Expect(Back.Read(One) && std::abs(Back.Place[0] - 21476.123) < 0.001 && std::abs(Back.Place[1] + 11700.456) < 0.001 && std::abs(Back.Place[2] - 3308.789) < 0.001, "aussi au bout de la carte, a 21 km du garage");
		One.clear();
		Truth(3.0).Write(One);
		Back.Read(One);
		Expect(Back.HoodOpen && Back.Held == 1 && std::abs(Back.LiftM - 0.87) < 0.006, "le capot et la hauteur du pont voyagent aussi");
		std::printf("  Position envoyee 30 fois par seconde : %zu octets, soit %.1f ko/s\n", One.size(), One.size() * 30 / 1024.0);

		std::printf("  Connexion                     retard     ecart de trajectoire moyen / pire     saccade\n");
		for (const auto& [Name, Delay, Jitter, Loss, Limit] : { std::tuple{ "parfaite", 0.0, 0.0, 0.0, 0.02 }, std::tuple{ "bonne (30 ms)", 0.030, 0.010, 0.01, 0.05 }, std::tuple{ "mauvaise (75 ms, 5 % perdus)", 0.075, 0.030, 0.05, 0.12 } })
		{
			std::mt19937 Dice(11);
			const auto Chance = [&Dice] { return std::uniform_real_distribution<double>(0.0, 1.0)(Dice); };
			std::multimap<double, JeepMove> Way;
			MoveTrack Track;
			double Sum = 0.0, Most = 0.0, Jerk = 0.0, Lag = 0.0;
			JeepMove Before;
			bool Had = false;
			int Count = 0;
			for (int F = 0; F < 60 * 40; ++F)
			{
				// Les deux horloges n'ont rien en commun.
				const double T = F / 60.0, Mine = T + 1234.5;
				if (F % 2 == 0 && Chance() >= Loss) { Bytes Sent; Truth(T).Write(Sent); JeepMove Got; Got.Read(Sent); Way.insert({ Mine + Delay + Jitter * Chance(), Got }); }
				while (!Way.empty() && Way.begin()->first <= Mine) { Track.Push(Way.begin()->second, Way.begin()->first); Way.erase(Way.begin()); }
				JeepMove Seen;
				if (!Track.Sample(Mine, Seen)) { continue; }
				if (T > 5.0)
				{
					const JeepMove Real = Truth(Seen.TimeS);
					const double Off = std::sqrt(std::pow(Real.Place[0] - Seen.Place[0], 2) + std::pow(Real.Place[1] - Seen.Place[1], 2) + std::pow(Real.Place[2] - Seen.Place[2], 2));
					Sum += Off;
					Most = std::max(Most, Off);
					++Count;
					Lag = std::max(Lag, T - Seen.TimeS);
					// Entre deux images, la jeep montree doit avancer d'autant que la vraie.
					if (Had) { Jerk = std::max(Jerk, std::abs((Seen.Place[0] - Before.Place[0]) - 8.0 / 60.0)); }
				}
				Before = Seen;
				Had = true;
			}
			std::printf("  %-28s %4.0f ms   %5.1f cm / %.1f cm %22.1f cm\n", Name, Lag * 1000, Sum / Count * 100, Most * 100, Jerk * 100);
			Expect(Most < Limit, std::string("trajectoire fidele, connexion ") + Name);
			Expect(Jerk < 0.06, std::string("mouvement regulier, connexion ") + Name);
		}
	}

	// Deplacer un objet en une fois : a deux, rien ne se perd et rien ne se dedouble.
	void TestSharedThings()
	{
		using Place = MoveOrder::Place;
		Jeep Car = Jeep::MakeFrontDrive();
		std::optional<Item> Tools = TakeNew("boite_outils"), Lamp = TakeNew("lampe"), Gearbox = TakeNew("boite_origine");
		const std::uint32_t T = Tools->Uid, L = Lamp->Uid, G = Gearbox->Uid;
		Car.Trunk.Place(Tools, 0, 0, false);
		Car.Trunk.Place(Lamp, 4, 0, false);
		Car.Trunk.Place(Gearbox, 5, 0, false);
		PlayerInventory One, Two;
		const auto Count = [&] { return Car.Trunk.Entries().size() + One.Everything().size() + Two.Everything().size(); };

		Expect(One.Move(Car.Trunk, { T, Place::Trunk, Place::Hands }, 40.0) == PlaceResult::Ok && One.Hands, "sortir la boite du coffre");
		Expect(Two.Move(Car.Trunk, { T, Place::Trunk, Place::Hands }, 40.0) == PlaceResult::NothingToPlace && !Two.Hands, "le deuxieme arrive trop tard");
		Expect(Two.Move(Car.Trunk, { G, Place::Trunk, Place::Hands }, 40.0) == PlaceResult::TooHeavy && Car.Trunk.Entries().size() == 2, "trop lourd : elle reste dans le coffre");
		Expect(Two.Move(Car.Trunk, { G, Place::Trunk, Place::Hands }, 80.0) == PlaceResult::Ok && Two.Hands, "a deux, elle se porte");
		Expect(One.Move(Car.Trunk, { T, Place::Hands, Place::Trunk, 3, 0, false }, 40.0) == PlaceResult::NoRoom && One.Hands && One.Hands->Uid == T, "place prise : elle reste dans les mains");
		Expect(One.Move(Car.Trunk, { T, Place::Hands, Place::Trunk, 0, 0, true }, 40.0) == PlaceResult::Ok && !One.Hands, "la ranger tournee");
		Expect(Car.Trunk.CanPlace(TakeNew("boite_outils"), 0, 1, false, T) && !Car.Trunk.CanPlace(TakeNew("boite_outils"), 0, 1, false), "un objet ne se gene pas lui-meme");
		Expect(One.Move(Car.Trunk, { T, Place::Trunk, Place::Trunk, 0, 1, false }, 40.0) == PlaceResult::Ok, "le glisser d'une case dans le coffre");
		Expect(Two.Move(Car.Trunk, { L, Place::Trunk, Place::Belt, 1 }, 40.0) == PlaceResult::Ok && Two.Belt(1) && Two.Hands->Uid == G, "du coffre a la ceinture, mains pleines");
		Expect(Two.Move(Car.Trunk, { L, Place::Belt, Place::Belt, 1 }, 40.0) == PlaceResult::Ok && Two.Belt(1), "le reposer au meme endroit");
		Expect(Two.Move(Car.Trunk, { L, Place::Belt, Place::Hands }, 40.0) == PlaceResult::SlotTaken && Two.Belt(1), "mains pleines : il reste a la ceinture");
		Expect(Two.Move(Car.Trunk, { L, Place::Belt, Place::None }, 40.0) == PlaceResult::WrongSlot && Two.Belt(1), "lacher dans le vide ne perd rien");
		Expect(One.Move(Car.Trunk, { T, Place::Trunk, Place::Pocket, 0 }, 40.0) == PlaceResult::WrongSlot && Count() == 3, "toujours trois objets");

		Bytes Bag;
		{ ByteWriter W(Bag); StateIO::PutBag(W, Two); StateIO::PutMotor(W, Car.Motor); }
		PlayerInventory Copy;
		EngineBuild Motor;
		ByteReader R(Bag.data(), Bag.size());
		Expect(StateIO::GetBag(R, Copy) && StateIO::GetMotor(R, Motor) && R.Done(), "le sac et un moteur se relisent");
		Expect(Copy.Hands && Copy.Hands->Uid == G && Copy.Belt(1) && Copy.Belt(1)->Uid == L && Copy.Everything().size() == 2, "le sac recu est le meme");
		Bytes Again;
		{ ByteWriter W(Again); StateIO::PutBag(W, Copy); StateIO::PutMotor(W, Motor); }
		Expect(Again == Bag && StateIO::Print(Again) == StateIO::Print(Bag), "a l'octet pres");
		ByteReader Cut(Bag.data(), Bag.size() / 2);
		PlayerInventory Half;
		EngineBuild None;
		Expect(!(StateIO::GetBag(Cut, Half) && StateIO::GetMotor(Cut, None)), "un message coupe est refuse");
	}

	void TestJeepState()
	{
		// Une jeep chargee, usee, qui roule. La copie doit continuer exactement comme elle.
		Jeep Car = Jeep::MakeFrontDrive();
		AddRearShaft(Car, 0.6);
		std::optional<Item> Load = TakeNew("boite_outils"), Plank = TakeNew("planche"), Turbo = TakeNew("turbo_petit");
		Car.Trunk.PlaceAnywhere(Load);
		Car.Roof.Place(Plank);
		Car.Motor.Install(EngineSlot::Turbo, Turbo, Garage);
		Car.SetCondition(Slot::SpringFL, 0.4);
		Rig First(Car, MakeSand(), 5);
		First.Settle(1.0 / 120.0);
		First.Drive(1.0 / 120.0, 8.0, FourByFour(true), 6.0);
		Bytes State;
		StateIO::Write(First.Car, State);
		Jeep Other = Jeep::MakeFrontDrive();
		const std::uint64_t Before = StateIO::Layout(Other);
		Expect(StateIO::Read(Other, State), "l'etat de la jeep se relit");
		Bytes Again;
		StateIO::Write(Other, Again);
		Expect(State == Again, "rien ne se perd en route");
		Expect(StateIO::Layout(Other) == StateIO::Layout(First.Car) && StateIO::Layout(Other) != Before, "un changement de piece ou de chargement se voit");
		Expect(std::abs(Other.ComputeMass().MassKg - First.Car.ComputeMass().MassKg) < 1.0e-9, "meme poids");
		Rig Second = First;
		Second.Car = Other;
		const double A = First.Drive(1.0 / 120.0, 10.0, FourByFour(true), 7.0), B = Second.Drive(1.0 / 120.0, 10.0, FourByFour(true), 7.0);
		std::printf("  Etat complet : %zu octets. 10 s plus loin : %.6f m pour l'une, %.6f m pour l'autre\n", State.size(), A, B);
		Expect(A == B && First.Car.EngineTempC() == Second.Car.EngineTempC(), "celui qui prend le volant continue exactement pareil");
		State.resize(State.size() / 2);
		Expect(!StateIO::Read(Other, State) && StateIO::Layout(Other) == StateIO::Layout(First.Car), "un etat coupe est refuse sans rien changer");
	}

	// --- Pieces --------------------------------------------------------------------

	// Met une piece de ce type a un emplacement, a la place de l'ancienne.
	void Fit(Jeep& Car, Slot Where, const char* Id, double Condition = 1.0)
	{
		std::optional<Item> Old, New = MakeItem(Id, Condition);
		Car.Remove(Where, Old, Garage);
		Expect(New.has_value() && New->Spec && Car.Install(Where, New, Garage) == WorkResult::Ok, std::string("monter ") + Id);
	}
	void FitAll(Jeep& Car, const char* Wheel, const char* Chain = nullptr)
	{
		for (int W = 0; W < WheelCount; ++W) { Fit(Car, WheelSlot(W), Wheel); if (Chain) { Fit(Car, ChainSlot(W), Chain); } }
	}

	// La meme jeep, avec tout ce qu'il y a de mieux.
	Jeep MakeRallyJeep(const char* Tag, int Bore)
	{
		Jeep Car = Jeep::MakeStarter();
		const std::string B = Tag, Piston = "piston_" + std::to_string(Bore) + "_sport";
		for (int W = 0; W < WheelCount; ++W) { std::optional<Item> Off; Car.Remove(WheelSlot(W), Off, Garage); }
		for (const Slot S : { Slot::RearShaft, Slot::FrontShaft, Slot::TransferCase, Slot::Gearbox, Slot::Radiator, Slot::FrontAxle, Slot::RearAxle }) { std::optional<Item> Off; Car.Remove(S, Off, Garage); }
		for (int W = 0; W < WheelCount; ++W)
		{
			std::optional<Item> Off;
			Car.Remove(DamperSlot(W), Off, Garage);
			Fit(Car, SpringSlot(W), "ressort_sport");
			Fit(Car, DamperSlot(W), "amortisseur_sport");
			Fit(Car, BrakeSlot(W), "frein_sport");
		}
		EngineBuild Old, New = Assemble(("bloc_" + B + "_sport").c_str(), ("culasses_" + B + "_sport").c_str(), Piston.c_str(), "admission_sport", "echappement_sport", "turbo_sport");
		Expect(Car.RemoveEngine(Old, GarageFloor) == WorkResult::Ok && Car.InstallEngine(New, GarageFloor) == WorkResult::Ok, "moteur sport dans la jeep");
		Fit(Car, Slot::FrontAxle, "pont_avant_sport");
		Fit(Car, Slot::RearAxle, "pont_arriere_sport");
		Fit(Car, Slot::Radiator, "radiateur_sport");
		Fit(Car, Slot::Gearbox, "boite_sport");
		Fit(Car, Slot::TransferCase, "transfert_sport");
		Fit(Car, Slot::FrontShaft, "arbre_avant_sport");
		Fit(Car, Slot::RearShaft, "arbre_arriere_sport");
		FitAll(Car, "roue_rallye");
		return Car;
	}

	// Chrono sur sol plat, l'air compris. Rend la vitesse ; note le temps pour 100 km/h et l'arret depuis 100.
	struct Lap { double To100 = -1.0, Top = 0.0, StopM = 0.0, HotC = 0.0; };
	Lap Chrono(const Jeep& Car, const Soil& Ground)
	{
		constexpr double Dt = 1.0 / 120.0;
		Lap L;
		Rig R(Car, Ground, 0);
		R.Settle(Dt);
		Controls In;
		In.RearEngaged = true;
		In.Throttle = 1.0;
		const auto Air = [&] { R.Vx -= Dt * 0.9 * R.Vx * std::abs(R.Vx) / R.Car.ComputeMass().MassKg; };
		double Before = 0.0;
		for (double T = 0.0; T < 70.0; T += Dt)
		{
			const EngineMap Map = R.Car.Motor.BuildMap();
			if (In.Gear < R.Car.GearCount() && R.Car.RpmInGear(In, In.Gear) > 0.94 * Map.MaxRpm) { ++In.Gear; }
			R.Step(Dt, In);
			Air();
			if (L.To100 < 0.0 && R.Vx > 100.0 / 3.6) { L.To100 = T; }
			if (T > 69.0) { Before = std::max(Before, R.Vx); }
		}
		L.Top = Before * 3.6;
		R.Vx = 100.0 / 3.6;
		In.Gear = 0;
		In.Throttle = 0.0;
		In.Brake = 1.0;
		for (int W = 0; W < WheelCount; ++W) { L.HotC = std::max(L.HotC, R.Car.BrakeTempC(W)); }
		const double From = R.X;
		for (double T = 0.0; T < 20.0 && R.Vx > 0.3; T += Dt) { R.Step(Dt, In); Air(); }
		L.StopM = R.X - From;
		for (int W = 0; W < WheelCount; ++W) { L.HotC = std::max(L.HotC, R.Car.BrakeTempC(W)); }
		return L;
	}

	void TestParts()
	{
		// Le catalogue se tient : chaque piece a un nom, une fiche, et trouve sa place.
		std::map<std::string, int> Ids;
		std::map<ItemKind, std::array<int, 3>> Grades;
		bool Clean = true;
		for (const ItemSpec& S : Catalogue())
		{
			++Ids[S.Id];
			if (S.Kind == ItemKind::Misc) { continue; }
			++Grades[S.Kind][static_cast<size_t>(S.Grade)];
			Clean = Clean && S.MassKg > 0.0 && !S.Name.empty() && (S.Kind == ItemKind::CylinderHead || S.Kind >= ItemKind::FrontShaft || !StatLines(S).empty());
			if (S.Kind == ItemKind::CylinderHead) { const ItemSpec* B = FindSpec(S.Fits); Clean = Clean && B && B->Kind == ItemKind::EngineBlock && B->Banks == S.Banks; }
			if (S.Kind == ItemKind::EngineBlock) { Clean = Clean && FindSpec("piston_" + std::to_string(S.Bore)) && S.Cylinders <= EngineBuild::MaxCylinders; }
		}
		for (const auto& [Id, N] : Ids) { Clean = Clean && N == 1; }
		bool Choice = true;
		for (const auto& [Kind, N] : Grades) { Choice = Choice && N[0] + N[1] + N[2] >= 2 && (Kind == ItemKind::Chain || (N[0] > 0 && N[2] > 0)); }
		std::printf("  %zu objets au catalogue, dont %zu sortes de pieces\n", Catalogue().size(), Grades.size());
		Expect(Clean && Grades.size() == 18, "catalogue complet et sans doublon");
		Expect(Choice, "chaque sorte de piece existe d'origine et en sport");
		Expect(std::string(QualityLabel(MakeItem("bloc_v4_16", 0.45))) == "Usé" && std::string(QualityLabel(MakeItem("bloc_v4_16"))) == "Bon" && std::string(QualityLabel(MakeItem("bloc_v4_16_sport"))) == "Très bon", "use, bon, tres bon");
		for (const char* Id : { "bloc_v6_35_sport", "ressort_sport", "ressort_rehausse", "frein_sport", "roue_cloutee", "chaines_neige", "boite_sport" })
		{
			std::printf("  %s :", FindSpec(Id)->Name.c_str());
			for (const std::string& Line : StatLines(*FindSpec(Id))) { std::printf(" %s ;", Line.c_str()); }
			std::printf("\n");
		}

		// Un moteur accepte la culasse de sa famille, d'origine ou sport, et elle seule.
		{
			EngineBuild E;
			std::optional<Item> Hand = MakeItem("bloc_v6_28_sport");
			E.InstallBlock(Hand, Garage);
			Hand = MakeItem("culasses_v6_35");
			Expect(E.Install(EngineSlot::Head, Hand, Garage) == WorkResult::DoesNotFit, "une culasse d'un autre moteur ne va pas");
			Hand = MakeItem("culasses_v6_28");
			Expect(E.Install(EngineSlot::Head, Hand, Garage) == WorkResult::Ok, "une culasse d'origine va sur le bloc sport de la meme famille");
		}
		std::printf("  %-44s%9s%15s%15s\n", "Moteur", "Poids", "Couple", "Puissance");
		const std::tuple<const char*, const char*, const char*, int> Motors[] = { { "4", "bloc_4", "culasse_4", 98 }, { "6", "bloc_6", "culasse_6", 98 }, { "v4_16", "bloc_v4_16", "culasses_v4_16", 84 }, { "v4_23", "bloc_v4_23", "culasses_v4_23", 92 }, { "v6_28", "bloc_v6_28", "culasses_v6_28", 84 },
			{ "v6_35", "bloc_v6_35", "culasses_v6_35", 92 }, { "v8_47", "bloc_v8_47", "culasses_v8_47", 92 }, { "v8", "bloc_v8", "culasses_v8", 101 }, { "v8_62", "bloc_v8_62", "culasses_v8_62", 101 } };
		for (const auto& [Tag, Block, Head, Bore] : Motors)
		{
			const std::string P = "piston_" + std::to_string(Bore);
			const EngineBuild Base = Assemble(Block, Head, P.c_str(), "admission_origine", "echappement_origine", nullptr);
			const EngineBuild Sport = Assemble((std::string(Block) + "_sport").c_str(), (std::string(Head) + "_sport").c_str(), (P + "_sport").c_str(), "admission_sport", "echappement_sport", nullptr);
			const EngineBuild Best = Assemble((std::string(Block) + "_sport").c_str(), (std::string(Head) + "_sport").c_str(), (P + "_sport").c_str(), "admission_sport", "echappement_sport", "turbo_sport");
			PrintEngine((FindSpec(Block)->Name + ", d'origine").c_str(), Base);
			PrintEngine("   sport", Sport);
			PrintEngine("   sport, turbo sport", Best);
			Expect(Sport.Peak().PowerHp > Base.Peak().PowerHp * 1.3 && Sport.MassKg() < Base.MassKg(), std::string("le sport est plus fort et plus leger : ") + Tag);
			const EngineMap M = Best.BuildMap();
			double Bar = 0.0;
			for (double Rpm = 1000; Rpm < M.MaxRpm; Rpm += 100) { Bar = std::max(Bar, M.CylinderPressureBar(Rpm, M.TargetBoost(Rpm, 1.0))); }
			Expect(Bar < 34.0, std::string("les pistons sport tiennent le turbo sport : ") + Tag);
		}

		// Chaines et pneus : la pente la plus raide, depuis l'arret, sur chaque sol.
		const std::vector<std::pair<const char*, Soil>> Soils = { { "rocher", MakeRock() }, { "mouille", MakeSoil(GroundKind::Rock, 1.0) }, { "gravier", MakeGravel() }, { "terre", MakeDirt() }, { "boue", MakeMud() }, { "sable", MakeSand() }, { "neige", MakeSoil(GroundKind::Snow, 0.2) } };
		struct Shoe { const char* Name; const char* Wheel; const char* Chain; };
		const std::vector<Shoe> Shoes = { { "d'origine", "roue_origine", nullptr }, { "+ chaines a neige", "roue_origine", "chaines_neige" }, { "+ chaines renforcees", "roue_origine", "chaines_renforcees" }, { "etroit", "roue_etroite", nullptr }, { "large", "roue_large", nullptr },
			{ "crampons", "roue_crampons", nullptr }, { "gomme tendre", "roue_tendre", nullptr }, { "hiver", "roue_hiver", nullptr }, { "cloute", "roue_cloutee", nullptr }, { "rallye", "roue_rallye", nullptr }, { "slick", "roue_slick", nullptr } };
		std::vector<Jeep> Cars;
		for (const Shoe& S : Shoes) { Cars.push_back(Jeep::MakeFrontDrive()); AddRearShaft(Cars.back()); FitAll(Cars.back(), S.Wheel, S.Chain); }
		std::vector<std::vector<std::future<int>>> Jobs(Shoes.size());
		for (size_t I = 0; I < Shoes.size(); ++I) { for (const auto& [Name, G] : Soils) { Jobs[I].push_back(std::async(std::launch::async, [&Car = Cars[I], &Ground = G] { return MaxSlope(Car, Ground, FourByFour(true), 1.0 / 60.0); })); } }
		std::printf("  Pente maximale en 4x4 :%8s", "");
		for (const auto& [Name, G] : Soils) { std::printf("%9s", Name); }
		std::printf("\n");
		std::vector<std::vector<int>> Best(Shoes.size());
		for (size_t I = 0; I < Shoes.size(); ++I)
		{
			std::printf("    %-26s", Shoes[I].Name);
			for (auto& Job : Jobs[I]) { Best[I].push_back(Job.get()); std::printf("%9d", Best[I].back()); }
			std::printf("\n");
		}
		enum { Rock, WetRock, Gravel, Dirt, Mud, Sand, Snow };
		Expect(Best[1][Snow] >= Best[0][Snow] + 8 && Best[2][Snow] >= Best[1][Snow], "sur la neige, les chaines changent tout");
		Expect(Best[1][Mud] > Best[0][Mud], "dans la boue, les chaines aident");
		Expect(Best[1][Rock] < Best[0][Rock] - 5 && Best[1][Gravel] < Best[0][Gravel], "sur le dur, les chaines glissent");
		for (size_t I = 3; I < Shoes.size(); ++I) { Expect(Best[1][Snow] > Best[I][Snow], std::string("aucun pneu ne vaut une chaine sur la neige : ") + Shoes[I].Name); }
		Expect(Best[8][Snow] > Best[7][Snow] && Best[7][Snow] > Best[0][Snow], "neige : cloute, puis hiver, puis pneu d'origine");
		Expect(Best[5][Mud] > Best[0][Mud] && Best[10][Mud] < Best[0][Mud], "boue : les crampons aident, le slick non");

		// Une chaine par roue : chacune se monte seule, a la main, loin de tout.
		{
			Jeep Car = Jeep::MakeFrontDrive();
			std::optional<Item> Hand = MakeItem("chaines_neige"), Off;
			const double R0 = Car.WheelRadius(2), Kg = Car.ComputeMass().MassKg;
			Expect(Car.Install(ChainSlot(2), Hand, WorkContext{}) == WorkResult::Ok && !Hand, "une chaine se met sans cric ni outils");
			Expect(Car.IsChained(2) && !Car.IsChained(0) && !Car.IsChained(1) && !Car.IsChained(3) && Car.WheelRadius(2) > R0 && Car.WheelRadius(3) == R0 && Car.ComputeMass().MassKg > Kg, "sur cette roue seulement");
			Expect(Car.Remove(WheelSlot(2), Off, Garage) == WorkResult::Blocked, "la chaine s'enleve avant la roue");
			Expect(Car.Remove(ChainSlot(2), Off, WorkContext{}) == WorkResult::Ok && !Car.IsChained(2), "et s'enleve a la main");
			Hand = Off;
			Off.reset();
			Car.Remove(WheelSlot(2), Off, Garage);
			Expect(Car.Install(ChainSlot(2), Hand, WorkContext{}) == WorkResult::NeedsWheel && Hand, "pas de chaine sans roue");

			// Deux chaines a l'avant seulement : mieux que rien, moins bien que quatre.
			Jeep Two = Jeep::MakeFrontDrive();
			AddRearShaft(Two);
			Jeep One = Two;
			Fit(Two, ChainSlot(0), "chaines_neige");
			Fit(Two, ChainSlot(1), "chaines_neige");
			const int Half = MaxSlope(Two, Soils[Snow].second, FourByFour(true), 1.0 / 60.0);
			std::printf("  Neige : sans chaine %d degres, deux a l'avant %d, quatre %d\n", Best[0][Snow], Half, Best[1][Snow]);
			Expect(Half > Best[0][Snow] && Half < Best[1][Snow], "deux chaines aident a moitie");
		}

		// Usure : sur la neige a 40 km/h elle dure, sur la route a 90 km/h elle casse vite.
		const auto Life = [](const Soil& G, double Ms, const char* Id)
		{
			Jeep Car = Jeep::MakeFrontDrive();
			AddRearShaft(Car);
			FitAll(Car, "roue_origine", Id);
			Rig R(Car, G, 0);
			R.Settle(1.0 / 60.0);
			R.Vx = Ms;
			Controls In;
			In.Gear = 3;
			In.RearEngaged = true;
			double T = 0.0;
			for (; T < 600.0 && R.Car.IsChained(0); T += 1.0 / 60.0) { In.Throttle = std::clamp(0.3 + 0.5 * (Ms - R.Vx), 0.0, 1.0); In.Brake = R.Vx > Ms + 1.0 ? 0.3 : 0.0; R.Step(1.0 / 60.0, In); R.Vx = Ms; }
			return std::pair<double, double>(T, R.Car.Part(ChainSlot(0))->Condition);
		};
		const auto Slow = Life(Soils[Snow].second, 9.0, "chaines_neige"), Road = Life(MakeRock(), 9.0, "chaines_neige"), Fast = Life(MakeRock(), 25.0, "chaines_neige"), Strong = Life(MakeRock(), 25.0, "chaines_renforcees");
		std::printf("  Chaine apres 10 min a 32 km/h : neige %.0f %%, route %.0f %%. A 90 km/h sur route : cassee en %.0f s, la renforcee en %.0f s\n", Slow.second * 100, Road.second * 100, Fast.first, Strong.first);
		Expect(Slow.second > 0.99 && Road.second < 0.97 && Road.second > 0.6 && Fast.first > 30.0 && Fast.first < 400.0 && Strong.first > Fast.first * 1.4, "une chaine dure sur la neige et casse vite sur la route");

		// La jeep d'origine, puis avec les meilleures pieces.
		auto A = std::async(std::launch::async, [] { Jeep Car = Jeep::MakeFrontDrive(); AddRearShaft(Car); return Chrono(Car, MakeGravel()); });
		const Jeep Rally = MakeRallyJeep("v4_16", 84), Rally6 = MakeRallyJeep("v6_28", 84), Rally8 = MakeRallyJeep("v8_62", 101);
		auto B = std::async(std::launch::async, [&] { return Chrono(Rally, MakeGravel()); });
		auto C = std::async(std::launch::async, [&] { return Chrono(Rally6, MakeGravel()); });
		auto D = std::async(std::launch::async, [&] { return Chrono(Rally8, MakeGravel()); });
		const auto Show = [](const char* Name, const Jeep& Car, const Lap& L) { const MassProperties M = Car.ComputeMass(); std::printf("  %-22s %4.0f kg, %3.0f ch, 0 a 100 km/h en %4.1f s, %3.0f km/h au plus, arret depuis 100 en %2.0f m (freins %.0f C), bascule a %.0f degres\n", Name, M.MassKg, Car.Motor.Peak().PowerHp, L.To100, L.Top, L.StopM, L.HotC, M.RolloverDeg()); };
		Jeep Plain = Jeep::MakeFrontDrive();
		AddRearShaft(Plain);
		const Lap La = A.get(), Lb = B.get(), Lc = C.get(), Ld = D.get();
		Show("Jeep d'origine", Plain, La);
		Show("Tout sport, V4 1,6 L", Rally, Lb);
		Show("Tout sport, V6 2,8 L", Rally6, Lc);
		Show("Tout sport, V8 6,2 L", Rally8, Ld);
		// Une voiture du championnat du monde : environ 380 ch, 1 260 kg, 0 a 100 sur terre en 4 s et demie, 190 a 200 km/h.
		const double Hp = Rally.Motor.Peak().PowerHp, Kg = Rally.ComputeMass().MassKg;
		Expect(Hp > 320.0 && Hp < 440.0 && Kg < 1350.0, "puissance et poids d'une voiture de rallye mondiale");
		Expect(Lb.To100 > 3.2 && Lb.To100 < 5.0 && Lb.Top > 180.0 && Lb.Top < 215.0, "accelerations et pointe d'une voiture de rallye mondiale");
		Expect(Lb.StopM < 0.8 * La.StopM && La.To100 > 2.5 * Lb.To100, "et la jeep d'origine est loin derriere");

		// Freins : en longue descente, ceux d'origine chauffent et faiblissent, pas les sport.
		const auto Descent = [](const char* Id)
		{
			Jeep Car = Jeep::MakeFrontDrive();
			AddRearShaft(Car);
			for (int W = 0; W < WheelCount; ++W)
			{
				std::optional<Item> Tyre;
				Car.Remove(WheelSlot(W), Tyre, Garage);
				Fit(Car, BrakeSlot(W), Id);
				Car.Install(WheelSlot(W), Tyre, Garage);
			}
			Rig R(Car, MakeGravel(), -14);
			R.Settle(1.0 / 60.0);
			Controls In;
			In.Gear = 0;
			R.Vx = 19.0;
			for (double T = 0.0; T < 240.0; T += 1.0 / 60.0) { In.Brake = std::clamp(0.3 + 0.4 * (R.Vx - 19.0), 0.0, 1.0); R.Step(1.0 / 60.0, In); }
			return std::pair<double, double>(R.Car.BrakeTempC(0), R.Car.BrakeFade(0));
		};
		const auto Weak = Descent("frein_origine"), Good = Descent("frein_sport");
		std::printf("  4 min de descente a 25 %% et 68 km/h, frein seul : origine %.0f C et %.0f %% de force, sport %.0f C et %.0f %%\n", Weak.first, Weak.second * 100, Good.first, Good.second * 100);
		Expect(Weak.second < 0.95 && Good.second == 1.0, "les freins d'origine fatiguent en longue descente, pas les sport");
		{
			Jeep Car = Jeep::MakeFrontDrive();
			std::optional<Item> Off;
			Car.Remove(WheelSlot(0), Off, Garage);
			Off.reset();
			Expect(Car.Remove(BrakeSlot(0), Off, Field) == WorkResult::Ok && Off->Spec->Id == "frein_origine", "un frein se change au cric, avec les outils");
		}

		// Une ancienne partie, d'avant les freins et les chaines.
		{
			Jeep Car = Jeep::MakeStarter(), Other = Jeep::MakeFrontDrive();
			Bytes New, Old;
			Fit(Car, ChainSlot(1), "chaines_renforcees", 0.5);
			StateIO::Write(Car, New);
			Expect(StateIO::Read(Other, New) && Other.IsChained(1) && !Other.IsChained(0), "les chaines s'enregistrent");
			// Ce qui suit les vingt premiers emplacements est ecrit a la fin : on le coupe.
			Bytes Tail;
			ByteWriter W(Tail);
			W.Whole(SlotCount - FirstSlots, 1);
			for (int I = FirstSlots; I < SlotCount; ++I) { StateIO::Put(W, Car.Part(static_cast<Slot>(I))); }
			Old.assign(New.begin(), New.end() - static_cast<std::ptrdiff_t>(Tail.size() + 8 * WheelCount));
			Expect(StateIO::Read(Other, Old) && Other.Part(BrakeSlot(3)) && Other.Part(BrakeSlot(3))->Spec->Id == "frein_origine" && !Other.Part(ChainSlot(1)), "une ancienne partie recoit ses freins, et aucune chaine");
		}
	}

	// Garee dans une pente, moteur coupe : le frein a main tient, sans que la jeep descende peu a peu.
	void TestParking()
	{
		Jeep Car = Jeep::MakeFrontDrive();
		AddRearShaft(Car);
		double Worst = 0.0;
		// Dans la boue, 20 degres depassent l'adherence : la, glisser est normal.
		struct Case { Soil Ground; double Slope; bool FourWheels; };
		for (const Case& C : { Case{ MakeRock(), -20.0, true }, { MakeRock(), 20.0, true }, { MakeGravel(), -14.0, true }, { MakeGravel(), -9.0, true }, { MakeGravel(), 9.0, true }, { MakeGravel(), 20.0, true },
			{ MakeMud(), -9.0, true }, { MakeMud(), 9.0, true }, { MakeGravel(), -9.0, false }, { MakeGravel(), 9.0, false } })
		{
			{
				const Soil& G = C.Ground;
				const double Slope = C.Slope;
				Rig R(Car, G, Slope);
				Controls Parked;
				Parked.Handbrake = true;
				Parked.Ignition = false;
				Parked.RearEngaged = C.FourWheels;
				for (double T = 0.0; T < 2.0; T += 1.0 / 120.0) { R.Step(1.0 / 120.0, Parked); }
				const double From = R.X;
				for (double T = 0.0; T < 5.0; T += 1.0 / 120.0) { R.Step(1.0 / 120.0, Parked); }
				const double Creep = std::abs(R.X - From);
				std::printf("  %-8s %+4.0f degres, %s : %.1f cm en 5 s, %.3f m/s\n", G.Name.c_str(), Slope, C.FourWheels ? "4x4" : "traction", Creep * 100.0, R.Vx);
				Worst = std::max(Worst, Creep);
			}
		}
		Expect(Worst < 0.02, "une jeep garee dans la pente reste ou elle est");
	}

	void TestSave()
	{
		// Du sol creuse par endroits, en partie simplifie.
		GroundField Trail;
		SharedGround Shared(Trail, ValleySoil);
		const auto Roll = [&](double From, double To)
		{
			for (double X = From; X < To; X += 0.05)
			{
				for (const double Side : { -0.72, 0.72 })
				{
					Print Mark;
					Mark.X = X; Mark.Y = Side + 0.4 * std::sin(X * 0.05); Mark.DepthM = 0.06 + 0.03 * std::sin(X); Mark.TrailM = 0.05; Mark.AlongM = std::fmod(X, 40.0);
					Shared.Press(Mark, ValleySoil(X, Side, { 0.4 }));
				}
				const std::vector<SharedGround::Spot> Near{ { X, 0.0 } };
				if (std::fmod(X, 0.5) < 0.05) { Shared.Step(0.1, { 0.4, 0.6 }, false, std::fmod(X, 5.0) < 0.05 ? &Near : nullptr); }
			}
		};
		Roll(0.0, 300.0);
		GroundCopy Copy;
		Copy.Begin(Trail);
		int Turns = 1;
		while (!Copy.Continue(Trail, 0.05)) { ++Turns; }
		Bytes Whole, Pieces;
		Shared.WriteAll(Whole);
		GroundCopy::Join(Copy.Clock(), Copy.Take(), Pieces);
		Expect(Pieces == Whole && Turns > 3, "copier le sol par petits morceaux donne exactement le meme fichier");
		size_t Simple = 0, SimpleBytes = 0;
		for (const auto& Pair : Trail.AllTiles()) { if (!Pair.second.Fine) { Bytes One; ByteWriter W(One); SharedGround::WriteTile(W, Pair.second); ++Simple; SimpleBytes += One.size(); } }
		std::printf("  300 m de piste : %.2f Mo en %d fois. Un carre simplifie : %.1f ko, soit environ %.1f Mo par km de vieille piste\n", Whole.size() / 1048576.0, Turns, SimpleBytes / 1024.0 / std::max<size_t>(1, Simple), SimpleBytes / 1048576.0 / std::max<size_t>(1, Simple) * Trail.AllTiles().size() / 0.3);
		Roll(300.0, 310.0);
		Copy.Begin(Trail);
		Copy.Continue(Trail, -1.0);
		Whole.clear();
		Shared.WriteAll(Whole);
		GroundCopy::Join(Copy.Clock(), Copy.Take(), Pieces);
		std::printf("  Puis 10 m de plus : %zu carres recopies sur %zu\n", Copy.Rewritten(), Trail.AllTiles().size());
		Expect(Pieces == Whole, "la copie suivante est exacte aussi");
		Expect(Copy.Rewritten() < Trail.AllTiles().size() / 2, "seul ce qui a change est recopie");

		SaveFile File;
		File.Put("sol", Pieces);
		File.Put("vide", {});
		File.Put("nouveaute", { 1, 2, 3 });
		Bytes Disk;
		File.Write(Disk);
		SaveFile Back;
		Expect(Back.Read(Disk) && Back.Parts == File.Parts && Back.Find("sol") && Back.Find("vide")->empty() && !Back.Find("autre"), "la partie se relit a l'identique, et un morceau absent se remarque");
		GroundField Again;
		SharedGround Read(Again, ValleySoil);
		Expect(Read.ReadAll(*Back.Find("sol")) && Read.Digest() == Shared.Digest(), "les traces relues sont les memes au bit pres");
		int Caught = 0;
		for (const size_t At : { size_t{ 0 }, size_t{ 5 }, Disk.size() / 2, Disk.size() - 1 }) { Bytes Bad = Disk; Bad[At] ^= 16; Caught += Back.Read(Bad) ? 0 : 1; }
		Bytes Short(Disk.begin(), Disk.begin() + static_cast<std::ptrdiff_t>(Disk.size() / 3));
		Expect(Caught == 4 && !Back.Read(Short) && !Back.Read({}) && Back.Parts.empty(), "un fichier abime ou coupe est refuse");

		// Apres avoir relance le jeu, les numeros des objets relus sont deja pris.
		Item Old = MakeItem("planche");
		Old.Uid += 5000;
		Bytes Data;
		ByteWriter W(Data);
		StateIO::Put(W, Old);
		ByteReader R(Data.data(), Data.size());
		std::optional<Item> One;
		Expect(StateIO::Get(R, One) && One->Uid == Old.Uid && MakeItem("planche").Uid > Old.Uid, "un nouvel objet ne prend jamais le numero d'un objet relu");
	}

	void TestConcrete()
	{
		// 500 m de route toute droite : de plus en plus de trous et de marches a mesure qu'elle vieillit.
		struct Seen { double Gone = 0.0, Rough = 0.0, Deep = 0.0; };
		const auto Road = [](double Wear)
		{
			Seen Out;
			int Count = 0;
			for (double S = 0.0; S < 500.0; S += 0.1)
			{
				for (double A = -1.7; A <= 1.71; A += 0.2)
				{
					TrailSpot P;
					P.Trail = 3; P.Kind = PathKind::Concrete; P.S = S; P.Across = A; P.Off = std::abs(A); P.Half = 1.9; P.Rough = P.Own = 1.0; P.Wear = Wear;
					const World::Slab Here = World::SlabOf(P, 1000.0 + S, 300.0 + A);
					++Count;
					Out.Gone += Here.Whole < 0.5 ? 1.0 : 0.0;
					Out.Rough += Here.Whole > 0.5 ? std::abs(Here.UpM - 0.045) : 0.0;
					Out.Deep = std::max(Out.Deep, 0.045 - Here.UpM);
				}
			}
			Out.Gone *= 100.0 / Count; Out.Rough *= 100.0 / Count;
			return Out;
		};
		const Seen Town = Road(0.0), Middle = Road(0.5), Lost = Road(1.0);
		std::printf("  Beton parti : %.1f %% au village, %.1f %% a mi-chemin, %.1f %% loin de tout ; creux de %.0f cm au plus\n", Town.Gone, Middle.Gone, Lost.Gone, 100.0 * Lost.Deep);
		Expect(Town.Gone < 1.0 && Middle.Gone > 3.0 * Town.Gone + 1.0 && Lost.Gone > 1.6 * Middle.Gone && Lost.Gone < 35.0, "plus on s'eloigne d'un village, plus il y a de nids-de-poule");
		Expect(Town.Rough < 0.5 && Lost.Rough > 2.0 * Town.Rough && Lost.Deep < 0.25, "les dalles bougent avec l'age, sans devenir des murs");
		Expect(World::WearAt(World::SouthOf(1114400), World::WestOf(2610540)) == 0.0 && World::WearAt(World::SouthOf(1116440), World::WestOf(2616350)) == 1.0, "neuve a Grimentz, vieille au lac du Touno");
	}

	void TestPools()
	{
		// Un creux large et peu profond de 12 cm, sur un sol plat puis en pente.
		constexpr int Side = 81;
		const auto Pool = [&](double Slope, double Hole)
		{
			std::vector<float> H(Side * Side);
			for (int I = 0; I < Side; ++I)
			{
				for (int J = 0; J < Side; ++J)
				{
					const double X = 0.1 * (I - 40), Y = 0.1 * (J - 40), Q = std::hypot(X / 1.8, Y / 1.1);
					H[I * Side + J] = static_cast<float>(Slope * X - (Q < 1.0 ? Hole * (1.0 - Q * Q) : 0.0));
				}
			}
			PoolMap Map;
			Map.Fill(H, Side, Side, 12, 0.02);
			double Most = 0.0;
			int Wet = 0;
			float Low = 1.0e9f, High = -1.0e9f;
			for (int K = 0; K < Side * Side; ++K)
			{
				if (Map.Under[K] <= 0.0f) { continue; }
				++Wet;
				Most = std::max<double>(Most, Map.Under[K]);
				Low = std::min(Low, H[K] + Map.Under[K]); High = std::max(High, H[K] + Map.Under[K]);
			}
			struct Seen { double Most, Area, Uneven; };
			return Seen{ Most, 0.01 * Wet, Wet > 0 ? static_cast<double>(High) - Low : 0.0 };
		};
		const auto Flat = Pool(0.0, 0.12), Gentle = Pool(0.04, 0.12), Hill = Pool(0.20, 0.12), Bare = Pool(0.05, 0.0);
		std::printf("  Creux de 12 cm : a plat %.1f cm d'eau sur %.1f m2, pente de 4 %% %.1f cm sur %.1f m2, pente de 20 %% %.1f cm\n", 100 * Flat.Most, Flat.Area, 100 * Gentle.Most, Gentle.Area, 100 * Hill.Most);
		Expect(Flat.Most > 0.115 && Flat.Area > 5.0, "a plat, un creux se remplit jusqu'au bord");
		Expect(Gentle.Most > 0.04 && Gentle.Most < Flat.Most && Gentle.Area < Flat.Area, "en pente douce, l'eau sort par le bas : la flaque est plus petite");
		Expect(Hill.Most < 0.02, "en forte pente, elle ne reste pas");
		Expect(Bare.Area == 0.0, "sans creux, pas de flaque");
		Expect(Flat.Uneven < 1.0e-4 && Gentle.Uneven < 1.0e-4, "la surface de l'eau est plate, meme en pente");

		// Il pleut 5 minutes, puis plus rien.
		Weather Sky;
		Sky.Pools = 0.0;
		Sky.SetRaining(true);
		for (double T = 0.0; T < 170.0; T += 0.1) { Sky.Step(0.1); }
		const double Early = Sky.Pools, Soaked = Sky.Water;
		const auto Depth = [&](double Deep) { return std::max(0.0, Deep - PoolDropM(Deep, Sky.Pools)); };
		Sky.Water = Sky.Pools = 1.0;
		Sky.SetRaining(false);
		Sky.Rain = 0.0;
		const double Full = Depth(0.12);
		for (double T = 0.0; T < 900.0; T += 0.1) { Sky.Step(0.1); Sky.Rain = 0.0; }
		std::printf("  Apres 3 min de pluie : sol %.2f, creux %.2f. 15 min de sec plus tard : sol %.2f, creux %.2f, il reste %.1f cm dans un creux de 12 cm et %.1f cm dans un de 3 cm\n", Soaked, Early, Sky.Water, Sky.Pools, 100 * Depth(0.12), 100 * Depth(0.03));
		Expect(Soaked > 0.9 && Early > 0.6 && Early < Soaked, "la pluie mouille la terre, puis remplit les creux");
		Expect(Full > 0.119, "juste apres la pluie, un creux est plein");
		Expect(Sky.Water < 0.02 && Depth(0.12) > 0.05, "quand la terre a seche, il reste de l'eau dans les creux");
		Expect(Depth(0.03) / 0.03 < 0.9 * Depth(0.12) / 0.12, "les petites flaques baissent plus vite que les grandes");
		Expect(std::max(0.0, 0.12 - PoolDropM(0.12, 0.0)) == 0.0, "au bout du compte, tout seche");
		Expect(HeldMoisture(0.25, 1.0, 1.0) > 0.6 && HeldMoisture(0.25, 1.0, 0.4) > 0.45 && HeldMoisture(0.25, 0.0, 1.0) == 0.25 && HeldMoisture(0.84, 1.0, 1.0) == 0.84, "les ornieres restent grasses, le reste du chemin seche");
	}

	void TestSpray()
	{
		const auto At = [](GroundKind Ground, double Moisture, double Speed, double Slip, double Rain = 0.0)
		{
			WheelTouch T;
			T.Ground = Ground; T.Moisture = Moisture; T.SpeedMs = Speed; T.SlipMs = Slip; T.Rain = Rain;
			return T;
		};
		const auto Dust = [&](GroundKind Ground, double Moisture, double Speed, double Slip, double Rain = 0.0) { return WheelSpray::Of(At(Ground, Moisture, Speed, Slip, Rain)).Dust; };
		std::printf("  Poussiere sur une piste seche : 10 km/h %.2f, 25 km/h %.2f, 50 km/h %.2f, en patinant sur place %.2f\n",
			Dust(GroundKind::Gravel, 0.18, 2.8, 0), Dust(GroundKind::Gravel, 0.18, 7, 0), Dust(GroundKind::Gravel, 0.18, 14, 0), Dust(GroundKind::Gravel, 0.18, 0, 5));
		Expect(Dust(GroundKind::Gravel, 0.18, 0, 0) == 0.0, "a l'arret, pas de poussiere");
		Expect(Dust(GroundKind::Gravel, 0.18, 2.8, 0) < 0.08 && Dust(GroundKind::Gravel, 0.18, 7, 0) > 0.25 && Dust(GroundKind::Gravel, 0.18, 14, 0) > 0.7, "la poussiere monte avec la vitesse");
		Expect(Dust(GroundKind::Gravel, 0.18, 0, 5) > 0.4, "patiner sur place souleve la poussiere");
		Expect(Dust(GroundKind::Gravel, 0.55, 14, 0) == 0.0 && Dust(GroundKind::Earth, 0.7, 14, 5) == 0.0, "un sol mouille ne fait pas de poussiere");
		Expect(Dust(GroundKind::Gravel, 0.18, 14, 0, 0.2) == 0.0, "la pluie la fait tomber tout de suite, avant de mouiller la terre");
		Expect(Dust(GroundKind::Wood, 0.1, 10, 5) == 0.0 && Dust(GroundKind::Rock, 0.18, 7, 0) < 0.5 * Dust(GroundKind::Gravel, 0.18, 7, 0), "le bois n'en fait pas, le rocher presque pas");

		WheelTouch Meadow = At(GroundKind::Earth, 0.2, 7, 0), Woods = Meadow;
		Meadow.Bare = 0.0; Woods.Woods = 1.0; Woods.Moisture = 0.32;
		const double Bare = Dust(GroundKind::Earth, 0.2, 7, 0);
		Expect(WheelSpray::Of(Meadow).Dust < 0.15 * Bare, "dans un pre, l'herbe tient la terre");
		Expect(WheelSpray::Of(Woods).Dust < 0.5 * Bare && WheelSpray::Of(Woods).Dust > 0.0, "en foret, un peu de poussiere brune seulement");

		const WheelSpray Gravel = WheelSpray::Of(At(GroundKind::Gravel, 0.18, 3, 4)), Dry = WheelSpray::Of(At(GroundKind::Earth, 0.15, 3, 4)), Mud = WheelSpray::Of(At(GroundKind::Earth, 0.8, 3, 4)), Snow = WheelSpray::Of(At(GroundKind::Snow, 0.2, 5, 3));
		Expect(Gravel.Stones > 5.0 && Gravel.Mud == 0.0 && Gravel.Clods == 0.0, "le gravier jette des gravillons");
		Expect(Dry.Clods > 5.0 && Dry.Mud == 0.0 && Mud.Mud > 5.0 && Mud.Clods == 0.0, "la terre seche jette des mottes, la terre mouillee de la boue");
		Expect(Snow.Powder > 0.3 && Snow.Lumps > 5.0 && Snow.Dust == 0.0, "la neige jette de la neige");
		WheelTouch Ford = At(GroundKind::Gravel, 1.0, 4, 0);
		Ford.WaterM = 0.3;
		const WheelSpray Water = WheelSpray::Of(Ford);
		Expect(Water.Drops > 20.0 && Water.Mist > 0.2 && Water.Dust == 0.0 && Water.Stones == 0.0, "dans l'eau, une gerbe et rien d'autre");

		// Le moteur. Froid, puis chaud apres quelques minutes de route.
		Controls Idle = FourByFour(false), Push = FourByFour(false);
		Idle.Throttle = 0.0; Push.Throttle = 1.0;
		const auto Warm = [](const Jeep& Car, double Minutes)
		{
			Rig R(Car, MakeGravel(), 8);
			R.Settle(1.0 / 120.0);
			R.Drive(1.0 / 120.0, Minutes * 60.0, FourByFour(true), 6.0);
			return R.Car;
		};
		const Jeep Hot = Warm(Jeep::MakeStarter(), 3.0);
		Jeep Oily = Hot, Leaky = Hot, Starved = Hot, Bare2 = Hot;
		Oily.Motor.SetPistonCondition(2, 0.15);
		Leaky.Motor.SetCondition(EngineSlot::Head, 0.12);
		Starved.Motor.SetCondition(EngineSlot::Intake, 0.10);
		const EngineSmoke Fine = EngineSmoke::Of(Hot, Idle), Hard = EngineSmoke::Of(Hot, Push), Oil = EngineSmoke::Of(Oily, Idle), Joint = EngineSmoke::Of(Leaky, Idle), Soot = EngineSmoke::Of(Starved, Idle);
		std::printf("  Moteur a %.0f C, %.0f tr/min : au ralenti %.2f, a fond noir %.2f ; piston use bleu %.2f ; culasse usee blanc %.2f ; admission bouchee noir %.2f\n", Hot.EngineTempC(), Hot.EngineRpm(), Fine.Thickness(), Hard.Black, Oil.Blue, Joint.White, Soot.Black);
		Expect(Hot.EngineTempC() > 65.0 && Fine.Thickness() < 0.02, "chaud et en bon etat, il ne fume pas au ralenti");
		Expect(Hard.Black > 0.10 && Hard.Blue == 0.0 && Hard.White == 0.0, "quand il force, un peu de fumee noire");
		Expect(Oil.Blue > 0.3 && Oil.White == 0.0 && Oil.Black < 0.05, "un piston use : fumee bleue");
		Expect(Joint.White > 0.3 && Joint.Blue == 0.0, "une culasse usee : fumee blanche");
		Expect(Soot.Black > 0.15 && Soot.Blue == 0.0, "une admission bouchee : fumee noire meme au ralenti");
		Jeep Cold = Jeep::MakeStarter();
		Expect(EngineSmoke::Of(Cold, Idle).Thickness() == 0.0, "moteur arrete : rien");
		const EngineSmoke Early = EngineSmoke::Of(Warm(Cold, 0.1), Idle);
		Expect(Early.Vapor > 0.3 && Early.Blue == 0.0, "au demarrage a froid, un peu de vapeur");
		Jeep Boiling = Jeep::MakeStarter();
		Boiling.SetCondition(Slot::Radiator, 0.0);
		Rig Climb(Boiling, MakeGravel(), 20);
		Climb.Settle(1.0 / 120.0);
		Climb.Drive(1.0 / 120.0, 300.0, FourByFour(true), 3.0);
		Expect(EngineSmoke::Of(Climb.Car, Idle).Steam > 0.3 && Fine.Steam == 0.0, "radiateur mort : la vapeur sort du capot");
	}

	void TestMist()
	{
		std::printf("\n[La brume]\n");
		Expect(MistAt(6.5, 0.0, 0.0).Valley > 0.95, "a l'aube, le fond des vallees est dans la brume");
		Expect(MistAt(13.0, 0.0, 0.0).Valley == 0.0 && MistAt(13.0, 0.0, 0.0).Woods == 0.0, "un jour sec, il n'y en a plus a midi : l'effet ne coute rien");
		Expect(MistAt(23.5, 0.0, 0.0).Valley > 0.3 && MistAt(23.5, 0.0, 0.0).Valley < 0.6, "la nuit, elle revient doucement");
		Expect(MistAt(15.0, 0.6, 0.0).Woods > 0.9 && MistAt(15.0, 0.6, 0.0).Woods > MistAt(15.0, 0.6, 1.0).Woods, "apres l'averse, la foret fume plus que pendant");
		double Jump = 0.0;
		for (double Hour = 0.0; Hour < 24.0; Hour += 0.01) { Jump = std::max(Jump, std::abs(MistAt(std::fmod(Hour + 0.01, 24.0), 0.2, 0.0).Valley - MistAt(Hour, 0.2, 0.0).Valley)); }
		Expect(Jump < 0.01, "elle vient et s'en va sans a-coup, meme a minuit");
	}

	void TestDaylight()
	{
		// Le soleil : a l'est le matin, haut au sud a midi, a l'ouest le soir. X va vers le sud, Y vers l'ouest.
		const Heaven Morning = SunAt(8.0), Noon = SunAt(13.5), Evening = SunAt(19.0), Midnight = SunAt(1.5);
		std::printf("  Soleil : 8 h %.0f, 13 h 30 %.0f, 19 h %.0f, 1 h 30 %.0f degres. Lune a minuit : %.0f\n", Morning.HeightDeg, Noon.HeightDeg, Evening.HeightDeg, Midnight.HeightDeg, MoonAt(0.0).HeightDeg);
		Expect(Morning.Dir[1] < -0.8 && Morning.HeightDeg > 5.0, "le matin, le soleil est a l'est");
		Expect(Noon.Dir[0] > 0.6 && std::abs(Noon.Dir[1]) < 0.01 && Noon.HeightDeg > 45.0, "a midi, il est haut dans le sud");
		Expect(Evening.Dir[1] > 0.8 && Evening.HeightDeg > 3.0, "le soir, il est a l'ouest");
		Expect(Midnight.HeightDeg < -35.0, "la nuit, il est loin sous l'horizon");
		Expect(NightAt(12.0) == 0.0 && NightAt(18.5) == 0.0 && NightAt(23.0) == 1.0 && NightAt(3.0) == 1.0, "jour a midi, nuit a 23 h");
		double Rise = 0.0, Set = 0.0, Jump = 0.0, Dark = 24.0;
		for (double H = 0.0; H < 24.0; H += 0.01)
		{
			const Heaven A = SunAt(H), B = SunAt(H + 0.01), M = MoonAt(H), N = MoonAt(H + 0.01);
			if (A.HeightDeg < 0.0 && B.HeightDeg >= 0.0) { Rise = H; }
			if (A.HeightDeg >= 0.0 && B.HeightDeg < 0.0) { Set = H; }
			for (int I = 0; I < 3; ++I) { Jump = std::max({ Jump, std::abs(A.Dir[I] - B.Dir[I]), std::abs(M.Dir[I] - N.Dir[I]) }); }
			Jump = std::max(Jump, 0.2 * std::abs(NightAt(H + 0.01) - NightAt(H)));
			if (NightAt(H) > 0.9) { Dark = std::min(Dark, M.HeightDeg); }
		}
		std::printf("  Lever %.1f h, coucher %.1f h ; la lune ne descend pas sous %.0f degres pendant la nuit noire\n", Rise, Set, Dark);
		Expect(Rise > 6.3 && Rise < 7.5 && Set > 19.5 && Set < 20.7, "lever et coucher a des heures normales");
		Expect(Jump < 0.004, "rien ne saute, meme a minuit");
		Expect(Dark > 4.0, "la lune eclaire toute la nuit");

		// L'horloge
		DayClock Clock;
		double Seconds = 0.0, Night = 0.0, Low = 0.0, Last = Clock.Hour, Turned = 0.0;
		while (Turned < 24.0 && Seconds < 9000.0)
		{
			Clock.Step(0.05);
			Seconds += 0.05;
			Turned += std::remainder(Clock.Hour - Last, 24.0);
			Last = Clock.Hour;
			if (NightAt(Clock.Hour) > 0.9) { Night += 0.05; }
			const double High = SunAt(Clock.Hour).HeightDeg;
			if (High > -4.0 && High < 25.0) { Low += 0.05; }
		}
		std::printf("  Une journee : %.0f minutes, dont %.0f de nuit noire et %.0f de lumiere rasante\n", Seconds / 60.0, Night / 60.0, Low / 60.0);
		Expect(Low > 0.4 * Seconds, "la belle lumiere dure presque la moitie de la journee");
		Expect(Seconds > 40 * 60.0 && Seconds < 60 * 60.0 && Night > 7 * 60.0 && Night < 15 * 60.0, "une journee dure une bonne partie de jeu, la nuit est plus courte");
		Clock.Set(25.5);
		Expect(std::abs(Clock.Hour - 1.5) < 1e-9, "25 h 30, c'est 1 h 30");
		Clock.Set(-1.0);
		Expect(std::abs(Clock.Hour - 23.0) < 1e-9, "une heure avant minuit");
		Clock.Set(std::nan(""));
		Clock.SetPace(std::nan(""));
		Expect(Clock.Hour == 23.0 && Clock.Pace == 1.0, "une heure illisible ne change rien");
		Clock.SetPace(0.0);
		Clock.Step(1000.0);
		Expect(Clock.Hour == 23.0, "le temps arrete ne bouge pas");

		// Un invite, avec du retard et des envois irreguliers.
		DayClock Host, Guest;
		Host.Set(23.9);
		double Worst = 0.0, Back = 0.0;
		for (int I = 0; I < 6000; ++I)
		{
			Host.Step(1.0 / 60.0);
			const double Was = Guest.Hour;
			Guest.Step(1.0 / 60.0);
			if (I % 30 == 0) { Guest.Follow(Host.Hour - 0.0004 * (I % 7), Host.Pace); }
			if (I > 60) { Worst = std::max(Worst, std::abs(std::remainder(Host.Hour - Guest.Hour, 24.0))); Back = std::min(Back, std::remainder(Guest.Hour - Was, 24.0)); }
		}
		std::printf("  Invite : ecart %.1f s de la journee, recul %.2f s\n", Worst * 3600.0, -Back * 3600.0);
		Expect(Worst < 0.005 && Back > -0.0006, "l'invite a la meme heure, sans a-coups");
		Host.Set(12.0);
		Host.SetPace(0.0);
		Guest.Follow(Host.Hour, Host.Pace);
		Expect(Guest.Hour == 12.0 && Guest.Pace == 0.0, "l'hote change l'heure : l'invite suit tout de suite");
	}

	void TestSteering()
	{
		const auto Tap = [](double Seconds, double SpeedMs, double Sense)
		{
			double Deg = 0.0;
			for (double T = 0.0; T < Seconds - 1e-9; T += 1.0 / 60.0) { Deg = TurnWheel(Deg, 1.0, SpeedMs, Sense, 1.0 / 60.0); }
			return Deg;
		};
		const auto Reach = [&](double Share, double SpeedMs, double Sense) { double T = 0.0; while (T < 5.0 && Tap(T, SpeedMs, Sense) < Share * MostSteerDeg(SpeedMs, Sense)) { T += 1.0 / 60.0; } return T; };
		std::printf("  Appui de 0,1 s : %.1f degres a l'arret, %.1f a 36 km/h ; braquer a fond : %.2f s et %.2f s ; a 50 %% %.1f, a 200 %% %.1f degres\n",
			Tap(0.1, 0.0, 1.0), Tap(0.1, 10.0, 1.0), Reach(0.95, 0.0, 1.0), Reach(0.95, 10.0, 1.0), Tap(0.1, 10.0, 0.5), Tap(0.1, 10.0, 2.0));
		Expect(Tap(0.1, 10.0, 1.0) < 9.0 && Tap(0.1, 10.0, 1.0) > 4.0, "un appui bref : un petit coup de volant");
		Expect(Reach(0.95, 0.0, 1.0) < 0.75 && Reach(0.95, 10.0, 1.0) < 0.75, "un appui long braque a fond en moins de trois quarts de seconde");
		Expect(std::abs(Tap(3.0, 0.0, 1.0) - 38.0) < 0.1 && std::abs(Tap(4.0, 0.0, 0.25) - 38.0) < 0.5, "a l'arret, la butee reste la meme, meme au reglage le plus doux");
		Expect(Tap(0.1, 10.0, 0.5) < 0.6 * Tap(0.1, 10.0, 1.0) && Tap(0.1, 10.0, 2.0) > 1.6 * Tap(0.1, 10.0, 1.0), "le reglage change la vitesse du volant");
		double Deg = 30.0, T = 0.0;
		while (Deg > 3.0 && T < 3.0) { Deg = TurnWheel(Deg, 0.0, 5.0, 1.0, 1.0 / 60.0); T += 1.0 / 60.0; }
		Expect(T < 0.45, "relacher ramene le volant plus vite");
		double Least = 0.0;
		for (int I = 0; I < 200; ++I) { Deg = TurnWheel(Deg, 0.0, 5.0, 1.0, 0.09); Least = std::min(Least, Deg); }
		Expect(Least > -1e-6 && std::abs(Deg) < 0.01, "meme a 11 images par seconde, il ne depasse pas le milieu");
	}

	void TestCost()
	{
		Rig R(Jeep::MakeFrontDrive(), MakeSand(), 0);
		const auto T0 = std::chrono::steady_clock::now();
		for (int I = 0; I < 20000; ++I) { R.Step(1.0 / 120.0, FourByFour(true)); }
		const double Us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - T0).count() / 20000;
		std::printf("  Cout : %.1f microsecondes par pas de physique\n", Us);
		Expect(Us < 200.0, "le calcul reste leger");
	}
}

int main(int argc, char** argv)
{
	const std::string Only = argc > 1 ? argv[1] : "";
	const std::pair<const char*, void (*)()> Tests[] = {
		{ "Inventaire", TestInventory }, { "Heure", TestDaylight }, { "Brume", TestMist }, { "Volant", TestSteering }, { "Objets a deux", TestSharedThings }, { "Atelier", TestWorkshop }, { "Moteur", TestEngine }, { "Poids", TestWeight }, { "Jeep de depart", TestStarter }, { "Degats", TestDamage },
		{ "Suspension", TestSuspension }, { "Pentes", TestSlopes }, { "Creusement", TestDigging }, { "Eau dans le sol", TestWater }, { "Repartir", TestRestart }, { "Traces", TestTracks }, { "Gue", TestFording }, { "Boite de vitesses", TestGearbox },
		{ "Differentiels", TestDifferentials },
		{ "Temperature", TestHeat }, { "Conduite normale", TestNormalDriving },
		{ "Pas de temps", TestTimeStep }, { "Sol a deux", TestSharedGround }, { "Jeep vue de loin", TestRemoteJeep }, { "Jeep qui change de main", TestJeepState }, { "Garee dans la pente", TestParking }, { "Pieces", TestParts }, { "Partie enregistree", TestSave }, { "Poussiere et fumee", TestSpray }, { "Flaques", TestPools }, { "Route en beton", TestConcrete }, { "Cout", TestCost } };
	for (const auto& Test : Tests)
	{
		if (!Only.empty() && Only != Test.first) { continue; }
		const auto T0 = std::chrono::steady_clock::now();
		std::printf("%s\n", Test.first);
		Test.second();
		std::printf("  (%.1f s)\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count());
	}
	std::printf("\n%d verifications, %d echec(s)\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
