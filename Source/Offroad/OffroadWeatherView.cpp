#include "OffroadWeatherView.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkyLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Offroad.h"
#include "OffroadAlp.h"
#include "OffroadDam.h"
#include "OffroadForest.h"
#include "OffroadScree.h"
#include "OffroadGarage.h"
#include "OffroadHorizon.h"
#include "OffroadJeepPawn.h"
#include "OffroadMap.h"
#include "OffroadMeadow.h"
#include "OffroadMesh.h"
#include "OffroadPicture.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"
#include "OffroadWaters.h"

namespace
{
	// Bien plus claire qu'une vraie lune, a cote du soleil de 8,4 : on doit pouvoir marcher sans lampe.
	constexpr double MoonLux = 0.16;
	// En dessous de cette clarte moyenne, la nuit reste sombre.
	constexpr double NightEye = 0.1, NightEyeToon = 2.3;   // le ciel peint du style cartoon est bien plus lumineux
}

AOffroadWeatherView::AOffroadWeatherView()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AOffroadWeatherView::Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep, AOffroadGarage* InGarage,
	const FOffroadSky& InSky)
{
	Terrain = InTerrain;
	Jeep = InJeep;
	Garage = InGarage;
	Look = InSky;
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
	{
		CloudMaterial = UMaterialInstanceDynamic::Create(Material, this);
		CloudMaterial->SetVectorParameterValue(TEXT("Storm_LightningColor"), FLinearColor(0, 0, 0, 10));   // pas d'orage, juste la pluie
		if (Look.Clouds) { Look.Clouds->SetMaterial(CloudMaterial); }
	}
	Horizon = GetWorld()->SpawnActor<AOffroadHorizon>();
	Forest = GetWorld()->SpawnActor<AOffroadForest>();
	Scree = GetWorld()->SpawnActor<AOffroadScree>();
	if (!OffroadStyle::IsPhoto()) { GetWorld()->SpawnActor<AOffroadMeadow>()->Build(Terrain); }
	if (!OffroadStyle::IsPhoto())
	{
		if (UMaterialInterface* Sky = OffroadStyle::Material(TEXT("Ciel")))
		{
			Dome = NewObject<UStaticMeshComponent>(this);
			DomeLook = UMaterialInstanceDynamic::Create(Sky, this);
			Dome->SetStaticMesh(FOffroadMesh::Ball(4).Make(TEXT("Ciel"), DomeLook));
			Dome->SetMaterial(0, DomeLook);
			Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Dome->SetCastShadow(false);
			Dome->SetWorldScale3D(FVector(80000.0));
			Dome->SetupAttachment(GetRootComponent());
			Dome->RegisterComponent();
		}
	}
	if (OffroadStyle::IsToon())
	{
		if (Look.Clouds) { Look.Clouds->SetVisibility(false); }
		if (UMaterialInterface* Drawn = OffroadStyle::Material(TEXT("Image"))) { Look.Picture->Settings.AddBlendable(Drawn, 1.0f); }
	}
	if (UMaterialInterface* Haze = OffroadStyle::IsReal() && FApp::CanEverRender() ? OffroadStyle::Material(TEXT("Brume")) : nullptr)
	{
		MistMap = OffroadMap::MakeMist(this);
		MistLook = UMaterialInstanceDynamic::Create(Haze, this);
		MistLook->SetTextureParameterValue(TEXT("Carte"), MistMap);
		Look.Picture->Settings.AddBlendable(MistLook, 0.0f);
		MistSlot = Look.Picture->Settings.WeightedBlendables.Array.Num() - 1;
	}
	Waters = GetWorld()->SpawnActor<AOffroadWaters>();
	Waters->Build(Terrain, Jeep);
	GetWorld()->SpawnActor<AOffroadDam>()->Build();
	UpdateSky(0.0, Terrain->GetHour());

	const auto Instances = [this](const TCHAR* Shape, int32 Count)
	{
		UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(this);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Shape));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->RegisterComponent();
		TArray<FTransform> Hidden;
		Hidden.Init(FTransform(FRotator::ZeroRotator, FVector(0, 0, -9000), FVector(0.001)), Count);
		Mesh->AddInstances(Hidden, false, true);
		Mesh->SetVisibility(false);
		return Mesh;
	};
	RainMesh = Instances(TEXT("/Engine/BasicShapes/Cube.Cube"), MaxRain);
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Pluie.M_Pluie"))) { RainLook = UMaterialInstanceDynamic::Create(Material, this); RainMesh->SetMaterial(0, RainLook); }
	FRandomStream Random(11);
	for (int32 I = 0; I < MaxRain; ++I) { RainSeeds.Add(FVector(Random.FRand(), Random.FRand(), Random.FRand())); }
}

void AOffroadWeatherView::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Terrain) { return; }
	const double Rain = Terrain->GetRain(), Water = Terrain->GetWater();
	// Le ciel se couvre avant les premieres gouttes, et se degage apres les dernieres.
	const double Want = Terrain->IsRaining() ? 1.0 : Rain;
	if (!FMath::IsNearlyEqual(Gloom, Want, 0.0005) || Hour != Terrain->GetHour() || FMath::Abs(Water - MistWater) > 0.004) { MistWater = Water; UpdateSky(FMath::FInterpConstantTo(Gloom, Want, DeltaSeconds, 1.0 / 14.0), Terrain->GetHour()); }
	Horizon->SetWeather(Rain, Water);
	// Les fenetres s'allument au crepuscule.
	const bool bEvening = Night > 0.45;
	if (bEvening != bWindowsLit)
	{
		bWindowsLit = bEvening;
		OffroadStyle::LightWindows(GetWorld(), Night);
		if (const AOffroadAlp* Alps = AOffroadAlp::Get(GetWorld())) { Alps->LightDoors(bEvening); }
	}
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (Dome && Local && Local->PlayerCameraManager) { Dome->SetWorldLocation(Local->PlayerCameraManager->GetCameraLocation()); }
	SetExposure();

	UpdateRain(GetWorld()->GetTimeSeconds());
}

void AOffroadWeatherView::UpdateSky(double NewGloom, double NewHour)
{
	Gloom = NewGloom;
	Hour = NewHour;
	Night = offroad::NightAt(Hour);
	const offroad::Heaven Sun = offroad::SunAt(Hour), Moon = offroad::MoonAt(Hour);
	const auto Turn = [](UDirectionalLightComponent* Light, const offroad::Heaven& From) { Light->SetWorldRotation(FVector(-From.Dir[0], -From.Dir[1], -From.Dir[2]).Rotation()); };
	// La lumiere du jour qui rebondit sur le sol : pleine quand le soleil est haut, nulle au crepuscule.
	const double Day = offroad::noise::Smooth(-3.0, 18.0, Sun.HeightDeg);
	const double G = FMath::SmoothStep(0.0, 1.0, Gloom);
	const float F = static_cast<float>(G);
	const bool bReal = OffroadStyle::IsReal();
	Look.Sun->SetIntensity(FMath::Lerp(bReal ? 8.4 : 7.0, 0.45, G));
	Turn(Look.Sun, Sun);
	// Sous l'horizon, il rougit encore le ciel, mais n'eclaire plus le sol : ses ombres ne servent plus.
	Look.Sun->SetVisibility(Sun.HeightDeg > -14.0);
	const bool bUp = Sun.HeightDeg > -2.0;
	Look.Sun->SetCastShadows(bUp);
	if (Look.Sun->LightingChannels.bChannel0 != bUp) { Look.Sun->SetLightingChannels(bUp, false, !bUp); }   // sans ombres, il eclairerait les pentes par en dessous
	Turn(Look.Moon, Moon);
	// Elle n'eclaire vraiment qu'une fois haute, et la nuit bien tombee : au crepuscule, c'est encore le ciel qui eclaire.
	const double Moonlight = MoonLux * offroad::noise::Smooth(0.55, 1.0, Night) * offroad::noise::Smooth(2.0, 16.0, Moon.HeightDeg);
	// Une seule des deux compte pour la brume et la poussiere.
	Look.Sun->SetForwardShadingPriority(Sun.HeightDeg > -3.0 ? 2 : 0);
	Look.Moon->SetForwardShadingPriority(1);
	Look.Moon->SetVisibility(Moonlight > 0.0);
	Look.Moon->SetIntensity(static_cast<float>(Moonlight * FMath::Lerp(1.0, 0.45, G)));
	// Pres de l'horizon, l'air le rougit deja : sa propre teinte tire alors un peu vers le rose, sinon tout devient moutarde.
	const float Low = static_cast<float>(1.0 - offroad::noise::Smooth(4.0, 20.0, Sun.HeightDeg));
	const float Last = static_cast<float>(1.0 - offroad::noise::Smooth(-1.0, 5.0, Sun.HeightDeg));
	const FLinearColor Warm = FMath::Lerp(FLinearColor(0.96f, 0.90f, 1.22f), FLinearColor(0.74f, 1.62f, 1.50f), Last);   // au dernier moment : rose dore, pas rouge sang
	Look.Sun->SetLightColor(FMath::Lerp(bReal ? FMath::Lerp(FLinearColor(1.0f, 0.945f, 0.86f), Warm, Low) : FLinearColor(1.0f, 0.97f, 0.92f), FLinearColor(0.86f, 0.90f, 0.95f), F));
	// Le sol eclaire renvoie un peu de lumiere vers le haut : sans elle, le dessous des pierres et des branches est tout noir.
	if (bReal && Look.Ambient) { Look.Ambient->SetLowerHemisphereColor(FMath::Lerp(FLinearColor(0.0008f, 0.0011f, 0.0014f), FMath::Lerp(FLinearColor(0.095f, 0.098f, 0.055f), FLinearColor(0.040f, 0.043f, 0.040f), F), static_cast<float>(Day))); }
	// Une brume de fin d'apres-midi au fond des vallees : elle separe les plans, comme sur une photo de montagne.
	Look.Fog->SetFogDensity(FMath::Lerp(bReal ? 0.0042 : 0.0004, 0.012, FMath::Square(G)));
	Look.Fog->SetFogHeightFalloff(FMath::Lerp(bReal ? 0.018 : 0.030, 0.010, G));
	// Un ciel de pluie n'est pas bleu : la lumiere s'est melangee dans les nuages.
	Look.Air->SetSkyLuminanceFactor(FMath::Lerp(FLinearColor::White, FLinearColor(1.50f, 1.06f, 0.72f) * 1.9f, F));
	Look.Air->SetMieScatteringScale(FMath::Lerp(0.003996f, 0.030f, F));
	Look.Air->SetAerialPespectiveViewDistanceScale(FMath::Lerp(1.7f, 1.0f, F));   // montagnes bleutees au loin
	if (CloudMaterial)
	{
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), FMath::Lerp(-0.2, 0.42, G));
		CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), FMath::Lerp(0.008, 0.030, G));
		CloudMaterial->SetScalarParameterValue(TEXT("StormClouds"), G);
	}
	if (DomeLook)
	{
		const auto Vector = [this](const TCHAR* Name, const offroad::Heaven& H) { DomeLook->SetVectorParameterValue(Name, FLinearColor(static_cast<float>(H.Dir[0]), static_cast<float>(H.Dir[1]), static_cast<float>(H.Dir[2]))); };
		DomeLook->SetScalarParameterValue(TEXT("Gris"), F);
		DomeLook->SetScalarParameterValue(TEXT("Nuit"), static_cast<float>(Night));
		DomeLook->SetScalarParameterValue(TEXT("Tour"), static_cast<float>(offroad::StarTurn(Hour)));
		Vector(TEXT("Soleil"), Sun);
		Vector(TEXT("Lune"), Moon);
		Dome->SetVisibility(OffroadStyle::IsToon() || Night > 0.02);
	}
	if (RainLook) { RainLook->SetScalarParameterValue(TEXT("Lumiere"), static_cast<float>(FMath::Lerp(1.0, 0.09, Night))); }
	OffroadPicture::Set(Look.Picture->Settings, G, Night);
	UpdateMist(Sun, Moon, Moonlight, G);
	SetExposure();
}

void AOffroadWeatherView::UpdateMist(const offroad::Heaven& Sun, const offroad::Heaven& Moon, double Moonlight, double Grey)
{
	Mist = offroad::MistAt(Hour, Terrain->GetWater(), Terrain->GetRain());
	if (!MistLook) { return; }
	// Sans brume, l'effet ne coute rien : il n'est pas calcule.
	static const bool bWithout = FParse::Param(FCommandLine::Get(), TEXT("OffroadSansBrume"));   // pour comparer, et pour mesurer ce qu'elle coute
	const bool bAny = !bWithout && (Mist.Valley > 0.01 || Mist.Woods > 0.01);
	Look.Picture->Settings.WeightedBlendables.Array[MistSlot].Weight = bAny ? 1.0f : 0.0f;
	if (!bAny) { return; }
	const auto Put = [this](const TCHAR* Name, const FLinearColor& Value) { MistLook->SetVectorParameterValue(Name, Value); };
	// La lumiere qui arrive dans la brume : le soleil deja rougi par l'air, ou la lune.
	const bool bSun = Sun.HeightDeg > -1.5;
	const offroad::Heaven& Light = bSun ? Sun : Moon;
	FLinearColor Direct = Look.Moon->GetLightColor() * static_cast<float>(Moonlight);
	if (bSun) { Direct = Look.Sun->GetLightColor() * Look.Air->GetAtmosphereTransmitanceOnGroundAtPlanetTop(Look.Sun) * (Look.Sun->Intensity * static_cast<float>(offroad::noise::Smooth(-1.5, 1.5, Sun.HeightDeg))); }
	// Dans la brume, la lumiere rebondit de goutte en goutte et se melange : au couchant, elle est rose, pas rouge vif.
	const float Grey1 = Direct.R * 0.35f + Direct.G * 0.45f + Direct.B * 0.20f;
	Direct = FMath::Lerp(Direct, FLinearColor(Grey1, Grey1, Grey1), 0.45f);
	Put(TEXT("Soleil"), FLinearColor(static_cast<float>(Light.Dir[0]), static_cast<float>(Light.Dir[1]), static_cast<float>(Light.Dir[2])));
	Put(TEXT("Lumiere"), Direct);
	// Et celle du ciel tout entier : bleue le jour, mauve au crepuscule, grise sous la pluie.
	const float Day = static_cast<float>(offroad::noise::Smooth(-7.0, 22.0, Sun.HeightDeg)), Dusk = static_cast<float>(offroad::noise::Smooth(-13.0, -4.0, Sun.HeightDeg) * (1.0 - offroad::noise::Smooth(-2.0, 7.0, Sun.HeightDeg)));
	FLinearColor Vault = FLinearColor(0.30f, 0.40f, 0.56f) * Day + FLinearColor(0.055f, 0.046f, 0.078f) * Dusk + FLinearColor(0.0050f, 0.0075f, 0.0125f) * static_cast<float>(Night);
	Vault = FMath::Lerp(Vault, FLinearColor(0.34f, 0.36f, 0.38f) * (0.1f + 0.9f * Day), static_cast<float>(Grey) * (1.0f - static_cast<float>(Night)));
	Put(TEXT("Ciel"), Vault);
	MistLook->SetScalarParameterValue(TEXT("Vallee"), static_cast<float>(Mist.Valley));
	MistLook->SetScalarParameterValue(TEXT("Bois"), static_cast<float>(Mist.Woods));
}

// En altitude, la neige fait fermer l'oeil : sans correction, elle deviendrait grise et le ciel noir.
void AOffroadWeatherView::SetExposure()
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const double High = Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation().Z * 0.01 : 0.0;
	const double Style = OffroadStyle::IsToon() ? 0.42 : OffroadStyle::IsReal() ? 0.58 : 0.0;
	Look.Picture->Settings.AutoExposureBias = static_cast<float>(Style + FMath::Lerp(-0.35, -0.35 + 0.65 * offroad::noise::Smooth(900.0, 1900.0, High), 1.0 - FMath::SmoothStep(0.0, 1.0, Gloom)));
	// L'oeil s'habitue au noir, mais pas completement : sinon, la nuit serait claire comme le jour.
	Look.Picture->Settings.AutoExposureMinBrightness = static_cast<float>(FMath::Lerp(-10.0, OffroadStyle::IsToon() ? NightEyeToon : NightEye, FMath::Sqrt(Night)));
}

void AOffroadWeatherView::UpdateRain(double Time)
{
	const int32 Count = FMath::RoundToInt32(MaxRain * Terrain->GetRain());
	if (Count <= 0)
	{
		if (bRainShown) { RainMesh->SetVisibility(false); bRainShown = false; }
		return;
	}
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->PlayerCameraManager) { return; }
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
	const FTransform Cab = Jeep->GetActorTransform();
	constexpr double Box = 1300.0, High = 900.0, Fall = 850.0;
	const FVector Wind(130.0, 60.0, 0.0);
	const FRotator Lean = FVector(Wind.X, Wind.Y, -Fall).ToOrientationRotator();
	const auto Wrap = [](double V, double Size) { return V - Size * FMath::FloorToDouble(V / Size); };

	Places.SetNumUninitialized(MaxRain, EAllowShrinking::No);
	for (int32 I = 0; I < MaxRain; ++I)
	{
		const FVector& S = RainSeeds[I];
		const double Speed = Fall * (0.85 + 0.3 * S.X);
		const FVector At(Eye.X + Wrap(S.X * Box + Wind.X * Time - Eye.X, Box) - Box * 0.5, Eye.Y + Wrap(S.Y * Box + Wind.Y * Time - Eye.Y, Box) - Box * 0.5,
			Eye.Z + Wrap(S.Z * High - Speed * Time - Eye.Z, High) - High * 0.4);
		const FVector In = Cab.InverseTransformPosition(At);
		// Il ne pleut ni dans le garage, ni sous le toit de la jeep.
		const bool bCovered = I >= Count || FVector::DistSquared(At, Eye) < 160.0 * 160.0 || (Garage->Contains(At) && At.Z < Garage->GetActorLocation().Z + 430.0)
			|| (FMath::Abs(In.X + 22.0) < 74.0 && FMath::Abs(In.Y) < 72.0 && In.Z > -20.0 && In.Z < 108.0);
		Places[I] = FTransform(Lean.Quaternion() * FRotator(90, 0, 0).Quaternion(), At, bCovered ? FVector(0.0001) : FVector(0.0028, 0.0028, 0.38));
	}
	RainMesh->BatchUpdateInstancesTransforms(0, Places, true, true, true);
	if (!bRainShown) { RainMesh->SetVisibility(true); bRainShown = true; }
}
