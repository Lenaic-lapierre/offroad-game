#include "OffroadAlp.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Offroad.h"
#include "OffroadCharacter.h"
#include "OffroadMap.h"
#include "OffroadShapes.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"

namespace
{
	// Le long de quelle piste, et ou : 0 au depart, 1 a l'arrivee. Numeros des pistes : Tools/WorldPrep.cpp.
	struct FWish { const TCHAR* Name; int32 Piste; double Share; };
	const FWish Wishes[] = {
		{ TEXT("Alpage de Roua"), 4, 0.62 }, { TEXT("Alpage du Toûno"), 5, 0.55 }, { TEXT("Alpage de Nava"), 17, 0.45 },
		{ TEXT("Mayens de Pralong"), 7, 0.62 }, { TEXT("Alpage de la Lé"), 8, 0.28 }, { TEXT("Mayens de Pinsec"), 11, 0.55 },
		{ TEXT("Alpage de Torrent"), 12, 0.60 }, { TEXT("Alpage de Châteaupré"), 13, 0.70 }, { TEXT("Alpage de Singline"), 15, 0.38 },
		{ TEXT("Alpage de Bendolla"), 16, 0.50 }, { TEXT("Petit Mountet"), 18, 0.45 }, { TEXT("Alpage d'Arpitettaz"), 20, 0.50 },
		{ TEXT("Alpage de Combautanna"), 21, 0.60 } };
}

AOffroadAlp::AOffroadAlp()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AOffroadAlp* AOffroadAlp::Get(const UWorld* World)
{
	TActorIterator<AOffroadAlp> It(World);
	return It ? *It : nullptr;
}

void AOffroadAlp::Build()
{
	FAlp Home;
	Home.Name = TEXT("Garage");
	USceneComponent* Yard = NewObject<USceneComponent>(this);
	Yard->SetupAttachment(GetRootComponent());
	Yard->RegisterComponent();
	BuildFlag(Home, Yard, AOffroadTerrain::OnGround(6.2, 6.2));
	Alps.Add(Home);
	for (FAlp Spot : Spots()) { BuildChalet(Spot); Alps.Add(MoveTemp(Spot)); }
}

bool AOffroadAlp::IsYard(double X, double Y)
{
	for (const FAlp& Spot : Spots()) { if (FVector2D::DistSquared(Spot.At, FVector2D(X, Y)) < 100.0) { return true; } }
	return false;
}

const TArray<AOffroadAlp::FAlp>& AOffroadAlp::Spots()
{
	static const TArray<FAlp> Found = []
	{
		TArray<FAlp> Alps;
		const offroad::World& Map = OffroadMap::World();
		for (const FWish& Wish : Wishes)
		{
			if (Wish.Piste >= static_cast<int32>(Map.Pistes.size())) { continue; }
			const offroad::Trail& Piste = Map.Pistes[Wish.Piste];
			const double Middle = Wish.Share * Piste.back().S;
			FAlp Best;
			double Least = 1.0e9;
			// L'endroit le plus plat, sans arbre ni eau, dans les 600 m de part et d'autre.
			for (const offroad::TrailPoint& P : Piste)
			{
				if (FMath::Abs(P.S - Middle) > 600.0) { continue; }
				for (double Far = 15.0; Far < 33.0; Far += 4.0)
				{
					for (double Turn = 0.0; Turn < 360.0; Turn += 45.0)
					{
						const FVector2D At = FVector2D(P.X, P.Y) + FVector2D(1, 0).GetRotated(Turn) * Far;
						if (Map.NearRoad(At.X, At.Y).Off < 13.0 || Map.WaterAt(At.X, At.Y).Found || Map.NearRiver(At.X, At.Y).Off < 16.0) { continue; }
						double Low = 1.0e9, High = -1.0e9, Trees = 0.0;
						for (double X = -5.0; X <= 5.0; X += 2.5)
						{
							for (double Y = -5.0; Y <= 5.0; Y += 2.5)
							{
								const double H = Map.HeightM(At.X + X, At.Y + Y, false);
								Low = FMath::Min(Low, H);
								High = FMath::Max(High, H);
							}
						}
						for (double Angle = 0.0; Angle < 360.0; Angle += 60.0) { const FVector2D T = At + FVector2D(7, 0).GetRotated(Angle); Trees = FMath::Max(Trees, Map.ForestAt(T.X, T.Y)); }
						double Bare = 0.0;     // part de cailloux et de rocher autour : un alpage est dans l'herbe
						for (double Angle = 0.0; Angle < 360.0; Angle += 45.0) { for (const double Ring : { 5.0, 10.0, 15.0 }) { const FVector2D T = At + FVector2D(Ring, 0).GetRotated(Angle); Bare += Map.CoverAt(T.X, T.Y) != offroad::Cover::Grass ? 1.0 / 24.0 : 0.0; } }
						const double Price = (High - Low) + 0.3 * FMath::Abs(0.5 * (High + Low) - P.Z) + 14.0 * Trees + 5.0 * Bare + 0.002 * FMath::Abs(P.S - Middle);
						if (Price >= Least) { continue; }
						Least = Price;
						Best.At = At;
						Best.LowM = Low;
						Best.HighM = High;
						Best.Trees = Trees;
						Best.Piste = FVector2D(P.X, P.Y);
					}
				}
			}
			if (Least > 1.0e8) { UE_LOG(LogOffroad, Warning, TEXT("Pas de place pour : %s"), Wish.Name); continue; }
			Best.Name = Wish.Name;
			const FVector2D To = Best.Piste - Best.At;
			Best.Yaw = FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X));
			Alps.Add(MoveTemp(Best));
		}
		return Alps;
	}();
	return Found;
}

void AOffroadAlp::BuildFlag(FAlp& Alp, USceneComponent* Here, const FVector& Foot)
{
	using EShape = OffroadShapes::EShape;
	const FLinearColor Red(0.45f, 0.02f, 0.02f), White(0.80f, 0.80f, 0.78f), Wood(0.30f, 0.17f, 0.08f);
	const auto Put = [&](EShape Shape, const FVector& Up, const FVector& Size, const FLinearColor& Color)
	{
		OffroadShapes::Add(this, Here, Shape, Foot + Up, Size, Color)->SetCollisionProfileName(TEXT("BlockAll"));
	};
	Put(EShape::Cylinder, FVector(0, 0, 420), FVector(10, 10, 900), White);
	Put(EShape::Cube, FVector(0, 65, 780), FVector(3, 120, 160), White);
	Put(EShape::Cube, FVector(0, 185, 780), FVector(3, 120, 160), Red);
	// La boite ou l'on signe le carnet : c'est elle qu'on regarde pour enregistrer.
	Put(EShape::Cube, FVector(0, 0, 118), FVector(34, 44, 30), Wood);
	Put(EShape::Cube, FVector(0, 0, 136), FVector(42, 52, 6), Red);
	Alp.Flag = Here->GetComponentTransform().TransformPosition(Foot + FVector(0, 0, 120));
}

void AOffroadAlp::BuildChalet(FAlp& Alp)
{
	using EShape = OffroadShapes::EShape;
	const FLinearColor Stone(0.27f, 0.26f, 0.24f), Wood(0.105f, 0.052f, 0.026f), Pale(0.30f, 0.17f, 0.08f), Slate(0.10f, 0.105f, 0.11f), Red(0.45f, 0.02f, 0.02f);
	USceneComponent* Here = NewObject<USceneComponent>(this);
	Here->SetupAttachment(GetRootComponent());
	Here->SetRelativeLocationAndRotation(FVector(Alp.At.X, Alp.At.Y, Alp.HighM) * 100.0, FRotator(0, Alp.Yaw, 0));
	Here->RegisterComponent();
	const FLinearColor Glass(0.05f, 0.07f, 0.09f);
	const auto Dressed = [&](EShape Shape, const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn)
	{
		UStaticMeshComponent* Mesh = OffroadShapes::Add(this, Here, Shape, Center, Size, Color, Turn);
		OffroadStyle::Dress(Mesh, Color == Stone ? EStuff::Stone : Color == Wood || Color == Pale ? EStuff::Wood : Color == Slate ? EStuff::Slate : Color == Glass ? EStuff::Glass : EStuff::Paint, Color);
		if (Color == Glass) { OffroadStyle::AddWindow(Mesh); }
		return Mesh;
	};
	const auto Put = [&](EShape Shape, const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn = FRotator::ZeroRotator)
	{
		Dressed(Shape, Center, Size, Color, Turn)->SetCollisionProfileName(TEXT("BlockAll"));
	};
	// Pour les yeux seulement : les deux joueurs peuvent avoir choisi un style different.
	const auto Trim = [&](const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn = FRotator::ZeroRotator) { Dressed(EShape::Cube, Center, Size, Color, Turn); };
	const auto GroundCm = [&](double X, double Y)
	{
		const FVector2D P = Alp.At + FVector2D(X, Y).GetRotated(Alp.Yaw) * 0.01;
		return (AOffroadTerrain::HeightM(P.X, P.Y) - Alp.HighM) * 100.0;
	};

	// Le socle de pierre descend jusqu'au plus bas du terrain.
	constexpr double Sill = 45.0, Long = 760.0, Wide = 580.0, Wall = 250.0;
	const double Deep = (Alp.HighM - Alp.LowM) * 100.0 + 120.0;
	Put(EShape::Cube, FVector(0, 0, 0.5 * (Sill - Deep)), FVector(Long + 40.0, Wide + 40.0, Sill + Deep), Stone);
	Put(EShape::Cube, FVector(0, 0, Sill + 0.5 * Wall), FVector(Long, Wide, Wall), Wood);
	// Le toit a deux pans, le pignon vers la piste.
	constexpr double Pitch = 27.0, Eave = 70.0;
	const double Rise = FMath::Tan(FMath::DegreesToRadians(Pitch)), Half = 0.5 * Wide + Eave, Top = Sill + Wall;
	for (int32 I = 0; I < 5; ++I)
	{
		const double Step = 0.2 * 0.5 * Wide * Rise, Up = (I + 0.5) * Step;
		Put(EShape::Cube, FVector(0, 0, Top + Up), FVector(Long, Wide - 2.0 * (I + 1) * Step / Rise, Step), Wood);
	}
	for (const double Side : { -1.0, 1.0 })
	{
		Put(EShape::Cube, FVector(20, Side * 0.5 * Half, Top + 0.5 * Wide * Rise - 0.5 * Half * Rise + 8.0), FVector(Long + 150.0, Half / FMath::Cos(FMath::DegreesToRadians(Pitch)) + 6.0, 16), Slate, FRotator(0, 0, Side * Pitch));
	}
	Put(EShape::Cube, FVector(-160, 120, Top + 150.0), FVector(70, 70, 190), Stone);
	// La facade : porte, deux fenetres aux volets rouges.
	const double Front = 0.5 * Long;
	Put(EShape::Cube, FVector(Front + 3, 0, Sill + 100.0), FVector(8, 95, 200), Pale);
	Put(EShape::Cube, FVector(Front + 60, 0, 0.5 * Sill - 40.0), FVector(80, 140, Sill + 80.0), Stone);
	for (const double Y : { -185.0, 185.0 })
	{
		Put(EShape::Cube, FVector(Front + 3, Y, Sill + 140.0), FVector(8, 70, 75), Glass);
		for (const double Side : { -1.0, 1.0 }) { Put(EShape::Cube, FVector(Front + 4, Y + Side * 54.0, Sill + 140.0), FVector(8, 34, 80), Red); }
	}
	if (!OffroadStyle::IsPhoto())
	{
		const FLinearColor White(0.72f, 0.70f, 0.64f), Leaf(0.05f, 0.13f, 0.03f);
		// Les fenetres : cadre, croisillon, bac a fleurs.
		for (const double Y : { -185.0, 185.0 })
		{
			const double Z = Sill + 140.0;
			for (const double Side : { -1.0, 1.0 }) { Trim(FVector(Front + 7, Y + Side * 35.0, Z), FVector(8, 7, 84), White); Trim(FVector(Front + 7, Y, Z + Side * 38.5), FVector(8, 76, 7), White); }
			Trim(FVector(Front + 7, Y, Z), FVector(6, 4, 74), White);
			Trim(FVector(Front + 7, Y, Z + 8), FVector(6, 68, 4), White);
			Trim(FVector(Front + 17, Y, Z - 52), FVector(24, 88, 18), Pale);
			for (int32 I = 0; I < 9; ++I) { Trim(FVector(Front + 17 + 5.0 * ((I * 7) % 3 - 1), Y - 36.0 + 9.0 * I, Z - 38 + 3.0 * ((I * 5) % 3)), FVector(13, 12, 12), I % 3 == 1 ? Leaf : FLinearColor(0.62f, 0.02f, 0.03f), FRotator(20.0 * I, 35.0 * I, 0)); }
		}
		// Les poutres croisees des coins, les pannes sous le toit, la planche de rive.
		for (const double X : { -1.0, 1.0 }) { for (const double Y : { -1.0, 1.0 }) { for (int32 I = 0; I < 6; ++I) { Trim(FVector(X * (0.5 * Long + (I % 2 ? 9.0 : -4.0)), Y * (0.5 * Wide + (I % 2 ? -4.0 : 9.0)), Sill + 21.0 + 41.6 * I), FVector(30, 30, 34), Wood); } } }
		for (const double Share : { -0.92, -0.46, 0.0, 0.46, 0.92 })
		{
			const double Y = Share * 0.5 * Wide;
			Trim(FVector(28, Y, Top + (0.5 * Wide - FMath::Abs(Y)) * Rise - 12.0), FVector(Long + 118.0, 20, 24), Pale);
		}
		for (const double End : { -1.0, 1.0 })
		{
			for (const double Side : { -1.0, 1.0 }) { Trim(FVector(20 + End * (0.5 * Long + 74.0), Side * 0.5 * Half, Top + 0.5 * Wide * Rise - 0.5 * Half * Rise - 2.0), FVector(7, Half / FMath::Cos(FMath::DegreesToRadians(Pitch)) + 8.0, 26), Pale, FRotator(0, 0, Side * Pitch)); }
		}
		// Un balcon sous le pignon, une lampe pres de la porte, la porte a deux vantaux.
		Trim(FVector(Front + 34, 0, Top - 14.0), FVector(66, Wide - 90.0, 9), Pale);
		Trim(FVector(Front + 64, 0, Top + 54.0), FVector(8, Wide - 90.0, 9), Pale);
		for (int32 I = 0; I <= 20; ++I) { Trim(FVector(Front + 64, (I / 20.0 - 0.5) * (Wide - 100.0), Top + 20.0), FVector(5, 13, 62), I % 5 == 0 ? Wood : Pale); }
		Trim(FVector(Front + 8, 0, Sill + 100.0), FVector(4, 4, 196), Wood);
		Trim(FVector(Front + 8, 0, Sill + 203.0), FVector(12, 112, 12), Wood);
		// Le chapeau de la cheminee.
		Trim(FVector(-160, 120, Top + 252.0), FVector(92, 92, 12), Slate);
	}
	// La lampe au-dessus de la porte : de nuit, on trouve l'alpage de loin.
	UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
	Lamp->SetupAttachment(Here);
	Lamp->SetRelativeLocation(FVector(Front + 40.0, 0, Sill + 222.0));
	Lamp->SetIntensityUnits(ELightUnits::Candelas);
	Lamp->SetIntensity(2.2f);
	Lamp->SetAttenuationRadius(1500.0f);
	Lamp->SetLightColor(FLinearColor(1.0f, 0.62f, 0.30f));
	Lamp->SetCastShadows(false);
	Lamp->SetVisibility(false);
	Lamp->RegisterComponent();
	DoorLamps.Add(Lamp);
	// Un tas de bois sous l'avant-toit.
	for (int32 I = 0; I < 9; ++I) { Put(EShape::Cylinder, FVector(-250.0 + 26.0 * (I % 5), 0.5 * Wide + 32.0, Sill + 14.0 + 24.0 * (I / 5)), FVector(24, 24, 62), Pale, FRotator(0, 0, 90)); }
	// Le bassin, dans un tronc creuse.
	const double Basin = GroundCm(620, -270);
	Put(EShape::Cube, FVector(620, -270, Basin + 5.0), FVector(90, 300, 80), Pale);
	Put(EShape::Cube, FVector(620, -270, Basin + 44.0), FVector(66, 276, 4), FLinearColor(0.03f, 0.09f, 0.10f));
	Put(EShape::Cube, FVector(570, -270, Basin + 50.0), FVector(16, 16, 170), Pale);
	// Le drapeau rouge et blanc se voit de loin : ici, on peut enregistrer.
	BuildFlag(Alp, Here, FVector(560, 330, GroundCm(560, 330)));
}

void AOffroadAlp::LightDoors(bool bOn) const
{
	for (UPointLightComponent* Lamp : DoorLamps) { Lamp->SetVisibility(bOn); }
}

int32 AOffroadAlp::Nearest(const FVector2D& AtM, double& FarM) const
{
	int32 Best = -1;
	FarM = 1.0e9;
	for (int32 I = 0; I < Alps.Num(); ++I)
	{
		const double Far = FVector2D::Distance(Alps[I].At, AtM);
		if (Far < FarM) { FarM = Far; Best = I; }
	}
	return Best;
}

int32 AOffroadAlp::Visited(const FVector& Where, int32 Before) const
{
	double Far = 0.0;
	const int32 Here = Nearest(FVector2D(Where) * 0.01, Far);
	// Un peu plus loin pour en repartir : sur la limite, on n'arrive pas dix fois.
	return Here >= 0 && Far < (Here == Before ? ReachM + 12.0 : ReachM) ? Here : -1;
}

int32 AOffroadAlp::FlagSeen(const FVector& Eye, const FVector& Way) const
{
	for (int32 I = 0; I < Alps.Num(); ++I)
	{
		const FVector To = Alps[I].Flag - Eye;
		if (To.Size() < 260.0 && FVector::DotProduct(To.GetSafeNormal(), Way) > 0.90) { return I; }
	}
	return -1;
}
