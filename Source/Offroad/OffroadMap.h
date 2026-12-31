#pragma once

#include "CoreMinimal.h"
#include "OffroadSim/World.h"

class UTexture2D;
enum class EGround : uint8;

// La carte preparee d'avance (dossier Monde) : relief, pistes, lacs, et l'image des couleurs vues de loin.
namespace OffroadMap
{
	// A appeler avant de construire le monde.
	void Load();
	inline const offroad::World& World() { return offroad::World::Get(); }

	// Couleur de la photo aerienne, en lumiere lineaire. Faux sans image.
	bool PhotoAt(double X, double Y, FLinearColor& Color);
	// Couleur du sol vu de pres : la matiere, nuancee par la photo.
	FLinearColor ColorAt(double X, double Y);
	FLinearColor ColorOf(EGround Ground);

	// Images pour dessiner le lointain. Rien si la carte manque.
	UTexture2D* MakeColors(UObject* Owner);
	UTexture2D* MakeNormals(UObject* Owner);
	UTexture2D* MakeOuterColors(UObject* Owner);
	UTexture2D* MakeOuterNormals(UObject* Owner);
	// Pour les styles sans photo. Rouge : pierrier, vert : roche, bleu : neige, transparence : foret.
	UTexture2D* MakeCover(UObject* Owner);
	UTexture2D* MakeOuterCover(UObject* Owner);
	// La place des pistes, pour les voir de loin.
	UTexture2D* MakeWays(UObject* Owner);
	// Part de piste ici, de 0 a 1, et sa boue.
	// bFine : avec les ornieres et l'herbe du milieu, trop etroites pour les cartes a 1 m et plus.
	FVector2f WayAt(double X, double Y, bool bFine = false);
	// Sentier de foret : 1 la ou le chemin est en terre noire plutot qu'en cailloux, et le sous-bois brun autour.
	double EarthAt(double X, double Y);
	// Part d'herbe au milieu d'une piste abimee, de 0 a 1.
	double MiddleGrass(double X, double Y, const offroad::TrailSpot& Piste);

	// Les lieux ou le panneau peut envoyer la jeep.
	// Les cours d'eau vus de loin : la part de chaque point de 4 m sous l'eau courante.
	UTexture2D* MakeStreams(UObject* Owner);
	// Pour la brume, un point tous les 64 m : l'altitude du fond de la vallee, la part de vallee ou d'eau, l'altitude du sol, la foret.
	UTexture2D* MakeMist(UObject* Owner);
	constexpr double MistStepM = 64.0, MistLowM = -400.0, MistSpanM = 4600.0;
	constexpr int32 MistX = 640, MistY = 522;
	struct FPlace { const TCHAR* Name; double X, Y; float Yaw; };
	TConstArrayView<FPlace> Places();
	// Un endroit plat et degage au bord d'une piste. Numeros des pistes : Tools/WorldPrep.cpp. Share : 0 au depart, 1 a l'arrivee.
	FVector2D Beside(int32 Piste, double Share);
}
