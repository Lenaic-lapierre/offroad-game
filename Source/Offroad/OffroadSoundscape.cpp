#include "OffroadSoundscape.h"

#include "Async/Async.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadCharacter.h"
#include "OffroadComfort.h"
#include "OffroadGarage.h"
#include "OffroadMap.h"
#include "OffroadJeepPawn.h"
#include "OffroadTerrain.h"
#include "Sound/SoundGenerator.h"

using namespace offroad;

namespace
{
	class FOffroadSoundGenerator : public ISoundGenerator
	{
	public:
		FOffroadSoundGenerator(const FSoundGeneratorInitParams& Params, TSharedPtr<FOffroadSoundFeed, ESPMode::ThreadSafe> InFeed)
			: Feed(InFeed), Mix(MakeUnique<Soundscape>(Params.SampleRate)) {}

		virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override
		{
			const double Start = FPlatformTime::Seconds();
			{
				FScopeLock Guard(&Feed->Lock);
				if (Feed->bNewBank) { Mix->Use(Feed->Bank, Feed->Seed); Feed->bNewBank = false; }
				Mix->Set(Feed->State);
				Swap(Events, Feed->Events);
			}
			for (const FOffroadSoundFeed::FEvent& E : Events) { Mix->Play(E.Kind, E.Volume, E.Pan); }
			Events.Reset();
			Mix->Render(OutAudio, NumSamples / 2);
			for (int32 I = 0; I < FaderCount; ++I) { Feed->Activity[I] = Mix->ActivityOf(static_cast<Fader>(I)); }

			double Sum = 0.0, Top = Feed->Peak.load();
			for (int32 I = 0; I < NumSamples; ++I) { Sum += double(OutAudio[I]) * OutAudio[I]; Top = FMath::Max(Top, FMath::Abs(double(OutAudio[I]))); }
			Feed->Energy = Feed->Energy.load() + Sum;
			Feed->Peak = Top;
			Feed->Frames += NumSamples / 2;
			Feed->WorkS = Feed->WorkS.load() + FPlatformTime::Seconds() - Start;
			return NumSamples;
		}

	private:
		TSharedPtr<FOffroadSoundFeed, ESPMode::ThreadSafe> Feed;
		TUniquePtr<Soundscape> Mix;
		TArray<FOffroadSoundFeed::FEvent> Events;
	};

	double Smooth(double A, double B, double X)
	{
		const double T = FMath::Clamp((X - A) / (B - A), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	GroundKind KindOf(EGround Ground)
	{
		switch (Ground)
		{
		case EGround::Gravel: return GroundKind::Gravel;
		case EGround::Rock: return GroundKind::Rock;
		case EGround::Sand: case EGround::Snow: return GroundKind::Sand;   // la neige crisse doucement, comme du sable
		case EGround::Wood: return GroundKind::Wood;
		default: return GroundKind::Earth;
		}
	}
}

bool UOffroadSynth::Init(int32& SampleRate)
{
	NumChannels = 2;
	SampleRate = 48000;   // celle des enregistrements
	return true;
}

ISoundGeneratorPtr UOffroadSynth::CreateSoundGenerator(const FSoundGeneratorInitParams& InParams)
{
	return ISoundGeneratorPtr(new FOffroadSoundGenerator(InParams, Feed));
}

AOffroadSoundscape::AOffroadSoundscape()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // apres la camera
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Feed = MakeShared<FOffroadSoundFeed, ESPMode::ThreadSafe>();
}

AOffroadSoundscape* AOffroadSoundscape::Get(const UWorld* World)
{
	TActorIterator<AOffroadSoundscape> It(World);
	return It ? *It : nullptr;
}

void AOffroadSoundscape::PlayAt(const UWorld* World, Hit Kind, const FVector& Where, double Volume)
{
	if (AOffroadSoundscape* Sound = Get(World)) { Sound->Play(Kind, Where, Volume); }
}

void AOffroadSoundscape::BeginPlay()
{
	Super::BeginPlay();
	LoadLevels();
	Synth = NewObject<UOffroadSynth>(this);
	Synth->Feed = Feed;
	Synth->bAllowSpatialization = false;   // la distance et la direction sont deja dans le melange
	Synth->SetupAttachment(GetRootComponent());
	Synth->RegisterComponent();
	Synth->Start();

	// Les enregistrements se chargent en arriere-plan. En attendant, le son est calcule.
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Sons/Prets"));
	TWeakObjectPtr<AOffroadSoundscape> Self(this);
	const uint32 Seed = FPlatformTime::Cycles();
	Async(EAsyncExecution::ThreadPool, [Folder, Self, Seed, Shared = Feed]
	{
		const double Start = FPlatformTime::Seconds();
		auto Bank = std::make_shared<SoundBank>();
		std::string Problem;
		const bool bLoaded = Bank->Load([&Folder](const std::string& File, std::vector<std::uint8_t>& Bytes)
		{
			TArray<uint8> Raw;
			if (!FFileHelper::LoadFileToArray(Raw, *(Folder / UTF8_TO_TCHAR(File.c_str())))) { return false; }
			Bytes.assign(Raw.GetData(), Raw.GetData() + Raw.Num());
			return true;
		}, Problem);
		if (!bLoaded)
		{
			UE_LOG(LogOffroad, Error, TEXT("Enregistrements illisibles (%s) : sons calcules seulement. Lancer Tools/prepare-sounds.sh"), UTF8_TO_TCHAR(Problem.c_str()));
			return;
		}
		UE_LOG(LogOffroad, Display, TEXT("Enregistrements charges en %.0f ms, %.0f Mo"), (FPlatformTime::Seconds() - Start) * 1000.0, Bank->Bytes() / 1048576.0);
		{
			FScopeLock Guard(&Shared->Lock);
			Shared->Bank = Bank;
			Shared->Seed = Seed;
			Shared->bNewBank = true;
		}
		AsyncTask(ENamedThreads::GameThread, [Self] { if (AOffroadSoundscape* Sound = Self.Get()) { Sound->bBankReady = true; } });
	});
}

// --- Curseurs -------------------------------------------------------------------

FString AOffroadSoundscape::LevelsFile() { return OffroadComfort::Folder() / TEXT("sons.txt"); }

void AOffroadSoundscape::LoadLevels()
{
	FString Text;
	if (!FPaths::FileExists(LevelsFile()) || !FFileHelper::LoadFileToString(Text, *LevelsFile())) { return; }
	const int32 Read = Levels.Read(TCHAR_TO_UTF8(*Text));
	UE_LOG(LogOffroad, Display, TEXT("Reglages des sons : %d lus dans %s"), Read, *LevelsFile());
}

void AOffroadSoundscape::SaveLevels()
{
	SaveIn = 0.0;
	if (!FFileHelper::SaveStringToFile(UTF8_TO_TCHAR(Levels.Write().c_str()), *LevelsFile(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogOffroad, Error, TEXT("Impossible d'ecrire %s"), *LevelsFile());
	}
}

void AOffroadSoundscape::SetLevel(Fader Which, float Gain)
{
	if (Levels.Of(Which) == Gain) { return; }
	Levels.Set(Which, Gain);
	SaveIn = 0.6;
}

void AOffroadSoundscape::ResetLevels()
{
	Levels = SoundLevels();
	SaveIn = 0.6;
}

void AOffroadSoundscape::Preview(Fader Which)
{
	const bool bStop = GetPreview() == Which;
	Previewed = Which;
	PreviewLeft = bStop ? 0.0 : 4.0;
	PreviewHit = 0.15;
}

void AOffroadSoundscape::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SaveIn > 0.0) { SaveLevels(); }
	Super::EndPlay(EndPlayReason);
}

double AOffroadSoundscape::PanOf(
const FVector& Where) const
{
	const FVector To = Where - Ear;
	const double Far = To.Size();
	// Tout pres, le son est partout ; plus loin, il vient d'un cote.
	return Far < 1.0 ? 0.0 : FVector::DotProduct(To / Far, EarRight) * Smooth(40.0, 350.0, Far) * 0.85;
}

void AOffroadSoundscape::Play(Hit Kind, const FVector& Where, double Volume)
{
	const double Metres = FVector::Dist(Where, Ear) * 0.01;
	const double Heard = Volume / (1.0 + FMath::Pow(Metres / 6.0, 1.3));
	if (Heard < 0.01) { return; }
	++Played[static_cast<int32>(Kind)];
	FScopeLock Guard(&Feed->Lock);
	if (Feed->Events.Num() < 32) { Feed->Events.Add({ Kind, static_cast<float>(Heard), static_cast<float>(PanOf(Where)) }); }
}

double AOffroadSoundscape::TakeLoudnessDb()
{
	const int64 Frames = Feed->Frames.load();
	const double Energy = Feed->Energy.load();
	const double Mean = (Energy - SeenEnergy) / FMath::Max<double>(1.0, 2.0 * (Frames - SeenFrames));
	SeenFrames = Frames;
	SeenEnergy = Energy;
	return 10.0 * FMath::LogX(10.0, Mean + 1e-12);
}

void AOffroadSoundscape::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (SaveIn > 0.0 && (SaveIn -= DeltaSeconds) <= 0.0) { SaveLevels(); }
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller || !Controller->PlayerCameraManager || !Terrain || !Jeep || !Garage) { return; }
	Ear = Controller->PlayerCameraManager->GetCameraLocation();
	EarRight = FRotationMatrix(Controller->PlayerCameraManager->GetCameraRotation()).GetUnitAxis(EAxis::Y);
	SplashPause -= DeltaSeconds;
	Opening = FMath::Min(1.0, Opening + DeltaSeconds / 1.5);

	const bool bAboard = Jeep->GetRider() != nullptr;
	const bool bInside = bAboard && !Jeep->IsChaseView();
	SoundState State;
	State.Volume = Opening * 0.9;
	HearJeep(State, bAboard, bInside);
	HearNature(State);
	const bool bIndoors = Garage->Contains(Ear) && Ear.Z < Garage->GetActorLocation().Z + 430.0;
	State.InCab = bInside ? 1.0 : 0.0;
	State.Covered = bInside || bIndoors ? 1.0 : 0.0;
	State.Room = bIndoors ? 0.85 : 0.0;
	if (Garage->IsHoistBusy())
	{
		const FVector Hook = Garage->GetActorLocation() + FVector(0, 0, 300);
		State.Hoist = 1.0 / (1.0 + FMath::Pow(FVector::Dist(Hook, Ear) * 0.01 / 7.0, 1.4));
		State.HoistPan = PanOf(Hook);
	}
	for (TActorIterator<AOffroadCharacter> It(GetWorld()); It; ++It) { HearSteps(*It); }

	State.Levels = Levels;
	if (PreviewLeft > 0.0)
	{
		PreviewLeft -= DeltaSeconds;
		State.Levels = Levels.Solo(Previewed);
		const Hit Brief = SceneOf(Previewed, State);
		State.Volume = Opening * 0.9;
		// Un bruit bref se rejoue, pour entendre ses variantes.
		if (Brief != Hit::Count && (PreviewHit -= DeltaSeconds) <= 0.0) { PreviewHit = Brief == Hit::EngineStart ? 9.0 : 0.75; Play(Brief, Ear, 1.0); }
	}

	FScopeLock Guard(&Feed->Lock);
	Feed->State = State;
}

void AOffroadSoundscape::HearJeep(SoundState& State, bool bAboard, bool bInside)
{
	State.JeepDistanceM = bInside ? 0.0 : FVector::Dist(Jeep->EngineLocation(), Ear) * 0.01;
	State.JeepPan = PanOf(Jeep->GetActorLocation());
	const double Speed = Jeep->SpeedMs();
	int32 Gear = 1;
	bool bLow = false, bRear = false, bBrake = false;
	{
		FScopeLock Lock(&Jeep->SimLock);
		const EngineBuild& Motor = Jeep->Sim.Motor;
		State.Engine.Rpm = Jeep->Sim.EngineRpm();
		State.Engine.Load = Jeep->Input.Throttle;
		State.Engine.Cylinders = Motor.Cylinders();
		for (int32 C = 0; C < EngineBuild::MaxCylinders; ++C) { State.Engine.Strength[C] = C < Motor.Cylinders() ? Motor.CylinderOutput(C) : 1.0; }
		State.Engine.BoostBar = Jeep->Sim.BoostBar();
		const auto& Head = Motor.Part(EngineSlot::Head);
		const double Health = FMath::Min(Motor.Block() ? Motor.Block()->Condition : 1.0, Head ? Head->Condition : 1.0);
		State.Engine.Wear = Smooth(0.55, 0.05, Health);
		Gear = Jeep->Input.Gear;
		bLow = Jeep->Input.LowRange;
		bRear = Jeep->Input.RearEngaged;
		bBrake = Jeep->Input.Handbrake;
		// La gamme courte et la marche arriere chantent plus fort.
		State.Engine.GearHz = FMath::Abs(Jeep->Sim.RpmInGear(Jeep->Input, Gear)) / 60.0 * (bLow || Gear < 0 ? 15.0 : 6.0);
	}
	const bool bHeldUp = Jeep->GetHold() != AOffroadJeepPawn::EHold::None;
	for (int32 I = 0; I < WheelCount; ++I)
	{
		const AOffroadJeepPawn::FWheelView W = Jeep->GetWheel(I);
		RollSound& Out = State.Wheels[I];
		Out.Grounded = W.bGrounded && !bHeldUp;
		Out.SpeedMs = Speed;
		Out.SlipMs = W.SlipMs;
		Out.Moisture = W.Moisture;
		Out.WaterM = W.WaterM;
		Out.Ground = KindOf(W.Ground);
		const bool bWet = W.WaterM > 0.045;   // une riviere, ou une vraie flaque
		if (bWet && !bWheelWet[I] && FMath::Abs(Speed) > 1.2 && SplashPause <= 0.0)
		{
			SplashPause = 0.7;
			Play(Hit::Splash, Jeep->GetActorLocation(), FMath::Clamp(FMath::Abs(Speed) / 6.0, 0.2, 1.0) * FMath::Clamp(W.WaterM / 0.12, 0.45, 1.0));
		}
		bWheelWet[I] = bWet || (bWheelWet[I] && W.WaterM > 0.015);
	}
	State.AirMs = bAboard ? FMath::Abs(Speed) : 0.0;

	// Leviers et capot : on ecoute ce qui change.
	const FVector Cab = Jeep->GetActorTransform().TransformPosition(FVector(20, 0, 20));
	if (bWatching && bAboard)
	{
		if (Gear != LastGear) { Play(Hit::Gear, Cab, 0.7); }
		if (bLow != bLastLow || bRear != bLastRear) { Play(Hit::Gear, Cab, 1.0); }
		if (bBrake != bLastBrake && FMath::Abs(Speed) < 6.0) { Play(bBrake ? Hit::HandbrakeOn : Hit::HandbrakeOff, Cab, 0.8); }
	}
	if (bWatching && Jeep->IsHoodOpen() != bLastHood) { Play(Jeep->IsHoodOpen() ? Hit::HoodOpen : Hit::Hood, Jeep->HoodLocation(), 0.8); }
	LastGear = Gear; bLastLow = bLow; bLastRear = bRear; bLastBrake = bBrake; bLastHood = Jeep->IsHoodOpen(); bWatching = true;
	for (const AOffroadJeepPawn::FSoundEvent& E : Jeep->TakeSounds()) { Play(E.Kind, bInside ? Ear : Jeep->GetActorLocation(), E.Volume); }
}

void AOffroadSoundscape::HearNature(SoundState& State)
{
	const double X = Ear.X * 0.01, Y = Ear.Y * 0.01, Z = Ear.Z * 0.01;
	const double Rain = Terrain->GetRain(), Water = Terrain->GetWater();
	State.Rain = Rain;
	State.Flood = Water;

	// Le point de riviere le plus proche : une riviere de la carte, ou le torrent du terrain d'essai.
	double Nearest = 1.0e9, Half = offroad::valley::RiverHalfWidth, White = 0.0;
	FVector From = Ear;
	const double Outside = offroad::valley::Outside(X, Y);
	if (Outside < 200.0)
	{
		for (double Along = -24.0; Along <= 24.0; Along += 6.0)
		{
			const double RY = FMath::Clamp(Y + Along, AOffroadTerrain::MinY, AOffroadTerrain::MaxY);
			const FVector P(AOffroadTerrain::RiverX(RY) * 100.0, RY * 100.0, offroad::valley::RiverLevelM(RY) * 100.0);
			const double Far = FVector::Dist(P, Ear) * 0.01;
			if (Far < Nearest) { Nearest = Far; From = P; }
		}
	}
	if (Outside > 0.0)
	{
		// Un point sur trois suffit pour trouver le bon endroit : ils sont tous les 4 m.
		for (const offroad::Trail& Way : OffroadMap::World().Rivers)
		{
			for (size_t I = 0; I < Way.size(); I += 3)
			{
				const offroad::TrailPoint& Q = Way[I];
				if (FMath::Abs(Q.X - X) > 150.0 || FMath::Abs(Q.Y - Y) > 150.0) { continue; }
				const double Far = FVector::Dist(FVector(Q.X, Q.Y, Q.Z), FVector(X, Y, Z));
				if (Far < Nearest) { Nearest = Far; From = FVector(Q.X, Q.Y, Q.Z) * 100.0; Half = Q.Half; White = Q.Rock; }
			}
		}
	}
	const double Bank = FMath::Max(0.0, Nearest - Half);
	const double AtFord = 1.0 + (offroad::valley::OnTestGround ? 0.35 : 0.0) * Smooth(18.0, 6.0, FVector2D::Distance(FVector2D(X, Y), FVector2D(AOffroadTerrain::RiverX(AOffroadTerrain::FordY()), AOffroadTerrain::FordY())) - 6.0);   // l'eau saute sur les galets
	State.River = FMath::Min(1.0, 0.8 * AtFord / FMath::Pow(1.0 + Bank / (9.0 + 9.0 * White), 1.7));
	State.RiverPan = PanOf(From);
	// Un bisse fait un petit bruit d'eau, tout pres seulement.
	if (const offroad::BisseSpot Canal = OffroadMap::World().NearBisse(X, Y); Canal.Open > 0.0)
	{
		const double Trickle = 0.20 * Canal.Open / FMath::Pow(1.0 + FMath::Sqrt(FMath::Square(Canal.Off) + FMath::Square(Z - Canal.Z)) / 4.0, 1.8);
		if (Trickle > State.River)
		{
			State.River = Trickle;
			const double Aside = Canal.Off;
			const offroad::BisseSpot Step = OffroadMap::World().NearBisse(X + 0.1, Y), Over = OffroadMap::World().NearBisse(X, Y + 0.1);
			State.RiverPan = PanOf(Ear - FVector(Step.Off - Aside, Over.Off - Aside, 0.0) * 1000.0 * Aside);
		}
	}

	// Au point de vue et en altitude : plus de vent, moins d'oiseaux.
	const double Summit = FMath::Max(Outside > 0.0 ? 0.0 : Smooth(268.0, 298.0, X), Smooth(700.0, 1300.0, Z));
	State.Wind = FMath::Clamp(0.22 + 0.55 * Smooth(4.0, 22.0, Z) + 0.25 * Rain, 0.0, 1.0);
	// Les oiseaux se taisent sous la pluie, et s'eloignent quand la jeep passe.
	const double Noise = Smooth(1.0, 8.0, FMath::Abs(Jeep->SpeedMs())) * Smooth(40.0, 8.0, State.JeepDistanceM);
	// La nuit, ils dorment : on entend les grillons et l'air du soir, partout.
	const double Night = Terrain->GetNight();
	State.Birds = (1.0 - Smooth(0.05, 0.6, Rain)) * (1.0 - 0.7 * Summit) * (1.0 - 0.5 * Noise) * (1.0 - Night);
	State.Evening = FMath::Max(Summit, 0.9 * Night) * (1.0 - Rain);
}

void AOffroadSoundscape::HearSteps(const AOffroadCharacter* Who)
{
	FFeet& Feet = Walkers.FindOrAdd(Who);
	const FVector Here = Who->GetActorLocation();
	const double Moved = FVector::Dist2D(Here, Feet.Last);
	Feet.Last = Here;
	if (Who->IsAboard() || Moved > 150.0 || !Who->GetCharacterMovement()->IsMovingOnGround()) { Feet.Stride = 0.0; return; }
	Feet.Stride += Moved;
	const double Speed = Who->GetVelocity().Size2D() * 0.01;
	// Un humain fait 1,8 pas par seconde en marchant et 3 en courant : c'est la foulee qui s'allonge.
	const double PerSecond = FMath::Lerp(1.8, 3.0, Smooth(1.5, 5.5, Speed));
	if (Feet.Stride < FMath::Max(55.0, Speed * 100.0 / PerSecond)) { return; }
	Feet.Stride = 0.0;
	const double X = Here.X * 0.01, Y = Here.Y * 0.01;
	Hit Step = Hit::StepEarth;
	if (Garage->Contains(Here)) { Step = Hit::StepRock; }
	else if (Terrain->WaterDepthM(X, Y) > 0.03 || Terrain->PuddleM(X, Y) > 0.02) { Step = Hit::StepWater; }
	else
	{
		switch (AOffroadTerrain::GroundAt(X, Y))
		{
		case EGround::Gravel: Step = Hit::StepGravel; break;
		case EGround::Rock: Step = Hit::StepRock; break;
		default: if (Terrain->MoistureAt(X, Y) > 0.55) { Step = Hit::StepMud; } break;
		}
	}
	Play(Step, Here - FVector(0, 0, 80), FMath::Clamp(0.45 + 0.09 * Speed, 0.4, 1.0));
}
