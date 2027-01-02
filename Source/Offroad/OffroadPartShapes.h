#pragma once

#include "CoreMinimal.h"
#include "OffroadSim/EngineBuild.h"

class UStaticMesh;
class UStaticMeshComponent;

// Le dessin des pieces mecaniques : moteurs, boites, ponts, ressorts, freins, pneus, chaines.
// Chaque piece est un seul maillage. La matiere de chaque morceau est un numero ecrit dans les points (voir PIECE dans Tools/make_styles.py),
// la rouille et la salete viennent de l'etat de l'exemplaire.
namespace OffroadPartShapes
{
	// Mounted : a sa place dans la jeep ou sur le moteur. Loose : posee seule.
	enum class EPose : uint8 { Mounted, Loose };

	// Cette sorte d'objet a un vrai dessin. Les outils et les planches, non.
	bool Draws(const offroad::ItemSpec& Spec);

	struct FShape
	{
		UStaticMesh* Mesh = nullptr;      // rien quand le jeu tourne sans image
		FTransform Rest;                  // pour la poser au sol : a plat, le dessous a zero, centree
		FVector Size = FVector::ZeroVector;   // une fois posee, en cm
		FBox Around{ ForceInit };         // telle que dessinee, avant de la poser
	};
	// Fabriquee a la premiere demande, puis gardee. Left : pour une roue, le cote gauche de la jeep.
	const FShape& Of(const offroad::ItemSpec& Spec, double Condition, EPose Pose, bool bLeft = false);
	bool IsReady(const offroad::ItemSpec& Spec, double Condition, EPose Pose, bool bLeft = false);

	// Ajoute la piece sous Parent. La place est celle du dessin : pour la poser au sol, passer Of(...).Rest.
	UStaticMeshComponent* Add(AActor* Owner, USceneComponent* Parent, const offroad::ItemSpec& Spec, double Condition, EPose Pose, const FTransform& Where = FTransform::Identity, bool bLeft = false);
	void SetWear(UStaticMeshComponent* Mesh, double Condition);

	// Un moteur tel qu'il est : ce qui manque ne se voit pas. Le milieu du bloc est a l'origine, l'avant vers +X.
	void AddEngine(AActor* Owner, USceneComponent* Parent, const offroad::EngineBuild& Motor, TArray<TObjectPtr<UStaticMeshComponent>>& Out, double* Top = nullptr);
	// Change quand une piece du moteur change ou s'use pour de bon : il faut alors le redessiner.
	uint32 EngineLook(const offroad::EngineBuild& Motor);
	// Longueur du bloc, en cm.
	double EngineLength(const offroad::ItemSpec& Block);
	// Ou est chaque piston dans ce dessin, pour le viser.
	FVector PistonSpot(const offroad::ItemSpec& Block, int32 Cylinder);
	FVector EngineSpot(const offroad::ItemSpec& Block, offroad::EngineSlot Where);
	// Une chaine dessinee pour la roue d'origine, a l'echelle de cette roue.
	FVector ChainScale(const offroad::ItemSpec& Wheel);
}
