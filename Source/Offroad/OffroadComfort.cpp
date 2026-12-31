#include "OffroadComfort.h"

#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Offroad.h"

namespace
{
	struct FComfort { float Head = 1.0f, Spray = 1.0f, Steering = 1.0f; bool bChanged = false; };

	FString File() { return OffroadComfort::Folder() / TEXT("confort.txt"); }

	FComfort& Mine()
	{
		static FComfort Now = []
		{
			FComfort Read;
			FString Text;
			if (FPaths::FileExists(File()) && FFileHelper::LoadFileToString(Text, *File())) { FParse::Value(*Text, TEXT("camera="), Read.Head); FParse::Value(*Text, TEXT("poussiere="), Read.Spray); FParse::Value(*Text, TEXT("volant="), Read.Steering); }
			Read.Head = FMath::IsFinite(Read.Head) ? FMath::Clamp(Read.Head, 0.0f, OffroadComfort::MostHeadMotion) : 1.0f;
			Read.Spray = FMath::IsFinite(Read.Spray) ? FMath::Clamp(Read.Spray, 0.0f, OffroadComfort::MostSpray) : 1.0f;
			Read.Steering = FMath::IsFinite(Read.Steering) ? FMath::Clamp(Read.Steering, OffroadComfort::LeastSteering, OffroadComfort::MostSteering) : 1.0f;
			return Read;
		}();
		return Now;
	}
}

FString OffroadComfort::Folder()
{
	// Un essai automatique ne touche jamais aux reglages du joueur.
	FString Part;
	FParse::Value(FCommandLine::Get(), TEXT("OffroadTest="), Part);
	const bool bTest = FString(FCommandLine::Get()).Contains(TEXT("OffroadTest"));
	return FPaths::ConvertRelativePathToFull(bTest ? FPaths::ProjectSavedDir() / TEXT("essai-reglages") / Part : FPaths::ProjectDir() / TEXT("Reglages"));
}

float OffroadComfort::HeadMotion() { return Mine().Head; }

void OffroadComfort::SetHeadMotion(float Much)
{
	const float Wanted = FMath::Clamp(Much, 0.0f, MostHeadMotion);
	if (Mine().Head == Wanted) { return; }
	Mine().Head = Wanted;
	Mine().bChanged = true;
}

float OffroadComfort::Spray() { return Mine().Spray; }

void OffroadComfort::SetSpray(float Much)
{
	const float Wanted = FMath::Clamp(Much, 0.0f, MostSpray);
	if (Mine().Spray == Wanted) { return; }
	Mine().Spray = Wanted;
	Mine().bChanged = true;
}

float OffroadComfort::Steering() { return Mine().Steering; }

void OffroadComfort::SetSteering(float Much)
{
	const float Wanted = FMath::Clamp(Much, LeastSteering, MostSteering);
	if (Mine().Steering == Wanted) { return; }
	Mine().Steering = Wanted;
	Mine().bChanged = true;
}

void OffroadComfort::Save()
{
	if (!Mine().bChanged) { return; }
	Mine().bChanged = false;
	if (!FFileHelper::SaveStringToFile(FString::Printf(TEXT("camera=%.2f\npoussiere=%.2f\nvolant=%.2f\n"), Mine().Head, Mine().Spray, Mine().Steering), *File(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { UE_LOG(LogOffroad, Error, TEXT("Impossible d'ecrire %s"), *File()); }
}
