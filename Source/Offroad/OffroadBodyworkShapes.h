#pragma once

#include "CoreMinimal.h"
#include "OffroadBodywork.h"

class UStaticMesh;

// Le dessin des pieces, separe de leur montage.
namespace OffroadBodyworkShapes
{
	// En quoi est faite chaque partie d'une piece. L'ordre suit la table des aspects dans OffroadBodyworkShapes.cpp.
	enum class ELook : uint8 { Paint, Plastic, Trim, Metal, Rim, Chrome, Rubber, Cloth, Liner, Windshield, Window, Privacy, HeadLens, TailLens, ReverseLens, Amber, Dial, Count };

	struct FPieceMesh
	{
		EPanel Panel = EPanel::Tub;
		ELook Look = ELook::Paint;
		bool bBackGlass = false;
		UStaticMesh* Mesh = nullptr;
	};

	inline const FVector BackGlassPivot(-171.0, 0.0, 100.0);
	// La charniere de la piece, dans le repere de la jeep. Zero pour celles qui ne bougent pas.
	FVector PivotOf(EPanel Panel);
	const TArray<FPieceMesh>& All();
	const TArray<FPieceMesh>& Wheel(bool bLeft);
	const TArray<FPieceMesh>& SteeringWheel();
	// Toute la jeep au repos, dans un fichier que Tools/Dessin.cpp transforme en images sans carte graphique.
	bool Export(const FString& File);
	UStaticMeshComponent* AddPiece(AActor* Owner, USceneComponent* Parent, const FPieceMesh& Piece);
}
