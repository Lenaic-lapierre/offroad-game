#pragma once

#include "OffroadSim/Jeep.h"
#include "OffroadSim/Soil.h"

// Ce que les roues soulevent et ce que le moteur fume. Des quantites seulement : le dessin est dans OffroadSpray.
// Rien ne passe par le reseau : chaque joueur le recalcule d'apres la jeep qu'il voit.
namespace offroad
{
	struct WheelTouch
	{
		GroundKind Ground = GroundKind::Earth;
		double Bare = 1.0;        // 1 : piste ou terre nue, 0 : pre, l'herbe tient la terre
		double Woods = 0.0;       // 1 : sentier de foret, terre noire et fraiche
		double Moisture = 0.18;
		double Rain = 0.0;        // la pluie colle la poussiere bien avant de mouiller la terre
		double WaterM = 0.0;
		double SpeedMs = 0.0;     // avec son signe
		double SlipMs = 0.0;      // la gomme par rapport au sol
	};

	struct OFFROADSIM_API WheelSpray
	{
		double Dust = 0.0;        // epaisseur du nuage, 0 a 1
		double Powder = 0.0;      // neige soulevee, 0 a 1
		double Mist = 0.0;        // brouillard d'eau, 0 a 1
		double Stones = 0.0;      // par seconde
		double Clods = 0.0;       // mottes de terre seche, par seconde
		double Mud = 0.0;         // paquets de boue, par seconde
		double Lumps = 0.0;       // paquets de neige, par seconde
		double Drops = 0.0;       // gouttes, par seconde

		static WheelSpray Of(const WheelTouch& Touch);
	};

	// Sur le terrain, pas de pourcentage : la couleur de la fumee dit ce qui ne va pas.
	struct OFFROADSIM_API EngineSmoke
	{
		double Flow = 0.0;        // gaz qui sortent, 0 au ralenti eteint, 1 a fond
		double Vapor = 0.0;       // blanche et breve : moteur froid
		double Black = 0.0;       // noire : le moteur force, ou il manque d'air
		double Blue = 0.0;        // bleue : il brule de l'huile, pistons ou cylindres uses
		double White = 0.0;       // blanche, epaisse, qui dure : la culasse laisse passer l'eau
		double Steam = 0.0;       // vapeur au capot : il surchauffe
		bool HasPipe = true;      // sans echappement, tout sort sous le moteur

		double Thickness() const { return Vapor + Black + Blue + White; }
		static EngineSmoke Of(const Jeep& Car, const Controls& Input);
	};
}
