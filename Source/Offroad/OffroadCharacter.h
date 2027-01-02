#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "OffroadSim/Inventory.h"
#include "OffroadSim/Jeep.h"
#include "OffroadBodywork.h"
#include "OffroadShare.h"
#include "OffroadCharacter.generated.h"

class AOffroadGarage;
class AOffroadItemActor;
class AOffroadJeepPawn;
class UCameraComponent;
class UStaticMeshComponent;

// Une piece sur laquelle on peut travailler au garage.
struct FWorkPoint
{
	enum class EKind : uint8 { JeepSlot, EnginePart, Piston, Block };
	EKind Kind = EKind::JeepSlot;
	int32 Index = 0;
	bool bOnStand = false;       // moteur pose sur l'etabli
	FVector Location = FVector::ZeroVector;
	offroad::PartReport Report;
};

// Le joueur a pied : porter, ranger, reparer, guider.
UCLASS()
class AOffroadCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AOffroadCharacter();
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	using ACharacter::SetBase;
	virtual void SetBase(FMovementBaseInterfaceData* Under, const FName BoneName = NAME_None, bool bNotifyActor = true) override;

	offroad::PlayerInventory Inventory;

	UPROPERTY()
	TObjectPtr<AOffroadJeepPawn> Jeep;
	UPROPERTY()
	TObjectPtr<AOffroadGarage> Garage;
	UPROPERTY()
	TObjectPtr<class AOffroadTerrain> Terrain;

	// --- A bord. L'hote distribue les places : 1 conducteur, 2 passager, 0 a pied.
	static constexpr uint8 DriverSeat = 1, PassengerSeat = 2;
	void EnterJeep(uint8 Wanted = DriverSeat);
	void LeaveJeep();
	uint8 GetSeat() const { return Seat; }
	bool IsAboard() const { return ShownSeat != 0; }
	static AOffroadCharacter* InSeat(const UWorld* World, uint8 Which);
	// Joueur 1, 2... : couleur de la veste et nom affiche.
	uint8 GetNumber() const { return Number; }
	void SetNumber(uint8 InNumber) { Number = InNumber; }
	static FLinearColor JacketOf(uint8 InNumber);
	bool IsBodyBuilt() const;

	// --- Voler : seulement pour visiter la carte pendant qu'on construit le jeu (panneau O).
	void SetFlying(bool bOn);
	bool IsFlying() const;
	double FlySpeedMs() const;
	// Ou l'on se tiendrait a pied : a cote de la jeep, ou au sol sous celui qui vole.
	FVector StandingPlace() const;
	static constexpr double FastFactor = 6.0;
	FVector HeadLocation() const;
	const class UOffroadBody* GetBody() const { return Body; }
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Actions, aussi utilisees par l'essai automatique.
	bool PickUpItem(AOffroadItemActor* Target);
	void DropHands();
	// Sur la place des pieces : prend un exemplaire de celle-la, pose un moteur complet sur l'etabli, ou remet en place ce qu'on tient.
	void TakeShown(int32 Index);
	// Mains pleines : attache l'objet. Mains vides : prend celui-la, et rien si Uid est nul.
	void UseRoof(uint32 Uid = 0);
	void TurnHood();
	// Un objet glisse a la souris d'une case a une autre.
	void MoveItem(const offroad::MoveOrder& Order);
	void WorkOnAimedPart();
	// La chaine fait ce qui est utile : poser le bloc du coffre sur l'etabli, sortir, remettre ou echanger le moteur.
	void HoistEngine();
	// Ce que ferait la chaine, et ce qu'il reste a faire avant. Vides si rien n'est possible.
	void DescribeHoist(FString& Action, FString& Before) const;
	// Trop lourd a la main, meme si un palan peut le lever.
	bool NeedsHoist(const offroad::Item& Object) const;
	void UseLift();
	void UseJack();

	// --- Peindre la jeep, a l'atelier : P ouvre le nuancier, la molette choisit, E peint la piece visee, T toute la voiture.
	bool IsPainting() const;
	void TogglePaint();
	int32 AimedPanel() const;                      // la piece peinte visee, ou -1
	void PaintPanel(uint8 Panel);                  // une piece, ou FJeepPaint::WholeCar
	const FJeepPaint::FCoat& GetBrush() const { return Brush; }

	// A deux, une action peut se faire chez celui qui a la main (voir OffroadShare.h).
	void Answer(const FDeed& Deed, FDone& Done);   // ici, pour ce joueur
	void Finish(const FDone& Done);                // la reponse a ma demande
	bool IsWaiting() const { return Pending != 0; }
	// Ce qu'on voit porter : numero dans le catalogue + 1, ou 0.
	uint16 GetCarried() const { return Carried; }

	// Ce que E va toucher : le plus proche le long du regard.
	enum class ETouch : uint8 { Nothing, Item, Door, Roof, Hood, Trunk, Flag, Show };
	struct FTouch { ETouch What = ETouch::Nothing; uint8 Seat = 0; uint32 Uid = 0; };
	FTouch Touching() const;

	// La lampe de poche : il faut l'avoir sur soi.
	void ToggleTorch();
	bool IsTorchOn() const { return bTorch; }
	bool Has(const char* Id) const;

	// Contexte
	bool NearTrunk() const;
	// Derriere la jeep, et en train de regarder le coffre.
	bool AimsAtTrunk() const;
	bool NearRoof() const;
	bool NearDoor() const;
	bool NearPassengerDoor() const;
	bool InWorkshop() const;
	bool NearHood() const;
	// Pres du capot, et en train de le regarder plutot que la portiere.
	bool AimsAtHood() const;
	// Roue la plus proche, ou -1.
	int32 NearWheel() const;
	double LiftLimitKg() const;
	offroad::WorkContext MakeContext() const;
	AOffroadItemActor* GetAimedItem() const { return AimedItem; }

	TArray<FWorkPoint> CollectWorkPoints() const;
	// Parmi elles, celles que l'on a sous les yeux : c'est tout ce que l'ecran montre et ce que R demonte.
	TArray<FWorkPoint> VisibleWorkPoints() const;
	int32 FindAimedPoint(const TArray<FWorkPoint>& Points) const;
	offroad::WorkResult WorkOn(const FWorkPoint& Point);

	void Say(const FString& Text);
	// Un message pour ce joueur, meme s'il est sur un autre PC.
	void Inform(const FString& Text) { if (IsLocallyControlled()) { Say(Text); } else { ClientTell(Text); } }
	struct FMessage { FString Text; double Time = 0.0; };
	TArray<FMessage> Messages;

	void RefreshHeldItem();
	UCameraComponent* GetCamera() const { return Camera; }

private:
	// Chez un invite, la vallee et le personnage n'arrivent pas toujours dans le meme ordre.
	void FindValley();
	UFUNCTION(Server, Reliable)
	void ServerSeat(uint8 Wanted);
	UFUNCTION(Server, Reliable)
	void ServerSave(uint8 Flag);
	UFUNCTION(Server, Reliable)
	void ServerTorch(bool bOn);
	void SetTorch(bool bOn);
	void UpdateTorch();
	UPROPERTY(Replicated)
	bool bTorch = false;
	UPROPERTY()
	TObjectPtr<class USpotLightComponent> Torch;
	void TouchFlag(int32 Flag);
	UFUNCTION(Client, Reliable)
	void ClientTell(const FString& Text);
	UFUNCTION()
	void OnRep_Seat() { ApplySeat(); }
	void TakeSeat(uint8 Wanted);     // chez l'hote
	void ApplySeat();
	void UpdateBody(float DeltaSeconds);
	// La jeep qui avance pousse la personne devant elle.
	void MakeWay(float DeltaSeconds);
	bool Do(FDeed Deed);
	bool Perform(const FDeed& Deed);
	bool TakeFromGround(uint32 Uid);
	bool PutDown();
	bool TakeExhibit(int32 Index);
	bool WorkRoof(uint32 Uid);
	bool WorkAt(const FDeed& Deed);
	offroad::WorkResult WorkOnPoint(const FWorkPoint& Point);
	bool MoveEngine();
	bool RunLift();
	bool RunJack();
	bool OpenHood(bool bOpen);
	bool PaintHere(uint8 Panel, uint8 Coat);
	void PickTint(int32 Step);
	void TurnFinish() { if (IsPainting()) { Brush.bMatte = !Brush.bMatte; } }
	void PaintWhole() { if (IsPainting()) { PaintPanel(FJeepPaint::WholeCar); } }
	bool MoveHere(const offroad::MoveOrder& Order);
	void Noise(offroad::Hit Kind, const FVector& Where, double Volume);
	// La ou est le joueur. Pour un ami, la ou il etait en demandant.
	FVector Here() const { return bActing ? ActingAt : GetActorLocation(); }
	void Interact();
	void ToggleInventory();
	void TogglePanel();
	void CloseInventory();
	void ToggleRain();
	// Traces de pas, pieds qui s'enfoncent, courant. Rend le frein a la marche, 0 a 1.
	double WalkOnGround(float DeltaSeconds);
	void Fly(const class APlayerController& Player, float DeltaSeconds);
	void EndFlight();
	void FlyFaster() { if (IsPainting()) { PickTint(1); } if (bFlying) { FlyMs = FMath::Min(FlyMs * 1.25, 100.0); } }
	void FlySlower() { if (IsPainting()) { PickTint(-1); } if (bFlying) { FlyMs = FMath::Max(FlyMs / 1.25, 4.0); } }
	void SwitchContainer();
	void MouseDown();
	void MouseUp();
	void RotateOrWork();
	class AOffroadHUD* GetScreen() const;
	bool HasNearby(const char* Id) const;
	bool LoadWithHoist(AOffroadItemActor* Target);
	bool HasBlockInTrunk() const;
	void UnloadBlock();

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HeldMesh;
	UPROPERTY()
	TObjectPtr<AOffroadItemActor> AimedItem;
	UPROPERTY()
	TObjectPtr<class UOffroadBody> Body;
	UPROPERTY(ReplicatedUsing = OnRep_Seat)
	uint8 Seat = 0;
	UPROPERTY(Replicated)
	uint8 Number = 0;
	UPROPERTY(Replicated)
	uint16 Carried = 0;
	uint8 ShownSeat = 0;
	double AimedFar = 0.0;
	int32 AimedShow = -1;                // la piece exposee que l'on regarde
	double ReplaceUntil = -1.0;          // remplacer le moteur de l'etabli : il faut le dire deux fois
	bool bActing = false;
	FVector ActingAt = FVector::ZeroVector;
	double ActingYaw = 0.0;
	TArray<FString>* Told = nullptr;     // les messages pour un ami
	uint16 Pending = 0, LastTicket = 0;  // une demande a la fois
	offroad::WorkResult LastWork = offroad::WorkResult::Ok;
	uint8 PaintedAs = 255;
	bool bPainting = false;
	FJeepPaint::FCoat Brush;             // ce qu'il y a dans le pistolet
	double BodyDownCm = 0.0;
	std::uint32_t HeldUid = 0;
	FVector LastStep = FVector::ZeroVector;
	bool bLeftFoot = false;
	double FeetDownCm = 0.0;
	bool bFlying = false;
	double FlyMs = 30.0;
	int32 AtAlp = -1;                    // l'alpage ou l'on est, pour l'annoncer une fois
	double FlyAskedUntil = -1.0;         // descendre de la jeep, puis s'envoler
	float WalkAcceleration = 0.0f;
};
