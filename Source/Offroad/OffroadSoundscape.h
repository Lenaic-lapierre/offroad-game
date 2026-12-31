#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/Jeep.h"
#include "OffroadSim/Sound.h"

#include <atomic>
#include <memory>

#include "OffroadSoundscape.generated.h"

class AOffroadCharacter;
class AOffroadGarage;
class AOffroadJeepPawn;
class AOffroadTerrain;

// Ce que le jeu envoie au calcul du son, qui tourne dans son propre fil.
struct FOffroadSoundFeed
{
	struct FEvent { offroad::Hit Kind = offroad::Hit::Thump; float Volume = 1.0f, Pan = 0.0f; };

	FCriticalSection Lock;
	offroad::SoundState State;
	TArray<FEvent> Events;
	std::shared_ptr<const offroad::SoundBank> Bank;
	uint32 Seed = 1;
	bool bNewBank = false;

	// Mesures, pour les essais.
	std::atomic<int64> Frames{ 0 };
	std::atomic<double> Energy{ 0.0 };
	std::atomic<double> Peak{ 0.0 };
	std::atomic<double> WorkS{ 0.0 };
	std::atomic<float> Activity[offroad::FaderCount]{};
};

UCLASS()
class UOffroadSynth : public USynthComponent
{
	GENERATED_BODY()

public:
	TSharedPtr<FOffroadSoundFeed, ESPMode::ThreadSafe> Feed;

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& InParams) override;
};

// Les oreilles du joueur : decrit au melangeur ce qui se passe autour de la camera.
UCLASS()
class AOffroadSoundscape : public AActor
{
	GENERATED_BODY()

public:
	AOffroadSoundscape();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep, AOffroadGarage* InGarage) { Terrain = InTerrain; Jeep = InJeep; Garage = InGarage; }
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void SetPlayer(AOffroadCharacter* InPlayer) { Player = InPlayer; }

	// Les curseurs du panneau de reglages. Ils s'enregistrent tout seuls.
	const offroad::SoundLevels& GetLevels() const { return Levels; }
	void SetLevel(offroad::Fader Which, float Gain);
	void ResetLevels();
	bool HasUnsavedLevels() const { return SaveIn > 0.0; }
	float ActivityOf(offroad::Fader Which) const { return Feed->Activity[static_cast<int32>(Which)].load(); }
	// Ecouter un son seul quelques secondes. Une deuxieme fois : arreter.
	void Preview(offroad::Fader Which);
	offroad::Fader GetPreview() const { return PreviewLeft > 0.0 ? Previewed : offroad::Fader::Count; }
	static FString LevelsFile();

	static AOffroadSoundscape* Get(const UWorld* World);
	// Un bruit bref, a un endroit du monde.
	static void PlayAt(const UWorld* World, offroad::Hit Kind, const FVector& Where, double Volume = 1.0);
	void Play(offroad::Hit Kind, const FVector& Where, double Volume);

	// Pour les essais : volume moyen depuis le dernier appel, en dB, et nombre de bruits joues.
	double TakeLoudnessDb();
	int32 PlayedCount(offroad::Hit Kind) const { return Played[static_cast<int32>(Kind)]; }
	const FOffroadSoundFeed& GetFeed() const { return *Feed; }
	bool HasRecordings() const { return bBankReady; }

private:
	void Listen();
	void HearJeep(offroad::SoundState& State, bool bAboard, bool bInside);
	void HearNature(offroad::SoundState& State);
	void HearSteps(const AOffroadCharacter* Who);
	void LoadLevels();
	void SaveLevels();

	UPROPERTY()
	TObjectPtr<UOffroadSynth> Synth;
	UPROPERTY()
	TObjectPtr<AOffroadTerrain> Terrain;
	UPROPERTY()
	TObjectPtr<AOffroadJeepPawn> Jeep;
	UPROPERTY()
	TObjectPtr<AOffroadGarage> Garage;
	UPROPERTY()
	TObjectPtr<AOffroadCharacter> Player;

	TSharedPtr<FOffroadSoundFeed, ESPMode::ThreadSafe> Feed;
	std::atomic<bool> bBankReady{ false };
	FVector Ear = FVector::ZeroVector;
	FVector EarRight = FVector::RightVector;
	double PanOf(const FVector& Where) const;

	int32 LastGear = 1;
	bool bLastLow = false, bLastRear = false, bLastBrake = false, bLastHood = false, bWatching = false;
	bool bWheelWet[offroad::WheelCount] = {};
	double SplashPause = 0.0;
	offroad::SoundLevels Levels;
	double SaveIn = 0.0;          // secondes avant l'ecriture du fichier
	offroad::Fader Previewed = offroad::Fader::Count;
	double PreviewLeft = 0.0, PreviewHit = 0.0;
	struct FFeet { FVector Last = FVector::ZeroVector; double Stride = 0.0; };
	TMap<TWeakObjectPtr<const AOffroadCharacter>, FFeet> Walkers;
	double Opening = 0.0;         // le son monte en douceur au lancement
	int32 Played[static_cast<int32>(offroad::Hit::Count)] = {};
	int64 SeenFrames = 0;
	double SeenEnergy = 0.0;
};
