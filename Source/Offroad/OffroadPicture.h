#pragma once

struct FPostProcessSettings;

// Le developpement de l'image, comme une photo retouchee : lumieres chaudes, ombres un peu bleues, details releves, coins assombris.
namespace OffroadPicture
{
	// A la creation du monde.
	void Prepare(FPostProcessSettings& Look);
	// Selon le temps, 0 grand soleil a 1 pluie, et l'heure, 0 jour a 1 nuit.
	void Set(FPostProcessSettings& Look, double Gloom, double Night);
}
