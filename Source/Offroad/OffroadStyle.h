#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class UStaticMesh;

// L'aspect du jeu, choisi au lancement : -OffroadStyle=photo, realiste ou cartoon.
// « Photo » colorie le sol avec les photos aeriennes. Les deux autres ne s'en servent plus :
// la carte dit ce qu'il y a a chaque endroit (herbe, pierrier, roche, neige, foret), le style dit a quoi ca ressemble.
enum class EOffroadStyle : uint8 { Photo, Real, Toon };
enum class EStuff : uint8 { Paint, Wood, Stone, Slate, Metal, Rubber, Glass, Cloth };

namespace OffroadStyle
{
	EOffroadStyle Now();
	inline bool IsPhoto() { return Now() == EOffroadStyle::Photo; }
	inline bool IsToon() { return Now() == EOffroadStyle::Toon; }
	inline bool IsReal() { return Now() == EOffroadStyle::Real; }
	// /Game/Styles/M_<nom>Reel ou M_<nom>Cartoon. Nul, avec une erreur dans le journal, s'il manque.
	UMaterialInterface* Material(const TCHAR* Name);
	// Herbe, arbres et cailloux apparaissent sans cesse autour de la jeep. Chaque fois, le moteur recalculait la carte 3D de l'eclairage
	// indirect : 6 ms par image, un tiers du temps. Ils gardent leurs ombres, mais n'entrent plus dans cette carte.
	void KeepOutOfLighting(UPrimitiveComponent* Mesh);
	// Un modele scanne de /Game/Decor.
	UStaticMesh* Scan(const TCHAR* Path);
	// Les cartes des sols, les memes pour le sol proche et le lointain. Gardees tant que le jeu tourne.
	void SetMaps(UMaterialInstanceDynamic* Material);
	// En quoi est fait un objet : bois, pierre, ardoise... Sans effet dans le style « photo ».
	void Dress(UPrimitiveComponent* Mesh, EStuff Stuff, const FLinearColor& Color);
	// Un objet qui brille de sa propre couleur : 0 = eteint.
	void Glow(UPrimitiveComponent* Mesh, float Strength);
	// Une fenetre : elle s'eclaire a la nuit tombee.
	void AddWindow(UPrimitiveComponent* Mesh);
	void LightWindows(const UWorld* World, double Night);
	// Un cube d'un metre aux aretes adoucies, pour un objet de cette taille.
	UStaticMesh* SoftCube(const FVector& SizeCm);
}
