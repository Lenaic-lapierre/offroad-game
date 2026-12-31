#pragma once

#include "OffroadSim/Items.h"

#include <vector>

namespace offroad
{
	// Ou l'eau reste quand il a plu. Sur une grille de hauteurs, chaque creux se remplit jusqu'au point le plus bas de son bord :
	// au-dela, l'eau s'en va. Une pente reguliere ne garde donc rien, un creux large et plat garde une grande flaque.
	struct PoolMap
	{
		static constexpr float Outside = 1.0e9f;   // pas de sol connu ici : l'eau s'echappe par la
		static constexpr float None = -1.0f;       // loin de toute flaque
		std::vector<float> Under;                  // de combien l'eau recouvre ce point, creux plein. Negatif : le sol depasse
		std::vector<float> Deep;                   // profondeur du creux entier, au plus bas

		// Heights : Wide x High metres, colonne par colonne. Least : les creux moins profonds ne comptent pas.
		OFFROADSIM_API void Fill(const std::vector<float>& Heights, int Wide, int High, int LeastNodes, double Least);
	};

	// De combien l'eau d'un creux a baisse. Pools : 1 juste apres la pluie, 0 quand tout est sec.
	// Les petites flaques partent les premieres. Le meme calcul est dans le dessin du sol (Tools/make_styles.py).
	inline double PoolDropM(double Deep, double Pools) { const double Gone = 1.0 - Pools; return Gone * (Deep + 0.03 * Gone); }
}
