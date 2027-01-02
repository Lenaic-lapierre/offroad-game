#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OffroadSim/EngineBuild.h"
#include "OffroadShowroom.generated.h"

class UBoxComponent;

// La place des pieces, contre la cour : chaque piece du jeu, alignee, usee, bonne et tres bonne, avec son etiquette.
// Ce n'est pas un stock a enregistrer : chaque jeu construit la meme, et on y prend autant d'exemplaires qu'on veut.
UCLASS()
class AOffroadShowroom : public AActor
{
	GENERATED_BODY()

public:
	AOffroadShowroom();
	virtual void Tick(float DeltaSeconds) override;
	void Build();
	static AOffroadShowroom* Get(const UWorld* World);

	struct FExhibit
	{
		const offroad::ItemSpec* Spec = nullptr;
		double Condition = 1.0;
		bool bEngine = false;                  // un moteur complet, Spec est son bloc
		FVector Spot = FVector::ZeroVector;    // en cm, dans le repere de la place
		FVector Size = FVector::ZeroVector;
		bool bShown = false;
	};
	const TArray<FExhibit>& GetExhibits() const { return Exhibits; }
	// Le moteur complet expose, fait de pieces toutes neuves dans la partie.
	static offroad::EngineBuild MakeEngine(const offroad::ItemSpec& Block, double Condition);
	// L'objet expose que touche ce composant, ou -1.
	int32 IndexOf(const UPrimitiveComponent* Hull) const;
	FVector Where(int32 Index) const { return GetActorLocation() + Exhibits[Index].Spot; }
	bool IsComplete() const { return NextShown >= Exhibits.Num(); }
	// Pour les essais : tout dessiner tout de suite.
	void Finish() { while (!IsComplete()) { ShowNext(); } }

private:
	void ShowNext();
	void Label(const FExhibit& One);

	TArray<FExhibit> Exhibits;
	UPROPERTY()
	TArray<TObjectPtr<UBoxComponent>> Hulls;
	int32 NextShown = 0;
};
