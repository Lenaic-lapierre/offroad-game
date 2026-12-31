#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UStaticMesh;

// Fabrique une forme triangle par triangle, sans passer par l'editeur. En metres.
struct FOffroadMesh
{
	struct FPoint { FVector3f At, Normal; FVector4f Color = FVector4f(1, 1, 1, 1); FVector2f UV = FVector2f::ZeroVector; };
	TArray<FPoint> Points;
	TArray<int32> Corners;

	int32 Add(const FVector3f& At, const FVector3f& Normal, const FVector4f& Color = FVector4f(1, 1, 1, 1), const FVector2f& UV = FVector2f::ZeroVector) { return Points.Add({ At, Normal, Color, UV }); }
	// Le sens est corrige d'apres les normales des coins.
	void Face(int32 A, int32 B, int32 C);
	void Quad(int32 A, int32 B, int32 C, int32 D) { Face(A, B, C); Face(A, C, D); }
	void Append(const FOffroadMesh& Other, const FTransform3f& Where);
	// Normales lissees d'apres les faces voisines.
	void Smooth();
	UStaticMesh* Make(const TCHAR* Name, UMaterialInterface* Look, bool bBoxCollision = false) const;

	// Une boule decoupee en facettes : un rocher taille, aux aretes un peu usees.
	static FOffroadMesh Rock(int32 Seed, int32 Detail, float Soft);
	static FOffroadMesh Ball(int32 Detail);
};
