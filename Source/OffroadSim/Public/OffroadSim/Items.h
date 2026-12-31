#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Hors d'Unreal, la macro d'export est vide. Dans Unreal, elle vaut DLLEXPORT ou
// DLLIMPORT, que ce module en C++ pur doit definir lui-meme.
#ifndef OFFROADSIM_API
#define OFFROADSIM_API
#endif
#ifndef DLLEXPORT
#define DLLEXPORT __declspec(dllexport)
#endif
#ifndef DLLIMPORT
#define DLLIMPORT __declspec(dllimport)
#endif

#ifdef _MSC_VER
// Les conteneurs standard dans une classe exportee : sans risque ici, tout est compile ensemble.
#pragma warning(disable : 4251)
#endif

namespace offroad
{
	enum class ItemKind : std::uint8_t
	{
		Misc,
		EngineBlock,
		CylinderHead,
		Piston,
		Intake,
		Exhaust,
		Turbo,
		Radiator,
		Gearbox,
		TransferCase,
		FrontShaft,
		RearShaft,
		FrontAxle,
		RearAxle,
		Spring,
		Damper,
		Wheel
	};

	// Fiche d'un type d'objet. Les valeurs de reglage inutiles a un type restent a zero.
	struct ItemSpec
	{
		std::string Id;
		std::string Name;
		ItemKind Kind = ItemKind::Misc;

		// Place prise dans une grille (sac, coffre, boite a gants), en cases.
		int GridW = 1;
		int GridH = 1;

		// Dimensions reelles, utilisees pour l'arrimage sur le toit.
		double LengthCm = 10.0;
		double WidthCm = 10.0;
		double MassKg = 1.0;

		// Peut s'accrocher a la ceinture (lampe, carte...).
		bool FitsBelt = false;

		// Ressort
		double SpringRate = 0.0;     // N/m
		double LiftM = 0.0;          // hauteur ajoutee a la caisse
		// Amortisseur
		double DampingRate = 0.0;    // N.s/m
		// Roue
		double RadiusM = 0.0;
		double WidthM = 0.0;
		double Grip = 1.0;

		// Bloc moteur
		int Cylinders = 0;
		double DisplacementL = 0.0;
		double MaxRpm = 0.0;
		double Inertia = 0.0;
		// Bloc et pistons : diametre du cylindre en mm. Il doit correspondre.
		int Bore = 0;
		// Culasse : identifiant du bloc sur lequel elle se monte. Vide = universel.
		std::string Fits;
		// Pistons
		double Quality = 1.0;         // rendement par rapport a l'origine
		double MaxPressureBar = 0.0;  // au-dela, le piston s'abime
		// Admission et echappement : litres d'air par seconde
		double FlowLps = 0.0;
		// Turbo
		double BoostBar = 0.0;
		double SpoolLps = 0.0;        // debit necessaire pour souffler a fond
		// Radiateur
		double Cooling = 1.0;
	};

	// Un exemplaire concret d'un objet, avec son etat.
	struct Item
	{
		std::uint32_t Uid = 0;
		const ItemSpec* Spec = nullptr;
		double Condition = 1.0;      // 1 = neuf, 0 = hors service
		bool Punctured = false;      // roues uniquement

		bool IsValid() const { return Spec != nullptr; }
	};

	// Catalogue de depart : la jeep et ce qu'on peut trouver autour.
	OFFROADSIM_API const std::vector<ItemSpec>& Catalogue();
	OFFROADSIM_API const ItemSpec* FindSpec(const std::string& Id);
	OFFROADSIM_API Item MakeItem(const std::string& Id, double Condition = 1.0);
	// Ce numero sert deja, dans une partie relue ou chez un autre joueur : les nouveaux objets prendront plus haut.
	OFFROADSIM_API void KeepUid(std::uint32_t Used);
}
