#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "OffroadBodywork.generated.h"

class UMaterialInstanceDynamic;
class UOffroadLamps;
class UStaticMeshComponent;

// Les pieces de carrosserie. Chacune se peint, s'use et se remplace seule.
// L'ordre est celui de la sauvegarde et des messages entre joueurs : ajouter a la fin des pieces peintes, ne jamais deplacer.
enum class EPanel : uint8
{
	Tub, Hood, DoorLeft, DoorRight, Grille, FenderFrontLeft, FenderFrontRight, FenderRearLeft, FenderRearRight, Tailgate, Roof,
	Painted,                                       // jusqu'ici, les pieces peintes
	BumperFront = Painted, BumperRear, Spare, Inside, Count
};

// La peinture de chaque piece : la teinte et le fini. C'est tout ce qui est enregistre et envoye a l'autre joueur.
struct FJeepPaint
{
	struct FTint { const TCHAR* Name; FLinearColor Color; };
	struct FCoat
	{
		uint8 Tint = 0;
		bool bMatte = false;
		bool operator==(const FCoat& O) const { return Tint == O.Tint && bMatte == O.bMatte; }
		uint8 Code() const { return static_cast<uint8>(Tint | (bMatte ? 0x80 : 0)); }
		// Faux si la teinte n'existe pas.
		static bool Decode(uint8 Code, FCoat& Out);
	};
	static constexpr int32 Panels = static_cast<int32>(EPanel::Painted);
	static constexpr uint8 WholeCar = 255;
	static const TArray<FTint>& Tints();
	static const TCHAR* PanelName(int32 Panel);

	FCoat Of[Panels];                              // vert fonce, brillant

	void Set(uint8 Panel, const FCoat& Coat);      // une piece, ou WholeCar
	bool operator==(const FJeepPaint& O) const;
	TArray<uint8> Write() const;
	// Une piece ajoutee plus tard au jeu garde sa couleur d'origine ; une piece inconnue est ignoree.
	bool Read(const uint8* Data, int32 Count);
};

// La carrosserie : une Wrangler a deux portes et toit dur, dessinee par le code aux mesures de la jeep simulee.
// Rien ici ne touche a la physique. Repere : celui de la jeep, en cm.
UCLASS()
class UOffroadBodywork : public USceneComponent
{
	GENERATED_BODY()

public:
	// HoodPivot : la charniere du capot, animee par la jeep.
	void Build(USceneComponent* HoodPivot, UOffroadLamps* Lamps);

	const FJeepPaint& GetPaint() const { return Paint; }
	void SetPaint(const FJeepPaint& New);
	// Une piece neuve n'a ni rayure ni rouille : 0. La jeep de depart a vecu.
	void SetWear(EPanel Panel, float Wear);
	// La piece peinte visee, ou -1. Depart et direction dans le repere de la jeep.
	int32 Aimed(const FVector& From, const FVector& Way) const;

	void OpenDoor(uint8 Seat);                     // s'ouvre, puis se referme
	void KeepTailgate(bool bOpen) { bTailgateHeld = bOpen; }
	void OpenTailgate();                           // un instant : quelqu'un d'autre s'est servi
	void Animate(float DeltaSeconds);
	double GetDoorAngle(uint8 Seat) const { return DoorAngle[Seat == 2 ? 1 : 0]; }
	double GetTailgateAngle() const { return TailgateAngle; }

	// Les places reservees, vides pour l'instant : galerie de toit, treuil, snorkel cote copilote, rampe de phares, jerricans.
	enum class EPlace : uint8 { RoofRack, Winch, Snorkel, LightBar, Jerrycans, Count };
	USceneComponent* PlaceFor(EPlace What) const { return Places[static_cast<int32>(What)]; }
	USceneComponent* Root(EPanel Panel) const { return Roots[static_cast<int32>(Panel)]; }

	// Une roue complete, l'exterieur vers +Y. Celles de gauche sont en miroir.
	void AddWheel(USceneComponent* Parent, bool bLeft);
	// Le volant, dessine a plat dans son repere : X vers le bas, Z vers le conducteur.
	void AddSteeringWheel(USceneComponent* Parent);

private:
	void Dress(EPanel Panel, UStaticMeshComponent* Mesh);
	void Refresh(int32 Panel);

	FJeepPaint Paint;
	float Wear[static_cast<int32>(EPanel::Count)] = {};
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Roots;
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Places;
	UPROPERTY()
	TObjectPtr<USceneComponent> BackGlass;         // la vitre arriere se leve avec la porte
	struct FCoated { int32 Panel = 0; TWeakObjectPtr<UMaterialInstanceDynamic> Look; };
	TArray<FCoated> Coated;

	double DoorAngle[2] = {}, DoorTime[2] = {};
	double TailgateAngle = 0.0, TailgateTime = 0.0;
	bool bTailgateHeld = false;
};
