#include "OffroadDam.h"

#include "Materials/MaterialInterface.h"
#include "Offroad.h"
#include "OffroadMap.h"
#include "ProceduralMeshComponent.h"

using offroad::World;

AOffroadDam::AOffroadDam()
{
	Wall = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mur"));
	SetRootComponent(Wall);
	Wall->bUseAsyncCooking = false;
	Wall->SetCollisionProfileName(TEXT("BlockAll"));
}

void AOffroadDam::Build()
{
	const World& Map = OffroadMap::World();
	if (!Map.IsLoaded()) { return; }
	// Le meme arc que dans Tools/WorldPrep.cpp, arrondi de la meme facon.
	TArray<FVector2D> P;
	for (const auto& A : offroad::dam::Arc) { P.Add(FVector2D(World::SouthOf(A[1]), World::WestOf(A[0]))); }
	for (int32 Round = 0; Round < 3; ++Round)
	{
		TArray<FVector2D> N{ P[0] };
		for (int32 I = 0; I + 1 < P.Num(); ++I) { N.Add(FMath::Lerp(P[I], P[I + 1], 0.25)); N.Add(FMath::Lerp(P[I], P[I + 1], 0.75)); }
		N.Add(P.Last());
		P = MoveTemp(N);
	}
	TArray<FVector2D> Way{ P[0] };
	TArray<double> Along{ 0.0 };
	double Left = 3.0;
	for (int32 I = 0; I + 1 < P.Num(); ++I)
	{
		const double Long = FVector2D::Distance(P[I], P[I + 1]);
		for (; Left < Long; Left += 3.0) { Way.Add(FMath::Lerp(P[I], P[I + 1], Left / Long)); Along.Add(Along.Last() + 3.0); }
		Left -= Long;
	}
	const int32 Count = Way.Num();
	const auto Tangent = [&](int32 I) { return (Way[FMath::Min(I + 1, Count - 1)] - Way[FMath::Max(I - 1, 0)]).GetSafeNormal(); };
	// Vers la vallee, au nord.
	const double Sign = Tangent(Count / 2).Y < 0.0 ? 1.0 : -1.0;
	const auto Out = [&](int32 I) { const FVector2D T = Tangent(I); return FVector2D(T.Y, -T.X) * Sign; };

	// Le profil, de l'amont a l'aval : distance a l'arc, hauteur sous la crete, et 1 si c'est un parapet.
	struct FStep { double D, Z; bool bRail; };
	TArray<FStep> Profile;
	constexpr double Lake = -8.4, Valley = 10.4, Floor = 0.03, Rail = 1.0;
	for (double H = 48.0; H > 1.0; H -= 12.0) { Profile.Add({ Lake - 0.22 * H, -H, false }); }
	Profile.Append({ { Lake, 0.0, false }, { Lake, Rail, true }, { Lake + 0.4, Rail, true }, { Lake + 0.4, Floor, false }, { Valley - 0.4, Floor, false }, { Valley - 0.4, Rail, true },
		{ Valley + 0.5, Rail, true }, { Valley + 0.5, -1.4, false }, { Valley, -1.9, false } });
	for (double H = 8.0; H < 175.0; H += 8.0) { Profile.Add({ Valley + 0.27 * H, -H, false }); }

	TArray<bool> RailLake, RailValley;
	for (int32 I = 0; I < Count; ++I)
	{
		const auto Drop = [&](double D) { const FVector2D Q = Way[I] + Out(I) * D; return Map.HeightM(Q.X, Q.Y) < offroad::dam::TopM - 1.2; };
		RailLake.Add(Drop(Lake - 7.0));
		RailValley.Add(Drop(Valley + 7.0));
	}

	TArray<FVector> Vertices, Normals;
	TArray<FVector2D> UVs;
	TArray<int32> Triangles;
	const FVector Origin(Way[Count / 2] * 100.0, offroad::dam::TopM * 100.0);
	double Down = 0.0;
	for (int32 K = 0; K + 1 < Profile.Num(); ++K)
	{
		const FStep A = Profile[K], B = Profile[K + 1];
		const double Wide = FMath::Sqrt(FMath::Square(B.D - A.D) + FMath::Square(B.Z - A.Z));
		const int32 First = Vertices.Num();
		for (int32 I = 0; I < Count; ++I)
		{
			const FVector2D N = Out(I);
			const auto Height = [&](const FStep& S) { return S.bRail && !(S.D < 0.0 ? RailLake[I] : RailValley[I]) ? Floor : S.Z; };
			const double ZA = Height(A), ZB = Height(B);
			const FVector Normal = FVector(N * (ZA - ZB), B.D - A.D).GetSafeNormal();
			for (const TPair<double, double>& Q : { TPair<double, double>(A.D, ZA), TPair<double, double>(B.D, ZB) })
			{
				Vertices.Add(FVector((Way[I] + N * Q.Key) * 100.0, (offroad::dam::TopM + Q.Value) * 100.0) - Origin);
				Normals.Add(Normal.IsNearlyZero() ? FVector::UpVector : Normal);
			}
			UVs.Add(FVector2D(Along[I], Down));
			UVs.Add(FVector2D(Along[I], Down + Wide));
			if (I + 1 == Count) { continue; }
			const int32 V = First + I * 2;
			for (const TStaticArray<int32, 3>& T : { TStaticArray<int32, 3>{ V, V + 1, V + 3 }, TStaticArray<int32, 3>{ V, V + 3, V + 2 } }) { Triangles.Append({ T[0], T[1], T[2] }); }
		}
		Down += Wide;
	}
	// Le dessus de chaque face doit etre visible.
	for (int32 T = 0; T < Triangles.Num(); T += 3)
	{
		const FVector& A = Vertices[Triangles[T]];
		if (FVector::DotProduct(FVector::CrossProduct(Vertices[Triangles[T + 2]] - A, Vertices[Triangles[T + 1]] - A), Normals[Triangles[T]] + Normals[Triangles[T + 2]]) < 0.0) { Swap(Triangles[T + 1], Triangles[T + 2]); }
	}
	SetActorLocation(Origin);
	Wall->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), true);
	UMaterialInterface* Concrete = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Beton.M_Beton"));
	if (Concrete) { Wall->SetMaterial(0, Concrete); }
	else { UE_LOG(LogOffroad, Error, TEXT("Materiau M_Beton absent : lancer Tools/make-materials.sh")); }
	UE_LOG(LogOffroad, Display, TEXT("Barrage : %.0f m de long, %d triangles"), Along.Last(), Triangles.Num() / 3);
}
