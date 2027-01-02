#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "OffroadBodywork.h"
#include "OffroadPairTest.generated.h"

// Deux jeux sur le meme PC, comme deux amis : l'un ouvre sa partie, l'autre le rejoint, et ils conduisent
// chacun leur tour avec les vraies touches. Chacun note ce qu'il calcule et ce qu'il voit ;
// Tests/two-test.ps1 compare. Lancer avec -OffroadPair=hote et -OffroadPair=invite.
UCLASS()
class AOffroadPairTest : public AActor
{
	GENERATED_BODY()

public:
	AOffroadPairTest();
	void Begin(const FString& InSide);
	virtual void Tick(float DeltaSeconds) override;

private:
	void PlayHost();
	void PlayGuest();
	// Objets, coffre, toit, pieces, pont, cric, chaine : -OffroadPairThings.
	void PrepareThings();
	void ThingsHost();
	void ThingsGuest();
	void NoteThings();
	void LookAt(const FVector& Target);
	void StandBy(double X, double Y, const FVector& Target);   // repere de la jeep
	void GoTo(const char* Id);
	int32 ExhibitIndex() const;
	void ToExhibit();
	bool Holds(const class AOffroadCharacter* Who, const char* Id) const;
	bool OnGround(const char* Id) const;
	const FJeepPaint::FCoat& CoatOf(EPanel Panel) const;
	bool InTrunk(const char* Id) const;
	void Drag(const FVector2D& From, const FVector2D& To);
	// Vrai une seule fois, quand le temps partage depasse At.
	bool Once(double At);
	void Hold(const FKey& Which, bool bDown);
	void Tap(const FKey& Which);
	void Drive(double SpeedMs);
	void Brake();
	void StandAtDoor(uint8 Seat);
	void LookAtHandle();
	void Walk();
	// Le trajet de l'essai : la piste de depart, ou celle du glacier de Zinal (-OffroadPairFar). X en metres, comme dans la vallee de depart.
	FVector2D RouteAt(double X, double Aside = 0.0) const;
	double RouteX() const;
	void FindFar();
	void Check(bool bOk, const TCHAR* What);
	int32 Raised() const;
	int32 RaisedByMe = 0;
	void Shot(const TCHAR* Name);
	class AOffroadCharacter* Friend() const;
	void NotePlaces();
	void Finish();

	FString Side;
	TArray<FString> Trace;
	TSet<FKey> Down;
	FKey Tapped;
	double Linked = -1.0;     // horloge commune aux deux jeux, depuis que l'autre est la
	double Began = 0.0;
	FString ClockFile;
	double Before = -1.0;
	double Waited = 0.0;
	int32 FarTrail = -1;
	double FarFrom = 0.0;
	double Driven = 0.0;      // metres
	FVector LastPlace = FVector::ZeroVector;
	double WorstFrame = 0.0;
	double Frames = 0.0, FrameSum = 0.0;
	double TapPause = 0.0;
	int32 Failed = 0;
	bool bPlaced = false;
	bool bAsked = false;
	bool bDone = false;
	bool bLeaves = false;     // l'invite quitte la partie pendant qu'il conduit
	bool bCloses = false;     // l'hote ferme la partie pendant que l'invite conduit
	bool bImages = false;
	bool bThings = false;
	bool bWon = false;
};
