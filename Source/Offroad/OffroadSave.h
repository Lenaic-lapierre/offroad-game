#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/Save.h"
#include "Tasks/Task.h"
#include "OffroadSave.generated.h"

class AOffroadCharacter;
class AOffroadGameState;

// La partie enregistree : jeep, objets, traces, atelier, temps qu'il fait et joueur, dans Partie/partie.sav.
// Seulement quand un joueur le demande, touche E, a un drapeau (AOffroadAlp). Rien d'automatique :
// quitter fait reprendre au dernier drapeau touche. Jamais chez un invite : la partie est celle de l'hote.
UCLASS(NotBlueprintable)
class AOffroadSave : public AActor
{
	GENERATED_BODY()

public:
	AOffroadSave();
	static AOffroadSave* Get(const UWorld* World);
	// Pas pendant les essais, sauf s'ils donnent leur propre dossier : -OffroadPartie=...
	static bool IsWanted();
	// Vrai si une partie enregistree a repris.
	bool Begin(AOffroadGameState* InValley, AOffroadCharacter* InMe);
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Quelqu'un touche ce drapeau. Le jeu continue pendant l'enregistrement.
	void Ask(int32 Flag, AOffroadCharacter* Who);
	// Tout de suite, en une seule image : pour les essais, et si on quitte pendant un enregistrement.
	void SaveNow();
	// Une partie neuve. L'ancienne est gardee a cote.
	void StartOver();
	FString Describe() const;

	// Ce que contient la partie en ce moment : les essais comparent avant et apres.
	struct FMark
	{
		struct FThing { uint32 Uid = 0; FString What; FVector At = FVector::ZeroVector; double Condition = 1.0; };
		TArray<FThing> Things;   // au sol, puis sur moi
		TArray<uint8> Paint;     // la couleur de chaque piece de la jeep
		uint64 Layout = 0, Ground = 0;
		int32 Tiles = 0, Held = 0;
		double DepthM = 0.0, Water = 0.0, Pools = 0.0, JeepYaw = 0.0, Hour = 0.0;
		bool bLamps = false;
		FVector Jeep = FVector::ZeroVector, Me = FVector::ZeroVector;
		void Archive(FArchive& Ar);
		// Vide si tout est pareil. bExact : le sol au bit pres.
		FString Differs(const FMark& Other, bool bExact) const;
	};
	FMark Look() const;
	bool IsBusy() const { return bAsked || bCopying || Writing.IsValid(); }
	const FString& GetFolder() const { return Folder; }
	static FString FileIn(const FString& Folder);
	double WorstCopyMs = 0.0;

private:
	struct FPacked { offroad::SaveFile File; std::vector<offroad::GroundCopy::Piece> Ground; double Clock = 0.0; FString Folder; };
	TSharedRef<FPacked> Pack() const;
	static bool WriteFile(FPacked& Packed);
	static bool ReadFile(const FString& Path, offroad::SaveFile& Out);
	enum class ERestore : uint8 { Done, Unreadable, Half };
	ERestore Restore(const offroad::SaveFile& File);
	void MoveHome(const FVector& Shift);
	void OnClosing(UWorld* World);
	void Restart();

	UPROPERTY()
	TObjectPtr<AOffroadGameState> Valley;
	UPROPERTY()
	TObjectPtr<AOffroadCharacter> Me;
	FString Folder;
	offroad::GroundCopy Copy;
	bool bAsked = false, bCopying = false, bClosed = false, bFailed = false;
	int32 PackedAlp = 0;          // le drapeau touche
	TWeakObjectPtr<AOffroadCharacter> Asker;
	FString LastPlace;            // le dernier enregistrement
	FDateTime LastWhen = FDateTime(0);
	UE::Tasks::TTask<bool> Writing;
	FDelegateHandle Closing;
};
