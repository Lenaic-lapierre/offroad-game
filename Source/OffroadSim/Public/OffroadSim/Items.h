#pragma once

#include <array>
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
		Wheel,
		Brake,
		Chain
	};

	// Les sols que distinguent les pneus et les chaines. La terre va de seche a boueuse, le rocher de sec a mouille.
	enum class Footing : std::uint8_t { Rock, WetRock, Gravel, Earth, Mud, Sand, Snow, Wood, Count };
	constexpr int FootingCount = static_cast<int>(Footing::Count);
	OFFROADSIM_API const char* FootingName(Footing Where);

	// Fiche d'un type d'objet. Les valeurs de reglage inutiles a un type restent a zero.
	struct ItemSpec
	{
		std::string Id;
		std::string Name;
		ItemKind Kind = ItemKind::Misc;

		// Place prise dans une grille (sac, coffre, boite a gants), en cases.
		int GridW = 1;
		int GridH = 1;

		// Qualite de fabrication : 0 d'origine, 1 renforcee, 2 sport. L'etat de l'exemplaire, lui, est dans Item.
		int Grade = 0;
		// Resistance aux chocs et aux frottements, par rapport a l'origine.
		double Toughness = 1.0;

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
		// Roue : adherence sur chaque sol, par rapport au pneu d'origine. Chaine : la meme chose, une fois montee.
		std::array<double, FootingCount> Tread = { 1, 1, 1, 1, 1, 1, 1, 1 };

		// Bloc moteur
		int Cylinders = 0;
		double DisplacementL = 0.0;
		double MaxRpm = 0.0;
		double Inertia = 0.0;
		// Bloc et pistons : diametre du cylindre en mm. Il doit correspondre.
		int Bore = 0;
		int Banks = 1;               // 1 : en ligne, 2 : en V
		double BestRpm = 0.0;        // regime ou les cylindres se remplissent le mieux
		double SpreadRpm = 0.0;      // plus il est grand, plus le moteur est a l'aise loin de ce regime
		// Bloc : sa famille. Culasse : la famille de blocs sur laquelle elle se monte.
		std::string Fits;
		// Pistons
		double Quality = 1.0;         // rendement par rapport a l'origine
		double MaxPressureBar = 0.0;  // au-dela, le piston s'abime
		// Admission et echappement : litres d'air par seconde
		double FlowLps = 0.0;
		// Turbo
		double BoostBar = 0.0;
		double SpoolLps = 0.0;        // debit necessaire pour souffler a fond
		double LagS = 0.5;            // temps de reponse
		// Boite de vitesses
		std::vector<double> Ratios;
		double ReverseRatio = 0.0;
		double MaxTorqueNm = 0.0;     // au-dela, la boite s'abime
		// Boite de transfert
		double LowRatio = 0.0;
		// Pont : part de l'ecart entre les deux roues qu'un glissement limite retire, par milliseconde
		double SlipLimit = 0.0;
		// Frein
		double BrakeNm = 0.0;         // couple le plus fort, par roue
		double FadeC = 0.0;           // au-dela de cette temperature, il perd sa force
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

	// Usé, Bon ou Très bon : l'etat de l'exemplaire et la qualite de la piece, en un mot.
	OFFROADSIM_API const char* QualityLabel(const Item& Object);
	OFFROADSIM_API const char* QualityLabel(const ItemSpec& Spec, double Condition);
	// Ce que la piece change, en clair : deux ou trois lignes courtes. Vide pour un objet sans reglage.
	OFFROADSIM_API std::vector<std::string> StatLines(const ItemSpec& Spec);

	// Catalogue de depart : la jeep et ce qu'on peut trouver autour.
	OFFROADSIM_API const std::vector<ItemSpec>& Catalogue();
	OFFROADSIM_API const ItemSpec* FindSpec(const std::string& Id);
	OFFROADSIM_API Item MakeItem(const std::string& Id, double Condition = 1.0);
	// Ce numero sert deja, dans une partie relue ou chez un autre joueur : les nouveaux objets prendront plus haut.
	OFFROADSIM_API void KeepUid(std::uint32_t Used);
}
