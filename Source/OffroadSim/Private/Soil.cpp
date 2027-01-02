#include "OffroadSim/Soil.h"

#include <algorithm>
#include <cmath>

namespace offroad
{
	namespace
	{
		struct WetKey
		{
			double Moisture, TanPhi, CohesionPa, Modulus, Exponent, Dig, MaxSink, PassGain, Pushed, Repose, Flow;
		};

		// Ordres de grandeur de terramecanique (Bekker, Wong) aux deux bouts, regles pour le jeu entre les deux.
		constexpr WetKey Earth[] = {
			{ 0.00, 0.68, 6000, 2.5e7, 0.90, 0.0012, 0.08, 0.04, 0.35, 1.60, 1e-9 },   // croute seche
			{ 0.30, 0.64, 7000, 7.0e6, 0.85, 0.0025, 0.14, 0.05, 0.40, 1.40, 1e-8 },   // terre fraiche
			{ 0.50, 0.50, 7000, 2.6e6, 0.82, 0.0050, 0.22, 0.07, 0.50, 1.10, 1e-6 },   // terre grasse
			{ 0.68, 0.32, 6000, 1.1e6, 0.80, 0.0065, 0.32, 0.09, 0.60, 0.75, 2e-5 },   // boue
			{ 0.85, 0.28, 4300, 7.5e5, 0.75, 0.0100, 0.38, 0.12, 0.72, 0.25, 6e-4 },   // boue molle
			{ 1.00, 0.25, 3300, 5.2e5, 0.70, 0.0150, 0.44, 0.15, 0.80, 0.04, 4e-3 } }; // presque liquide
		// Le sable sec s'eboule. Mouille, il se tient et porte mieux.
		constexpr WetKey Sand[] = {
			{ 0.00, 0.53, 1000, 1.53e6, 1.10, 0.0150, 0.30, 0.05, 0.75, 0.62, 3e-3 },
			{ 0.55, 0.58, 2500, 4.00e6, 1.00, 0.0060, 0.20, 0.05, 0.55, 1.20, 1e-6 },
			{ 1.00, 0.50, 2000, 2.20e6, 0.95, 0.0090, 0.28, 0.07, 0.65, 0.60, 5e-4 } };

		template <size_t N>
		Soil Blend(const WetKey (&Keys)[N], double Moisture)
		{
			const double M = std::clamp(Moisture, 0.0, 1.0);
			size_t I = 0;
			while (I + 2 < N && M > Keys[I + 1].Moisture) { ++I; }
			const WetKey& A = Keys[I];
			const WetKey& B = Keys[I + 1];
			const double T = std::clamp((M - A.Moisture) / (B.Moisture - A.Moisture), 0.0, 1.0);
			const auto Mix = [T](double X, double Y) { return X + (Y - X) * T; };
			const auto MixLog = [T](double X, double Y) { return X * std::pow(Y / X, T); };

			Soil G;
			G.TanPhi = Mix(A.TanPhi, B.TanPhi);
			G.CohesionPa = Mix(A.CohesionPa, B.CohesionPa);
			G.BearingModulus = MixLog(A.Modulus, B.Modulus);
			G.BearingExponent = Mix(A.Exponent, B.Exponent);
			G.DigPerSlipMeter = MixLog(A.Dig, B.Dig);
			G.MaxSinkM = Mix(A.MaxSink, B.MaxSink);
			G.PassGain = Mix(A.PassGain, B.PassGain);
			G.PushedShare = Mix(A.Pushed, B.Pushed);
			G.Repose = Mix(A.Repose, B.Repose);
			G.FlowM2S = MixLog(A.Flow, B.Flow);
			return G;
		}
	}

	Soil MakeSoil(GroundKind Kind, double Moisture)
	{
		const double Wet = std::clamp(Moisture, 0.0, 1.0);
		Soil G;
		switch (Kind)
		{
		case GroundKind::Earth:
			G = Blend(Earth, Wet);
			G.Name = Wet < 0.27 ? "Terre sèche" : Wet < 0.45 ? "Terre humide" : Wet < 0.60 ? "Terre grasse" : Wet < 0.80 ? "Boue" : "Boue liquide";
			G.Sharpness = 0.15 * (1.0 - Wet);
			break;
		case GroundKind::Sand:
			G = Blend(Sand, Wet);
			G.Name = Wet < 0.3 ? "Sable" : "Sable mouillé";
			G.DigMaxSlipMs = 2.5;
			break;
		case GroundKind::Gravel:
			G.Name = "Gravier";
			G.TanPhi = 0.65 - 0.07 * Wet;
			G.Sharpness = 0.35;
			G.PrintM = 0.012;
			break;
		case GroundKind::Rock:
			G.Name = "Rocher";
			G.TanPhi = 0.95 - 0.20 * Wet;   // un rocher mouille glisse
			G.Sharpness = 1.0;
			break;
		case GroundKind::Snow:
			// Neve de glacier : on s'y enfonce un peu, elle se tasse sous la roue et glisse. Mouillee, elle porte moins.
			G.Name = "Neige";
			G.TanPhi = 0.40 - 0.08 * Wet;
			G.CohesionPa = 1500.0;
			G.BearingModulus = 2.2e6 - 0.9e6 * Wet;
			G.BearingExponent = 1.05;
			G.DigPerSlipMeter = 0.007;
			G.DigMaxSlipMs = 2.5;
			G.MaxSinkM = 0.26;
			G.PassGain = 0.02;
			G.PushedShare = 0.25;
			G.Repose = 1.8;
			G.FlowM2S = 1.0e-9;
			break;
		case GroundKind::Wood:
			G.Name = "Bois";
			G.TanPhi = 0.90 - 0.30 * Wet;   // du bois brut : la gomme et les crampons mordent dedans
			break;
		}
		G.Kind = Kind;
		G.Wet = Wet;
		return G;
	}

	double TreadOn(const ItemSpec& Spec, const Soil& Ground)
	{
		const auto At = [&Spec](Footing F) { return Spec.Tread[static_cast<size_t>(F)]; };
		const auto Mix = [](double A, double B, double T) { return A + (B - A) * std::clamp(T, 0.0, 1.0); };
		switch (Ground.Kind)
		{
		case GroundKind::Rock: return Mix(At(Footing::Rock), At(Footing::WetRock), Ground.Wet / 0.6);
		case GroundKind::Gravel: return At(Footing::Gravel);
		case GroundKind::Earth: return Mix(At(Footing::Earth), At(Footing::Mud), (Ground.Wet - 0.40) / 0.28);
		case GroundKind::Sand: return At(Footing::Sand);
		case GroundKind::Snow: return At(Footing::Snow);
		case GroundKind::Wood: return At(Footing::Wood);
		}
		return 1.0;
	}

	Soil MakeRock() { return MakeSoil(GroundKind::Rock, 0.0); }
	Soil MakeGravel() { return MakeSoil(GroundKind::Gravel, 0.0); }
	Soil MakeDirt() { return MakeSoil(GroundKind::Earth, 0.2); }
	Soil MakeSand() { return MakeSoil(GroundKind::Sand, 0.0); }
	Soil MakeMud() { return MakeSoil(GroundKind::Earth, 0.78); }

	SinkResult ComputeSink(const Soil& Ground, double LoadN, double WheelRadiusM, double WheelWidthM, double PressureBar)
	{
		constexpr double CarcassBar = 0.3;   // rigidite propre du pneu
		const double ContactPressurePa = (std::max(PressureBar, 0.0) + CarcassBar) * 1.0e5;

		SinkResult Result;
		Result.ContactAreaM2 = LoadN / ContactPressurePa;
		if (Ground.BearingModulus <= 0.0 || LoadN <= 0.0)
		{
			return Result;
		}

		const double K = Ground.BearingModulus;
		const double N = Ground.BearingExponent;
		const double Diameter = 2.0 * WheelRadiusM;

		// Roue rigide (formule de Bekker), ou pneu souple qui s'aplatit : le moins profond gagne.
		const double Rigid = std::pow(3.0 * LoadN / ((3.0 - N) * WheelWidthM * K * std::sqrt(Diameter)),
			2.0 / (2.0 * N + 1.0));
		const double Soft = std::pow(ContactPressurePa / K, 1.0 / N);
		Result.SinkM = std::min(std::min(Rigid, Soft), Ground.MaxSinkM);
		Result.ContactAreaM2 = std::max(Result.ContactAreaM2, WheelWidthM * std::sqrt(Diameter * Result.SinkM));
		Result.ResistanceN = CompactionForce(Ground, WheelWidthM, 0.0, Result.SinkM);
		return Result;
	}

	double CompactionForce(const Soil& Ground, double WheelWidthM, double FromM, double ToM)
	{
		const double From = std::max(0.0, FromM);
		if (Ground.BearingModulus <= 0.0 || ToM <= From) { return 0.0; }
		const double P = Ground.BearingExponent + 1.0;
		return WheelWidthM * Ground.BearingModulus / P * (std::pow(ToM, P) - std::pow(From, P));
	}

	double WallForce(const Soil& Ground, double HeightM, double LengthM)
	{
		if (HeightM <= 0.0) { return 0.0; }
		// Butee passive de Rankine.
		const double Root = Ground.TanPhi + std::sqrt(1.0 + Ground.TanPhi * Ground.TanPhi);
		return LengthM * HeightM * (0.5 * 17000.0 * Root * Root * HeightM + 2.0 * Ground.CohesionPa * Root);
	}

	double FootSink(const Soil& Ground)
	{
		if (Ground.BearingModulus <= 0.0) { return 0.0; }
		// Le talon et la pointe enfoncent bien plus que la pression moyenne.
		return std::min(0.6 * Ground.MaxSinkM, std::pow(90000.0 / Ground.BearingModulus, 1.0 / Ground.BearingExponent));
	}
}
