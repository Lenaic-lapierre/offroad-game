#include "OffroadSim/Items.h"

#include <atomic>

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

		ItemSpec MakeSpring(const char* Id, const char* Name, double Rate, double LiftM)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Spring, 2, 2, 40, 14, 5);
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

		ItemSpec MakeWheel(const char* Id, const char* Name, double RadiusM, double WidthM, double Grip, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Wheel, 3, 3, RadiusM * 200.0, WidthM * 100.0, MassKg);
			S.RadiusM = RadiusM;
			S.WidthM = WidthM;
			S.Grip = Grip;
			return S;
		}

		ItemSpec MakeBlock(const char* Id, const char* Name, int GridW, int Cylinders, double Litres,
			int Bore, double MaxRpm, double Inertia, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::EngineBlock, GridW, 6, GridW * 9.0, 50, MassKg);
			S.Cylinders = Cylinders;
			S.DisplacementL = Litres;
			S.Bore = Bore;
			S.MaxRpm = MaxRpm;
			S.Inertia = Inertia;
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

		ItemSpec MakeTurbo(const char* Id, const char* Name, int Size, double Bar, double SpoolLps, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Turbo, Size, 2, 25, 22, MassKg);
			S.BoostBar = Bar;
			S.SpoolLps = SpoolLps;
			return S;
		}

		ItemSpec MakeRadiator(const char* Id, const char* Name, double Cooling, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Radiator, 5, 3, 60, 45, MassKg);
			S.Cooling = Cooling;
			return S;
		}

		ItemSpec MakeBelt(const char* Id, const char* Name, double MassKg)
		{
			ItemSpec S = Make(Id, Name, ItemKind::Misc, 1, 1, 18, 6, MassKg);
			S.FitsBelt = true;
			return S;
		}

		std::vector<ItemSpec> BuildCatalogue()
		{
			return {
				// Mecanique de la jeep
				MakeRadiator("radiateur_origine", "Radiateur d'origine", 1.0, 9),
				MakeRadiator("radiateur_renforce", "Radiateur renforcé", 1.7, 14),
				Make("boite_origine", "Boîte de vitesses d'origine", ItemKind::Gearbox, 5, 3, 70, 35, 55),
				Make("transfert_origine", "Boîte de transfert", ItemKind::TransferCase, 4, 3, 45, 35, 38),
				Make("arbre_avant", "Arbre de transmission avant", ItemKind::FrontShaft, 8, 1, 80, 9, 9),
				Make("arbre_arriere", "Arbre de transmission arrière", ItemKind::RearShaft, 14, 1, 140, 10, 14),
				Make("pont_avant", "Pont avant", ItemKind::FrontAxle, 15, 4, 150, 35, 75),
				Make("pont_arriere", "Pont arrière", ItemKind::RearAxle, 15, 4, 150, 35, 70),

				// Moteur. Le 4 et le 6 cylindres partagent les memes pistons.
				MakeBlock("bloc_4", "Bloc 4 cylindres 2,5 L", 7, 4, 2.5, 98, 4600, 0.18, 110),
				MakeBlock("bloc_6", "Bloc 6 cylindres 4,0 L", 9, 6, 4.0, 98, 4800, 0.26, 165),
				MakeBlock("bloc_v8", "Bloc V8 5,2 L", 8, 8, 5.2, 101, 4800, 0.30, 175),
				MakeHead("culasse_4", "Culasse 4 cylindres", "bloc_4", 6, 22),
				MakeHead("culasse_6", "Culasse 6 cylindres", "bloc_6", 8, 34),
				MakeHead("culasses_v8", "Paire de culasses V8", "bloc_v8", 7, 42),
				MakePiston("piston_98", "Piston 98 mm", 98, 1.0, 13.0, 0.9),
				MakePiston("piston_98_forge", "Piston forgé 98 mm", 98, 1.05, 22.0, 0.8),
				MakePiston("piston_101", "Piston 101 mm", 101, 1.0, 13.0, 1.0),
				MakePiston("piston_101_forge", "Piston forgé 101 mm", 101, 1.05, 22.0, 0.9),
				MakeFlow("admission_origine", "Admission d'origine", ItemKind::Intake, 3, 2, 150, 8),
				MakeFlow("admission_grand_debit", "Admission grand débit", ItemKind::Intake, 3, 3, 300, 7),
				MakeFlow("echappement_origine", "Échappement d'origine", ItemKind::Exhaust, 8, 2, 160, 12),
				MakeFlow("echappement_libre", "Échappement libre", ItemKind::Exhaust, 8, 2, 320, 9),
				MakeTurbo("turbo_petit", "Petit turbo", 2, 0.5, 35, 7),
				MakeTurbo("turbo_gros", "Gros turbo", 3, 1.0, 95, 12),

				// Suspension
				MakeSpring("ressort_souple", "Ressort souple", 24000, 0.0),
				MakeSpring("ressort_origine", "Ressort d'origine", 30000, 0.0),
				MakeSpring("ressort_ferme", "Ressort ferme", 42000, 0.0),
				MakeSpring("ressort_rehausse", "Ressort rehaussé", 33000, 0.06),
				MakeDamper("amortisseur_origine", "Amortisseur d'origine", 2400),
				MakeDamper("amortisseur_renforce", "Amortisseur renforcé", 3800),

				// Roues
				MakeWheel("roue_origine", "Roue d'origine", 0.37, 0.20, 1.0, 26),
				MakeWheel("roue_crampons", "Roue à crampons", 0.40, 0.25, 1.15, 34),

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
			};
		}
	}

	const std::vector<ItemSpec>& Catalogue()
	{
		static const std::vector<ItemSpec> Items = BuildCatalogue();
		return Items;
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
