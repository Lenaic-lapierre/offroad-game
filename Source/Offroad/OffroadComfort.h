#pragma once

#include "CoreMinimal.h"

// Les reglages de confort du joueur, gardes dans Reglages/confort.txt. Chacun a les siens : rien ne passe par le reseau.
namespace OffroadComfort
{
	// Mouvement de la tete au volant : 0 = camera fixe, 1 = normal, 1,5 = tres vivant.
	constexpr float MostHeadMotion = 1.5f;
	float HeadMotion();
	void SetHeadMotion(float Much);
	// Poussiere et fumees : 0 = aucune, 1 = normal, 1,5 = epaisses. Moins : la route se voit mieux, et un petit PC respire.
	constexpr float MostSpray = 1.5f;
	float Spray();
	void SetSpray(float Much);
	// Le volant, au clavier : 1 = normal, 0,25 = tres doux, 2 = tres vif.
	constexpr float LeastSteering = 0.25f, MostSteering = 2.0f;
	float Steering();
	void SetSteering(float Much);
	// Le dossier des reglages : celui du joueur, ou pendant un essai automatique un dossier a part, un par essai.
	FString Folder();
	// Ecrit le fichier s'il a change.
	void Save();
}
