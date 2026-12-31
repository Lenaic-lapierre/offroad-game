#include "OffroadMesh.h"

#include "Engine/StaticMesh.h"
#include "OffroadSim/World.h"
#include "StaticMeshAttributes.h"

void FOffroadMesh::Face(int32 A, int32 B, int32 C)
{
	const FVector3f Turn = FVector3f::CrossProduct(Points[B].At - Points[A].At, Points[C].At - Points[A].At);
	const bool bSwap = FVector3f::DotProduct(Turn, Points[A].Normal + Points[B].Normal + Points[C].Normal) > 0.0f;
	Corners.Append({ A, bSwap ? C : B, bSwap ? B : C });
}

void FOffroadMesh::Append(const FOffroadMesh& Other, const FTransform3f& Where)
{
	const int32 First = Points.Num();
	for (const FPoint& P : Other.Points) { Points.Add({ Where.TransformPosition(P.At), Where.TransformVectorNoScale(P.Normal), P.Color, P.UV }); }
	for (const int32 C : Other.Corners) { Corners.Add(First + C); }
}

void FOffroadMesh::Smooth()
{
	TArray<FVector3f> Sum;
	Sum.SetNumZeroed(Points.Num());
	for (int32 I = 0; I < Corners.Num(); I += 3)
	{
		// Le produit vectoriel pointe vers l'interieur : les triangles du moteur tournent a gauche.
		const FVector3f N = FVector3f::CrossProduct(Points[Corners[I + 2]].At - Points[Corners[I]].At, Points[Corners[I + 1]].At - Points[Corners[I]].At);
		for (int32 K = 0; K < 3; ++K) { Sum[Corners[I + K]] += N; }
	}
	for (int32 I = 0; I < Points.Num(); ++I) { Points[I].Normal = Sum[I].GetSafeNormal(1.0e-20f, Points[I].Normal); }
}

UStaticMesh* FOffroadMesh::Make(const TCHAR* Name, UMaterialInterface* Look, bool bBoxCollision) const
{
	FMeshDescription Shape;
	FStaticMeshAttributes Attributes(Shape);
	Attributes.Register();
	const FPolygonGroupID Group = Shape.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Aspect");
	TArray<FVertexInstanceID> Made;
	Made.Reserve(Points.Num());
	for (const FPoint& P : Points)
	{
		const FVertexID V = Shape.CreateVertex();
		Attributes.GetVertexPositions()[V] = P.At * 100.0f;
		const FVertexInstanceID Corner = Shape.CreateVertexInstance(V);
		FVector3f Side, Up;
		P.Normal.FindBestAxisVectors(Side, Up);
		Attributes.GetVertexInstanceNormals()[Corner] = P.Normal;
		Attributes.GetVertexInstanceTangents()[Corner] = Side;
		Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
		Attributes.GetVertexInstanceColors()[Corner] = P.Color;
		Attributes.GetVertexInstanceUVs().Set(Corner, 0, P.UV);
		Made.Add(Corner);
	}
	for (int32 I = 0; I < Corners.Num(); I += 3) { Shape.CreatePolygon(Group, { Made[Corners[I]], Made[Corners[I + 1]], Made[Corners[I + 2]] }); }
	UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(Look, TEXT("Aspect"), TEXT("Aspect")));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bBuildSimpleCollision = bBoxCollision;
	Params.bFastBuild = true;
	Mesh->BuildFromMeshDescriptions({ &Shape }, Params);
	return Mesh;
}

FOffroadMesh FOffroadMesh::Ball(int32 Detail)
{
	const float G = 1.618034f;
	const FVector3f First[12] = { { -1, G, 0 }, { 1, G, 0 }, { -1, -G, 0 }, { 1, -G, 0 }, { 0, -1, G }, { 0, 1, G }, { 0, -1, -G }, { 0, 1, -G }, { G, 0, -1 }, { G, 0, 1 }, { -G, 0, -1 }, { -G, 0, 1 } };
	const int32 Faces[20][3] = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
	FOffroadMesh M;
	for (const FVector3f& P : First) { const FVector3f N = P.GetSafeNormal(); M.Add(N, N); }
	for (const auto& F : Faces) { M.Face(F[0], F[1], F[2]); }
	for (int32 Round = 0; Round < Detail; ++Round)
	{
		TMap<TPair<int32, int32>, int32> Middles;
		const auto Middle = [&](int32 A, int32 B)
		{
			const TPair<int32, int32> Key(FMath::Min(A, B), FMath::Max(A, B));
			if (const int32* Known = Middles.Find(Key)) { return *Known; }
			const FVector3f N = (M.Points[A].At + M.Points[B].At).GetSafeNormal();
			return Middles.Add(Key, M.Add(N, N));
		};
		const TArray<int32> Old = MoveTemp(M.Corners);
		M.Corners.Reset();
		for (int32 I = 0; I < Old.Num(); I += 3)
		{
			const int32 A = Old[I], B = Old[I + 1], C = Old[I + 2], AB = Middle(A, B), BC = Middle(B, C), CA = Middle(C, A);
			M.Corners.Append({ A, AB, CA, AB, B, BC, CA, BC, C, AB, BC, CA });
		}
	}
	return M;
}

FOffroadMesh FOffroadMesh::Rock(int32 Seed, int32 Detail, float Soft)
{
	const auto Dice = [Seed](int32 K) { return static_cast<float>(offroad::noise::Lattice(Seed * 131 + K, Seed * 17 - K * 7)); };
	struct FCut { FVector3f N; float Far; };
	TArray<FCut> Cuts;
	for (int32 I = 0; I < 15; ++I)
	{
		const float Z = 1.0f - 2.0f * (I + 0.5f) / 15.0f + 0.16f * (Dice(I * 3) - 0.5f), A = 2.399963f * I + 0.8f * Dice(I * 3 + 1), R = FMath::Sqrt(FMath::Max(0.0f, 1.0f - Z * Z));
		Cuts.Add({ FVector3f(R * FMath::Cos(A), R * FMath::Sin(A), Z).GetSafeNormal(), 0.36f + 0.14f * Dice(I * 3 + 2) });
	}
	FOffroadMesh M = Ball(Detail);
	for (FPoint& P : M.Points)
	{
		// Le plan le plus proche, avec un arrondi la ou deux plans se rencontrent.
		float Sum = 0.0f;
		for (const FCut& Cut : Cuts) { const float D = FVector3f::DotProduct(P.At, Cut.N); if (D > 0.02f) { Sum += FMath::Pow(D / Cut.Far, Soft); } }
		P.At *= FMath::Pow(Sum, -1.0f / Soft);
	}
	M.Smooth();
	return M;
}
