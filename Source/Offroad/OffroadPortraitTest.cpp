// Partie « portraits » : photographie chaque sapin scanne de trois cotes, pour le montrer de loin. Lance par Tools/make-sapins.sh.
#include "OffroadAutoTest.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Offroad.h"
#include "OffroadForest.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	constexpr int32 Wide = 256, High = 512, Fine = 4;          // une image, et la finesse a laquelle elle est prise

	bool Write(const TArray<FColor>& Pixels, int32 SizeX, int32 SizeY, const TCHAR* Name)
	{
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Png = Module.CreateImageWrapper(EImageFormat::PNG);
		if (!Png || !Png->SetRaw(Pixels.GetData(), Pixels.Num() * sizeof(FColor), SizeX, SizeY, ERGBFormat::BGRA, 8)) { return false; }
		return FFileHelper::SaveArrayToFile(Png->GetCompressed(), *(FPaths::ProjectSavedDir() / TEXT("Sapins") / Name));
	}
}

bool AOffroadAutoTest::RunPortraits()
{
	using namespace OffroadTrees;
	const TConstArrayView<FKind> Models = Kinds(true);
	if (!FApp::CanEverRender() || Models.Num() != 6) { Check(false, TEXT("les portraits demandent la carte graphique et les six sapins scannes")); return true; }
	static UStaticMeshComponent* Tree = nullptr;
	static UStaticMeshComponent* Low = nullptr;
	static USceneCaptureComponent2D* Eye = nullptr;
	static TStrongObjectPtr<UTextureRenderTarget2D> Shots[3];
	static TArray<FColor> Colors, Slopes;
	static int32 Frames = 0;
	const FVector Studio(0, 0, 500000.0);
	if (!Eye)
	{
		const auto Model = [this] { UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this); Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); Mesh->RegisterComponent(); return Mesh; };
		Tree = Model();
		Low = Model();
		for (TStrongObjectPtr<UTextureRenderTarget2D>& Shot : Shots) { Shot.Reset(NewObject<UTextureRenderTarget2D>(this)); Shot->RenderTargetFormat = RTF_RGBA32f; Shot->ClearColor = FLinearColor(0, 0, 0, 0); Shot->InitAutoFormat(Wide * Fine, High * Fine); Shot->UpdateResourceImmediate(true); }
		Eye = NewObject<USceneCaptureComponent2D>(this);
		Eye->ProjectionType = ECameraProjectionMode::Orthographic;
		Eye->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		Eye->bCaptureEveryFrame = Eye->bCaptureOnMovement = false;
		Eye->bAlwaysPersistRenderingState = true;
		Eye->ShowFlags.SetAtmosphere(false);
		Eye->ShowFlags.SetFog(false);
		Eye->RegisterComponent();
		Eye->ShowOnlyComponents = { Tree, Low };
		Colors.Init(FColor(0, 0, 0, 0), Wide * Columns * High * Rows);
		Slopes.Init(FColor(128, 128, 255, 255), Wide * Columns * High * Rows);
		Point = 0;
		Frames = 0;
	}
	if (Point >= Models.Num() * Turns)
	{
		Check(Write(Colors, Wide * Columns, High * Rows, TEXT("couleur.png")) && Write(Slopes, Wide * Columns, High * Rows, TEXT("pente.png")), TEXT("les portraits sont ecrits"));
		return true;
	}
	const int32 Kind = Point / Turns, Turn = Point % Turns, Skirted = SkirtOf(Kind);
	FKind Whole = Models[Kind];
	if (Skirted >= 0) { Whole.WideM = FMath::Max(Whole.WideM, Models[Skirted].WideM * Whole.HighM * 0.55 / Models[Skirted].HighM); }
	const double Frame = FrameM(Whole);
	if (Frames == 0)
	{
		const auto Dress = [&](UStaticMeshComponent* Mesh, const FKind& Model, const FOffroadTree& As)
		{
			Mesh->SetStaticMesh(Model.Mesh);
			for (int32 I = 0; I < Model.Mesh->GetStaticMaterials().Num(); ++I)
			{
				UMaterialInstanceDynamic* Plain = UMaterialInstanceDynamic::Create(Model.Mesh->GetMaterial(I), this);
				Plain->SetScalarParameterValue(TEXT("Neutre"), 1.0f);
				// Les images entieres, tout de suite : l'appareil photo ne les reclame pas de lui-meme.
				TArray<UTexture*> Used;
				Plain->GetUsedTextures(Used);
				for (UTexture* One : Used) { if (UTexture2D* Picture = Cast<UTexture2D>(One)) { Picture->SetForceMipLevelsToBeResident(600.0f); Picture->WaitForStreaming(); } }
				Mesh->SetMaterial(I, Plain);
			}
			FTransform Where = Place(As, Model);
			Where.AddToTranslation(Studio);
			Mesh->SetWorldTransform(Where);
		};
		// La taille qui donne au grand sapin son echelle d'origine.
		FOffroadTree As{ FVector::ZeroVector, static_cast<float>(Whole.HighM / 8.75), 0.0f };
		Dress(Tree, Models[Kind], As);
		Low->SetVisibility(Skirted >= 0);
		if (Skirted >= 0) { Dress(Low, Models[Skirted], Skirt(As)); }
		const double Angle = 180.0 * Turn / Turns;
		const FVector Fore = FRotator(0, Angle, 0).Vector();
		Eye->OrthoWidth = static_cast<float>(Frame * 50.0);
		Eye->SetWorldLocationAndRotation(Studio + FVector(0, 0, Frame * 50.0) - Fore * 4000.0, FRotator(0, Angle, 0));
	}
	// Quelques images pour rien : le temps que les details arrivent.
	const auto Take = [&](int32 Which, ESceneCaptureSource Source) { Eye->CaptureSource = Source; Eye->TextureTarget = Shots[Which].Get(); Eye->CaptureScene(); };
	Take(0, ESceneCaptureSource::SCS_BaseColor);
	if (++Frames < (Turn == 0 ? 40 : 12)) { return false; }
	Take(1, ESceneCaptureSource::SCS_Normal);
	Take(2, ESceneCaptureSource::SCS_SceneDepth);
	TArray<FLinearColor> Read[3];
	for (int32 I = 0; I < 3; ++I) { Shots[I]->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Read[I], FReadSurfaceDataFlags(RCM_MinMax, CubeFace_MAX)); }
	const int32 Tile = Kind * Turns + Turn, X0 = Tile % Columns * Wide, Y0 = Tile / Columns * High;
	FLinearColor Mean(0, 0, 0, 0);
	TArray<FLinearColor> Small, Slope;
	Small.SetNumZeroed(Wide * High);
	Slope.SetNumZeroed(Wide * High);
	for (int32 Y = 0; Y < High; ++Y)
	{
		for (int32 X = 0; X < Wide; ++X)
		{
			FLinearColor Color(0, 0, 0, 0), Way(0, 0, 0, 0);
			for (int32 K = 0; K < Fine * Fine; ++K)
			{
				const int32 At = (Y * Fine + K / Fine) * Wide * Fine + X * Fine + K % Fine;
				if (Read[2][At].R > 7000.0f || Read[2][At].R <= 0.0f) { continue; }
				Color += FLinearColor(Read[0][At].R, Read[0][At].G, Read[0][At].B, 1.0f);
				Way += FLinearColor(Read[1][At].R, Read[1][At].G, Read[1][At].B, 1.0f);
			}
			Mean += Color;
			Small[Y * Wide + X] = Color;
			Slope[Y * Wide + X] = Way;
		}
	}
	const double Cover = Mean.A / (Wide * High * Fine * Fine);
	Mean *= 1.0f / FMath::Max(1.0f, Mean.A);
	// Le vide prend la couleur des aiguilles voisines : sinon le bord des branches serait noir de loin.
	for (int32 Y = 0; Y < High; ++Y)
	{
		for (int32 X = 0; X < Wide; ++X)
		{
			FLinearColor C = Small[Y * Wide + X], N = Slope[Y * Wide + X];
			const float Alpha = C.A / (Fine * Fine);
			for (int32 Ring = 1; Ring <= 6 && C.A <= 0.0f; ++Ring)
			{
				for (int32 DY = -Ring; DY <= Ring; ++DY)
				{
					for (int32 DX = -Ring; DX <= Ring; ++DX)
					{
						const int32 PX = X + DX, PY = Y + DY;
						if (PX >= 0 && PX < Wide && PY >= 0 && PY < High) { C += Small[PY * Wide + PX]; N += Slope[PY * Wide + PX]; }
					}
				}
			}
			const FLinearColor Shown = C.A > 0.0f ? C * (1.0f / C.A) : Mean;
			const FVector3f Dir = N.A > 0.0f ? FVector3f(N.R, N.G, N.B).GetSafeNormal() : FVector3f(0, 0, 1);
			FColor Out = Shown.ToFColor(true);
			Out.A = static_cast<uint8>(FMath::RoundToInt32(255.0f * Alpha));
			const int32 To = (Y0 + Y) * Wide * Columns + X0 + X;
			Colors[To] = Out;
			Slopes[To] = FLinearColor(0.5f + 0.5f * Dir.X, 0.5f + 0.5f * Dir.Y, 0.5f + 0.5f * Dir.Z, 1.0f).ToFColor(false);
		}
	}
	Check(Cover > 0.04 && Cover < 0.7 && Mean.G > Mean.B, FString::Printf(TEXT("sapin %d, cote %d : %.0f %% de l'image, couleur %.3f %.3f %.3f"), Kind + 1, Turn + 1, 100.0 * Cover, Mean.R, Mean.G, Mean.B));
	++Point;
	Frames = 0;
	return false;
}
