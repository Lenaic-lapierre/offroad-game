#include "OffroadGameState.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "OffroadAlp.h"
#include "OffroadGarage.h"
#include "OffroadItemActor.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadPairTest.h"
#include "OffroadPicture.h"
#include "OffroadShapes.h"
#include "OffroadShowroom.h"
#include "OffroadSoundscape.h"
#include "OffroadSpray.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"
#include "OffroadWeatherView.h"

void AOffroadGameState::BeginPlay()
{
	Super::BeginPlay();
	// Chez l'hote, AOffroadGameMode s'en charge avant l'arrivee du joueur.
	if (GetNetMode() != NM_Client || Terrain) { return; }
	BuildValley();
	PlaceItems(false);
}

void AOffroadGameState::BuildValley()
{
	UWorld* World = GetWorld();
	OffroadMap::Load();
	BuildSky();
	Terrain = World->SpawnActor<AOffroadTerrain>();
	Garage = World->SpawnActor<AOffroadGarage>(AOffroadGarage::StaticClass(), FTransform(AOffroadTerrain::OnGround(0, 0)));
	if (!offroad::valley::OnTestGround || FParse::Param(FCommandLine::Get(), TEXT("OffroadPlacePieces"))) { World->SpawnActor<AOffroadShowroom>(AOffroadShowroom::StaticClass(), FTransform(AOffroadTerrain::OnGround(0, 0)))->Build(); }
	// Le meme nom dans tous les jeux : quelqu'un debout sur la jeep est montre au bon endroit chez les autres.
	FActorSpawnParameters Named;
	Named.Name = TEXT("Jeep");
	Jeep = World->SpawnActor<AOffroadJeepPawn>(AOffroadJeepPawn::StaticClass(),
		FTransform(AOffroadTerrain::OnGround(0, 0, AOffroadJeepPawn::MountHeightCm + 12.0)), Named);
	Jeep->SetNetAddressable();

	AOffroadWeatherView* Weather = World->SpawnActor<AOffroadWeatherView>();
	Weather->Build(Terrain, Jeep, Garage, Sky);
	Jeep->SetTerrain(Terrain);
	World->SpawnActor<AOffroadSpray>()->Build(Terrain, Jeep, Garage);
	Sound = World->SpawnActor<AOffroadSoundscape>();
	Sound->Build(Terrain, Jeep, Garage);
	Link = World->SpawnActor<AOffroadLink>();
	Alps = World->SpawnActor<AOffroadAlp>();
	Alps->Build();
	Link->Build(Terrain, Jeep);

	FString Side;
	if (FParse::Value(FCommandLine::Get(), TEXT("OffroadPair="), Side)) { World->SpawnActor<AOffroadPairTest>()->Begin(Side); }
}

void AOffroadGameState::BuildSky()
{
	UWorld* World = GetWorld();
	// Le soleil et la lune. AOffroadWeatherView les fait tourner avec l'heure.
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>();
	Sun->SetMobility(EComponentMobility::Movable);
	Sky.Sun = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());
	Sky.Sun->SetIntensity(7.0f);
	Sky.Sun->SetLightColor(FLinearColor(1.0f, 0.97f, 0.92f));
	Sky.Sun->SetAtmosphereSunLight(true);
	Sky.Sun->SetLightSourceAngle(0.7f);
	if (OffroadStyle::IsReal())
	{
		Sky.Sun->SetLightSourceAngle(1.1f);
		Sky.Sun->ContactShadowLength = 22.0f;
		Sky.Sun->ContactShadowLengthInWS = true;
		// Ces petites ombres de contact sont pour l'herbe, qui n'en a pas d'autres. Tout ce qui porte deja une vraie ombre s'en passe :
		// les plis du sol faisaient de longs traits noirs, vus de loin.
		Sky.Sun->ContactShadowCastingIntensity = 0.0f;
		Sky.Sun->ContactShadowNonCastingIntensity = 0.55f;
		Sky.Sun->bCastCloudShadows = true;
		Sky.Sun->CloudShadowStrength = 0.75f;
		Sky.Sun->CloudShadowExtent = 14.0f;
		Sky.Sun->SetEnableLightShaftBloom(true);
		Sky.Sun->SetBloomScale(0.06f);
		Sky.Sun->SetVolumetricScatteringIntensity(1.6f);
		Sky.Sun->MarkRenderStateDirty();
	}

	ADirectionalLight* Moon = World->SpawnActor<ADirectionalLight>();
	Moon->SetMobility(EComponentMobility::Movable);
	Sky.Moon = Cast<UDirectionalLightComponent>(Moon->GetLightComponent());
	Sky.Moon->SetVisibility(false);
	Sky.Moon->SetLightColor(FLinearColor(0.60f, 0.76f, 1.0f));
	Sky.Moon->SetAtmosphereSunLight(true);
	Sky.Moon->SetAtmosphereSunLightIndex(1);
	Sky.Moon->SetAtmosphereSunDiskColorScale(FLinearColor::Black);   // son disque est peint dans le ciel, avec ses taches
	Sky.Moon->SetLightSourceAngle(1.1f);
	Sky.Moon->SetVolumetricScatteringIntensity(1.2f);

	// L'atmosphere commence au niveau de la mer, plus bas que le garage.
	ASkyAtmosphere* Air = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FTransform(FVector(0, 0, offroad::World::SeaM * 100.0 - 200.0)));
	Sky.Air = Air->GetComponent();
	Sky.Air->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform;
	Sky.Air->MarkRenderStateDirty();

	ASkyLight* Ambient = World->SpawnActor<ASkyLight>();
	Ambient->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Ambient->GetLightComponent()->SetRealTimeCaptureEnabled(true);
	Sky.Ambient = Ambient->GetLightComponent();

	// La brume est plus epaisse au fond de la grande vallee qu'au garage.
	AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FTransform(FVector(0, 0, offroad::World::SeaM * 100.0)));
	Sky.Fog = Fog->GetComponent();
	Sky.Fog->SetVolumetricFog(true);
	Sky.Fog->SetVolumetricFogScatteringDistribution(0.55f);

	// Exposition bornee, pour garder des ombres et des couleurs franches.
	APostProcessVolume* Look = World->SpawnActor<APostProcessVolume>();
	Sky.Picture = Look;
	Look->bUnbound = true;
	OffroadPicture::Prepare(Look->Settings);

	AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>();
	Sky.Clouds = Clouds->FindComponentByClass<UVolumetricCloudComponent>();
}

// --- Les pieces a trouver -------------------------------------------------------

namespace
{
	// Au bord de quelle piste, et ou : 0 au depart, 1 a l'arrivee. Plus c'est loin et raide, meilleure est la piece.
	constexpr int32 WreckPiste = 6;
	constexpr double WreckShare = 0.14;
	struct FFind { const char* Id; int32 Count, Piste; double Share; };
	const FFind Finds[] = {
		{ "arbre_arriere", 1, WreckPiste, WreckShare }, { "piston_98", 1, WreckPiste, WreckShare },      // a cote de l'epave
		{ "radiateur_renforce", 1, 7, 0.96 },                                                          // Zinal
		{ "turbo_petit", 1, 3, 0.96 }, { "ressort_rehausse", 4, 4, 0.42 },                              // St-Luc, Tignousa
		{ "admission_grand_debit", 1, 15, 0.96 },                                                      // Sorebois
		{ "bloc_6", 1, 9, 0.96 }, { "culasse_6", 1, 9, 0.96 }, { "piston_98_forge", 6, 9, 0.96 } };     // Grimentz

	// Pose au sol, meme loin de tout joueur : la, aucun sol solide n'existe encore.
	void Lay(UWorld* World, const offroad::Item& Object, const FVector2D& At, float YawDeg)
	{
		const auto H = [&](double DX, double DY) { return AOffroadTerrain::HeightM(At.X + DX, At.Y + DY); };
		const FVector Up = FVector(H(-0.4, 0) - H(0.4, 0), H(0, -0.4) - H(0, 0.4), 0.8).GetSafeNormal();
		AOffroadItemActor::Place(World, Object, FTransform(FRotationMatrix::MakeFromZX(Up, FRotator(0, YawDeg, 0).Vector()).ToQuat(), AOffroadTerrain::OnGround(At.X, At.Y)));
	}
}

void AOffroadGameState::LayFind(int32 Which, int32 Nth, const offroad::Item& Object) const
{
	const FFind& Find = Finds[Which];
	const FVector2D Spot = OffroadMap::Beside(Find.Piste, Find.Share);
	int32 Rank = Nth;
	for (int32 I = 0; I < Which; ++I) { if (Finds[I].Piste == Find.Piste && Finds[I].Share == Find.Share) { Rank += Finds[I].Count; } }
	// En rond, a portee de main les unes des autres. A l'epave, un peu plus loin de la carcasse.
	const FVector2D At = Spot + FVector2D(Find.Piste == WreckPiste ? 2.6 : 0.9, 0).GetRotated(50.0 * Rank);
	Lay(GetWorld(), Object, At, 70.0f * Rank);
}

void AOffroadGameState::Rehome(const offroad::Item& Object, int32& Loose) const
{
	for (int32 I = 0; I < UE_ARRAY_COUNT(Finds); ++I)
	{
		if (Object.Spec->Id != Finds[I].Id) { continue; }
		int32 There = 0;
		const FVector2D Spot = OffroadMap::Beside(Finds[I].Piste, Finds[I].Share);
		for (TActorIterator<AOffroadItemActor> It(GetWorld()); It; ++It) { There += It->GetItem().Spec->Id == Object.Spec->Id && FVector2D::Distance(FVector2D(It->GetActorLocation()) * 0.01, Spot) < 6.0 ? 1 : 0; }
		if (There < Finds[I].Count) { LayFind(I, There, Object); return; }
	}
	Lay(GetWorld(), Object, FVector2D(10.0 + 1.1 * (Loose / 2), Loose % 2 ? 6.5 : -6.5), 0.0f);
	++Loose;
}

void AOffroadGameState::PlaceItems(bool bThings)
{
	UWorld* World = GetWorld();
	const auto Put = [World, bThings](const char* Id, double X, double Y, float Yaw = 0.0f, double Condition = 1.0)
	{
		if (!bThings) { return; }
		AOffroadItemActor::Drop(World, offroad::MakeItem(Id, Condition), AOffroadTerrain::OnGround(X, Y, 60.0), Yaw);
	};

	// Au garage : de quoi partir.
	Put("boite_outils", -2.9, -3.8, 90);
	Put("cric", -2.0, -3.9, 0);
	Put("sangles", -1.2, -3.9, 20);
	Put("roue_origine", 0.2, -3.7);
	Put("lampe", -2.9, -2.9);
	Put("carte", -3.0, -2.5);
	Put("piston_98", -2.8, 3.9);
	Put("piston_98", -2.5, 3.9);
	Put("palan_portable", 6.5, -5.6, 5);
	for (int32 I = 0; I < 3; ++I) { Put("planche", 7.5, -6.6 - 0.35 * I, 0); }
	Put("buche", 7.5, -8.0, 4);

	const bool bTest = offroad::valley::OnTestGround;
	// L'epave : au bord de la piste de Mission. Sur le terrain d'essai, atteignable en simple traction.
	const FVector2D WreckAt = bTest ? FVector2D(94.0, -55.0) : OffroadMap::Beside(WreckPiste, WreckShare);
	const FVector Wreck = AOffroadTerrain::OnGround(WreckAt.X, WreckAt.Y);
	AActor* Shell = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Shell);
	Shell->SetRootComponent(Root);
	Root->RegisterComponent();
	Shell->SetActorLocationAndRotation(Wreck, FRotator(4, 35, -9));
	const FLinearColor Rust(0.22f, 0.09f, 0.04f);
	const auto Part = [&](const FVector& Center, const FVector& Size)
	{
		OffroadShapes::Add(Shell, Root, OffroadShapes::EShape::Cube, Center, Size, Rust)->SetCollisionProfileName(TEXT("BlockAll"));
	};
	Part(FVector(0, 0, 45), FVector(320, 140, 50));
	Part(FVector(110, 0, 80), FVector(110, 120, 25));
	Part(FVector(-30, 0, 110), FVector(130, 135, 6));
	for (const double X : { -92.0, 32.0 }) { for (const double Y : { -64.0, 64.0 }) { Part(FVector(X, Y, 90), FVector(5, 5, 44)); } }

	if (!bTest)
	{
		if (!bThings) { return; }
		for (int32 I = 0; I < UE_ARRAY_COUNT(Finds); ++I) { for (int32 K = 0; K < Finds[I].Count; ++K) { LayFind(I, K, offroad::MakeItem(Finds[I].Id)); } }
		return;
	}
	Put("arbre_arriere", 91.0, -51.2, 70);
	Put("piston_98", 92.6, -51.8);

	// Recompenses sur les cotes.
	Put("turbo_petit", 72.0, 34.0, 30);
	for (int32 I = 0; I < 4; ++I) { Put("ressort_rehausse", 57.0 + 0.6 * I, -36.0); }

	// Au-dela de la boue et du sable : il faut le 4x4.
	Put("admission_grand_debit", 185.0, -24.0);
	Put("radiateur_renforce", 187.0, 22.0);
	Put("bloc_6", 277.0, 12.0, 20);
	Put("culasse_6", 278.0, 13.4, 20);
	for (int32 I = 0; I < 6; ++I) { Put("piston_98_forge", 276.0 + 0.3 * I, 10.4); }
}
