#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "OffroadSim/Items.h"
#include "OffroadWeatherView.h"
#include "OffroadGameState.generated.h"

class AOffroadAlp;
class AOffroadGarage;
class AOffroadJeepPawn;
class AOffroadLink;
class AOffroadSoundscape;
class AOffroadTerrain;

// Construit la vallee d'essai : lumiere, terrain, garage, jeep, objets.
// Chaque jeu construit la sienne, pareille chez tous. AOffroadLink garde ensuite la jeep et le sol identiques.
UCLASS()
class AOffroadGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	void BuildValley();
	// bThings : aussi les objets. Chez un invite, ils arrivent de l'hote.
	void PlaceItems(bool bThings = true);
	// Pour une partie commencee avant que le garage soit a Vissoie : un objet reste sur l'ancien depart retrouve sa nouvelle place, ou la cour.
	void Rehome(const offroad::Item& Object, int32& Loose) const;

	UPROPERTY()
	TObjectPtr<AOffroadTerrain> Terrain;
	UPROPERTY()
	TObjectPtr<AOffroadJeepPawn> Jeep;
	UPROPERTY()
	TObjectPtr<AOffroadGarage> Garage;
	UPROPERTY()
	TObjectPtr<AOffroadSoundscape> Sound;
	UPROPERTY()
	TObjectPtr<AOffroadLink> Link;
	UPROPERTY()
	TObjectPtr<AOffroadAlp> Alps;

	const FOffroadSky& GetSky() const { return Sky; }

private:
	void LayFind(int32 Which, int32 Nth, const offroad::Item& Object) const;
	void BuildSky();

	UPROPERTY()
	FOffroadSky Sky;
};
