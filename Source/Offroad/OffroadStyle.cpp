#include "OffroadStyle.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Offroad.h"
#include "OffroadMap.h"
#include "OffroadMesh.h"
#include "UObject/StrongObjectPtr.h"

EOffroadStyle OffroadStyle::Now()
{
	static const EOffroadStyle Chosen = []
	{
		FString Name;
		FParse::Value(FCommandLine::Get(), TEXT("OffroadStyle="), Name);
		return Name == TEXT("photo") ? EOffroadStyle::Photo : Name == TEXT("cartoon") ? EOffroadStyle::Toon : EOffroadStyle::Real;
	}();
	return Chosen;
}

UMaterialInterface* OffroadStyle::Material(const TCHAR* Name)
{
	const FString Full = FString::Printf(TEXT("M_%s%s"), Name, IsToon() ? TEXT("Cartoon") : TEXT("Reel"));
	UMaterialInterface* Found = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Styles/%s.%s"), *Full, *Full));
	if (!Found) { UE_LOG(LogOffroad, Error, TEXT("Materiau %s absent : lancer Tools/make-styles.sh"), *Full); }
	return Found;
}

void OffroadStyle::KeepOutOfLighting(UPrimitiveComponent* Mesh)
{
	Mesh->SetAffectDistanceFieldLighting(false);
	Mesh->SetAffectDynamicIndirectLighting(false);
}

UStaticMesh* OffroadStyle::Scan(const TCHAR* Path)
{
	const FString Full(Path);
	UStaticMesh* Found = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Decor/%s.%s"), *Full, *FPaths::GetBaseFilename(Full)));
	if (!Found) { UE_LOG(LogOffroad, Error, TEXT("Scan %s absent : lancer Tools/make-decor.sh"), Path); }
	return Found;
}

void OffroadStyle::SetMaps(UMaterialInstanceDynamic* Material)
{
	if (!FApp::CanEverRender()) { return; }
	static TStrongObjectPtr<UTexture2D> Cover, Ways, Outer, Slopes, OuterSlopes, Streams;
	if (!Cover)
	{
		UObject* Here = GetTransientPackage();
		Cover.Reset(OffroadMap::MakeCover(Here));
		Ways.Reset(OffroadMap::MakeWays(Here));
		Outer.Reset(OffroadMap::MakeOuterCover(Here));
		Slopes.Reset(OffroadMap::MakeNormals(Here));
		OuterSlopes.Reset(OffroadMap::MakeOuterNormals(Here));
		Streams.Reset(OffroadMap::MakeStreams(Here));
	}
	Material->SetTextureParameterValue(TEXT("Sols"), Cover.Get());
	Material->SetTextureParameterValue(TEXT("Pistes"), Ways.Get());
	Material->SetTextureParameterValue(TEXT("PourtourSols"), Outer.Get());
	Material->SetTextureParameterValue(TEXT("Normales"), Slopes.Get());
	Material->SetTextureParameterValue(TEXT("PourtourNormales"), OuterSlopes.Get());
	Material->SetTextureParameterValue(TEXT("Torrents"), Streams.Get());
}

void OffroadStyle::Dress(UPrimitiveComponent* Mesh, EStuff Stuff, const FLinearColor& Color)
{
	if (IsPhoto()) { return; }
	UMaterialInstanceDynamic* Look = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
	if (!Look) { return; }
	Look->SetVectorParameterValue(TEXT("Color"), Color);
	Look->SetScalarParameterValue(TEXT("Matiere"), static_cast<float>(Stuff));
}

void OffroadStyle::Glow(UPrimitiveComponent* Mesh, float Strength)
{
	if (IsPhoto()) { return; }
	if (UMaterialInstanceDynamic* Look = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0))) { Look->SetScalarParameterValue(TEXT("Lueur"), Strength); }
}

static TArray<TWeakObjectPtr<UPrimitiveComponent>> Panes;

void OffroadStyle::AddWindow(UPrimitiveComponent* Mesh) { Panes.Add(Mesh); }

void OffroadStyle::LightWindows(const UWorld* World, double Night)
{
	// Le verre est presque noir : c'est sa teinte de lampe qui brille.
	const bool bLit = Night > 0.45;
	Panes.RemoveAllSwap([](const TWeakObjectPtr<UPrimitiveComponent>& One) { return !One.IsValid(); });
	for (const TWeakObjectPtr<UPrimitiveComponent>& One : Panes)
	{
		UMaterialInstanceDynamic* Look = One->GetWorld() == World ? Cast<UMaterialInstanceDynamic>(One->GetMaterial(0)) : nullptr;
		if (!Look) { continue; }
		Look->SetVectorParameterValue(TEXT("Color"), bLit ? FLinearColor(1.0f, 0.52f, 0.17f) : FLinearColor(0.05f, 0.07f, 0.09f));
		Look->SetScalarParameterValue(TEXT("Lueur"), bLit ? 1.3f : 0.0f);
	}
}

UStaticMesh* OffroadStyle::SoftCube(
const FVector& SizeCm)
{
	static TMap<FIntVector, TStrongObjectPtr<UStaticMesh>> Made;
	TStrongObjectPtr<UStaticMesh>& Mesh = Made.FindOrAdd(FIntVector(FMath::RoundToInt32(SizeCm.X * 2), FMath::RoundToInt32(SizeCm.Y * 2), FMath::RoundToInt32(SizeCm.Z * 2)));
	if (Mesh) { return Mesh.Get(); }
	// L'arrondi, en cm, puis dans l'echelle de chaque axe : le composant etire ce cube d'un metre.
	const double Least = FMath::Max(0.5, SizeCm.GetMin());
	const double Round = FMath::Clamp(Least * (IsToon() ? 0.24 : 0.10), 0.1, IsToon() ? 7.0 : 2.0);
	const FVector3f R(FVector(Round) / SizeCm.ComponentMax(FVector(0.5)));
	constexpr int32 Steps = 3;                        // facettes de l'arrondi
	FOffroadMesh M;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		for (const float Side : { -1.0f, 1.0f })
		{
			const int32 U = (Axis + 1) % 3, V = (Axis + 2) % 3;
			// Une face, bordee de la moitie de ses arrondis.
			TArray<float, TInlineAllocator<12>> Turn;
			for (int32 I = 0; I <= Steps; ++I) { Turn.Add(-0.25f * UE_PI * (1.0f - static_cast<float>(I) / Steps)); }
			for (int32 I = 0; I <= Steps; ++I) { Turn.Add(0.25f * UE_PI * I / Steps); }
			const int32 Wide = Turn.Num(), First = M.Points.Num();
			for (int32 I = 0; I < Wide; ++I)
			{
				for (int32 J = 0; J < Wide; ++J)
				{
					FVector3f N, At;
					N[Axis] = Side;
					N[U] = FMath::Tan(Turn[I]);
					N[V] = FMath::Tan(Turn[J]);
					N = N.GetSafeNormal();
					At[Axis] = Side * (0.5f - R[Axis]) + N[Axis] * R[Axis];
					At[U] = (I <= Steps ? -1.0f : 1.0f) * (0.5f - R[U]) + N[U] * R[U];
					At[V] = (J <= Steps ? -1.0f : 1.0f) * (0.5f - R[V]) + N[V] * R[V];
					M.Add(At, (N / R).GetSafeNormal(), FVector4f(1, 1, 1, 1), FVector2f(static_cast<float>(I) / (Wide - 1), static_cast<float>(J) / (Wide - 1)));
				}
			}
			for (int32 I = 0; I + 1 < Wide; ++I) { for (int32 J = 0; J + 1 < Wide; ++J) { const int32 A = First + I * Wide + J; M.Quad(A, A + 1, A + Wide + 1, A + Wide); } }
		}
	}
	// Le composant etire aussi les normales, dans l'autre sens : N / R redonne la bonne direction une fois etiree.
	Mesh.Reset(M.Make(TEXT("Cube"), nullptr, true));
	return Mesh.Get();
}
