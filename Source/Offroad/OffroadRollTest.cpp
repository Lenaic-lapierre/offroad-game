// L'essai des tonneaux : la jeep lancee, le volant a fond d'un cote puis de l'autre, partout sur la piste abimee et le sentier de foret.
#include "OffroadAutoTest.h"

#include "Misc/App.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadCharacter.h"
#include "OffroadJeepPawn.h"
#include "OffroadLink.h"
#include "OffroadMap.h"
#include "OffroadTerrain.h"

using namespace offroad;

namespace
{
	enum class EMove : uint8 { Swerve, Hold };   // un coup de volant puis l'autre, ou le volant garde a fond
	struct FTry { bool bForest; double S, SpeedMs; EMove Move; };

	const TArray<FTry>& Tries()
	{
		static const TArray<FTry> All = []
		{
			TArray<FTry> Made;
			// -OffroadRollNear=2700 : le coup de volant autour d'un seul endroit, metre par metre. Dit si un tonneau tient au hasard du depart.
			double Near = 0.0;
			if (FParse::Value(FCommandLine::Get(), TEXT("OffroadRollNear="), Near))
			{
				for (int32 I = -12; I <= 12; ++I) { Made.Add({ false, Near + I, 8.3, EMove::Swerve }); }
				return Made;
			}
			for (const double S : { 250.0, 480.0, 700.0, 950.0, 1200.0, 1500.0, 1800.0, 2100.0, 2400.0, 2700.0 })
			{
				Made.Add({ false, S, 8.3, EMove::Hold });
				Made.Add({ false, S, 8.3, EMove::Swerve });
				Made.Add({ false, S, 12.5, EMove::Swerve });
			}
			for (const double S : { 60.0, 190.0, 320.0, 450.0, 580.0, 710.0 })
			{
				Made.Add({ true, S, 5.5, EMove::Swerve });
				Made.Add({ true, S, 8.3, EMove::Swerve });
			}
			return Made;
		}();
		return All;
	}
}

bool AOffroadAutoTest::RunRolls(float DeltaSeconds)
{
	if (StepTime < Mark) { return false; }
	static int32 Over[3] = {}, Count[3] = {}, Lifted = 0;
	static double Most = 0.0, Push = 0.0;
	const World& Map = OffroadMap::World();
	if (Point >= Tries().Num())
	{
		UE_LOG(LogOffroad, Display, TEXT("ESSAI : tonneaux : %d sur %d a 30 km/h, %d sur %d a 45 km/h, %d sur %d en foret ; deux roues en l'air %d fois"), Over[0], Count[0], Over[1], Count[1], Over[2], Count[2], Lifted);
		Check(Over[0] == 0 && Over[1] <= 1 && Over[2] == 0, TEXT("un coup de volant a fond ne retourne pas la jeep sur un chemin"));
		return true;
	}
	const FTry& T = Tries()[Point];
	const int32 Kind = T.bForest ? 2 : T.SpeedMs > 10.0 ? 1 : 0;
	if (Sub == 0)
	{
		const Trail& Way = Map.Pistes[T.bForest ? Map.PathOf(PathKind::Forest) : 6];
		TrailPoint From = Way.front();
		for (const TrailPoint& P : Way) { if (P.S >= T.S) { From = P; break; } }
		if (!Jeep->GetRider()) { Player->EnterJeep(); FullDrive(); }
		Terrain->Prepare(From.X, From.Y);
		AOffroadLink::Get(GetWorld())->PlaceJeep(From.X, From.Y);
		Jeep->bAutoDrive = Jeep->bAutoKeyboard = true;
		Jeep->AutoThrottle = Jeep->AutoSteer = Jeep->AutoBrake = 0.0;
		Mark = StepTime + 0.8;
		Sub = 1;
		return false;
	}
	if (Sub == 1)
	{
		// Lancee d'un coup, comme si elle roulait deja.
		JeepMove M = Jeep->Describe(0.0);
		const FVector Ahead = Jeep->GetActorForwardVector();
		for (int32 I = 0; I < 3; ++I) { M.Speed[I] = Ahead[I] * T.SpeedMs; }
		for (int32 I = 0; I < WheelCount; ++I) { M.WheelSpin[I] = T.SpeedMs / 0.37; }
		M.Input.Gear = T.SpeedMs > 10.0 ? 3 : 2;
		Jeep->TakeOver(M);
		Jeep->bAutoDrive = Jeep->bAutoKeyboard = true;
		Noted = StepTime;
		Most = Push = 0.0;
		TurnMeters = 0.0;
		Sub = 2;
		return false;
	}
	const double Time = StepTime - Noted, Side = Point % 2 && Tries().Num() != 25 ? -1.0 : 1.0;
	Jeep->AutoThrottle = FMath::Clamp(0.4 + 0.4 * (T.SpeedMs - Jeep->SpeedMs()), 0.0, 1.0);
	Jeep->AutoSteer = Time < 0.35 ? 0.0 : T.Move == EMove::Hold ? Side : Time < 1.35 ? Side : -Side;
	const double Roll = FMath::Abs(static_cast<double>(FRotator::NormalizeAxis(Jeep->GetActorRotation().Roll)));
	Most = FMath::Max(Most, Roll);
	Push = FMath::Max(Push, FMath::Abs(Jeep->GetPhysicsAngularVelocityZ()) * Jeep->GetVelocity().Size2D() * 0.01 / 9.81);
	int32 Up = 0;
	for (int32 I = 0; I < WheelCount; ++I) { Up += Jeep->GetWheel(I).bGrounded ? 0 : 1; }
	if (Up == 2 && Jeep->GetWheel(0).bGrounded == Jeep->GetWheel(2).bGrounded) { TurnMeters += DeltaSeconds; }
	if (Time < 2.9 && Roll < 75.0) { return false; }
	const TrailSpot Where = Map.NearPiste(Jeep->GetActorLocation().X * 0.01, Jeep->GetActorLocation().Y * 0.01);
	const bool bOver = Roll > 60.0;
	++Count[Kind];
	Over[Kind] += bOver;
	Lifted += TurnMeters > 0.25;
	UE_LOG(LogOffroad, Display, TEXT("ESSAI : %s S %.0f, %.0f km/h, %s : %s, devers max %.0f deg, %.2f g de cote, deux roues en l'air %.1f s, a %.0f m du chemin"), T.bForest ? TEXT("foret") : TEXT("piste"), T.S, T.SpeedMs * 3.6, T.Move == EMove::Hold ? TEXT("plein virage") : TEXT("coup de volant"), bOver ? TEXT("RETOURNEE") : TEXT("debout"), Most, Push, TurnMeters, Where.Off);
	Jeep->AutoStop();
	++Point;
	Sub = 0;
	Mark = StepTime + 0.1;
	return false;
}
