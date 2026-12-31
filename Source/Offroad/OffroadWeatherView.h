#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/Daylight.h"
#include "OffroadSim/Weather.h"
#include "OffroadWeatherView.generated.h"

class AOffroadForest;
class AOffroadScree;
class AOffroadGarage;
class AOffroadHorizon;
class AOffroadWaters;
class AOffroadJeepPawn;
class AOffroadTerrain;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

// Les reglages du ciel que la pluie change.
USTRUCT()
struct FOffroadSky
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Moon;
	UPROPERTY()
	TObjectPtr<class USkyLightComponent> Ambient;
	UPROPERTY()
	TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY()
	TObjectPtr<class USkyAtmosphereComponent> Air;
	UPROPERTY()
	TObjectPtr<class UVolumetricCloudComponent> Clouds;
	UPROPERTY()
	TObjectPtr<class APostProcessVolume> Picture;
};

// Le temps qu'il fait et l'heure qu'il est : pluie, ciel gris, soleil, lune et etoiles.
UCLASS()
class AOffroadWeatherView : public AActor
{
	GENERATED_BODY()

public:
	AOffroadWeatherView();
	virtual void Tick(float DeltaSeconds) override;
	void Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep, AOffroadGarage* InGarage,
		const FOffroadSky& InSky);

	AOffroadHorizon* GetHorizon() const { return Horizon; }
	AOffroadForest* GetForest() const { return Forest; }
	AOffroadScree* GetScree() const { return Scree; }
	AOffroadWaters* GetWaters() const { return Waters; }
	const offroad::Mist& GetMist() const { return Mist; }

private:
	void UpdateSky(double NewGloom, double NewHour);
	void UpdateRain(double Time);
	void SetExposure();
	void UpdateMist(const offroad::Heaven& Sun, const offroad::Heaven& Moon, double Moonlight, double Grey);

	static constexpr int32 MaxRain = 600;

	UPROPERTY()
	TObjectPtr<AOffroadTerrain> Terrain;
	UPROPERTY()
	TObjectPtr<AOffroadJeepPawn> Jeep;
	UPROPERTY()
	TObjectPtr<AOffroadGarage> Garage;
	UPROPERTY()
	FOffroadSky Look;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
	UPROPERTY()
	TObjectPtr<class AOffroadHorizon> Horizon;
	double Gloom = 0.0;           // ciel couvert, 0 a 1
	double Hour = 12.0, Night = 0.0;
	UPROPERTY()
	TObjectPtr<class AOffroadWaters> Waters;
	UPROPERTY()
	TObjectPtr<class AOffroadForest> Forest;
	UPROPERTY()
	TObjectPtr<class AOffroadScree> Scree;
	// Le ciel peint du style cartoon. Dans le style realiste, il ne sert que la nuit : l'atmosphere d'Unreal, plus la lune et les etoiles.
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Dome;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DomeLook;
	// La brume des vallees et des forets : un calcul sur toute l'image, d'apres la carte du fond des vallees.
	UPROPERTY()
	TObjectPtr<class UTexture2D> MistMap;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MistLook;
	int32 MistSlot = INDEX_NONE;
	double MistWater = -1.0;      // l'eau du sol au dernier calcul
	offroad::Mist Mist;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> RainMesh;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RainLook;

	TArray<FVector> RainSeeds;
	TArray<FTransform> Places;
	bool bRainShown = false, bWindowsLit = false;
};
