#include "OffroadGarage.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "OffroadPartShapes.h"
#include "OffroadShapes.h"
#include "OffroadStyle.h"

AOffroadGarage::AOffroadGarage()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AOffroadGarage::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Wall(0.30f, 0.20f, 0.13f), Timber(0.10f, 0.07f, 0.05f), Bench(0.22f, 0.24f, 0.26f);
	const FLinearColor Stone(0.27f, 0.26f, 0.24f), Floor(0.25f, 0.25f, 0.24f), Slate(0.10f, 0.105f, 0.11f), Pale(0.30f, 0.17f, 0.08f), Glass(0.05f, 0.07f, 0.09f), White(0.72f, 0.70f, 0.64f);
	// Pour les yeux seulement.
	const auto Trim = [&](const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* Mesh = OffroadShapes::Add(this, GetRootComponent(), OffroadShapes::EShape::Cube, Center, Size, Color, Turn);
		OffroadStyle::Dress(Mesh, Color == Stone || Color == Floor ? EStuff::Stone : Color == Wall || Color == Timber || Color == Pale ? EStuff::Wood : Color == Slate ? EStuff::Slate : Color == Glass ? EStuff::Glass : Color == Bench ? EStuff::Metal : EStuff::Paint, Color);
		if (Color == Glass) { OffroadStyle::AddWindow(Mesh); }
		return Mesh;
	};
	const auto Solid = [&](const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* Mesh = Trim(Center, Size, Color, Turn);
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		return Mesh;
	};
	Solid(FVector(-420, 0, 205), FVector(20, 980, 430), Wall);
	Solid(FVector(0, -480, 205), FVector(840, 20, 430), Wall);
	Solid(FVector(0, 480, 205), FVector(840, 20, 430), Wall);
	Solid(FVector(0, 0, 428), FVector(860, 980, 16), Timber);
	for (const double Side : { -1.0, 1.0 })
	{
		Solid(FVector(410, Side * 470, 205), FVector(24, 24, 430), Timber);
	}
	// La dalle, a ras du sol : les roues touchent toujours le vrai sol.
	Trim(FVector(-2, 0, -9), FVector(856, 964, 20), Floor);
	Trim(FVector(446, 0, -10), FVector(40, 940, 20), Stone);
	// Un soubassement de pierre, des poteaux et une lisse.
	Trim(FVector(-428, 0, 25), FVector(26, 1010, 110), Stone);
	for (const double Side : { -1.0, 1.0 })
	{
		Trim(FVector(0, Side * 488, 25), FVector(860, 26, 110), Stone);
		for (const double X : { -424.0, -140.0, 140.0 }) { Trim(FVector(X, Side * 491, 250), FVector(18, 10, 340), Timber); }
		// Une fenetre de chaque cote, vers l'arriere. On ne la voit que de dehors et de dedans, le mur reste plein.
		Trim(FVector(-280, Side * 489, 235), FVector(120, 12, 90), Glass);
		for (const double End : { -1.0, 1.0 }) { Trim(FVector(-280 + End * 62.0, Side * 493, 235), FVector(9, 14, 104), White); Trim(FVector(-280, Side * 493, 235 + End * 48.0), FVector(130, 14, 9), White); }
		Trim(FVector(-280, Side * 494, 235), FVector(5, 12, 92), White);
	}
	Trim(FVector(414, 0, 398), FVector(26, 960, 44), Timber);
	// Le toit a deux pans, le pignon vers la cour.
	constexpr double Pitch = 21.0, Half = 560.0, Under = 436.0;
	const double Rise = FMath::Tan(FMath::DegreesToRadians(Pitch));
	for (int32 I = 0; I < 6; ++I)
	{
		const double Step = 490.0 * Rise / 6.0;
		for (const double End : { -416.0, 408.0 }) { Trim(FVector(End, 0, Under + (I + 0.5) * Step), FVector(16, 980.0 - 2.0 * (I + 1) * Step / Rise, Step + 1.0), Wall); }
	}
	for (const double Side : { -1.0, 1.0 })
	{
		const double Low = Under + (490.0 - Half) * Rise, High = Under + 490.0 * Rise, Across = Half / FMath::Cos(FMath::DegreesToRadians(Pitch));
		Solid(FVector(20, Side * 0.5 * Half, 0.5 * (Low + High) + 9.0), FVector(1010, Across + 8.0, 14), Slate, FRotator(0, 0, Side * Pitch));
		for (const double End : { -484.0, 524.0 }) { Trim(FVector(End, Side * 0.5 * Half, 0.5 * (Low + High) + 1.0), FVector(7, Across + 10.0, 26), Pale, FRotator(0, 0, Side * Pitch)); }
	}
	// Au fond : une etagere et quelques caisses.
	for (const double Z : { 120.0, 185.0 }) { Trim(FVector(-388, 250, Z), FVector(44, 330, 5), Pale); }
	for (const double Y : { 95.0, 405.0 }) { Trim(FVector(-388, Y, 95), FVector(42, 7, 190), Timber); }
	for (int32 I = 0; I < 6; ++I) { Trim(FVector(-388 + 4 * (I % 3), 125.0 + 52.0 * I, (I % 2 ? 187.5 : 122.5) + 14.0), FVector(30, 34 + 4 * (I % 3), 28), I % 3 == 0 ? Bench : I % 3 == 1 ? Timber : Pale); }
	// Etabli pour le moteur.
	Solid(FVector(150, 330, 40), FVector(150, 90, 80), Bench);
	Trim(FVector(150, 330, 81), FVector(158, 98, 6), Pale);
	// Pont elevateur : deux colonnes et des bras qui montent sous la jeep.
	const FLinearColor Blue(0.03f, 0.10f, 0.30f);
	for (const double Side : { -1.0, 1.0 })
	{
		Solid(FVector(0, Side * 165, 130), FVector(30, 24, 260), Blue);
		for (const double Along : { -75.0, 75.0 })
		{
			LiftArms.Add(OffroadShapes::Add(this, GetRootComponent(), OffroadShapes::EShape::Cube, FVector(Along * 0.5, Side * 108, 12), FVector(130, 12, 9), Blue,
				FRotator(0, Side * Along > 0 ? 40 : -40, 0)));
		}
	}
	// Poutre roulante, chariot et chaine, pour sortir le moteur.
	Beam = OffroadShapes::Add(this, GetRootComponent(), OffroadShapes::EShape::Cube, FVector(110, 0, 405), FVector(20, 940, 18), Bench);
	Trolley = OffroadShapes::Add(this, GetRootComponent(), OffroadShapes::EShape::Cube, FVector(110, 0, 390), FVector(34, 30, 16), FLinearColor(0.60f, 0.42f, 0.02f));
	Chain = NewObject<UInstancedStaticMeshComponent>(this);
	Chain->SetStaticMesh(Beam->GetStaticMesh());
	Chain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Chain->SetupAttachment(GetRootComponent());
	Chain->RegisterComponent();
	OffroadShapes::SetColor(Chain, FLinearColor(0.30f, 0.30f, 0.31f));

	for (TObjectPtr<USceneComponent>* Root : { &StandEngine, &NewEngine })
	{
		*Root = NewObject<USceneComponent>(this);
		(*Root)->SetupAttachment(GetRootComponent());
		(*Root)->RegisterComponent();
	}

	// Deux lampes au plafond, et une au sol pour travailler sous la jeep.
	for (const FVector& At : { FVector(-150, 0, 385), FVector(250, 0, 385), FVector(-40, 0, 25) })
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		Light->SetupAttachment(GetRootComponent());
		Light->SetRelativeLocation(At);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(At.Z < 100.0 ? 2.5f : 9.0f);
		Light->SetAttenuationRadius(1200.0f);
		Light->SetLightColor(FLinearColor(1.0f, 0.78f, 0.52f));
		Light->RegisterComponent();
	}
}

void AOffroadGarage::StartExchange(const FVector& JeepEngine, double NewLengthCm)
{
	StartHoist(JeepEngine, true);
	bExchange = true;
	ExchangeLeg = 1;
	NewLength = NewLengthCm;
	// Celui qu'on voyait sur l'etabli part dans la jeep. Tick redessine l'etabli.
	for (UStaticMeshComponent* Old : NewParts) { Old->DestroyComponent(); }
	NewParts = MoveTemp(StandParts);
	StandParts.Reset();
	for (UStaticMeshComponent* Part : NewParts) { Part->AttachToComponent(NewEngine, FAttachmentTransformRules::KeepRelativeTransform); }
	StandLook = 0;
}

void AOffroadGarage::StartHoist(const FVector& JeepEngine, bool bToStand, bool bInFromTrunk)
{
	bFromTrunk = bInFromTrunk;
	ExchangeLeg = 0;
	HoistFrom = JeepEngine;
	bHoistToStand = bToStand;
	bExchange = false;
	HoistTime = 0.0;
	++HoistCount;
}

AOffroadGarage::FHoist AOffroadGarage::GetHoist() const
{
	return { HoistCount, HoistTime, static_cast<uint8>(ExchangeLeg), bHoistToStand, bFromTrunk, bExchange, NewLength, HoistFrom };
}

void AOffroadGarage::FollowHoist(const FHoist& Seen)
{
	if (Seen.Count == HoistCount) { return; }   // deja en train de le montrer
	if (Seen.bExchange) { StartExchange(Seen.From, Seen.NewLengthCm); } else { StartHoist(Seen.From, Seen.bToStand, Seen.bFromTrunk); }
	HoistCount = Seen.Count;
	HoistTime = Seen.Time;
	ExchangeLeg = Seen.Leg;
}

void AOffroadGarage::DrawChain(const FVector& HookWorld)
{
	const FVector Hook = GetActorTransform().InverseTransformPosition(HookWorld);
	Beam->SetRelativeLocation(FVector(Hook.X, 0, 405));
	Trolley->SetRelativeLocation(FVector(Hook.X, Hook.Y, 390));

	// Un maillon sur deux est tourne d'un quart de tour.
	constexpr double Link = 7.0;
	const int32 Count = FMath::Clamp(FMath::CeilToInt32((382.0 - Hook.Z) / Link), 1, 60);
	while (Chain->GetInstanceCount() > Count) { Chain->RemoveInstance(Chain->GetInstanceCount() - 1); }
	for (int32 I = 0; I < Count; ++I)
	{
		const FTransform Place(FRotator(0, I % 2 == 0 ? 0 : 90, 0), FVector(Hook.X, Hook.Y, 382.0 - Link * (I + 0.5)), FVector(0.045, 0.016, 0.082));
		if (I < Chain->GetInstanceCount()) { Chain->UpdateInstanceTransform(I, Place, false, I == Count - 1, true); }
		else { Chain->AddInstance(Place, false); }
	}
}

void AOffroadGarage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (UStaticMeshComponent* Arm : LiftArms)
	{
		FVector Place = Arm->GetRelativeLocation();
		// Au sol, les bras sont ranges bas. Leves, ils portent le dessous du chassis.
		Place.Z = 12.0 + LiftCm + FMath::Min(LiftCm, 38.0);
		Arm->SetRelativeLocation(Place);
	}

	const FVector Rest = StandEngineAt();
	FVector Engine = Rest;
	if (Stand.HasBlock())
	{
		// Vide, on garde le dernier moteur : la chaine l'emporte peut-etre.
		const uint32 Look = OffroadPartShapes::EngineLook(Stand);
		if (Look != StandLook)
		{
			StandLook = Look;
			StandLength = OffroadPartShapes::EngineLength(*Stand.Block()->Spec);
			for (UStaticMeshComponent* Old : StandParts) { Old->DestroyComponent(); }
			StandParts.Reset();
			OffroadPartShapes::AddEngine(this, StandEngine, Stand, StandParts);
		}
	}
	const auto Ease = [](double A, double B, double X) { const double S = FMath::Clamp((X - A) / (B - A), 0.0, 1.0); return S * S * (3.0 - 2.0 * S); };
	if (HoistTime >= 0.0)
	{
		HoistTime += DeltaSeconds;
		const double Raw = FMath::Clamp(HoistTime / HoistSeconds, 0.0, 1.0);
		// Monter, traverser, descendre. T : 0 dans la jeep, 1 sur l'etabli.
		const auto Carry = [&](const FVector& Seat, double T)
		{
			const double Up = Ease(0.0, 0.35, T), Across = Ease(0.32, 0.72, T), Down = Ease(0.70, 1.0, T);
			const double Top = GetActorLocation().Z + 235.0;
			return FVector(FMath::Lerp(HoistFrom.X, Seat.X, Across), FMath::Lerp(HoistFrom.Y, Seat.Y, Across), FMath::Lerp(FMath::Lerp(HoistFrom.Z, Top, Up), Seat.Z, Down));
		};
		FVector Moving;
		if (ExchangeLeg > 0)
		{
			// Les deux moteurs tiennent cote a cote sur l'etabli, le temps de l'echange.
			const FVector OldSeat = Rest + FVector(75.0 - 0.5 * StandLength, 0, 0), NewSeat = Rest - FVector(75.0 - 0.5 * NewLength, 0, 0);
			const bool bFirst = ExchangeLeg == 1;
			Engine = bFirst ? Carry(OldSeat, Raw) : FMath::Lerp(OldSeat, Rest, Ease(0.6, 1.0, Raw));
			const FVector New = bFirst ? FMath::Lerp(Rest, NewSeat, Ease(0.0, 0.15, Raw)) : Carry(NewSeat, 1.0 - Raw);
			NewEngine->SetWorldLocation(New);
			Moving = bFirst ? Engine : New;
		}
		else { Moving = Engine = Carry(Rest, bHoistToStand ? Raw : 1.0 - Raw); }
		DrawChain(Moving + FVector(0, 0, 26));
		if (HoistTime >= HoistSeconds)
		{
			HoistTime = ExchangeLeg == 1 ? 0.0 : -1.0;
			ExchangeLeg = ExchangeLeg == 1 ? 2 : 0;
		}
	}
	else
	{
		DrawChain(GetActorLocation() + FVector(110, 0, 300));
	}
	NewEngine->SetVisibility(ExchangeLeg > 0, true);
	StandEngine->SetWorldLocation(Engine);
	StandEngine->SetVisibility(Stand.HasBlock() || HoistTime >= 0.0, true);
}

bool AOffroadGarage::Contains(const FVector& Location) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(Location);
	return FMath::Abs(Local.X) < 460.0 && FMath::Abs(Local.Y) < 480.0;
}
