#pragma once

#include "OffroadSim/EngineBuild.h"
#include "OffroadSim/Inventory.h"
#include "OffroadSim/Items.h"
#include "OffroadSim/Soil.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace offroad
{
	// Ordre des roues partout : avant gauche, avant droite, arriere gauche, arriere droite.
	constexpr int WheelCount = 4;

	enum class Slot : std::uint8_t
	{
		Engine, Radiator, Gearbox, TransferCase,
		FrontShaft, RearShaft, FrontAxle, RearAxle,
		SpringFL, SpringFR, SpringRL, SpringRR,
		DamperFL, DamperFR, DamperRL, DamperRR,
		WheelFL, WheelFR, WheelRL, WheelRR,
		BrakeFL, BrakeFR, BrakeRL, BrakeRR,
		ChainFL, ChainFR, ChainRL, ChainRR,   // par-dessus le pneu, une par roue, jamais obligatoires
		Count
	};
	constexpr int SlotCount = static_cast<int>(Slot::Count);
	// Les parties d'avant les freins et les chaines n'ont que ces emplacements-la.
	constexpr int FirstSlots = static_cast<int>(Slot::BrakeFL);

	inline Slot SpringSlot(int Wheel) { return static_cast<Slot>(static_cast<int>(Slot::SpringFL) + Wheel); }
	inline Slot DamperSlot(int Wheel) { return static_cast<Slot>(static_cast<int>(Slot::DamperFL) + Wheel); }
	inline Slot WheelSlot(int Wheel) { return static_cast<Slot>(static_cast<int>(Slot::WheelFL) + Wheel); }
	inline Slot BrakeSlot(int Wheel) { return static_cast<Slot>(static_cast<int>(Slot::BrakeFL) + Wheel); }
	inline Slot ChainSlot(int Wheel) { return static_cast<Slot>(static_cast<int>(Slot::ChainFL) + Wheel); }
	// La roue a laquelle se rattache cet emplacement, ou -1.
	inline int WheelOf(Slot Where) { const int I = static_cast<int>(Where) - static_cast<int>(Slot::SpringFL); return I < 0 ? -1 : I % WheelCount; }
	OFFROADSIM_API const char* SlotName(Slot Where);

	// Position d'une piece, en metres : avant, droite, hauteur au-dessus du sol.
	struct SlotPoint { double Forward = 0.0, Right = 0.0, Up = 0.0; };
	OFFROADSIM_API SlotPoint SlotPosition(Slot Where);

	struct Controls
	{
		double Throttle = 0.0;   // 0 a 1
		double Brake = 0.0;      // 0 a 1
		bool Handbrake = false;  // roues arriere
		bool Parked = false;     // frein a main reste serre, meme sans tenir la touche
		int Gear = 1;            // -1 marche arriere, 0 point mort, 1 a GearCount()
		bool RearEngaged = false;// levier 4x4
		bool LowRange = false;   // gamme courte
		bool LockFront = false;
		bool LockRear = false;
		bool Ignition = true;    // contact mis : le moteur tourne
		bool Lamps = false;      // phares et feux allumes
	};

	// Ce que le moteur de jeu mesure pour chaque roue a chaque pas.
	struct WheelContact
	{
		bool Grounded = false;
		double StrutLengthM = 0.55;   // du point d'attache au centre de la roue posee sur le sol
		double StrutSpeed = 0.0;      // m/s, positif quand la suspension se comprime
		double ForwardSpeed = 0.0;    // vitesse du chassis au contact, dans l'axe de la roue
		double SideSpeed = 0.0;       // idem, vers la droite de la roue
		const Soil* Ground = nullptr;

		// Etat du sol sous la roue (voir GroundField), en metres sous la surface d'origine.
		double RutM = 0.0;            // ou la roue se pose
		double RutFrontM = 0.0;       // juste devant l'empreinte, dans l'axe de la roue
		double RutBackM = 0.0;
		double RutLeftM = 0.0;        // de chaque cote : les bords d'orniere guident la roue
		double RutRightM = 0.0;
	};

	// Forces a appliquer au chassis, dans le repere de la roue.
	struct WheelForce
	{
		double UpN = 0.0;
		double ForwardN = 0.0;
		double SideN = 0.0;
		double SinkM = 0.0;
		double Slip = 0.0;            // m/s, vitesse de patinage (son, projections, ornieres)
	};

	struct PartReport
	{
		Slot Where = Slot::Engine;
		std::string Name;
		bool Missing = false;
		double Condition = 0.0;
		std::string State;                 // "Comme neuf", "Usé"...
		std::vector<std::string> Effects;  // consequences sur la conduite
	};

	// Poids total, sa position et sa repartition. Tout ce qui est charge compte.
	struct MassProperties
	{
		double MassKg = 0.0;
		double ForwardM = 0.0;   // depuis le milieu des essieux
		double RightM = 0.0;     // depuis l'axe de la jeep
		double UpM = 0.0;        // au-dessus du sol, jeep d'origine
		// Inertie autour du centre de gravite, en kg.m2
		double RollInertia = 0.0;
		double PitchInertia = 0.0;
		double YawInertia = 0.0;

		// Devers a partir duquel la jeep bascule, a l'arret.
		OFFROADSIM_API double RolloverDeg() const;
	};

	class OFFROADSIM_API Jeep
	{
	public:
		// La jeep de depart : complete, avec des pieces qui ont vecu.
		static Jeep MakeStarter();
		// Pour les essais : pieces neuves, sans l'arbre arriere. C'est donc une traction.
		static Jeep MakeFrontDrive();

		// --- Pieces
		const std::optional<Item>& Part(Slot Where) const { return Parts[static_cast<int>(Where)]; }
		WorkResult Install(Slot Where, std::optional<Item>& Hand, const WorkContext& Context);
		WorkResult Remove(Slot Where, std::optional<Item>& Hand, const WorkContext& Context);
		void SetCondition(Slot Where, double Condition);

		// --- Moteur
		EngineBuild Motor;
		// Le moteur complet sort d'un bloc, au palan, et se pose sur l'etabli.
		WorkResult RemoveEngine(EngineBuild& Stand, const WorkContext& Context);
		WorkResult InstallEngine(EngineBuild& Stand, const WorkContext& Context);
		// Les deux moteurs changent de place. Celui de l'etabli doit pouvoir tourner.
		WorkResult ExchangeEngines(EngineBuild& Stand, const WorkContext& Context);

		// --- Rangement
		Grid Trunk{ 10, 6 };
		Grid GloveBox{ 4, 2 };
		RoofRack Roof;
		MassProperties ComputeMass() const;

		// --- Conduite
		bool RearDriven(const Controls& Input) const;
		bool FrontDriven() const;
		double RestStrutLength(int Wheel) const;   // ressort totalement detendu
		std::array<WheelForce, WheelCount> Step(double Dt, const Controls& Input,
			const std::array<WheelContact, WheelCount>& Contacts, double AirSpeed);

		// IntakeUnderM : hauteur d'eau au-dessus de la prise d'air. RadiatorWet : 0 a 1.
		void UpdateWater(double Dt, double IntakeUnderM, double RadiatorWet);
		bool IsDrowned() const { return Drowned; }
		// Temps restant avant de pouvoir redemarrer, une fois la prise d'air a l'air libre.
		double DryingLeftS() const { return DryS; }
		static constexpr double RestartSeconds = 8.0;

		double TyrePressureBar = 1.8;
		double EngineRpm() const { return Rpm; }
		// Regime que les roues imposeraient au moteur dans ce rapport, a la vitesse actuelle.
		double RpmInGear(const Controls& Input, int Gear) const;
		// Nombre de rapports de la boite montee.
		int GearCount() const;
		double EngineTempC() const { return TempC; }
		void HeatForTest(double Celsius) { TempC = Celsius; }
		double BoostBar() const { return Boost; }
		double WheelSpin(int Wheel) const { return Wheels[Wheel].Omega; }
		double WheelRadius(int Wheel) const;
		double WheelWidth(int Wheel) const;
		double WheelSink(int Wheel) const { return Wheels[Wheel].SinkM; }
		// La chaine est montee et tient encore.
		bool IsChained(int Wheel) const;
		double BrakeTempC(int Wheel) const { return Wheels[Wheel].BrakeC; }
		// 1 : ce frein a toute sa force d'origine a lui. Baisse quand il est trop chaud.
		double BrakeFade(int Wheel) const;
		// La roue est posee sur une planche : elle n'est plus enterree.
		void LiftWheel(int Wheel) { Wheels[Wheel].SinkM = 0.0; }

		// --- Degats, signales par le moteur de jeu
		// Un choc sec sur une roue, a une vitesse donnee (m/s).
		void OnWheelImpact(int Wheel, double SpeedMs, const Soil& Ground);
		// Une piece basse frotte au sol.
		void OnScrape(Slot Where, double ForceN, double DistanceM, const Soil& Ground);

		// --- Atelier
		std::vector<PartReport> Inspect() const;

	private:
		friend struct StateIO;
		struct WheelState
		{
			double Omega = 0.0;     // rad/s
			double StretchX = 0.0;  // deformation du pneu au sol, en m
			double StretchY = 0.0;
			double SinkM = 0.0;     // sous la surface d'origine
			double BrakeC = 20.0;   // temperature du frein
		};

		double ConditionOf(Slot Where) const;
		// Tours moteur par tour de roue. 0 au point mort, negatif en marche arriere.
		double TotalRatio(int Gear, bool LowRange) const;
		// Adherence du pneu et de sa chaine sur ce sol, usure comprise. 1 = le pneu d'origine neuf.
		double GripFactor(int Wheel, const Soil& Ground) const;
		double BrakeTorque(int Wheel) const;
		void WearChain(int Wheel, double Dt, double SpeedMs, double SlipMs, const Soil& Ground);
		double SpringForce(int Wheel, double StrutLengthM, double StrutSpeed) const;
		void UpdateTemperature(double Dt, double PowerW, double AirSpeed, double DisplacementL);

		std::array<std::optional<Item>, SlotCount> Parts;
		std::array<WheelState, WheelCount> Wheels;
		double Rpm = 0.0;
		double TempC = 20.0;
		double Boost = 0.0;
		bool Drowned = false;
		double UnderS = 0.0;
		double DryS = 0.0;
		double RadiatorWetness = 0.0;
	};

	OFFROADSIM_API const char* ConditionLabel(double Condition);

	// Le volant tenu avec des touches. Un appui bref donne un petit coup de volant, un appui long va jusqu'a la butee.
	// Sense : le reglage du joueur, 1 = d'origine.
	OFFROADSIM_API double MostSteerDeg(double SpeedMs, double Sense);
	// Wish : -1 a 1. Rend le nouvel angle des roues.
	OFFROADSIM_API double TurnWheel(double NowDeg, double Wish, double SpeedMs, double Sense, double Dt);
}
