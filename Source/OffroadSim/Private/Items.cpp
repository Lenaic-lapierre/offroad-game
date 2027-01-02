#include "OffroadSim/Items.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>

namespace offroad
{
	namespace
	{
		ItemSpec Make(const char* Id, const char* Name, ItemKind Kind, int W, int H,
			double LengthCm, double WidthCm, double MassKg)
		{
			ItemSpec S;
			S.Id = Id;
			S.Name = Name;
			S.Kind = Kind;
			S.GridW = W;
			S.GridH = H;
			S.LengthCm = LengthCm;
			S.WidthCm = WidthCm;
			S.MassKg = MassKg;
			return S;
		}

		// Qualite et resistance, a la suite d'une autre fiche.
		ItemSpec Graded(ItemSpec S, int Grade, double Toughness = 1.0)
		{
			S.Grade = Grade;
			S.Toughness = Toughness;
			return S;
		}

		ItemSpec MakeSpring(const char* Id, const char* Name, double Rate, double LiftM, double MassKg = 5)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Spring, 2, 2, 40, 14, MassKg);
			S.SpringRate = Rate;
			S.LiftM = LiftM;
			return S;
		}

		ItemSpec MakeDamper(const char* Id, const char* Name, double Rate)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Damper, 3, 1, 50, 7, 3);
			S.DampingRate = Rate;
			return S;
		}

		ItemSpec MakeWheel(const char* Id, const char* Name, double RadiusM, double WidthM, double MassKg, const std::array<double, FootingCount>& Tread)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Wheel, 3, 3, RadiusM * 200.0, WidthM * 100.0, MassKg);
			S.RadiusM = RadiusM;
			S.WidthM = WidthM;
			S.Tread = Tread;
			return S;
		}

		ItemSpec MakeBlock(const char* Id, const char* Name, int GridW, int Cylinders, double Litres,
			int Bore, double MaxRpm, double BestRpm, double SpreadRpm, double Inertia, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::EngineBlock, GridW, 6, GridW * 9.0, 50, MassKg);
			S.Cylinders = Cylinders;
			S.DisplacementL = Litres;
			S.Bore = Bore;
			S.MaxRpm = MaxRpm;
			S.Inertia = Inertia;
			S.BestRpm = BestRpm;
			S.SpreadRpm = SpreadRpm;
			S.Banks = 1;
			S.Fits = Id;
			return S;
		}

		ItemSpec MakeHead(const char* Id, const char* Name, const char* Block, int GridW, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::CylinderHead, GridW, 2, GridW * 9.0, 20, MassKg);
			S.Fits = Block;
			return S;
		}

		ItemSpec MakePiston(const char* Id, const char* Name, int Bore, double Quality, double MaxBar, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Piston, 1, 1, 12, 10, MassKg);
			S.Bore = Bore;
			S.Quality = Quality;
			S.MaxPressureBar = MaxBar;
			return S;
		}

		ItemSpec MakeFlow(const char* Id, const char* Name, ItemKind Kind, int W, int H, double Lps, double MassKg)
		{
			ItemSpec S = Make(Id, Name, Kind, W, H, W * 12.0, 15, MassKg);
			S.FlowLps = Lps;
			return S;
		}

		ItemSpec MakeTurbo(const char* Id, const char* Name, int Size, double Bar, double SpoolLps, double LagS, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Turbo, Size, 2, 25, 22, MassKg);
			S.BoostBar = Bar;
			S.SpoolLps = SpoolLps;
			S.LagS = LagS;
			return S;
		}

		ItemSpec MakeRadiator(const char* Id, const char* Name, double Cooling, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Radiator, 5, 3, 60, 45, MassKg);
			S.Cooling = Cooling;
			return S;
		}

		ItemSpec MakeGearbox(const char* Id, const char* Name, const std::vector<double>& Ratios, double Reverse, double MaxTorqueNm, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Gearbox, 5, 3, 70, 35, MassKg);
			S.Ratios = Ratios;
			S.ReverseRatio = Reverse;
			S.MaxTorqueNm = MaxTorqueNm;
			return S;
		}

		ItemSpec MakeTransfer(const char* Id, const char* Name, double LowRatio, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::TransferCase, 4, 3, 45, 35, MassKg);
			S.LowRatio = LowRatio;
			return S;
		}

		ItemSpec MakeAxle(const char* Id, const char* Name, ItemKind Kind, double MassKg, double SlipLimit)
		{
			ItemSpec S = Make(Id, Name, Kind, 15, 4, 150, 35, MassKg);
			S.SlipLimit = SlipLimit;
			return S;
		}

		ItemSpec MakeBrake(const char* Id, const char* Name, double Nm, double FadeC, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Brake, 3, 2, 32, 12, MassKg);
			S.BrakeNm = Nm;
			S.FadeC = FadeC;
			return S;
		}

		ItemSpec MakeChain(const char* Id, const char* Name, double MassKg, const std::array<double, FootingCount>& Tread)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Chain, 2, 2, 34, 28, MassKg);
			S.Tread = Tread;
			return S;
		}

		// Une famille de moteurs : bloc et culasses, d'origine et sport. Les pistons viennent de l'alesage.
		struct Family { const char* Tag; const char* Name; int Cylinders, Banks; double Litres; int Bore, GridW; double MaxRpm, MassKg, HeadKg; };
		void AddFamily(std::vector<ItemSpec>& All, const Family& F)
		{
			const std::string Block = std::string("bloc_") + F.Tag, Head = std::string("culasses_") + F.Tag;
			ItemSpec B = MakeBlock(Block.c_str(), (std::string("Bloc ") + F.Name).c_str(), F.GridW, F.Cylinders, F.Litres, F.Bore, F.MaxRpm, 0.50 * F.MaxRpm, 0.86 * F.MaxRpm, 0.04 + 0.052 * F.Litres, F.MassKg);
			B.Banks = F.Banks;
			All.push_back(B);
			ItemSpec H = MakeHead(Head.c_str(), (std::string("Culasses ") + F.Name).c_str(), Block.c_str(), F.GridW - 1, F.HeadKg);
			H.Banks = F.Banks;
			All.push_back(H);
		}

		// La version sport d'un bloc et de sa culasse : plus legere, et qui prend bien plus de tours.
		void AddSport(std::vector<ItemSpec>& All, const char* BlockId, double SportRpm)
		{
			const auto Of = [&All](auto Want) { return *std::find_if(All.begin(), All.end(), Want); };
			ItemSpec B = Of([BlockId](const ItemSpec& S) { return S.Id == BlockId; }), H = Of([BlockId](const ItemSpec& S) { return S.Kind == ItemKind::CylinderHead && S.Fits == BlockId; });
			B.Id += "_sport";
			B.Name += " sport";
			B.Grade = 2;
			B.MassKg = std::round(0.82 * B.MassKg);
			B.Inertia *= 0.60;
			B.MaxRpm = SportRpm;
			B.BestRpm = 0.58 * SportRpm;
			B.SpreadRpm = 0.74 * SportRpm;
			All.push_back(B);
			H.Id += "_sport";
			H.Name += " sport";
			H.Grade = 2;
			H.MassKg = std::round(0.80 * H.MassKg);
			H.Quality = 1.08;
			All.push_back(H);
		}

		ItemSpec MakeBelt(const char* Id, const char* Name, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Misc, 1, 1, 18, 6, MassKg);
			S.FitsBelt = true;
			return S;
		}

		std::vector<ItemSpec> BuildCatalogue()
		{
			// Sols : rocher, rocher mouille, gravier, terre, boue, sable, neige, bois.
			const auto G = [](double Rock, double WetRock, double Gravel, double Earth, double Mud, double Sand, double Snow, double Wood) { return std::array<double, FootingCount>{ Rock, WetRock, Gravel, Earth, Mud, Sand, Snow, Wood }; };
			using K = ItemKind;
			std::vector<ItemSpec> All = {
				// Refroidissement et transmission
				MakeRadiator("radiateur_origine", "Radiateur d'origine", 1.0, 9),
				Graded(MakeRadiator("radiateur_renforce", "Radiateur renforcé", 1.7, 14), 1),
				Graded(MakeRadiator("radiateur_sport", "Radiateur sport en aluminium", 2.6, 8), 2),
				MakeGearbox("boite_origine", "Boîte de vitesses d'origine", { 4.0, 2.35, 1.45, 1.0 }, 4.0, 420, 55),
				Graded(MakeGearbox("boite_renforcee", "Boîte renforcée 5 vitesses", { 4.6, 2.75, 1.8, 1.25, 0.9 }, 4.4, 750, 68), 1, 2.0),
				Graded(MakeGearbox("boite_sport", "Boîte sport 6 vitesses", { 3.75, 2.75, 2.1, 1.65, 1.36, 1.14 }, 3.6, 900, 42), 2, 1.5),
				MakeTransfer("transfert_origine", "Boîte de transfert d'origine", 2.7, 38),
				Graded(MakeTransfer("transfert_court", "Boîte de transfert à gamme très courte", 4.2, 44), 1, 2.0),
				Graded(MakeTransfer("transfert_sport", "Boîte de transfert sport allégée", 2.0, 24), 2),
				Make("arbre_avant", "Arbre de transmission avant", K::FrontShaft, 8, 1, 80, 9, 9),
				Graded(Make("arbre_avant_renforce", "Arbre avant renforcé", K::FrontShaft, 8, 1, 80, 11, 13), 1, 2.5),
				Graded(Make("arbre_avant_sport", "Arbre avant sport en carbone", K::FrontShaft, 8, 1, 80, 10, 4), 2, 1.2),
				Make("arbre_arriere", "Arbre de transmission arrière", K::RearShaft, 14, 1, 140, 10, 14),
				Graded(Make("arbre_arriere_renforce", "Arbre arrière renforcé", K::RearShaft, 14, 1, 140, 12, 20), 1, 2.5),
				Graded(Make("arbre_arriere_sport", "Arbre arrière sport en carbone", K::RearShaft, 14, 1, 140, 11, 6), 2, 1.2),
				MakeAxle("pont_avant", "Pont avant", K::FrontAxle, 75, 0.0),
				Graded(MakeAxle("pont_avant_renforce", "Pont avant renforcé", K::FrontAxle, 92, 0.004), 1, 2.5),
				Graded(MakeAxle("pont_avant_sport", "Pont avant sport autobloquant", K::FrontAxle, 52, 0.010), 2, 1.5),
				MakeAxle("pont_arriere", "Pont arrière", K::RearAxle, 70, 0.0),
				Graded(MakeAxle("pont_arriere_renforce", "Pont arrière renforcé", K::RearAxle, 86, 0.004), 1, 2.5),
				Graded(MakeAxle("pont_arriere_sport", "Pont arrière sport autobloquant", K::RearAxle, 48, 0.010), 2, 1.5),

				// Moteurs en ligne. Le 4 et le 6 cylindres partagent les memes pistons.
				MakeBlock("bloc_4", "Bloc 4 cylindres 2,5 L", 7, 4, 2.5, 98, 4600, 2200, 4200, 0.18, 110),
				MakeHead("culasse_4", "Culasse 4 cylindres", "bloc_4", 6, 22),
				MakeBlock("bloc_6", "Bloc 6 cylindres 4,0 L", 9, 6, 4.0, 98, 4800, 2200, 4200, 0.26, 165),
				MakeHead("culasse_6", "Culasse 6 cylindres", "bloc_6", 8, 34),
				MakeBlock("bloc_v8", "Bloc V8 5,2 L", 8, 8, 5.2, 101, 4800, 2200, 4200, 0.30, 175),
				MakeHead("culasses_v8", "Paire de culasses V8", "bloc_v8", 7, 42),
			};
			for (ItemSpec& S : All) { if (S.Id == "bloc_v8" || S.Id == "culasses_v8") { S.Banks = 2; } }
			for (const Family& F : { Family{ "v4_16", "V4 1,6 L", 4, 2, 1.6, 84, 5, 6000, 84, 18 }, Family{ "v4_23", "V4 2,3 L", 4, 2, 2.3, 92, 5, 5600, 98, 21 },
				Family{ "v6_28", "V6 2,8 L", 6, 2, 2.8, 84, 6, 5700, 126, 27 }, Family{ "v6_35", "V6 3,5 L", 6, 2, 3.5, 92, 6, 5500, 140, 30 },
				Family{ "v8_47", "V8 4,7 L", 8, 2, 4.7, 92, 8, 5300, 166, 40 }, Family{ "v8_62", "V8 6,2 L", 8, 2, 6.2, 101, 8, 5100, 192, 46 } }) { AddFamily(All, F); }
			for (const auto& [Id, Rpm] : { std::pair<const char*, double>{ "bloc_4", 6600 }, { "bloc_6", 6400 }, { "bloc_v8", 6800 }, { "bloc_v4_16", 8200 }, { "bloc_v4_23", 7500 },
				{ "bloc_v6_28", 7500 }, { "bloc_v6_35", 7300 }, { "bloc_v8_47", 7100 }, { "bloc_v8_62", 6700 } }) { AddSport(All, Id, Rpm); }
			for (const int Bore : { 84, 92, 98, 101 })
			{
				const std::string Tag = "piston_" + std::to_string(Bore), Size = " " + std::to_string(Bore) + " mm";
				const double Kg = Bore == 98 ? 0.9 : Bore == 101 ? 1.0 : 0.009 * Bore;
				All.push_back(MakePiston(Tag.c_str(), ("Piston" + Size).c_str(), Bore, 1.0, 13.0, Kg));
				All.push_back(Graded(MakePiston((Tag + "_forge").c_str(), ("Piston forgé" + Size).c_str(), Bore, 1.05, 22.0, Kg - 0.1), 1));
				All.push_back(Graded(MakePiston((Tag + "_sport").c_str(), ("Piston sport" + Size).c_str(), Bore, 1.08, 34.0, Kg - 0.25), 2));
			}
			const auto Add = [&All](std::initializer_list<ItemSpec> More) { All.insert(All.end(), More); };
			Add({
				MakeFlow("admission_origine", "Admission d'origine", K::Intake, 3, 2, 150, 8),
				Graded(MakeFlow("admission_grand_debit", "Admission grand débit", K::Intake, 3, 3, 300, 7), 1),
				Graded(MakeFlow("admission_sport", "Admission sport à papillons", K::Intake, 3, 3, 390, 5), 2),
				MakeFlow("echappement_origine", "Échappement d'origine", K::Exhaust, 8, 2, 160, 12),
				Graded(MakeFlow("echappement_libre", "Échappement libre", K::Exhaust, 8, 2, 320, 9), 1),
				Graded(MakeFlow("echappement_sport", "Échappement sport en titane", K::Exhaust, 8, 2, 420, 5), 2),
				MakeTurbo("turbo_petit", "Petit turbo", 2, 0.5, 35, 0.5, 7),
				Graded(MakeTurbo("turbo_gros", "Gros turbo", 3, 1.0, 95, 0.5, 12), 1),
				Graded(MakeTurbo("turbo_sport", "Turbo sport à réponse rapide", 2, 2.4, 46, 0.15, 8), 2),

				// Suspension
				MakeSpring("ressort_souple", "Ressort souple", 24000, 0.0),
				MakeSpring("ressort_origine", "Ressort d'origine", 30000, 0.0),
				Graded(MakeSpring("ressort_ferme", "Ressort ferme", 42000, 0.0), 1),
				Graded(MakeSpring("ressort_rehausse", "Ressort rehaussé", 33000, 0.06), 1),
				Graded(MakeSpring("ressort_long", "Ressort grand franchissement", 36000, 0.10, 6), 1),
				Graded(MakeSpring("ressort_sport", "Ressort sport court", 58000, -0.085, 3.5), 2),
				MakeDamper("amortisseur_origine", "Amortisseur d'origine", 2400),
				Graded(MakeDamper("amortisseur_renforce", "Amortisseur renforcé", 3800), 1, 1.8),
				Graded(MakeDamper("amortisseur_sport", "Amortisseur sport à réservoir", 5000), 2, 2.5),

				// Freins
				MakeBrake("frein_origine", "Frein d'origine", 1700, 380, 9),
				Graded(MakeBrake("frein_renforce", "Frein renforcé ventilé", 2300, 520, 12), 1),
				Graded(MakeBrake("frein_sport", "Frein sport à gros étrier", 3200, 750, 7), 2),

				// Roues
				MakeWheel("roue_origine", "Pneu d'origine", 0.37, 0.20, 26, G(1, 1, 1, 1, 1, 1, 1, 1)),
				MakeWheel("roue_etroite", "Pneu étroit", 0.38, 0.165, 23, G(0.95, 0.97, 0.97, 1.02, 1.10, 0.92, 1.12, 0.95)),
				Graded(MakeWheel("roue_large", "Pneu large basse pression", 0.39, 0.30, 34, G(1.02, 1.0, 1.02, 1.06, 1.08, 1.18, 1.12, 1.0)), 1),
				Graded(MakeWheel("roue_crampons", "Pneu à gros crampons", 0.40, 0.25, 34, G(0.92, 0.95, 1.05, 1.18, 1.35, 1.15, 1.18, 1.0)), 1),
				Graded(MakeWheel("roue_tendre", "Pneu à gomme tendre", 0.39, 0.25, 32, G(1.18, 1.25, 1.05, 1.05, 0.95, 1.05, 0.98, 1.20)), 1),
				Graded(MakeWheel("roue_hiver", "Pneu hiver", 0.37, 0.20, 25, G(0.95, 1.05, 0.98, 1.0, 1.0, 1.0, 1.40, 1.0)), 1),
				Graded(MakeWheel("roue_cloutee", "Pneu clouté", 0.37, 0.19, 27, G(0.82, 0.90, 1.0, 1.05, 1.02, 0.97, 1.65, 1.15)), 1),
				Graded(MakeWheel("roue_rallye", "Pneu rallye terre", 0.35, 0.22, 19, G(1.0, 0.95, 1.45, 1.35, 1.0, 1.10, 1.05, 1.0)), 2),
				Graded(MakeWheel("roue_slick", "Pneu slick pour route sèche", 0.34, 0.25, 18, G(1.28, 0.80, 0.85, 0.80, 0.50, 0.80, 0.45, 0.95)), 2),

				// Chaines : elles mordent ce qui est mou, et glissent sur ce qui est dur.
				MakeChain("chaines_neige", "Chaîne à neige", 5, G(0.68, 0.78, 0.92, 1.10, 1.40, 1.0, 1.85, 0.90)),
				Graded(MakeChain("chaines_renforcees", "Chaîne renforcée à picots", 9, G(0.62, 0.78, 0.95, 1.20, 1.60, 1.05, 2.05, 0.95)), 1, 2.5),

				// Equipement
				Make("boite_outils", "Boîte à outils", ItemKind::Misc, 3, 2, 50, 25, 12),
				Make("cric", "Cric", ItemKind::Misc, 2, 2, 35, 20, 7),
				Make("palan_portable", "Palan portable", ItemKind::Misc, 16, 2, 160, 20, 18),
				Make("sangles", "Sangles et manilles", ItemKind::Misc, 2, 2, 30, 25, 5),
				Make("jerrican", "Jerrican", ItemKind::Misc, 2, 3, 47, 17, 19),
				Make("planche", "Planche", ItemKind::Misc, 15, 2, 150, 25, 9),
				Make("buche", "Bûche", ItemKind::Misc, 14, 2, 140, 20, 24),
				Make("kit_meches", "Kit de mèches", ItemKind::Misc, 1, 1, 15, 8, 0.4),
				MakeBelt("lampe", "Lampe", 0.3),
				MakeBelt("carte", "Carte papier", 0.1),
				MakeBelt("talkie", "Talkie", 0.3),
			});
			return All;
		}
	}

	const std::vector<ItemSpec>& Catalogue()
	{
		static const std::vector<ItemSpec> Items = BuildCatalogue();
		return Items;
	}

	const char* FootingName(Footing Where)
	{
		static const char* const Names[] = { "rocher", "rocher mouillé", "gravier", "terre", "boue", "sable", "neige", "bois" };
		return Names[static_cast<int>(Where) % FootingCount];
	}

	const char* QualityLabel(const ItemSpec& Spec, double Condition)
	{
		if (Condition <= 0.0) { return "Hors service"; }
		return Condition < 0.70 ? "Usé" : Spec.Grade == 2 ? "Très bon" : "Bon";
	}
	const char* QualityLabel(const Item& Object) { return Object.Spec ? QualityLabel(*Object.Spec, Object.Condition) : ""; }

	std::vector<std::string> StatLines(const ItemSpec& S)
	{
		std::vector<std::string> Out;
		const auto Say = [&Out](const char* Format, auto... Values)
		{
			char Text[160];
			std::snprintf(Text, sizeof(Text), Format, Values...);
			Out.push_back(Text);
		};
		// Des nombres a la francaise, quel que soit le reglage de l'ordinateur.
		const auto Tenth = [](double V) { const long N = std::lround(std::abs(V) * 10.0); return std::string(V < 0.0 && N > 0 ? "-" : "") + std::to_string(N / 10) + (N % 10 ? "," + std::to_string(N % 10) : ""); };
		switch (S.Kind)
		{
		case ItemKind::EngineBlock:
			Say("%d cylindres de %d mm, %s L", S.Cylinders, S.Bore, Tenth(S.DisplacementL).c_str());
			Say("Jusqu'à %.0f tr/min", S.MaxRpm);
			break;
		case ItemKind::CylinderHead: if (S.Quality > 1.0) { Say("Compression %+.0f %%", (S.Quality - 1.0) * 100.0); } break;
		case ItemKind::Piston:
			Say("Supporte %.0f bar", S.MaxPressureBar);
			if (S.Quality > 1.0) { Say("Rendement %+.0f %%", (S.Quality - 1.0) * 100.0); }
			break;
		case ItemKind::Intake: case ItemKind::Exhaust: Say("Laisse passer %.0f L d'air par seconde", S.FlowLps); break;
		case ItemKind::Turbo:
			Say("Souffle à %s bar", Tenth(S.BoostBar).c_str());
			Say(S.LagS < 0.3 ? "Réponse rapide" : S.SpoolLps > 60.0 ? "Lent à se lancer" : "Se lance tôt");
			break;
		case ItemKind::Radiator: Say("Refroidit %s fois comme l'origine", Tenth(S.Cooling).c_str()); break;
		case ItemKind::Gearbox:
			Say("%d rapports %s", static_cast<int>(S.Ratios.size()), S.Ratios.back() > 1.05 ? "rapprochés" : "étagés");
			Say("Supporte %.0f Nm", S.MaxTorqueNm);
			break;
		case ItemKind::TransferCase: Say("Gamme courte %s fois plus lente", Tenth(S.LowRatio).c_str()); break;
		case ItemKind::FrontShaft: case ItemKind::RearShaft: case ItemKind::FrontAxle: case ItemKind::RearAxle:
			if (S.SlipLimit > 0.0) { Say(S.SlipLimit > 0.006 ? "Autobloquant fort" : "Autobloquant léger"); }
			if (S.Toughness > 1.0) { Say("Encaisse %s fois plus de coups", Tenth(S.Toughness).c_str()); }
			break;
		case ItemKind::Spring:
			Say("Raideur %.0f N/mm (origine 30)", S.SpringRate / 1000.0);
			// Ce que la caisse monte vraiment : la longueur du ressort, et ce qu'il s'ecrase sous 3,6 kN.
			Say("Hauteur de caisse %+.0f cm", 100.0 * (S.LiftM + 3600.0 / 30000.0 - 3600.0 / S.SpringRate) + (S.SpringRate == 30000.0 && S.LiftM == 0.0 ? 1.0e-6 : 0.0));
			break;
		case ItemKind::Damper:
			Say("Freine les rebonds %s fois comme l'origine", Tenth(S.DampingRate / 2400.0).c_str());
			break;
		case ItemKind::Brake:
			Say("%.0f Nm par roue", S.BrakeNm);
			Say("Tient jusqu'à %.0f °C", S.FadeC);
			break;
		case ItemKind::Wheel: case ItemKind::Chain:
		{
			if (S.Kind == ItemKind::Wheel) { Say("%.0f x %.0f cm", S.RadiusM * 200.0, S.WidthM * 100.0); }
			else { Say("Une chaîne par roue"); }
			// Les deux sols ou il est le meilleur, et le pire.
			std::array<int, FootingCount> Order{};
			for (int I = 0; I < FootingCount; ++I) { Order[static_cast<size_t>(I)] = I; }
			std::stable_sort(Order.begin(), Order.end(), [&S](int A, int B) { return S.Tread[static_cast<size_t>(A)] > S.Tread[static_cast<size_t>(B)]; });
			const auto One = [&](int I) { char Text[48]; std::snprintf(Text, sizeof(Text), "%s %+.0f %%", FootingName(static_cast<Footing>(I)), (S.Tread[static_cast<size_t>(I)] - 1.0) * 100.0); return std::string(Text); };
			if (S.Tread[static_cast<size_t>(Order[0])] < 1.005) { Say("Correct partout"); break; }
			Say("Adhérence : %s, %s", One(Order[0]).c_str(), One(Order[1]).c_str());
			if (S.Tread[static_cast<size_t>(Order.back())] < 0.995) { Say("Moins bon : %s", One(Order.back()).c_str()); }
			break;
		}
		case ItemKind::Misc: break;
		}
		if (Out.empty() && S.Kind != ItemKind::Misc) { Say("Pièce d'origine : ni gain, ni perte"); }
		return Out;
	}

	const ItemSpec* FindSpec(const std::string& Id)
	{
		for (const ItemSpec& Spec : Catalogue())
		{
			if (Spec.Id == Id)
			{
				return &Spec;
			}
		}
		return nullptr;
	}

	namespace { std::atomic<std::uint32_t> NextUid{ 1 }; }

	void KeepUid(std::uint32_t Used)
	{
		std::uint32_t Now = NextUid.load();
		while (Now <= Used && !NextUid.compare_exchange_weak(Now, Used + 1)) {}
	}

	Item MakeItem(const std::string& Id, double Condition)
	{
		Item Result;
		Result.Spec = FindSpec(Id);
		if (Result.Spec)
		{
			Result.Uid = NextUid++;
			Result.Condition = Condition;
		}
		return Result;
	}
}
