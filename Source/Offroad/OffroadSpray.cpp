#include "OffroadSpray.h"

#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Offroad.h"
#include "OffroadComfort.h"
#include "OffroadGarage.h"
#include "OffroadJeepPawn.h"
#include "OffroadMap.h"
#include "OffroadMesh.h"
#include "OffroadShapes.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"
#include "OffroadWaters.h"

using namespace offroad;

namespace
{
	const FVector Wind(78.0, 36.0, 0.0);   // comme la pluie, plus doux pres du sol

	// Quatre bouffees differentes sur une image : l'epaisseur, puis la pente des volutes pour les eclairer.
	UTexture2D* MakeSheet(UObject* Owner)
	{
		constexpr int32 Cell = 256, Side = Cell * 2, Count = 34;
		UTexture2D* Made = UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8, TEXT("Bouffees"));
		if (!Made) { return nullptr; }
		Made->SRGB = false;
		Made->Filter = TF_Bilinear;
		Made->AddressX = Made->AddressY = TA_Clamp;
		Made->NeverStream = true;
		TArray<FVector> Lumps[4];
		for (int32 One = 0; One < 4; ++One)
		{
			FRandomStream Random(101 + One);
			Lumps[One].Add(FVector(0.0, 0.0, 0.24));
			for (int32 I = 1; I < Count; ++I)
			{
				const double Far = 0.29 * FMath::Sqrt(Random.FRand()), Angle = 2.0 * UE_PI * Random.FRand();
				Lumps[One].Add(FVector(Far * FMath::Cos(Angle), Far * FMath::Sin(Angle), FMath::Lerp(0.17, 0.085, Far / 0.29) * Random.FRandRange(0.8, 1.2)));
			}
		}
		FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[0];
		uint8* Out = static_cast<uint8*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
		ParallelFor(Side, [&](int32 Row)
		{
			for (int32 Col = 0; Col < Side; ++Col)
			{
				const int32 One = Col / Cell + 2 * (Row / Cell);
				const FVector2D P((Col % Cell + 0.5) / Cell - 0.5, (Row % Cell + 0.5) / Cell - 0.5);
				double Thick = 0.0, Weight = 1.0e-6;
				FVector2D Slope = FVector2D::ZeroVector;
				for (const FVector& L : Lumps[One])
				{
					const FVector2D D = P - FVector2D(L.X, L.Y);
					const double T = D.SizeSquared() / (L.Z * L.Z);
					if (T >= 1.0) { continue; }
					Thick += FMath::Square(1.0 - T);
					// La volute la plus proche de nous donne sa pente.
					const double W = FMath::Exp(26.0 * L.Z * FMath::Sqrt(1.0 - T));
					Weight += W;
					Slope += D / L.Z * W;
				}
				Slope /= Weight;
				double Grain = 0.0;
				for (int32 K = 0; K < 4; ++K) { const double F = 7.0 * FMath::Pow(2.1, K); Grain += FMath::Pow(0.5, K + 1.0) * noise::Value((P.X + 3.7 * One + 11.0) * F, (P.Y + 9.1) * F); }
				const double Round = 1.0 - noise::Smooth(0.30, 0.49, P.Size());
				const double Dense = Round * (1.0 - FMath::Exp(-1.15 * Thick)) * FMath::Clamp(0.45 + 1.10 * Grain, 0.0, 1.0);
				uint8* Pixel = Out + 4 * (static_cast<int64>(Row) * Side + Col);
				const auto Byte = [](double V) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(V * 255.0), 0, 255)); };
				Pixel[2] = Byte(Dense);
				Pixel[1] = Byte(0.5 + 0.5 * FMath::Clamp(Slope.X + 0.5 * (Grain - 0.47), -1.0, 1.0));
				Pixel[0] = Byte(0.5 + 0.5 * FMath::Clamp(Slope.Y + 0.5 * (Grain - 0.47), -1.0, 1.0));
				Pixel[3] = 255;
			}
		});
		Mip.BulkData.Unlock();
		Made->UpdateResource();
		return Made;
	}

	GroundKind KindOf(EGround Ground)
	{
		switch (Ground)
		{
		case EGround::Gravel: return GroundKind::Gravel;
		case EGround::Rock: return GroundKind::Rock;
		case EGround::Sand: return GroundKind::Sand;
		case EGround::Snow: return GroundKind::Snow;
		case EGround::Wood: return GroundKind::Wood;
		default: return GroundKind::Earth;
		}
	}

	// La poussiere est toujours plus claire que le sol dont elle vient.
	FLinearColor DustColor(const WheelTouch& T)
	{
		if (OffroadStyle::IsToon())
		{
			const FLinearColor Track(0.95f, 0.64f, 0.34f), Earth(0.70f, 0.42f, 0.21f), Woods(0.36f, 0.20f, 0.11f), Stone(0.78f, 0.78f, 0.82f), Sand(1.0f, 0.80f, 0.46f);
			return T.Ground == GroundKind::Gravel ? Track : T.Ground == GroundKind::Rock ? Stone : T.Ground == GroundKind::Sand ? Sand : FMath::Lerp(Earth, Woods, static_cast<float>(T.Woods));
		}
		switch (T.Ground)
		{
		case GroundKind::Gravel: return FLinearColor(0.46f, 0.39f, 0.30f);
		case GroundKind::Rock: return FLinearColor(0.46f, 0.45f, 0.42f);
		case GroundKind::Sand: return FLinearColor(0.56f, 0.47f, 0.32f);
		default: return FMath::Lerp(FLinearColor(0.36f, 0.26f, 0.165f), FLinearColor(0.19f, 0.130f, 0.082f), static_cast<float>(T.Woods));
		}
	}
}

AOffroadSpray::AOffroadSpray()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UInstancedStaticMeshComponent* AOffroadSpray::MakeInstances(UStaticMesh* Shape, int32 Count)
{
	UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(this);
	Mesh->SetStaticMesh(Shape);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	OffroadStyle::KeepOutOfLighting(Mesh);
	Mesh->SetupAttachment(GetRootComponent());
	Mesh->RegisterComponent();
	TArray<FTransform> Hidden;
	Hidden.Init(FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(0.0001)), Count);
	Mesh->AddInstances(Hidden, false, true);
	Mesh->SetVisibility(false);
	return Mesh;
}

void AOffroadSpray::Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep, AOffroadGarage* InGarage)
{
	Terrain = InTerrain;
	Jeep = InJeep;
	Garage = InGarage;
	AddTickPrerequisiteActor(Jeep);

	// Une vitre d'un metre, tournee vers la camera a chaque image. Le style « photo » n'a pas la sienne : il prend la realiste.
	UMaterialInterface* Look = OffroadStyle::Material(TEXT("Bouffee"));
	PuffLook = Look ? UMaterialInstanceDynamic::Create(Look, this) : nullptr;
	FOffroadMesh Pane;
	const FVector3f Out(1, 0, 0);
	const FVector4f White(1, 1, 1, 1);
	Pane.Quad(Pane.Add(FVector3f(0, -0.5f, -0.5f), Out, White, FVector2f(0, 0)), Pane.Add(FVector3f(0, 0.5f, -0.5f), Out, White, FVector2f(1, 0)),
		Pane.Add(FVector3f(0, 0.5f, 0.5f), Out, White, FVector2f(1, 1)), Pane.Add(FVector3f(0, -0.5f, 0.5f), Out, White, FVector2f(0, 1)));
	if (PuffLook)
	{
		PuffMesh = MakeInstances(Pane.Make(TEXT("Bouffee"), PuffLook), MaxPuffs);
		PuffMesh->SetMaterial(0, PuffLook);
		PuffMesh->SetNumCustomDataFloats(Numbers);
		if (FApp::CanEverRender())
		{
			Sheet = MakeSheet(this);
			PuffLook->SetTextureParameterValue(TEXT("Nuages"), Sheet);
		}
	}

	UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UStaticMesh* Chip = FOffroadMesh::Rock(5, 1, 14.0f).Make(TEXT("Gravillon"), nullptr);
	const FLinearColor Colors[] = { FLinearColor(0.055f, 0.032f, 0.018f), FLinearColor(0.55f, 0.60f, 0.62f), FLinearColor(0.30f, 0.27f, 0.23f), FLinearColor(0.115f, 0.075f, 0.043f), FLinearColor(0.80f, 0.84f, 0.88f) };
	for (int32 Kind = 0; Kind < BitKinds; ++Kind)
	{
		const EBit What = static_cast<EBit>(Kind);
		BitMesh[Kind] = MakeInstances(What == EBit::Mud || What == EBit::Water ? Ball : Chip, MaxBits);
		OffroadShapes::SetColor(BitMesh[Kind], Colors[Kind]);
	}
	Puffs.Reserve(MaxPuffs);
	for (FLinearColor& One : Last) { One = FLinearColor::Black; }
}

int32 AOffroadSpray::PuffsOf(EPuff Kind) const
{
	int32 Count = 0;
	for (const FPuff& P : Puffs) { Count += P.Kind == Kind ? 1 : 0; }
	return Count;
}

int32 AOffroadSpray::Owed(double& Rest, double PerSecond, double Dt) const
{
	if (PerSecond <= 0.0) { Rest = FMath::FRand(); return 0; }
	Rest += PerSecond * Dt;
	const int32 Whole = FMath::FloorToInt32(Rest);
	Rest -= Whole;
	return FMath::Min(Whole, 12);
}

AOffroadSpray::FPuff& AOffroadSpray::Add(EPuff Kind)
{
	// Plein : la plus vieille laisse sa place.
	if (Puffs.Num() >= MaxPuffs)
	{
		int32 Oldest = 0;
		for (int32 I = 1; I < Puffs.Num(); ++I) { if (Puffs[I].Age / Puffs[I].Life > Puffs[Oldest].Age / Puffs[Oldest].Life) { Oldest = I; } }
		Puffs.RemoveAtSwap(Oldest, 1, EAllowShrinking::No);
	}
	FPuff& P = Puffs.AddDefaulted_GetRef();
	P.Kind = Kind;
	P.Sheet = static_cast<uint8>(Dice.RandRange(0, 3));
	P.Turn = Dice.FRand();
	P.TurnRate = Dice.FRandRange(-0.05, 0.05);
	++PuffsMade[static_cast<int32>(Kind)];
	return P;
}

void AOffroadSpray::Throw(EBit Kind, const FVector& At, const FVector& Velocity, double Spread)
{
	const int32 K = static_cast<int32>(Kind);
	FBit& B = Bits[K][NextBit[K]++ % MaxBits];
	++BitsMade[K];
	B = FBit();
	B.At = At + Dice.GetUnitVector() * 8.0;
	B.Velocity = Velocity * Dice.FRandRange(0.5, 1.2) + Dice.GetUnitVector() * Spread;
	B.Velocity.Z = FMath::Abs(B.Velocity.Z);
	B.Turn = FQuat(Dice.GetUnitVector(), Dice.FRandRange(0.0f, 6.28f));
	B.Life = Kind == EBit::Water ? Dice.FRandRange(0.5, 1.2) : Dice.FRandRange(1.0, 2.2);
	// Beaucoup de petits, peu de gros.
	const double Luck = FMath::Square(Dice.FRand());
	switch (Kind)
	{
	case EBit::Water: B.Size = FMath::Lerp(0.015, 0.05, Luck); break;
	case EBit::Stone: B.Size = FMath::Lerp(0.012, 0.045, Luck); break;
	case EBit::Snow: B.Size = FMath::Lerp(0.02, 0.09, Luck); break;
	default: B.Size = FMath::Lerp(0.02, 0.075, Luck); break;
	}
}

void AOffroadSpray::FromWheels(double Dt)
{
	const FVector Forward = Jeep->GetActorForwardVector(), Right = Jeep->GetActorRightVector(), Up = Jeep->GetActorUpVector();
	const double Speed = Jeep->SpeedMs(), Much = OffroadComfort::Spray(), Rain = Terrain->GetRain();
	for (int32 I = 0; I < WheelCount; ++I)
	{
		const AOffroadJeepPawn::FWheelView W = Jeep->GetWheel(I);
		const FVector Low = Jeep->WheelLow(I);
		const FVector Before = bHasLast && FVector::DistSquared(Low, LastLow[I]) < FMath::Square(500.0) ? LastLow[I] : Low;
		LastLow[I] = Low;
		if (!W.bGrounded || Jeep->GetHold() != AOffroadJeepPawn::EHold::None) { continue; }
		const double X = Low.X * 0.01, Y = Low.Y * 0.01;
		WheelTouch T;
		T.Ground = KindOf(W.Ground);
		T.Moisture = W.Moisture;
		T.Rain = Rain;
		T.WaterM = W.WaterM;
		T.SpeedMs = Speed;
		T.SlipMs = W.SlipMs;
		if (T.Ground == GroundKind::Earth && valley::Outside(X, Y) > 0.0)
		{
			T.Woods = OffroadMap::EarthAt(X, Y);
			T.Bare = OffroadMap::WayAt(X, Y).X;
		}
		const WheelSpray S = WheelSpray::Of(T);

		// Morceaux : la gomme les lache derriere la roue, un peu apres avoir quitte le sol.
		const double Tread = Speed + W.SlipMs;
		const auto Fling = [&](EBit Kind, double PerSecond, double Lift, double Spread)
		{
			for (int32 N = Owed(BitRest[I][static_cast<int32>(Kind)], PerSecond, Dt); N > 0; --N)
			{
				const double Angle = Dice.FRandRange(0.15, 0.85);
				Throw(Kind, FMath::Lerp(Before, Low, Dice.FRand()) - Forward * (FMath::Sign(Tread) * 14.0) + Right * Dice.FRandRange(-9.0, 9.0),
					(Forward * (Speed - Tread * FMath::Cos(Angle)) + Up * (FMath::Abs(Tread) * FMath::Sin(Angle) * Lift)) * 100.0, Spread * (0.4 + 0.12 * FMath::Abs(Tread)));
			}
		};
		Fling(EBit::Stone, S.Stones, 0.60, 70.0);
		Fling(EBit::Earth, S.Clods, 0.55, 60.0);
		Fling(EBit::Mud, S.Mud, 0.60, 70.0);
		Fling(EBit::Snow, S.Lumps, 0.60, 70.0);
		if (S.Drops > 0.0)
		{
			// L'eau part en gerbe sur le cote.
			const double Side = I % 2 == 0 ? -1.0 : 1.0, Fast = FMath::Min(FMath::Abs(Speed), 8.0);
			for (int32 N = Owed(BitRest[I][static_cast<int32>(EBit::Water)], S.Drops, Dt); N > 0; --N)
			{
				Throw(EBit::Water, Low + FVector(0, 0, W.WaterM * 100.0 - 5.0), Right * Side * Fast * 45.0 + Forward * Speed * 40.0 + FVector(0, 0, Fast * 45.0), Fast * 28.0);
			}
		}

		// Bouffees. Les roues arriere passent dans une terre deja remuee : elles soulevent davantage.
		const double Share = I < 2 ? 0.55 : 1.0;
		const double Thick = FMath::Max3(S.Dust, S.Powder, S.Mist);
		if (Thick < 0.03 || Much <= 0.0) { continue; }
		const double Slide = FMath::Clamp(W.SlipMs, -9.0, 9.0);
		for (int32 N = Owed(PuffRest[I], Share * FMath::Min(3.0 + 1.1 * FMath::Abs(Speed) + 1.0 * FMath::Abs(Slide), 14.0), Dt); N > 0; --N)
		{
			const EPuff Kind = Thick == S.Dust ? EPuff::Dust : Thick == S.Powder ? EPuff::Powder : EPuff::Mist;
			FPuff& P = Add(Kind);
			P.At = FMath::Lerp(Before, Low, Dice.FRand()) + FVector(0, 0, 12) - Forward * FMath::Sign(Speed) * 25.0 + Right * Dice.FRandRange(-12.0, 12.0);
			// La jeep entraine l'air derriere elle ; une roue qui patine souffle vers l'arriere.
			P.Velocity = Forward * (Speed * 24.0 - Slide * 42.0) + Dice.GetUnitVector() * (18.0 + 6.0 * FMath::Abs(Speed)) + FVector(0, 0, 30.0 + 9.0 * FMath::Min(FMath::Abs(Tread), 12.0));
			const double Luck = Dice.FRandRange(0.75, 1.25);
			P.From = 34.0 * Luck;
			if (Kind == EPuff::Dust)
			{
				P.Color = DustColor(T);
				P.Life = Dice.FRandRange(1.6, 3.2) * (0.65 + 0.35 * S.Dust);
				P.To = (120.0 + 170.0 * S.Dust) * Luck;
				P.Opacity = 0.05 + 0.40 * S.Dust;
				P.Rise = 10.0;
			}
			else if (Kind == EPuff::Powder)
			{
				P.Color = FLinearColor(0.80f, 0.86f, 0.94f);
				P.Life = Dice.FRandRange(0.9, 1.8);
				P.To = (90.0 + 120.0 * S.Powder) * Luck;
				P.Opacity = 0.08 + 0.40 * S.Powder;
				P.Rise = -25.0;
			}
			else
			{
				P.Color = FLinearColor(0.88f, 0.92f, 0.96f);
				P.Life = Dice.FRandRange(0.7, 1.5);
				P.From = 50.0 * Luck;
				P.To = (130.0 + 90.0 * S.Mist) * Luck;
				P.Opacity = 0.06 + 0.34 * S.Mist;
				P.Rise = -40.0;
				if (W.WaterM > 0.05) { P.At.Z += W.WaterM * 100.0; P.Velocity += Right * (I % 2 == 0 ? -1.0 : 1.0) * 28.0 * FMath::Min(FMath::Abs(Speed), 7.0); }
			}
			P.Opacity *= FMath::Min(1.0, Much) * Dice.FRandRange(0.7, 1.1);
			P.To *= FMath::Lerp(1.0, FMath::Max(1.0, Much), 0.6);
			P.Relief = Kind == EPuff::Mist ? 0.2f : 0.55f;
			Last[static_cast<int32>(Kind)] = P.Color;
		}
	}
	bHasLast = true;
}

void AOffroadSpray::FromFalls(double Dt)
{
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (!Waters.IsValid()) { TActorIterator<AOffroadWaters> It(GetWorld()); if (!It) { return; } Waters = *It; }
	const double Much = OffroadComfort::Spray();
	if (!Local || !Local->PlayerCameraManager || Much <= 0.0) { return; }
	const TConstArrayView<AOffroadWaters::FFall> Falls = Waters->GetFalls();
	const FVector Eye = Local->PlayerCameraManager->GetCameraLocation() * 0.01, Ahead = Local->PlayerCameraManager->GetCameraRotation().Vector();
	FallTimer -= Dt;
	if (FallTimer <= 0.0)
	{
		// Les trois chutes qui comptent le plus d'ici : hautes, proches et devant nous.
		FallTimer = 0.6;
		double Best[3] = {};
		for (int32& One : NearFalls) { One = -1; }
		for (int32 I = 0; I < Falls.Num(); ++I)
		{
			const FVector To = Falls[I].At - Eye;
			if (FMath::Abs(To.X) > 95.0 || FMath::Abs(To.Y) > 95.0) { continue; }
			const double Away = To.Size(), Worth = (Falls[I].HighM - 0.5) / (6.0 + Away) * (FVector::DotProduct(To, Ahead) > 0.0 ? 1.0 : 0.25);
			for (int32 K = 0; K < 3; ++K)
			{
				if (Worth <= Best[K]) { continue; }
				for (int32 L = 2; L > K; --L) { Best[L] = Best[L - 1]; NearFalls[L] = NearFalls[L - 1]; }
				Best[K] = Worth;
				NearFalls[K] = I;
				break;
			}
		}
	}
	for (int32 K = 0; K < 3; ++K)
	{
		if (NearFalls[K] < 0) { continue; }
		const AOffroadWaters::FFall& Fall = Falls[NearFalls[K]];
		const double Strong = FMath::Clamp((Fall.HighM - 0.5) / 2.0, 0.15, 1.0);
		for (int32 N = Owed(FallRest[K], 2.0 + 5.0 * Strong, Dt); N > 0; --N)
		{
			FPuff& P = Add(EPuff::Mist);
			const FVector2D Side(-Fall.Flow.Y, Fall.Flow.X), At = FVector2D(Fall.At) + Side * Dice.FRandRange(-0.8, 0.8) * Fall.HalfM + Fall.Flow * Dice.FRandRange(-0.2, 1.4);
			P.At = FVector(At, Fall.At.Z + 0.35) * 100.0;
			P.Velocity = FVector(Fall.Flow, 0.0) * Dice.FRandRange(40.0, 120.0) + Dice.GetUnitVector() * 30.0 + FVector(0, 0, 40.0 + 60.0 * Strong);
			P.Color = FLinearColor(0.86f, 0.91f, 0.94f);
			P.Life = Dice.FRandRange(1.4, 2.8);
			P.From = 60.0;
			P.To = (170.0 + 190.0 * Strong) * Dice.FRandRange(0.8, 1.2);
			P.Opacity = (0.05 + 0.13 * Strong) * FMath::Min(1.0, Much);
			P.Rise = -14.0;
			P.Relief = 0.2f;
		}
	}
}

void AOffroadSpray::FromEngine(double Dt)
{
	const EngineSmoke S = Jeep->ReadSmoke();
	const double Much = OffroadComfort::Spray();
	const FVector Pipe = S.HasPipe ? Jeep->PipeLocation() : Jeep->GetActorTransform().TransformPosition(FVector(92, 34, -24));
	const FVector Before = FVector::DistSquared(Pipe, LastPipe) < FMath::Square(500.0) ? LastPipe : Pipe;
	LastPipe = Pipe;
	if (Much <= 0.0) { return; }
	const FVector Forward = Jeep->GetActorForwardVector(), Moving = Forward * Jeep->SpeedMs() * 100.0;
	const double Thick = FMath::Min(1.0, S.Thickness());
	// Au ralenti, un cylindre faible fait tousser le moteur : la fumee sort par paquets.
	Beat += Dt * 5.0;
	const double Pulse = FMath::Lerp(0.55 + 0.45 * FMath::Sin(Beat * 6.28), 1.0, FMath::Min(1.0, 1.6 * S.Flow));
	const double Shown = Thick * (0.35 + 0.65 * S.Flow);
	for (int32 N = Owed(PipeRest, Shown > 0.02 ? 13.0 + 13.0 * S.Flow : 0.0, Dt); N > 0; --N)
	{
		FPuff& P = Add(EPuff::Exhaust);
		const float Whole = static_cast<float>(S.Vapor + S.White + S.Blue + S.Black);
		P.Color = (FLinearColor(0.80f, 0.82f, 0.85f) * static_cast<float>(S.Vapor + S.White) + FLinearColor(0.38f, 0.46f, 0.63f) * static_cast<float>(S.Blue) + FLinearColor(0.055f, 0.052f, 0.049f) * static_cast<float>(S.Black)) * (1.0f / Whole);
		P.Color.A = 1.0f;
		P.At = FMath::Lerp(Before, Pipe, Dice.FRand());
		P.Velocity = Moving * 0.35 + (S.HasPipe ? Forward * -(150.0 + 330.0 * S.Flow) : FVector(0, 0, -40)) + Dice.GetUnitVector() * (14.0 + 60.0 * S.Flow);
		// La vapeur s'efface vite, l'huile brulee et la suie trainent derriere.
		const double Stay = (0.8 * S.Vapor + 2.6 * S.White + 2.4 * S.Blue + 2.2 * S.Black) / Whole;
		P.Life = Stay * Dice.FRandRange(0.7, 1.2);
		P.From = 11.0;
		P.To = (70.0 + 55.0 * Stay) * Dice.FRandRange(0.8, 1.2) * (0.8 + 0.4 * S.Flow);
		P.Opacity = FMath::Min(0.50, 0.10 + 0.85 * Shown) * Pulse * FMath::Min(1.0, Much) * (1.0 - 0.62 * S.Black / Whole);   // la suie : un voile, pas un disque
		P.Rise = 38.0;
		P.Drag = 2.4;
		P.Relief = 0.8f;
		Last[static_cast<int32>(EPuff::Exhaust)] = P.Color;
	}
	for (int32 N = Owed(SteamRest, S.Steam > 0.02 ? 4.0 + 12.0 * S.Steam : 0.0, Dt); N > 0; --N)
	{
		FPuff& P = Add(EPuff::Steam);
		P.Color = FLinearColor(0.82f, 0.85f, 0.88f);
		// Par les bords du capot et la calandre.
		P.At = Jeep->HoodLocation() + Jeep->GetActorRightVector() * Dice.FRandRange(-58.0, 58.0) + Forward * Dice.FRandRange(-20.0, 58.0);
		P.Velocity = Moving * 0.55 + FVector(0, 0, 60.0 + 80.0 * S.Steam) + Dice.GetUnitVector() * 22.0;
		P.Life = Dice.FRandRange(0.9, 1.9);
		P.From = 12.0;
		P.To = (70.0 + 80.0 * S.Steam) * Dice.FRandRange(0.8, 1.2);
		P.Opacity = (0.12 + 0.40 * S.Steam) * FMath::Min(1.0, Much);
		P.Rise = 85.0;
		P.Relief = 0.8f;
		Last[static_cast<int32>(EPuff::Steam)] = P.Color;
	}
}

void AOffroadSpray::MovePuffs(double Dt)
{
	++Turn;
	for (int32 I = Puffs.Num() - 1; I >= 0; --I)
	{
		FPuff& P = Puffs[I];
		P.Age += Dt;
		if (P.Age >= P.Life) { Puffs.RemoveAtSwap(I, 1, EAllowShrinking::No); continue; }
		// L'air freine la bouffee, puis le vent l'emporte et elle monte ou retombe.
		const bool bCalm = Garage->Contains(P.At);
		const FVector Goal = (bCalm ? FVector::ZeroVector : Wind) + FVector(0, 0, P.Rise);
		P.Velocity = Goal + (P.Velocity - Goal) * FMath::Exp(-P.Drag * Dt);
		P.At += P.Velocity * Dt;
		P.Turn += P.TurnRate * Dt;
		if (P.FloorZ < -1.0e8 || (I + Turn) % 6 == 0) { P.FloorZ = Terrain->MeshHeightM(P.At.X * 0.01, P.At.Y * 0.01) * 100.0; }
		P.At.Z = FMath::Max(P.At.Z, P.FloorZ + 6.0);
	}
}

void AOffroadSpray::MoveBits(double Dt)
{
	for (int32 Kind = 0; Kind < BitKinds; ++Kind)
	{
		bool bAny = false;
		const bool bWater = Kind == static_cast<int32>(EBit::Water);
		Places.SetNumUninitialized(MaxBits, EAllowShrinking::No);
		for (int32 I = 0; I < MaxBits; ++I)
		{
			FBit& B = Bits[Kind][I];
			if (B.Life > 0.0)
			{
				B.Life -= Dt;
				if (!B.bDown)
				{
					B.Velocity.Z -= 981.0 * Dt;
					B.At += B.Velocity * Dt;
					const double Floor = Terrain->MeshHeightM(B.At.X * 0.01, B.At.Y * 0.01) * 100.0;
					if (B.Velocity.Z < 0.0 && B.At.Z < Floor)
					{
						// La goutte s'ecrase. Le caillou rebondit un peu, puis reste la un instant.
						B.At.Z = Floor;
						if (bWater) { B.Life = 0.0; }
						else if (Kind == static_cast<int32>(EBit::Stone) && B.Velocity.Z < -140.0) { B.Velocity = FVector(B.Velocity.X * 0.45, B.Velocity.Y * 0.45, -0.32 * B.Velocity.Z); }
						else { B.bDown = true; }
					}
				}
			}
			const bool bAlive = B.Life > 0.0;
			bAny |= bAlive;
			Places[I] = FTransform(B.Turn, bAlive ? B.At : Jeep->GetActorLocation(), FVector(bAlive ? B.Size * FMath::Min(1.0, B.Life * 5.0) : 0.0001));
		}
		if (bAny || bBitsShown[Kind]) { BitMesh[Kind]->BatchUpdateInstancesTransforms(0, Places, true, false, true); }
		if (bAny != bBitsShown[Kind]) { BitMesh[Kind]->SetVisibility(bAny); bBitsShown[Kind] = bAny; }
	}
}

void AOffroadSpray::Draw()
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!PuffMesh || !Player || !Player->PlayerCameraManager) { return; }
	if (Puffs.IsEmpty())
	{
		if (bPuffsShown) { PuffMesh->SetVisibility(false); bPuffsShown = false; }
		return;
	}
	const FVector Eye = Player->PlayerCameraManager->GetCameraLocation();
	const FRotationMatrix Facing(Player->PlayerCameraManager->GetCameraRotation());
	const FVector EyeUp = Facing.GetUnitAxis(EAxis::Z), Ahead = Facing.GetUnitAxis(EAxis::X), EyeRight = Facing.GetUnitAxis(EAxis::Y);
	// Tout pres de l'oeil, la bouffee s'efface : au volant, rien n'entre dans la cabine.
	const bool bInside = Jeep->GetRider() == Player && !Jeep->IsChaseView();
	const double Near = bInside ? 190.0 : 90.0, Clear = bInside ? 460.0 : 330.0;
	struct FOrder { double Far; int32 Index; };
	TArray<FOrder, TInlineAllocator<MaxPuffs>> Order;
	for (int32 I = 0; I < Puffs.Num(); ++I) { Order.Add({ FVector::DistSquared(Puffs[I].At, Eye), I }); }
	// Les plus lointaines d'abord : les proches se posent par-dessus.
	Order.Sort([](const FOrder& A, const FOrder& B) { return A.Far > B.Far; });
	Places.SetNumUninitialized(MaxPuffs, EAllowShrinking::No);
	Data.SetNumZeroed(MaxPuffs * Numbers, EAllowShrinking::No);
	for (int32 K = 0; K < MaxPuffs; ++K)
	{
		if (K >= Order.Num()) { Places[K] = FTransform(FQuat::Identity, Eye - Ahead * 100.0, FVector(0.0001)); continue; }
		const FPuff& P = Puffs[Order[K].Index];
		const double Far = FMath::Sqrt(Order[K].Far), T = P.Age / P.Life;
		// Elle gonfle vite, puis de moins en moins.
		const double Size = FMath::Lerp(P.From, P.To, FMath::Pow(T, 0.55));
		const double Seen = noise::Smooth(Near, Clear, Far - 0.25 * Size) * FMath::Min(1.0, P.Age * 9.0) * (1.0 - noise::Smooth(0.45, 1.0, T));
		// Vers le soleil, la poussiere s'allume.
		const FVector Toward = (P.At - Eye) / FMath::Max(1.0, Far);
		const double Glow = 1.0 + Backlight * FMath::Pow(FMath::Max(0.0, FVector::DotProduct(Toward, Sunward)), 4.0);
		Places[K] = FTransform(FRotationMatrix::MakeFromXZ(-Toward, EyeUp).ToQuat(), P.At + FVector(0, 0, 0.22 * Size), FVector(Seen > 0.004 ? Size * 0.01 : 0.0001));
		float* Out = &Data[K * Numbers];
		Out[0] = static_cast<float>(P.Color.R * Glow); Out[1] = static_cast<float>(P.Color.G * Glow); Out[2] = static_cast<float>(P.Color.B * Glow);
		Out[3] = static_cast<float>(P.Opacity * Seen);
		Out[4] = P.Sheet; Out[5] = static_cast<float>(FMath::Frac(P.Turn)); Out[6] = static_cast<float>(T); Out[7] = P.Relief;
		// Une petite bouffee ne se fond que sur quelques centimetres, sinon elle disparait contre la jeep.
		Out[8] = static_cast<float>(FMath::Clamp(0.30 * Size, 4.0, 50.0));
	}
	PuffMesh->SetCustomData(0, MaxPuffs - 1, Data, false);
	// Sans recreer tout l'objet : le moteur n'envoie que les places et les couleurs.
	PuffMesh->BatchUpdateInstancesTransforms(0, Places, true, false, true);
	PuffLook->SetVectorParameterValue(TEXT("SoleilVu"), FLinearColor(static_cast<float>(-FVector::DotProduct(Sunward, EyeRight)), static_cast<float>(FVector::DotProduct(Sunward, EyeUp)), static_cast<float>(-FVector::DotProduct(Sunward, Ahead)), 0.0f));
	if (!bPuffsShown) { PuffMesh->SetVisibility(true); bPuffsShown = true; }
}

void AOffroadSpray::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Terrain || !Jeep) { return; }
	const double Dt = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.001, 0.1);
	Sunward = Terrain->TowardLight();
	Backlight = 0.6 * (1.0 - Terrain->GetNight());
	FromWheels(Dt);
	FromEngine(Dt);
	FromFalls(Dt);
	MovePuffs(Dt);
	MoveBits(Dt);
	Draw();
}
