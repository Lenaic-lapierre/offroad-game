// Conduite : suspension, transmission, pneus et temperature.
#include "OffroadSim/Jeep.h"

#include <algorithm>
#include <cmath>

#include "JeepTuning.h"

namespace offroad
{
	// --- Volant -----------------------------------------------------------------

	static double Quickness(double SpeedMs) { return std::clamp((std::abs(SpeedMs) - 5.0) / 17.0, 0.0, 1.0); }

	double MostSteerDeg(double SpeedMs, double Sense)
	{
		// A l'arret, toujours la butee : il en faut pour les epingles. A haute vitesse, on braque moins.
		return std::lerp(38.0, 11.0 * std::clamp(Sense, 0.6, 1.5), Quickness(SpeedMs));
	}

	double TurnWheel(double NowDeg, double Wish, double SpeedMs, double Sense, double Dt)
	{
		const double Goal = std::clamp(Wish, -1.0, 1.0) * MostSteerDeg(SpeedMs, Sense);
		// Les bras ont une vitesse limitee. Ramener le volant ou contre-braquer va plus vite : c'est ce qui rattrape une glissade.
		const bool Home = std::abs(Goal) < std::abs(NowDeg) || Goal * NowDeg < 0.0;
		const double Rate = std::lerp(85.0, 42.0, Quickness(SpeedMs)) * std::max(0.1, Sense) * (Home ? 1.9 : 1.0);
		const double Soft = (Goal - NowDeg) * std::min(1.0, 9.0 * Dt);   // et le geste finit en douceur
		return NowDeg + std::clamp(Soft, -Rate * Dt, Rate * Dt);
	}

	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double SubStep = 0.001;
		constexpr double RadPerRpm = 2.0 * Pi / 60.0;

	}

	int Jeep::GearCount() const
	{
		const auto& Box = Part(Slot::Gearbox);
		return Box && !Box->Spec->Ratios.empty() ? static_cast<int>(Box->Spec->Ratios.size()) : 4;
	}

	double Jeep::TotalRatio(int Gear, bool LowRange) const
	{
		const auto& Box = Part(Slot::Gearbox);
		const auto& Transfer = Part(Slot::TransferCase);
		if (Gear == 0 || !Box || Box->Spec->Ratios.empty()) { return 0.0; }
		const double Turns = Gear > 0 ? Box->Spec->Ratios[static_cast<size_t>(std::min(Gear, GearCount()) - 1)] : -Box->Spec->ReverseRatio;
		return Turns * tuning::FinalRatio * (LowRange && Transfer ? Transfer->Spec->LowRatio : 1.0);
	}

	// --- Pneus, chaines et freins -------------------------------------------------

	bool Jeep::IsChained(int Wheel) const
	{
		return Part(WheelSlot(Wheel)) && ConditionOf(ChainSlot(Wheel)) > 0.0;
	}

	double Jeep::GripFactor(int Wheel, const Soil& Ground) const
	{
		const auto& Tyre = Part(WheelSlot(Wheel));
		if (!Tyre) { return 0.5 * 0.6; }
		const double Rubber = TreadOn(*Tyre->Spec, Ground) * tuning::TyreHealth(Tyre->Condition) * (Tyre->Punctured ? 0.6 : 1.0);
		if (!IsChained(Wheel)) { return Rubber; }
		// Ce sont les maillons qui touchent le sol. Le pneu dessous ne compte plus que pour un quart.
		const Item& Chain = *Part(ChainSlot(Wheel));
		const double Links = TreadOn(*Chain.Spec, Ground) * (0.75 + 0.25 * Rubber);
		return Rubber + (Links - Rubber) * tuning::ChainHealth(Chain.Condition);
	}

	void Jeep::WearChain(int Wheel, double Dt, double SpeedMs, double SlipMs, const Soil& Ground)
	{
		if (!IsChained(Wheel)) { return; }
		// Sur la neige ou dans la boue, elle s'enfonce sans frotter. Sur le dur, chaque maillon s'ecrase et rape.
		const double Hard = Ground.BearingModulus > 0.0 ? 0.0 : Ground.Kind == GroundKind::Gravel ? 0.5 : 1.0;
		const double Over = std::max(0.0, std::abs(SpeedMs) - tuning::ChainSafeMs) / 10.0;
		const double Wear = Hard * (std::abs(SpeedMs) * tuning::ChainHardWearPerM + std::max(0.0, std::abs(SlipMs) - 0.3) * tuning::ChainSlipWearPerM)
			+ Over * Over * tuning::ChainFastWear * (0.35 + 0.65 * Hard);
		Item& Chain = *Parts[static_cast<int>(ChainSlot(Wheel))];
		Chain.Condition = std::max(0.0, Chain.Condition - Wear * Dt / Chain.Spec->Toughness);
	}

	double Jeep::BrakeFade(int Wheel) const
	{
		const auto& Brake = Part(BrakeSlot(Wheel));
		if (!Brake) { return 0.0; }
		return 1.0 - (1.0 - tuning::BrakeFadeLeft) * std::clamp((Wheels[Wheel].BrakeC - Brake->Spec->FadeC) / tuning::BrakeFadeSpanC, 0.0, 1.0);
	}

	double Jeep::BrakeTorque(int Wheel) const
	{
		const auto& Brake = Part(BrakeSlot(Wheel));
		return Brake ? Brake->Spec->BrakeNm * tuning::BrakeHealth(Brake->Condition) * BrakeFade(Wheel) : 0.0;
	}

	double Jeep::WheelRadius(int Wheel) const
	{
		const auto& Tyre = Part(WheelSlot(Wheel));
		if (!Tyre)
		{
			return 0.20;   // on roule sur le moyeu
		}
		return Tyre->Spec->RadiusM - (Tyre->Punctured ? 0.05 : 0.0) + (IsChained(Wheel) ? tuning::ChainRadiusM : 0.0);
	}

	double Jeep::WheelWidth(int Wheel) const
	{
		const auto& Tyre = Part(WheelSlot(Wheel));
		return Tyre ? Tyre->Spec->WidthM : 0.10;
	}

	bool Jeep::FrontDriven() const
	{
		return ConditionOf(Slot::Gearbox) > 0.0 && ConditionOf(Slot::TransferCase) > 0.0
			&& ConditionOf(Slot::FrontShaft) > 0.0 && ConditionOf(Slot::FrontAxle) > 0.0;
	}

	bool Jeep::RearDriven(const Controls& Input) const
	{
		return Input.RearEngaged && ConditionOf(Slot::Gearbox) > 0.0 && ConditionOf(Slot::TransferCase) > 0.0
			&& ConditionOf(Slot::RearShaft) > 0.0 && ConditionOf(Slot::RearAxle) > 0.0;
	}

	double Jeep::RpmInGear(const Controls& Input, int Gear) const
	{
		const bool Front = FrontDriven();
		const bool Rear = RearDriven(Input);
		const int Count = (Front ? 2 : 0) + (Rear ? 2 : 0);
		if (Count == 0) { return 0.0; }
		const double Sum = (Front ? Wheels[0].Omega + Wheels[1].Omega : 0.0) + (Rear ? Wheels[2].Omega + Wheels[3].Omega : 0.0);
		return Sum / Count * TotalRatio(Gear, Input.LowRange) / RadPerRpm;
	}

	double Jeep::RestStrutLength(int Wheel) const
	{
		const auto& Spring = Part(SpringSlot(Wheel));
		if (!Spring)
		{
			return tuning::FreeStrutM - tuning::TravelM;
		}
		return tuning::FreeStrutM + Spring->Spec->LiftM - tuning::SpringSag(Spring->Condition);
	}

	double Jeep::SpringForce(int Wheel, double StrutLengthM, double StrutSpeed) const
	{
		const double Compression = RestStrutLength(Wheel) - StrutLengthM;
		if (Compression <= 0.0)
		{
			return 0.0;
		}
		const auto& Spring = Part(SpringSlot(Wheel));
		const auto& Damper = Part(DamperSlot(Wheel));

		double Force = Spring ? Spring->Spec->SpringRate * Compression : 0.0;
		if (Damper)
		{
			Force += Damper->Spec->DampingRate * (StrutSpeed > 0.0 ? tuning::DampCompress : tuning::DampExtend) * tuning::DamperHealth(Damper->Condition) * StrutSpeed;
		}
		const double Stop = (tuning::FreeStrutM - tuning::TravelM) - StrutLengthM;
		if (Stop > 0.0)
		{
			Force += tuning::BumpStopRate * Stop;
		}
		return std::max(0.0, Force);
	}

	std::array<WheelForce, WheelCount> Jeep::Step(double Dt, const Controls& Input,
		const std::array<WheelContact, WheelCount>& Contacts, double AirSpeed)
	{
		struct WheelStep
		{
			double Radius = 0.0;
			double LoadN = 0.0;
			double GripN = 0.0;
			double ResistanceN = 0.0;
			double WallN = 0.0;
			double DigRate = 0.0;
			double Dug = 0.0;
			double SumX = 0.0;
			double SumY = 0.0;
		};
		std::array<WheelStep, WheelCount> Now;
		std::array<WheelForce, WheelCount> Out;

		// 1. Suspension et sol : charge, enfoncement et adherence disponible.
		for (int W = 0; W < WheelCount; ++W)
		{
			const WheelContact& Contact = Contacts[W];
			WheelState& State = Wheels[W];
			WheelStep& Cur = Now[W];
			Cur.Radius = WheelRadius(W);

			if (!Contact.Grounded || !Contact.Ground)
			{
				State.StretchX = State.StretchY = State.SinkM = 0.0;
				continue;
			}

			// La roue s'enfonce : la suspension se detend d'autant.
			Cur.LoadN = SpringForce(W, Contact.StrutLengthM + State.SinkM, Contact.StrutSpeed);

			const auto& Tyre = Part(WheelSlot(W));
			const bool Flat = !Tyre || Tyre->Punctured;
			const double Width = WheelWidth(W);
			const Soil& Ground = *Contact.Ground;
			const bool Chained = IsChained(W);

			const SinkResult Fresh = ComputeSink(Ground, Cur.LoadN, Cur.Radius, Width, Flat ? 0.0 : TyrePressureBar);
			const double Rolled = std::abs(Contact.ForwardSpeed) * Dt;
			double Target = 0.0;
			if (Ground.BearingModulus > 0.0)
			{
				// Dans une orniere, le fond est deja tasse : la roue s'y pose et l'approfondit un peu.
				const double Again = Ground.PassGain * Fresh.SinkM * std::clamp((std::abs(Contact.ForwardSpeed) - 0.2) / 0.8, 0.0, 1.0);
				Target = std::min(std::max(Fresh.SinkM, Contact.RutM + (Contact.RutM > 0.01 ? Again : 0.0)), Ground.MaxSinkM);
			}
			if (Target > State.SinkM)
			{
				// Lisse, pour que l'enfoncement et la charge ne se renvoient pas la balle.
				State.SinkM += (Target - State.SinkM) * std::min(1.0, Dt / 0.05);
			}
			else
			{
				// Le sol ne repousse pas la roue : elle ne ressort de son trou qu'en roulant.
				State.SinkM = std::max(Target, State.SinkM - 0.8 * Rolled - (Ground.BearingModulus > 0.0 ? 0.0 : Dt));
			}

			const double Area = std::max(Fresh.ContactAreaM2, Width * std::sqrt(2.0 * Cur.Radius * State.SinkM));
			Cur.GripN = GripFactor(W, Ground) * (Cur.LoadN * Ground.TanPhi + Ground.CohesionPa * Area);

			// Avancer : tasser le sol devant, ou grimper le bord du trou si c'est plus facile.
			const double Ahead = Contact.ForwardSpeed >= 0.0 ? Contact.RutFrontM : Contact.RutBackM;
			const double Lip = std::clamp(State.SinkM - std::max(0.0, Ahead), 0.0, Cur.Radius);
			const double Cos = 1.0 - Lip / Cur.Radius;
			const double Climb = Cur.LoadN * std::sqrt(std::max(0.0, 1.0 - Cos * Cos));
			Cur.ResistanceN = std::min(CompactionForce(Ground, Width, Ahead, State.SinkM), Climb)
				+ Cur.LoadN * (tuning::RollingResistance + (Flat ? 0.10 : 0.0)
					+ (Chained ? (Ground.BearingModulus > 0.0 ? tuning::ChainRollingSoft : tuning::ChainRollingHard) : 0.0));

			const double Wall = State.SinkM - (Contact.SideSpeed > 0.0 ? Contact.RutRightM : Contact.RutLeftM);
			Cur.WallN = std::min(WallForce(Ground, Wall, std::sqrt(8.0 * Cur.Radius * State.SinkM)), 1.2 * Cur.LoadN);
			Cur.DigRate = Ground.DigPerSlipMeter * (Chained ? tuning::ChainDig : 1.0);
		}

		// 2. Transmission. Share[W] : tours moteur par tour de roue, repartis sur les roues motrices.
		const bool Front = FrontDriven();
		const bool Rear = RearDriven(Input);
		EngineMap Engine = Motor.BuildMap();
		if (Drowned || !Input.Ignition) { Engine.Runs = false; }
		const int DrivenCount = (Front ? 2 : 0) + (Rear ? 2 : 0);

		const double Ratio = TotalRatio(Input.Gear, Input.LowRange);
		const bool Connected = DrivenCount > 0 && Ratio != 0.0;

		const double BoxEff = tuning::GearHealth(ConditionOf(Slot::Gearbox)) * tuning::DrivelineEfficiency;
		const double FrontEff = tuning::ShaftEfficiency(ConditionOf(Slot::FrontShaft)) * tuning::GearHealth(ConditionOf(Slot::FrontAxle)) * BoxEff;
		const double RearEff = tuning::ShaftEfficiency(ConditionOf(Slot::RearShaft)) * tuning::GearHealth(ConditionOf(Slot::RearAxle)) * BoxEff;
		std::array<double, WheelCount> Share = {};
		std::array<double, WheelCount> Eff = {};
		for (int W = 0; W < WheelCount; ++W)
		{
			const bool Driven = W < 2 ? Front : Rear;
			Share[W] = Connected && Driven ? Ratio / DrivenCount : 0.0;
			Eff[W] = W < 2 ? FrontEff : RearEff;
		}

		const int SubSteps = std::max(1, static_cast<int>(std::ceil(Dt / SubStep)));
		const double H = Dt / SubSteps;
		double EnginePowerSum = 0.0, EngineTorqueSum = 0.0;
		// Une roue plus lourde ou plus grande est plus dure a lancer.
		std::array<double, WheelCount> Heavy = {}, BrakeNm = {}, BrakeJ = {};
		for (int W = 0; W < WheelCount; ++W)
		{
			const auto& Tyre = Part(WheelSlot(W));
			const double Kg = (Tyre ? Tyre->Spec->MassKg : 6.0) + (IsChained(W) ? Part(ChainSlot(W))->Spec->MassKg : 0.0);
			const double R = Tyre ? Tyre->Spec->RadiusM : 0.20;
			Heavy[W] = tuning::WheelInertia * (Kg * R * R) / (tuning::WheelMassKg * tuning::WheelRadiusM * tuning::WheelRadiusM);
			BrakeNm[W] = BrakeTorque(W);
		}
		const auto SlipLimit = [&](Slot Axle) { const auto& A = Part(Axle); return A ? std::min(1.0, A->Spec->SlipLimit * H * 1000.0) : 0.0; };
		const double FrontLimit = SlipLimit(Slot::FrontAxle), RearLimit = SlipLimit(Slot::RearAxle);

		for (int Sub = 0; Sub < SubSteps; ++Sub)
		{
			// Regime impose par les roues ; en dessous du ralenti, l'embrayage patine.
			double GearedRpm = 0.0;
			for (int W = 0; W < WheelCount; ++W)
			{
				GearedRpm += Share[W] * Wheels[W].Omega / RadPerRpm;
			}
			// Un moteur pointu se lance plus haut dans les tours : l'embrayage patine d'autant.
			const double LaunchRpm = tuning::IdleRpm + Input.Throttle * 0.5 * Engine.BestRpm;
			const bool Locked = Connected && GearedRpm > LaunchRpm;
			const double TargetRpm = Connected ? std::max(GearedRpm, LaunchRpm)
				: tuning::IdleRpm + Input.Throttle * (Engine.MaxRpm - tuning::IdleRpm);
			Rpm = Engine.Runs ? std::clamp(TargetRpm, 0.0, Engine.MaxRpm * 1.15) : 0.0;
			Boost += (Engine.TargetBoost(Rpm, Input.Throttle) - Boost) * std::min(1.0, H / Engine.LagS);

			double EngineTorque = 0.0;
			if (Engine.Runs && Connected)
			{
				if (Rpm < Engine.MaxRpm)
				{
					EngineTorque = Input.Throttle * Engine.Torque(Rpm, Boost);
				}
				if (Locked)
				{
					EngineTorque -= (1.0 - Input.Throttle) * Engine.Friction(Rpm);
				}
			}
			EngineTorqueSum += EngineTorque;
			EnginePowerSum += std::max(0.0, EngineTorque) * Rpm * RadPerRpm;

			// Pneus : une brosse elastique collee au sol, qui glisse au-dela de l'adherence.
			std::array<double, WheelCount> Torque = {};
			std::array<double, WheelCount> Inertia = {};
			for (int W = 0; W < WheelCount; ++W)
			{
				WheelState& State = Wheels[W];
				WheelStep& Cur = Now[W];
				Inertia[W] = Heavy[W];
				Torque[W] = EngineTorque * Share[W] * Eff[W];
				if (Cur.LoadN <= 0.0)
				{
					continue;
				}

				const WheelContact& Contact = Contacts[W];
				const double SlipX = State.Omega * Cur.Radius - Contact.ForwardSpeed;
				const double SlipY = -Contact.SideSpeed;
				const double SlipSpeed = std::hypot(SlipX, SlipY);
				const double Stiffness = tuning::TyreStiffnessPerN * Cur.LoadN;
				const double Damping = tuning::TyreDampingPerN * Cur.LoadN;
				const double MaxStretch = Cur.GripN / Stiffness;

				const double Decay = 1.0 + H * (SlipSpeed / MaxStretch
					+ std::abs(Contact.ForwardSpeed) / tuning::TyreRelaxationM);
				State.StretchX = (State.StretchX + H * SlipX) / Decay;
				State.StretchY = (State.StretchY + H * SlipY) / Decay;

				double Fx = Stiffness * State.StretchX + Damping * SlipX;
				double Fy = Stiffness * State.StretchY + Damping * SlipY;
				const double Size = std::hypot(Fx, Fy);
				const bool Sliding = Size > Cur.GripN;
				if (Sliding)
				{
					Fx *= Cur.GripN / Size;
					Fy *= Cur.GripN / Size;
				}
				Cur.SumX += Fx;
				Cur.SumY += Fy;

				Torque[W] -= Fx * Cur.Radius;
				if (!Sliding)
				{
					// Partie implicite : evite les oscillations a grand pas.
					Inertia[W] += H * Cur.Radius * Cur.Radius * (Damping + H * Stiffness);
				}

				Cur.Dug += Cur.DigRate * std::clamp(std::abs(SlipX) - 0.2, 0.0, Contact.Ground->DigMaxSlipMs) * H;
			}

			// Inertie du moteur, partagee entre les roues motrices. C'est elle qui fait
			// qu'un differentiel libre envoie tout dans la roue qui patine.
			double PushSum = 0.0;
			double ShareSum = 0.0;
			for (int W = 0; W < WheelCount; ++W)
			{
				PushSum += Share[W] * Torque[W] / Inertia[W];
				ShareSum += Share[W] * Share[W] / Inertia[W];
			}
			const double Back = Locked
				? Engine.Inertia * PushSum / (1.0 + Engine.Inertia * ShareSum) : 0.0;
			for (int W = 0; W < WheelCount; ++W)
			{
				Wheels[W].Omega += H * (Torque[W] - Back * Share[W]) / Inertia[W];
			}

			// Blocages : meme vitesse gauche/droite, puis meme vitesse avant/arriere.
			const auto Tie = [this](int A, int B)
			{
				const double Mean = 0.5 * (Wheels[A].Omega + Wheels[B].Omega);
				Wheels[A].Omega = Wheels[B].Omega = Mean;
			};
			if (Input.LockFront && Front) { Tie(0, 1); }
			if (Input.LockRear && Rear) { Tie(2, 3); }
			// Un autobloquant freine l'ecart entre les deux roues d'un pont, sans jamais le supprimer.
			for (int A = 0; A < WheelCount; A += 2)
			{
				const double Part_ = 0.5 * (A == 0 ? FrontLimit : RearLimit) * (Wheels[A].Omega - Wheels[A + 1].Omega);
				Wheels[A].Omega -= Part_;
				Wheels[A + 1].Omega += Part_;
			}
			// Freins : ils arretent la roue, mais ne la font jamais repartir a l'envers.
			std::array<double, WheelCount> BrakeLeft;
			for (int W = 0; W < WheelCount; ++W)
			{
				BrakeLeft[W] = H * BrakeNm[W] * (Input.Brake + (Input.Handbrake && W >= 2 ? tuning::HandbrakeShare : 0.0)) / Inertia[W];
			}
			const auto Slow = [&](int W)
			{
				double& Omega = Wheels[W].Omega;
				const double Used = std::min(std::abs(Omega), BrakeLeft[W]);
				BrakeJ[W] += Used * Inertia[W] * (std::abs(Omega) - 0.5 * Used);
				Omega -= std::copysign(Used, Omega);
				BrakeLeft[W] -= Used;
			};
			// En 4x4, le frein a main retient aussi les roues avant, a travers la transmission. Il doit agir avant elle :
			// sinon l'effort du sol sur les roues bloquees pousse celles de devant, et la jeep garee descend la pente.
			for (int Pass = Front && Rear ? (Input.Handbrake ? 10 : 1) : 0; Pass > 0; --Pass)
			{
				if (Input.Handbrake) { Slow(2); Slow(3); }
				const double Gap = 0.25 * (Wheels[0].Omega + Wheels[1].Omega - Wheels[2].Omega - Wheels[3].Omega);
				// Un arbre abime ne transmet qu'une partie de l'effort.
				const double FrontGain = Gap < 0.0 ? FrontEff / BoxEff : 1.0;
				const double RearGain = Gap > 0.0 ? RearEff / BoxEff : 1.0;
				Wheels[0].Omega -= Gap * FrontGain;
				Wheels[1].Omega -= Gap * FrontGain;
				Wheels[2].Omega += Gap * RearGain;
				Wheels[3].Omega += Gap * RearGain;
			}

			for (int W = 0; W < WheelCount; ++W) { Slow(W); }
		}

		UpdateTemperature(Dt, EnginePowerSum / SubSteps, AirSpeed, Engine.DisplacementL);
		if (Engine.Runs && Connected)
		{
			Motor.WearFromPressure(Engine.CylinderPressureBar(Rpm, Boost) * Input.Throttle, Dt);
			const double Most = Part(Slot::Gearbox)->Spec->MaxTorqueNm, Given = EngineTorqueSum / SubSteps;
			if (Most > 0.0 && Given > Most) { SetCondition(Slot::Gearbox, ConditionOf(Slot::Gearbox) - (Given / Most - 1.0) * tuning::GearboxWearPerS * Dt); }
		}

		// 3. Bilan par roue.
		for (int W = 0; W < WheelCount; ++W)
		{
			const double V = Contacts[W].ForwardSpeed;
			Out[W].UpN = Now[W].LoadN;
			WheelState& State = Wheels[W];
			State.BrakeC += (BrakeJ[W] - Dt * (tuning::BrakeCoolW + tuning::BrakeCoolAirW * std::abs(AirSpeed)) * (State.BrakeC - tuning::AmbientC)) / tuning::BrakeHeatJ;
			if (const auto& Brake = Part(BrakeSlot(W)); Brake && BrakeJ[W] > 50.0 * Dt && State.BrakeC > Brake->Spec->FadeC + 60.0) { SetCondition(BrakeSlot(W), Brake->Condition - tuning::BrakeWearPerS * Dt); }
			if (Contacts[W].Grounded && Contacts[W].Ground && Now[W].LoadN > 0.0) { WearChain(W, Dt, V, Wheels[W].Omega * Now[W].Radius - V, *Contacts[W].Ground); }
			if (Contacts[W].Grounded && Contacts[W].Ground)
			{
				Wheels[W].SinkM = std::max(Wheels[W].SinkM, std::min(Wheels[W].SinkM + Now[W].Dug, Contacts[W].Ground->MaxSinkM));
			}
			// Une resistance freine, elle ne fait jamais repartir dans l'autre sens.
			const double Carried = std::max(20.0, Now[W].LoadN / 9.81);
			const auto Against = [&](double ForceN, double Speed, double Soft)
			{
				return ForceN * std::clamp(Speed / std::max(Soft, ForceN * Dt / Carried), -1.0, 1.0);
			};
			Out[W].ForwardN = Now[W].SumX / SubSteps - Against(Now[W].ResistanceN, V, 0.05);
			Out[W].SideN = Now[W].SumY / SubSteps - Against(Now[W].WallN, Contacts[W].SideSpeed, 0.3);
			Out[W].SinkM = Wheels[W].SinkM;
			Out[W].Slip = Now[W].LoadN > 0.0 ? Wheels[W].Omega * Now[W].Radius - V : 0.0;
		}
		return Out;
	}

	void Jeep::UpdateWater(double Dt, double IntakeUnderM, double RadiatorWet)
	{
		RadiatorWetness = std::clamp(RadiatorWet, 0.0, 1.0);
		if (IntakeUnderM > 0.0)
		{
			// Une eclaboussure ne suffit pas, il faut que l'eau reste.
			UnderS += Dt;
			if (UnderS > 0.35 && !Drowned)
			{
				Drowned = true;
				// L'eau ne se comprime pas : les pistons prennent un coup, sans plus.
				if (Rpm > 0.0) { Motor.WearFromHeat(0.05); }
			}
			DryS = RestartSeconds;
			return;
		}
		UnderS = std::max(0.0, UnderS - Dt);
		if (Drowned)
		{
			DryS -= Dt;
			if (DryS <= 0.0) { Drowned = false; }
		}
	}

	void Jeep::UpdateTemperature(
double Dt, double PowerW, double AirSpeed, double DisplacementL)
	{
		const bool Running = Rpm > 0.0;
		const double HeatW = Running ? 2400.0 * DisplacementL + 0.85 * PowerW : 0.0;

		// Le thermostat s'ouvre progressivement.
		const double Open = std::clamp((TempC - (tuning::ThermostatC - 6.0)) / 12.0, 0.05, 1.0);
		const auto& Rad = Part(Slot::Radiator);
		const double Radiator = Rad ? Rad->Spec->Cooling * tuning::RadiatorHealth(Rad->Condition) : 0.02;
		const double Conductance = Open * Radiator
			* ((Running ? tuning::FanConductance : 40.0) + tuning::AirConductance * std::abs(AirSpeed) + 900.0 * RadiatorWetness);
		TempC += Dt * (HeatW - Conductance * (TempC - tuning::AmbientC)) / tuning::ThermalMass;

		TempC = std::min(TempC, tuning::BoilC);

		if (TempC > tuning::OverheatC)
		{
			Motor.WearFromHeat((TempC - tuning::OverheatC) * tuning::OverheatWearPerDegree * Dt);
		}
	}
}
