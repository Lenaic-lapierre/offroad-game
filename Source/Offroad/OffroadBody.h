#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "OffroadBody.generated.h"

// Un bonhomme fait de formes simples, comme la jeep. Il marche, s'assoit et tourne la tete.
// Son origine est le bas du dos.
UCLASS()
class UOffroadBody : public USceneComponent
{
	GENERATED_BODY()

public:
	void Build(const FLinearColor& Jacket);
	bool IsBuilt() const { return Hat != nullptr; }
	void Paint(const FLinearColor& Jacket);
	USceneComponent* GetChest() const { return Chest; }

	struct FPose
	{
		double SpeedMs = 0.0;       // vers l'avant du corps
		double HeadYaw = 0.0;       // par rapport au corps
		double HeadPitch = 0.0;
		bool bSeated = false;
		bool bDriving = false;      // les mains au volant
		double SteerDeg = 0.0;
		bool bInAir = false;
		bool bCarrying = false;     // les bras devant
	};
	void Pose(const FPose& Now, float DeltaSeconds);

	static constexpr double StandingCm = 92.0;   // du sol au bas du dos

private:
	struct FLimb { TObjectPtr<USceneComponent> Upper; TObjectPtr<USceneComponent> Lower; };
	USceneComponent* Joint(USceneComponent* Parent, const FVector& Place);
	static void Bend(const FLimb& Limb, double& Upper, double& Lower, double WantUpper, double WantLower, double Out, float DeltaSeconds);

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Joints;
	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> Clothes;
	UPROPERTY()
	TObjectPtr<USceneComponent> Chest;
	UPROPERTY()
	TObjectPtr<USceneComponent> Neck;
	UPROPERTY()
	TObjectPtr<USceneComponent> Hat;
	FLimb Legs[2], Arms[2];
	double LegUpper[2] = {}, LegLower[2] = {}, ArmUpper[2] = {}, ArmLower[2] = {};
	double Phase = 0.0;
	double Lean = 0.0;
};
