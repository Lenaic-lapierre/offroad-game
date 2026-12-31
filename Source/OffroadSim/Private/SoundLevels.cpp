#include "OffroadSim/SoundLevels.h"

#include "OffroadSim/Sound.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace offroad
{
	const FaderInfo& InfoOf(Fader Which)
	{
		static const FaderInfo All[] = {
			{ "general", "Tout", "" },
			{ "moteur", "Moteur", "La jeep" },
			{ "demarreur", "Démarrage et arrêt", "La jeep" },
			{ "turbo", "Turbo", "La jeep" },
			{ "pignons", "Pignons de la boîte", "La jeep" },
			{ "chocs", "Chocs de suspension", "La jeep" },
			{ "raclages", "Caisse qui frotte", "La jeep" },
			{ "vent_vitesse", "Vent de la vitesse", "La jeep" },
			{ "roues_gravier", "Sur le gravier", "Les roues" },
			{ "roues_terre", "Sur la terre", "Les roues" },
			{ "roues_boue", "Dans la boue", "Les roues" },
			{ "roues_eau", "Dans l'eau", "Les roues" },
			{ "roues_rocher", "Sur le rocher", "Les roues" },
			{ "roues_sable", "Dans le sable", "Les roues" },
			{ "roues_bois", "Sur le bois", "Les roues" },
			{ "pas_terre", "Terre et herbe", "Les pas" },
			{ "pas_gravier", "Gravier", "Les pas" },
			{ "pas_rocher", "Rocher et garage", "Les pas" },
			{ "pas_boue", "Boue", "Les pas" },
			{ "pas_eau", "Eau", "Les pas" },
			{ "pluie", "Pluie", "La nature" },
			{ "pluie_toit", "Pluie sur le toit", "La nature" },
			{ "riviere", "Rivière", "La nature" },
			{ "vent", "Vent", "La nature" },
			{ "oiseaux", "Oiseaux", "La nature" },
			{ "sommet", "Nuit et sommets", "La nature" },
			{ "portiere", "Portière", "Les gestes" },
			{ "capot", "Capot", "Les gestes" },
			{ "frein_main", "Frein à main", "Les gestes" },
			{ "levier", "Levier de vitesses", "Les gestes" },
			{ "cle", "Clé", "Les gestes" },
			{ "chaine", "Chaîne", "Les gestes" },
			{ "palan", "Palan", "Les gestes" },
			{ "objets", "Objets posés", "Les gestes" },
			{ "plouf", "Plongeon dans l'eau", "Les gestes" },
		};
		static_assert(sizeof(All) / sizeof(All[0]) == FaderCount);
		return All[std::min<size_t>(static_cast<size_t>(Which), FaderCount - 1)];
	}

	Fader FaderOf(Hit Kind)
	{
		switch (Kind)
		{
		case Hit::StepEarth: return Fader::StepEarth;
		case Hit::StepGravel: return Fader::StepGravel;
		case Hit::StepRock: return Fader::StepRock;
		case Hit::StepMud: return Fader::StepMud;
		case Hit::StepWater: return Fader::StepWater;
		case Hit::Gear: return Fader::Lever;
		case Hit::Door: case Hit::DoorOpen: return Fader::Door;
		case Hit::Hood: case Hit::HoodOpen: return Fader::Hood;
		case Hit::HandbrakeOn: case Hit::HandbrakeOff: return Fader::Handbrake;
		case Hit::Tool: return Fader::Tool;
		case Hit::Chain: return Fader::Chain;
		case Hit::Thump: return Fader::Objects;
		case Hit::Clunk: return Fader::Shocks;
		case Hit::Scrape: return Fader::Scrapes;
		case Hit::Splash: return Fader::Splash;
		default: return Fader::Starter;
		}
	}

	void SoundLevels::Set(Fader Which, float Value)
	{
		if (Which < Fader::Count && std::isfinite(Value)) { Gain[static_cast<size_t>(Which)] = std::clamp(Value, 0.0f, Most); }
	}

	SoundLevels SoundLevels::Solo(Fader Which) const
	{
		SoundLevels One;
		One.Gain.fill(0.0f);
		One.Set(Fader::General, Of(Fader::General));
		One.Set(Which, Of(Which));
		return One;
	}

	std::string SoundLevels::Write() const
	{
		std::string Text = "# Volume de chaque son, en pourcentage : 0 = muet, 100 = d'origine, 400 = le plus fort.\n"
			"# Ecrit par le jeu a chaque reglage (touche O). Lu au lancement.\n";
		const char* Group = "";
		for (int I = 0; I < FaderCount; ++I)
		{
			const FaderInfo& Info = InfoOf(static_cast<Fader>(I));
			if (std::string(Info.Group) != Group) { Group = Info.Group; Text += std::string("\n# ") + Group + "\n"; }
			char Line[96];
			std::snprintf(Line, sizeof Line, "%s = %d\n", Info.Key, static_cast<int>(std::lround(Gain[static_cast<size_t>(I)] * 100.0f)));
			Text += Line;
		}
		return Text;
	}

	int SoundLevels::Read(const std::string& Text)
	{
		int Understood = 0;
		for (size_t At = 0; At < Text.size();)
		{
			const size_t End = std::min(Text.find('\n', At), Text.size());
			const std::string Line = Text.substr(At, End - At);
			At = End + 1;
			const size_t Equal = Line.find('=');
			if (Line.empty() || Line[0] == '#' || Equal == std::string::npos) { continue; }
			const size_t First = Line.find_first_not_of(" \t"), Last = Line.find_last_not_of(" \t", Equal ? Equal - 1 : 0);
			if (First >= Equal || Last == std::string::npos) { continue; }
			const std::string Key = Line.substr(First, Last - First + 1);
			char* Rest = nullptr;
			const char* Number = Line.c_str() + Equal + 1;
			const double Percent = std::strtod(Number, &Rest);
			if (Rest == Number || !std::isfinite(Percent)) { continue; }
			for (int I = 0; I < FaderCount; ++I)
			{
				if (Key == InfoOf(static_cast<Fader>(I)).Key) { Set(static_cast<Fader>(I), static_cast<float>(Percent / 100.0)); ++Understood; }
			}
		}
		return Understood;
	}

	Hit SceneOf(Fader Which, SoundState& State)
	{
		const SoundLevels Kept = State.Levels;
		State = SoundState();
		State.Levels = Kept;
		State.Wind = 0.0;
		const auto Roll = [&State](GroundKind Ground, double Slip = 1.0, double Moisture = 0.1, double WaterM = 0.0)
		{
			RollSound W;
			W.SpeedMs = 6.0; W.SlipMs = Slip; W.Moisture = Moisture; W.WaterM = WaterM; W.Ground = Ground; W.Grounded = true;
			State.Wheels.fill(W);
		};
		switch (Which)
		{
		case Fader::General:
		case Fader::Engine: State.Engine.Rpm = 2200.0; State.Engine.Load = 0.5; break;
		case Fader::Starter: return Hit::EngineStart;
		case Fader::Turbo: State.Engine.Rpm = 3000.0; State.Engine.Load = 1.0; State.Engine.BoostBar = 0.9; break;
		case Fader::Gears: State.Engine.Rpm = 2500.0; State.Engine.Load = 0.6; State.Engine.GearHz = 420.0; break;
		case Fader::Shocks: return Hit::Clunk;
		case Fader::Scrapes: return Hit::Scrape;
		case Fader::AirRush: State.AirMs = 20.0; break;
		case Fader::WheelGravel: Roll(GroundKind::Gravel); break;
		case Fader::WheelEarth: Roll(GroundKind::Earth); break;
		case Fader::WheelMud: Roll(GroundKind::Earth, 3.0, 0.9); break;
		case Fader::WheelWater: Roll(GroundKind::Gravel, 0.5, 1.0, 0.35); break;
		case Fader::WheelRock: Roll(GroundKind::Rock, 2.0); break;
		case Fader::WheelSand: Roll(GroundKind::Sand, 3.0); break;
		case Fader::WheelWood: Roll(GroundKind::Wood, 2.0); break;
		case Fader::StepEarth: return Hit::StepEarth;
		case Fader::StepGravel: return Hit::StepGravel;
		case Fader::StepRock: return Hit::StepRock;
		case Fader::StepMud: return Hit::StepMud;
		case Fader::StepWater: return Hit::StepWater;
		case Fader::Rain: State.Rain = 1.0; break;
		case Fader::RoofRain: State.Rain = 1.0; State.Covered = 1.0; break;
		case Fader::River: State.River = 1.0; break;
		case Fader::Wind: State.Wind = 0.8; break;
		case Fader::Birds: State.Birds = 1.0; break;
		case Fader::Summit: State.Evening = 1.0; break;
		case Fader::Door: return Hit::Door;
		case Fader::Hood: return Hit::Hood;
		case Fader::Handbrake: return Hit::HandbrakeOn;
		case Fader::Lever: return Hit::Gear;
		case Fader::Tool: return Hit::Tool;
		case Fader::Chain: return Hit::Chain;
		case Fader::Hoist: State.Hoist = 1.0; break;
		case Fader::Objects: return Hit::Thump;
		case Fader::Splash: return Hit::Splash;
		default: break;
		}
		return Hit::Count;
	}
}
