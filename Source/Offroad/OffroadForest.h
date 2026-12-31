#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InstanceDataTypes.h"
#include "OffroadForest.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

struct FOffroadTree
{
	FVector At;          // pied de l'arbre, en metres
	float Size, Yaw;
};

namespace OffroadTrees
{
	// Les arbres d'un carre de 32 m : toujours les memes, chez tous les joueurs.
	void In(const FIntPoint& Cell, TArray<FOffroadTree>& Out);
	UInstancedStaticMeshComponent* AddMeshes(AActor* Owner, bool bNear);
	// Les modeles d'arbres du style choisi. Un seul dans le style « photo », plusieurs ailleurs.
	struct FKind { UStaticMesh* Mesh = nullptr; double HighM = 7.0; FVector Middle = FVector::ZeroVector; double WideM = 1.6; };
	TConstArrayView<FKind> Kinds(bool bNear);
	// Quel modele pour cet arbre, et comment le poser.
	int32 KindOf(const FOffroadTree& Tree);
	FTransform Place(const FOffroadTree& Tree, const FKind& Kind);
	// Les grands sapins scannes ont le tronc nu : un jeune sapin, a leur pied, garnit le bas. Rend son modele, ou -1.
	int32 SkirtOf(int32 Kind);
	FOffroadTree Skirt(const FOffroadTree& Tree);
	// Les portraits : chaque modele vu de trois cotes, dans une seule image (Tools/make-sapins.sh). De loin, ils remplacent les scans.
	constexpr int32 Columns = 8, Rows = 4, Turns = 3;
	double FrameM(const FKind& Kind);
}

// Les forets autour de la camera. Au-dela, seule leur couleur reste, sur le relief lointain.
UCLASS()
class AOffroadForest : public AActor
{
	GENERATED_BODY()

public:
	AOffroadForest();
	virtual void Tick(float DeltaSeconds) override;
	int32 TreeCount() const;
	int32 PatchCount() const { return Patches.Num(); }
	bool IsComplete() const { return bComplete; }
	// Pour les essais : combien d'arbres sont mal dessines (ni scan ni portrait, ou le mauvais), et combien sont des scans ou en plein fondu.
	int32 WrongCount(int32& Scans, int32& Both) const;

	static constexpr double PatchM = 128.0, NearM = 260.0, FarM = 1300.0;
	// Du scan au portrait : chaque sapin a sa propre distance, entre ces deux-la, et change en fondu sur FadeM (M_SapinReel, M_ArbreReel).
	static constexpr double FirstM = 38.0, LastM = 62.0, FadeM = 10.0;
	static double SwitchM(const FOffroadTree& Tree) { return FMath::Lerp(FirstM, LastM, FMath::Frac(Tree.Yaw * 0.731)); }

private:
	struct FSeen { FPrimitiveInstanceId Scan, Low, Portrait; };
	struct FPatch
	{
		TArray<FOffroadTree> Trees;
		TArray<UInstancedStaticMeshComponent*> Shown;     // un dessin par modele, ou rien
		TArray<UInstancedStaticMeshComponent*> Scans;     // les sapins detailles de ce carre, de la meme facon
		TArray<FSeen> Seen;                               // style realiste : ce qui est dessine pour chaque arbre
		bool bReady = false, bShown = false, bNear = false, bScans = false;
	};
	void Show(FPatch& Patch, bool bNear);
	void Hide(FPatch& Patch);
	void Follow(FPatch& Patch, const FVector& Eye);
	UInstancedStaticMeshComponent* Take(UStaticMesh* Mesh, bool bNear);

	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
	TArray<UInstancedStaticMeshComponent*> Free;
	TMap<FIntPoint, FPatch> Patches;
	int32 Waiting = 0;
	bool bComplete = false;
};
