#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "OffroadSim/Inventory.h"
#include "OffroadHUD.generated.h"

class AOffroadCharacter;
class AOffroadJeepPawn;
class UFont;

// Toute l'interface du prototype : tableau de bord, aides, atelier, inventaire.
UCLASS()
class AOffroadHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	bool IsInventoryOpen() const { return bOpen; }
	// Le panneau de reglages, a droite. On continue a jouer pendant qu'il est ouvert.
	void TogglePanel();
	bool IsPanelOpen() const { return Settings.IsValid(); }
	TSharedPtr<class SOffroadPanel> GetPanel() const { return Settings; }
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// Le sac seul, ou le coffre avec le sac.
	void ToggleInventory(AOffroadCharacter* Player, bool bWithTrunk = false);
	bool IsTrunkOpen() const { return bOpen && bTrunkOpen; }
	void SwitchContainer();
	void MousePressed();
	void MouseReleased();
	void RotateDragged();

	// Pour l'essai automatique : agir comme la souris, a une position d'ecran.
	void PressAt(const FVector2D& Point);
	void ReleaseAt(const FVector2D& Point);
	FVector2D HandsCell() const;
	FVector2D GridCell(int32 X, int32 Y) const;
	bool IsShowingTrunk() const { return bTrunk; }

private:
	enum class EPlace : uint8 { None, Hands, Pocket, Belt, Box };
	struct FSpot { EPlace Place = EPlace::None; int32 X = 0; int32 Y = 0; };

	void Panel(double X, double Y, double W, double H, const FLinearColor& Color);
	void Frame(double X, double Y, double W, double H, const FLinearColor& Color);
	void Text(const FString& Value, double X, double Y, const FLinearColor& Color, int32 Size = 13, bool bCenter = false);
	void DrawDriving(const AOffroadJeepPawn& Jeep);
	void DrawRiding(const AOffroadJeepPawn& Jeep);
	// Ce qui est pareil pour le conducteur et le passager.
	void DrawHandle(const AOffroadJeepPawn& Jeep);
	// Qui est qui, et ou est l'ami qu'on a perdu de vue.
	void DrawFriends(const AOffroadCharacter& Me);
	void DrawOnFoot(AOffroadCharacter& Player);
	// La fiche d'une piece : son nom, son etat, ce qu'elle change.
	void DrawCard(const offroad::ItemSpec& Spec, double Condition, bool bEngine);
	void DrawWorkshop(AOffroadCharacter& Player);
	// Le nuancier de la jeep, a l'atelier.
	void DrawPaint(const AOffroadCharacter& Player);
	void DrawInventory();
	void DrawMessages(AOffroadCharacter& Player);
	void DrawItem(const offroad::Item& Object, double X, double Y, double W, double H, float Alpha = 1.0f);

	offroad::Grid* Box() const;
	FSpot SpotAt(const FVector2D& Point) const;
	offroad::MoveOrder::Place PlaceOf(const FSpot& Spot) const;
	void ApplyCursor();
	// Milieu de la partie visible du jeu, quand le panneau en cache un bout.
	double MiddleX() const;
	void ClosePanel();
	// Deplace la jeep pour un essai. A pied, le joueur suit.
	void SendJeep(double X, double Y);
	FVector2D MousePoint() const;
	FVector2D Origin() const;
	double Cell() const;

	TSharedPtr<class SOffroadPanel> Settings;
	UPROPERTY()
	TObjectPtr<UFont> Font;
	UPROPERTY()
	TObjectPtr<AOffroadCharacter> Owner_;
	bool bOpen = false;
	bool bTrunk = false;       // la grille affichee est celle du coffre
	bool bTrunkOpen = false;   // le coffre a ete ouvert : on peut passer de l'un a l'autre
	// Copie de l'objet qui suit la souris. Le vrai reste a sa place jusqu'au relachement.
	std::optional<offroad::Item> Dragged;
	FSpot From;
	bool bRotated = false;
	FVector2D Pointer = FVector2D::ZeroVector;
};
