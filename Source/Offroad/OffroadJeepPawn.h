#pragma once

#include "CoreMinimal.h"

#include <atomic>

#include "GameFramework/Pawn.h"
#include "HAL/CriticalSection.h"
#include "HAL/ThreadSafeBool.h"
#include "Misc/ScopeLock.h"
#include "OffroadSim/Jeep.h"
#include "OffroadSim/Link.h"
#include "OffroadSim/Sound.h"
#include "OffroadSim/Spray.h"
#include "OffroadTerrain.h"
#include "OffroadJeepPawn.generated.h"

class AOffroadCharacter;
class UOffroadBodywork;
class UBoxComponent;
class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;

// La jeep dans le monde. Elle mesure le sol sous chaque roue, demande les forces
// au coeur de simulation (OffroadSim) et les applique au chassis.
UCLASS()
class AOffroadJeepPawn : public APawn
{
	GENERATED_BODY()

public:
	AOffroadJeepPawn();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void FeelGrain(int32 I, const FVector& Mount, const FQuat& Turn, const FVector& Up, double Radius, double Rest, double DeltaTime, const FHitResult (&Rays)[5], const bool (&bOnSoil)[5], double& Best, FHitResult& BestHit, bool& bHit);
	virtual void AsyncPhysicsTickActor(float DeltaTime, float SimTime) override;

	// Origine de l'acteur au-dessus du sol, jeep d'origine a l'arret.
	static constexpr double MountHeightCm = 79.0;

	// La simulation est lue par l'affichage et avancee par la physique : toujours verrouiller.
	mutable FCriticalSection SimLock;
	offroad::Jeep Sim;
	offroad::Controls Input;

	// A appeler apres tout changement de piece ou de chargement.
	void OnLoadChanged();
	// Chaque objet attache sur le toit, dans le repere de la jeep, en cm.
	struct FRoofLoad { uint32 Uid = 0; const offroad::ItemSpec* Spec = nullptr; FVector Center = FVector::ZeroVector, Half = FVector::ZeroVector; };
	TArray<FRoofLoad> RoofLoads() const;

	void SetTerrain(AOffroadTerrain* InTerrain) { Terrain = InTerrain; }
	// Nom du sol sous la roue la plus enfoncee, et enfoncement en metres.
	FString GroundName(double& SinkM) const;
	double GetWaterM() const;   // eau autour des roues
	const class UOffroadLamps* GetLamps() const { return Lamps; }
	void ToggleLamps();
	// L'heure sur le tableau de bord.
	double GetNight() const;
	FString GetHourText() const;

	// --- Places. Le conducteur peut etre un joueur de ce PC ou d'un autre.
	// Monter met le contact, descendre le coupe.
	void SetDriver(AOffroadCharacter* InDriver);
	void PlayDoor(uint8 Seat);                     // le bruit, et la portiere de cette place qui s'ouvre
	// Le joueur de ce PC est a bord : il voit depuis sa place, et ses touches vont a la jeep. Null : il descend.
	void SetRider(APlayerController* Who, uint8 Seat);
	APlayerController* GetRider() const { return Rider.Get(); }
	bool IsDrivenHere() const { return Rider.IsValid() && RiderSeat == 1; }
	uint8 GetRiderSeat() const { return Rider.IsValid() ? RiderSeat : 0; }
	// Ou s'assoit un corps : le bas du dos, dans le repere de la jeep. Un peu enfonce, pour tenir sous le toit.
	static FVector SeatPoint(uint8 Seat) { return FVector(-32.0, Seat == 2 ? 34.0 : -34.0, 14.0); }
	double GetSteerDeg() const { FScopeLock Lock(&SimLock); return SteerDeg; }
	struct FSoundEvent { offroad::Hit Kind = offroad::Hit::Thump; double Volume = 1.0; };
	TArray<FSoundEvent> TakeSounds();
	// Les bruits calcules ici, a faire entendre aux autres joueurs. Seulement si quelqu'un ecoute.
	TArray<FSoundEvent> TakeEcho();
	void SetEcho(bool bOn);
	void Hear(offroad::Hit Kind, double Volume);
	AOffroadCharacter* GetDriver() const { return Driver; }

	// --- A plusieurs (AOffroadLink) : une seule machine calcule la jeep, les autres la montrent.
	bool IsRemote() const { return bRemote; }
	void FollowOther();
	void Show(const offroad::JeepMove& Move);
	void TakeOver(const offroad::JeepMove& Move);
	offroad::JeepMove Describe(double TimeS) const;
	// Pas pendant que quelqu'un conduit, ni sur le pont.
	bool CanChangeHand() const;
	void WriteState(offroad::Bytes& Out) const;
	bool ReadState(const offroad::Bytes& In);
	// Pour la partie enregistree : l'etat, la place, les leviers, le pont ou le cric. Reprend a l'arret.
	void WriteSave(offroad::Bytes& Out) const;
	// Elsewhere : si la carte a change depuis, ou poser la jeep (en metres), d'apres son ancienne place (en cm).
	bool ReadSave(const offroad::Bytes& In, TFunctionRef<TOptional<FVector2D>(const FVector&)> Elsewhere);
	uint64 Layout() const { FScopeLock Lock(&SimLock); return offroad::StateIO::Layout(Sim); }
	virtual FVector GetVelocity() const override { return bRemote ? RemoteVelocity : Super::GetVelocity(); }

	double SpeedMs() const;
	// Vitesse de rotation autour de la verticale, en rad/s.
	double GetPhysicsAngularVelocityZ() const;
	FVector PartLocation(offroad::Slot Where) const;
	UStaticMeshComponent* PartMesh(offroad::Slot Where) const { return PartMeshes[static_cast<int32>(Where)]; }
	int32 EnginePartCount() const { return EngineParts.Num(); }
	FVector EngineLocation() const { return EngineRoot ? EngineRoot->GetComponentLocation() : GetActorTransform().TransformPosition(FVector(105, 0, 9)); }
	FVector TrunkLocation() const { return GetActorTransform().TransformPosition(FVector(-150, 0, 30)); }
	FVector DoorLocation(uint8 Seat = 1) const { return GetActorTransform().TransformPosition(FVector(-10, Seat == 2 ? 110 : -110, 0)); }
	void PlaceAt(const FVector& Ground, float YawDeg);
	// Posee sur ce sol, dans le sens de la pente.
	FTransform PoseAt(const FVector& Ground, float YawDeg);
	TArray<FString> TakeMessages();

	// Jeep soulevee : elle ne roule plus, on travaille dessus.
	enum class EHold : uint8 { None, Lift, Jack };
	EHold GetHold() const { return bRemote ? RemoteHold : Hold; }
	bool IsRaised() const { return bRemote ? bRemoteRaised : HoldAmount > 0.9; }
	bool IsOnLift() const { return GetHold() == EHold::Lift && IsRaised(); }
	int32 GetJackedWheel() const { return GetHold() == EHold::Jack && IsRaised() ? JackedWheel : -1; }
	bool IsJackShown() const;
	double GetLiftCm() const { return bRemote ? RemoteLiftCm : Hold == EHold::Lift ? HoldAmount * LiftHeightCm : 0.0; }
	void RaiseOnLift();
	void RaiseOnJack(int32 Wheel);
	// Refuse s'il manque une roue pour reposer la jeep.
	bool LowerToGround();
	static constexpr double LiftHeightCm = 150.0;

	void SetHoodOpen(bool bOpen) { bHoodOpen = bOpen; }
	bool IsHoodOpen() const { return bHoodOpen; }
	UOffroadBodywork* GetBodywork() const { return Bodywork; }
	FVector HoodLocation() const { return GetActorTransform().TransformPosition(FVector(105, 0, 36)); }

	// Boite manuelle.
	void ShiftUp();
	void ShiftDown();
	// Le moteur peine dans ce rapport, ou tourne trop vite.
	bool IsLugging() const;
	bool IsOverRevving() const;
	// Touche a gauche de "avancer" : A sur un clavier AZERTY, Q sur les autres.
	static FKey ShiftDownKey();

	// Poignee de la portiere du joueur de ce PC, vue de l'interieur.
	FVector HandleLocation() const { return GetActorTransform().TransformPosition(FVector(14, RiderSeat == 2 ? 63 : -63, 36)); }
	bool LooksAtHandle() const;
	bool IsChaseView() const { return bChaseView; }
	void SetLook(double Yaw, double Pitch) { LookYaw = Yaw; LookPitch = Pitch; }
	void SetEngineHidden(bool bHide) { bEngineHidden = bHide; }

	struct FWheelView
	{
		double StrutM = 0.45;
		double Spin = 0.0;
		double SinkM = 0.0;
		double SlipMs = 0.0;
		double LoadN = 0.0;
		EGround Ground = EGround::Dirt;
		double Moisture = 0.0;
		double WaterM = 0.0;          // eau au-dessus du bas de la roue
		bool bGrounded = false;
		bool bSoft = false;
	};
	FWheelView GetWheel(int32 Index) const;
	FVector WheelLow(int32 Index) const;      // la ou la roue touche le sol
	FVector WheelTop(int32 Index) const;      // le haut du pneu, cote dehors : la ou l'on attache une chaine
	FVector PipeLocation() const { return GetActorTransform().TransformPosition(FVector(-184, 40, -26)); }   // le bout de l'echappement
	offroad::EngineSmoke ReadSmoke() const;
	FVector GetHeadAt() const { return HeadAt; }   // de combien la tete du conducteur s'est deplacee, en metres

	// Pilotage automatique, pour les essais.
	bool bAutoDrive = false;
	double AutoThrottle = 0.0;
	double AutoBrake = 0.0;
	double AutoSteer = 0.0;
	bool bAutoKeyboard = false;   // traiter l'accelerateur comme une touche
	bool bAutoManual = false;     // laisser les rapports au joueur
	void SetChaseCamera(bool bChase);
	// Roule vers un point, en metres. Vrai une fois arrive.
	bool AutoDriveTo(const FVector2D& TargetM, double WantedMs, double Tolerance);
	void AutoStop();
	void AutoOff();
	void ToggleForTest(bool bRear, bool bLow) { FScopeLock Lock(&SimLock); Input.RearEngaged = bRear; Input.LowRange = bLow; }

private:
	void BuildBody();
	void RefreshLoadVisuals();
	void ReadDriver(float DeltaSeconds);
	void PushMessage(const FString& Text);
	void PressE();
	void PressA();
	void PressQ();
	void Exit();
	void ToggleFourWheel();
	void ToggleLowRange();
	void ToggleLocks();
	void TogglePressure();
	void ToggleCamera();
	void BeginHold(EHold Kind);
	void UpdateHold(float DeltaSeconds);
	void Recover();
	void ToggleRain();
	void TogglePanel();
	void ClosePanel();
	void BendGrass();
	void Emit(offroad::Hit Kind, double Volume);   // depuis n'importe quel fil
	struct FLater { double InS = 0.0; FSoundEvent Sound; bool bEngine = false; };
	void StartEngine();
	void StopEngine();
	void BindRiderKeys(UInputComponent& Keys);
	void ReadLook();
	void UpdateIgnition(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<AOffroadTerrain> Terrain;
	UPROPERTY()
	TObjectPtr<UBoxComponent> Chassis;
	UPROPERTY()
	TObjectPtr<UBoxComponent> CabCollision;
	// Ce que les personnages touchent. A part : la jeep ne bute pas contre quelqu'un, elle le pousse.
	UPROPERTY()
	TArray<TObjectPtr<UBoxComponent>> Skin;
	UPROPERTY()
	TObjectPtr<UCameraComponent> InsideCamera;
	UPROPERTY()
	TObjectPtr<USpringArmComponent> ChaseArm;
	UPROPERTY()
	TObjectPtr<UCameraComponent> ChaseCamera;
	UPROPERTY()
	TObjectPtr<AOffroadCharacter> Driver;
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> WheelPivots;
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> WheelSpinners;
	// Une piece dessinee par emplacement, comme offroad::Slot. Vide s'il manque.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PartMeshes;
	uint32 PartForms[offroad::SlotCount] = {};     // ce qui est dessine la : type de piece et forme
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> EngineParts;
	uint32 EngineLook = 0;
	void RefreshParts();
	void PoseParts();                              // ce qui bouge avec la suspension
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PipeMeshes;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> LoadMeshes;

	// Partages entre le jeu et la physique, sous SimLock.
	double SteerDeg = 0.0;
	offroad::MassProperties Physical{ 1450.0, 0.0, 0.0, 0.7, 500.0, 2400.0, 2600.0 };
	FWheelView Wheels[offroad::WheelCount];
	TArray<FString> Messages;

	// Physique uniquement.
	double LastStrut[offroad::WheelCount] = { 0.55, 0.55, 0.55, 0.55 };
	double GrainLift[offroad::WheelCount] = {};      // cm : ce que le petit relief souleve la roue
	double ImpactPause[offroad::WheelCount] = {};
	double ScrapePause = 0.0;
	double Rolled[offroad::WheelCount] = {};
	double Leak = 0.0;            // eau entree dans la caisse, 0 a 1
	double ClunkPause = 0.0;
public:
	std::atomic<int32> Clunks = 0;     // pour les essais : trop de bruits de choc fatiguent
private:
	double RubPause = 0.0;
	void TellWear(double DeltaTime);               // chaine cassee, freins trop chauds
	bool bWasChained[offroad::WheelCount] = {};
	double HotPause = 0.0, LinkPause = 0.0;
	bool bWasDrowned = false;

	EHold Hold = EHold::None;
	double HoldAmount = 0.0;      // 0 au sol, 1 leve
	double HoldTarget = 0.0;
	int32 JackedWheel = -1;
	FTransform HoldBase;
	FThreadSafeBool bHeld = false;
	FThreadSafeBool bRemote = false;
	FVector RemoteVelocity = FVector::ZeroVector;
	double RemoteTurn = 0.0;
	uint8 Jumps = 0;
	EHold RemoteHold = EHold::None;
	bool bRemoteRaised = false;
	// Une planche ou une buche est a portee des roues : on regarde alors toute la largeur du pneu.
	void LookForPlanks();
	std::atomic<bool> bPlankNear{ false };
	bool bWasOnItem[offroad::WheelCount] = {};
	double PlankGive[offroad::WheelCount] = {};   // cm : ce que la planche a cede sous la roue
	void ShowJack();
	double RemoteLiftCm = 0.0;

	TWeakObjectPtr<APlayerController> Rider;
	uint8 RiderSeat = 0;
	UPROPERTY()
	TObjectPtr<UInputComponent> RiderKeys;
	UPROPERTY()
	TObjectPtr<USceneComponent> SteeringWheel;
	UPROPERTY()
	TObjectPtr<UOffroadLamps> Lamps;
	UPROPERTY()
	TObjectPtr<UOffroadBodywork> Bodywork;

	bool bHoodOpen = false;
	bool bEngineHidden = false;
	double HoodAngle = 0.0;
	UPROPERTY()
	TObjectPtr<USceneComponent> HoodPivot;
	UPROPERTY()
	TObjectPtr<USceneComponent> EngineRoot;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> JackMesh;

	double LookYaw = 0.0;
	double LookPitch = -6.0;
	// La tete du conducteur, en metres et metres par seconde, dans le repere de la jeep.
	void MoveHead(float DeltaSeconds);
	FVector LastSeat = FVector::ZeroVector, SeatSpeed = FVector::ZeroVector, Shove = FVector::ZeroVector, HeadAt = FVector::ZeroVector, HeadSpeed = FVector::ZeroVector;
	FVector2D Sway = FVector2D::ZeroVector;
	bool bChaseView = false;
	double GearPause = 0.0;
	bool bParkGesture = false;    // cet appui sur Espace a deja serre ou desserre le frein a main
	double Pedal = 0.0;           // position du pied, 0 a 1

	FCriticalSection SoundLock;
	TArray<FSoundEvent> Sounds;
	TArray<FSoundEvent> Echo;
	bool bEcho = false;
	TArray<FLater> Later;
	double CrankS = -1.0;         // temps avant que le moteur parte. Negatif : rien en cours
	bool bWetCranking = false;
};
