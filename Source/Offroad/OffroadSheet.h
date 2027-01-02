#pragma once

#include "CoreMinimal.h"
#include "OffroadMesh.h"

// Les outils du tolier : plaques decoupees, toles pliees, tubes, pieces tournees. Tout est en cm.
// La couleur rouge des points vaut 1 sur les aretes : c'est la que la peinture s'ecaille en premier.
namespace OffroadSheet
{
	// Un coin du dessin. Round : rayon de l'arrondi. bFlush : le bord qui part d'ici continue dans une autre tole, ni arrondi ni tranche.
	struct FCorner
	{
		float U = 0.0f, V = 0.0f, Round = 0.0f;
		bool bFlush = false;
	};
	using FOutline = TArray<FCorner>;

	// Le plan ou l'on dessine : U et V dans le plan, W vers l'exterieur.
	struct FPlan
	{
		FVector3f O = FVector3f::ZeroVector, U = FVector3f(1, 0, 0), V = FVector3f(0, 0, 1), W = FVector3f(0, 1, 0);
		FVector3f At(float InU, float InV, float InW) const { return O + U * InU + V * InV + W * InW; }
		FVector3f Along(float InU, float InV, float InW) const { return (U * InU + V * InV + W * InW).GetSafeNormal(); }
	};

	FOutline Circle(float U, float V, float R, int32 Sides = 32);
	FOutline Oblong(float U, float V, float Wide, float Tall, float Round);

	// Une plaque decoupee, entre W0 et W1, avec ses trous. Bevel : arrondi des aretes. bBothSides : arrondie aussi derriere.
	void Plate(FOffroadMesh& M, const FPlan& Plan, const FOutline& Outline, const TArray<FOutline>& Holes, float W0, float W1, float Bevel, bool bBothSides = false);

	// Une ligne brisee dont les coins sont arrondis. Turns : le nombre de facettes par coin, pour des profils qui doivent se relier.
	TArray<FVector2f> Bend(const FOutline& Line, int32 Turns = 0);

	// Une tole : une grille de points, Rows lignes de Columns points. Inside : un point du cote interieur.
	void Skin(FOffroadMesh& M, const TArray<FVector3f>& Grid, int32 Rows, int32 Columns, const FVector3f& Inside, float Thick);

	void Tube(FOffroadMesh& M, const TArray<FVector3f>& Path, float Radius, int32 Sides = 10, bool bClosed = false);

	// Une piece tournee autour de Axis. Profile : rayon, puis hauteur ; en montant, l'exterieur est du cote des grands rayons.
	void Lathe(FOffroadMesh& M, const FVector3f& Center, const FVector3f& Axis, const TArray<FVector2f>& Profile, int32 Sides = 32);

	void Box(FOffroadMesh& M, const FVector3f& Center, const FVector3f& Size, float Round = 0.0f, const FRotator3f& Turn = FRotator3f::ZeroRotator);

	// La meme piece, de l'autre cote de la jeep.
	FOffroadMesh Mirrored(const FOffroadMesh& M);
	void AddBoth(FOffroadMesh& M, const FOffroadMesh& Right);
}
