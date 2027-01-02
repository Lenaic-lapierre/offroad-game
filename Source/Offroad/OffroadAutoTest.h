#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/Link.h"
#include "OffroadAutoTest.generated.h"

class AOffroadCharacter;
class AOffroadGarage;
class AOffroadJeepPawn;

// Joue toute seule et note le resultat dans le journal.
// Lancer le jeu avec -OffroadTest. Les captures vont dans Saved/Screenshots.
UCLASS()
class AOffroadAutoTest : public AActor
{
	GENERATED_BODY()

public:
	AOffroadAutoTest();
	virtual void Tick(float DeltaSeconds) override;
	// Part : quete, garage, boue, montee, virage, commandes, sol, gue, paysage, son, bloc, reglages, relais, inviter, planche, voyage, vol, partie, reprise, ancienne, style, depart. Vide : tout, a la suite.
	void Begin(AOffroadCharacter* InPlayer, AOffroadJeepPawn* InJeep, AOffroadGarage* InGarage, const FString& Part);

private:
	// Vrai quand l'etape est terminee.
	bool RunStep(float DeltaSeconds);
	void Check(bool bOk, const FString& What);
	void Shot(const TCHAR* Name);
	bool DriveTo(const FVector2D& TargetM, double SpeedMs, double Tolerance);
	void Stop();
	// Appuie sur une vraie touche du clavier.
	void Key(const FKey& Which, bool bDown = true, bool bUp = true);
	void LookAt(const FVector& Target);
	bool WorkSlot(int32 Slot);
	void FullDrive();
	double Follow(int32 Piste, double SpeedMs);
	// Profondeur moyenne des deux traces, a cette distance derriere la jeep.
	double TrackBehind(double BackCm) const;
	bool PickById(const char* Id);
	bool MountOnStand(const char* Id, int32 Kind, int32 Index);
	// Un vrai clic de souris dans l'interface.
	void ClickOn(const TSharedRef<class SWidget>& Widget, const FVector2f& Where);
	bool ClickText(const TCHAR* Text);
	// Ecrit au clavier, dans ce qui a la main.
	void Type(const TCHAR* Text);
	void StandAt(const FVector& Location, const FVector& LookTarget);
	// L'essai de la sauvegarde traverse plusieurs mondes, et un deuxieme lancement du jeu : son etape est notee a cote de la partie.
	int32 ReadStage() const;
	void WriteStage(int32 Stage) const;
	void CompareSaved(bool bExact);
	bool RunSave();
	bool RunStyle();
	bool RunStart();
	bool RunTrack(float DeltaSeconds, int32 Kind);   // 0 : les pistes, 1 : les sentiers, 2 : la route en beton
	bool RunSpray(float DeltaSeconds);
	bool RunRolls(float DeltaSeconds);
	bool RunPools(float DeltaSeconds);
	bool RunBisses(float DeltaSeconds);
	bool RunNight();
	bool RunMist();
	bool RunStreams();
	bool RunPortraits();
	bool RunBodywork(float DeltaSeconds);
	bool RunPaint();
	bool RunParts();
	bool ShootParts();
	static offroad::Jeep MakeSport();
	double LookForPools(bool bForest, double FromM, double ToM, FVector2D& Best);
	static bool FindMeadow(const FVector2D& Near, double LongM, FVector2D& From, FVector2D& Way);
	FVector2D FieldFrom = FVector2D::ZeroVector, FieldWay = FVector2D(1, 0);
	struct FTrackLog
	{
		double Before[offroad::SlotCount] = {};
		double Start = 0.0, RollRate = 0.0, PitchRate = 0.0, Roll = 0.0, Head = 0.0, HeadMost = 0.0, Speed = 0.0, Strut = 0.0, StrutSquare = 0.0, Low = 1.0, Off = 0.0, Grade = 0.0;
		int32 Count = 0, Hung = 0, Clunks = 0;
		FRotator Last = FRotator::ZeroRotator;
	};
	FTrackLog Ride;
	double SmoothRoll = 0.0, WornRoll = 0.0;
	void CountSeen(int32& Left, int32& Right, int32& Under, int32& Engine, int32& Springs) const;
	// Une pente reguliere en herbe, la plus proche.
	static FVector2D FindSlope(const FVector2D& Near, double LeastDeg, double MostDeg);
	bool RunFlight(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<AOffroadCharacter> Player;
	UPROPERTY()
	TObjectPtr<AOffroadJeepPawn> Jeep;
	UPROPERTY()
	TObjectPtr<AOffroadGarage> Garage;
	UPROPERTY()
	TObjectPtr<class AOffroadTerrain> Terrain;

	int32 Step = 0;
	int32 LastStep = 9;
	double StepTime = 0.0;
	int32 Point = 0;
	int32 Sub = 0;
	int32 Failures = 0;
	double Mark = 0.0;
	double WorstTilt = 0.0;
	double TurnYaw = 0.0;
	double TurnMeters = 0.0;
	double Noted = 0.0;
	offroad::JeepMove Handed;
	offroad::Bytes HandedState;
	UPROPERTY()
	TObjectPtr<class AOffroadSave> Save;
	double Lowest = 0.0;
	FVector2D Spot = FVector2D::ZeroVector;
};
