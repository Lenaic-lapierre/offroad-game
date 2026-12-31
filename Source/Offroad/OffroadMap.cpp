#include "OffroadMap.h"

#include "OffroadAlp.h"

#include "Async/ParallelFor.h"
#include "Misc/ScopeExit.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformTime.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Offroad.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"
#include "TextureResource.h"

using Grid = offroad::World;

namespace
{
	TArray64<uint8> Photo;   // BGRA, une ligne par X, une colonne par Y

	const FColor& PixelAt(int32 X, int32 Y) { return reinterpret_cast<const FColor*>(Photo.GetData())[static_cast<int64>(X) * Grid::SideY + Y]; }

	// Texture remplie depuis le code, avec ses versions reduites : sans elles, le lointain scintille.
	UTexture2D* MakeTexture(UObject* Owner, const TCHAR* Name, int32 Wide, int32 High, EPixelFormat Format, int32 Channels, bool bColor, const TArray64<uint8>& Pixels)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(Wide, High, Format, Name);
		if (!Texture) { return nullptr; }
		Texture->SRGB = bColor;
		Texture->Filter = TF_Trilinear;
		Texture->AddressX = Texture->AddressY = TA_Clamp;
		Texture->NeverStream = true;
		FTexturePlatformData* Data = Texture->GetPlatformData();
		TArray64<uint8> Level = Pixels, Smaller;
		for (int32 Mip = 0;; ++Mip)
		{
			if (Mip > 0)
			{
				const int32 NewWide = FMath::Max(1, Wide / 2), NewHigh = FMath::Max(1, High / 2);
				Smaller.SetNumUninitialized(static_cast<int64>(NewWide) * NewHigh * Channels);
				ParallelFor(NewHigh, [&](int32 J)
				{
					for (int32 I = 0; I < NewWide; ++I)
					{
						for (int32 C = 0; C < Channels; ++C)
						{
							const auto From = [&](int32 DI, int32 DJ) { return static_cast<int32>(Level[(static_cast<int64>(FMath::Min(J * 2 + DJ, High - 1)) * Wide + FMath::Min(I * 2 + DI, Wide - 1)) * Channels + C]); };
							Smaller[(static_cast<int64>(J) * NewWide + I) * Channels + C] = static_cast<uint8>((From(0, 0) + From(1, 0) + From(0, 1) + From(1, 1) + 2) / 4);
						}
					}
				});
				Level = MoveTemp(Smaller);
				Wide = NewWide;
				High = NewHigh;
				Data->Mips.Add(new FTexture2DMipMap(Wide, High));
			}
			FByteBulkData& Bulk = Data->Mips[Mip].BulkData;
			Bulk.Lock(LOCK_READ_WRITE);
			FMemory::Memcpy(Bulk.Realloc(Level.Num()), Level.GetData(), Level.Num());
			Bulk.Unlock();
			if (Wide == 1 && High == 1) { break; }
		}
		Texture->UpdateResource();
		return Texture;
	}

	// Le pourtour invente n'a pas de photo : ses couleurs viennent de ce qui le couvre.
	FLinearColor OuterColor(double X, double Y)
	{
		const offroad::World& Map = OffroadMap::World();
		const float Large = static_cast<float>(offroad::noise::Fbm(X / 420.0, Y / 420.0, 3));
		FLinearColor C;
		switch (Map.CoverAt(X, Y))
		{
		case offroad::Cover::Rock: C = FLinearColor(0.118f, 0.120f, 0.124f); break;
		case offroad::Cover::Scree: C = FLinearColor(0.200f, 0.185f, 0.162f); break;
		case offroad::Cover::Snow: C = FLinearColor(0.72f, 0.75f, 0.80f); break;
		case offroad::Cover::Sand: C = FLinearColor(0.36f, 0.31f, 0.22f); break;
		default: C = FMath::Lerp(FLinearColor(0.070f, 0.085f, 0.030f), FLinearColor(0.120f, 0.115f, 0.050f), Large); break;
		}
		return FMath::Lerp(C, FLinearColor(0.016f, 0.028f, 0.014f), 0.9f * static_cast<float>(Map.ForestAt(X, Y))) * (0.85f + 0.3f * Large);
	}
}

void OffroadMap::Load()
{
	if (World().IsLoaded()) { return; }
	offroad::valley::OnTestGround = FParse::Param(FCommandLine::Get(), TEXT("OffroadTerrainEssai"));
	const double Start = FPlatformTime::Seconds();
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Monde"));
	TArray64<uint8> File;
	if (!FFileHelper::LoadFileToArray(File, *(Folder / TEXT("anniviers.bin"))) || !Grid::Get().Load(File.GetData(), static_cast<size_t>(File.Num())))
	{
		UE_LOG(LogOffroad, Error, TEXT("Carte absente ou illisible : lancer Tools/make-world.sh"));
		return;
	}
	// Les alpages se choisissent avant : ils ne doivent jamais bouger d'une version a l'autre.
	std::vector<std::array<double, 3>> Keep;
	for (const AOffroadAlp::FAlp& Alp : AOffroadAlp::Spots()) { Keep.push_back({ Alp.At.X, Alp.At.Y, 11.0 }); }
	TArray64<uint8> Trails;
	if (!FFileHelper::LoadFileToArray(Trails, *(Folder / TEXT("chemins.bin"))) || !Grid::Get().LoadPaths(Trails.GetData(), static_cast<size_t>(Trails.Num()), Keep))
	{
		UE_LOG(LogOffroad, Error, TEXT("Sentiers et bisses absents ou illisibles : lancer Tools/make-chemins.sh"));
	}
	TArray64<uint8> Packed;
	if (OffroadStyle::IsPhoto() && FFileHelper::LoadFileToArray(Packed, *(Folder / TEXT("couleurs.jpg"))))
	{
		const TSharedPtr<IImageWrapper> Reader = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::JPEG);
		if (!Reader || !Reader->SetCompressed(Packed.GetData(), Packed.Num()) || Reader->GetWidth() != Grid::SideY || Reader->GetHeight() != Grid::SideX || !Reader->GetRaw(ERGBFormat::BGRA, 8, Photo)) { Photo.Empty(); }
	}
	if (OffroadStyle::IsPhoto() && Photo.IsEmpty()) { UE_LOG(LogOffroad, Error, TEXT("Image des couleurs absente : lancer Tools/make-world.sh")); }
	UE_LOG(LogOffroad, Display, TEXT("Carte lue en %.0f ms : %d pistes, %d rivieres, %d lacs, empreinte %08X, %d sentiers, %d bisses"), (FPlatformTime::Seconds() - Start) * 1000.0,
		static_cast<int32>(World().Pistes.size()), static_cast<int32>(World().Rivers.size()), static_cast<int32>(World().LakeLevels.size()), World().Checksum(), static_cast<int32>(World().Paths.size()), static_cast<int32>(World().Bisses.size()));
}

bool OffroadMap::PhotoAt(double X, double Y, FLinearColor& Color)
{
	if (Photo.IsEmpty() || Grid::OutsideM(X, Y) > 0.0) { return false; }
	const double GX = FMath::Clamp((X - Grid::MinX) / Grid::StepM, 0.0, Grid::SideX - 1.001), GY = FMath::Clamp((Y - Grid::MinY) / Grid::StepM, 0.0, Grid::SideY - 1.001);
	const int32 IX = static_cast<int32>(GX), IY = static_cast<int32>(GY);
	const float U = static_cast<float>(GX - IX), V = static_cast<float>(GY - IY);
	Color = FMath::Lerp(FMath::Lerp(FLinearColor(PixelAt(IX, IY)), FLinearColor(PixelAt(IX, IY + 1)), V), FMath::Lerp(FLinearColor(PixelAt(IX + 1, IY)), FLinearColor(PixelAt(IX + 1, IY + 1)), V), U);
	return true;
}

FLinearColor OffroadMap::ColorOf(EGround Ground)
{
	switch (Ground)
	{
	case EGround::Gravel: return FLinearColor(0.26f, 0.22f, 0.17f);
	case EGround::Rock: return FLinearColor(0.21f, 0.20f, 0.19f);
	case EGround::Mud: return FLinearColor(0.115f, 0.066f, 0.036f);
	case EGround::Sand: return FLinearColor(0.52f, 0.37f, 0.19f);
	case EGround::Snow: return FLinearColor(0.72f, 0.77f, 0.84f);
	default: return FLinearColor(0.095f, 0.125f, 0.035f);
	}
}

FLinearColor OffroadMap::ColorAt(double X, double Y)
{
	const FLinearColor Own = ColorOf(AOffroadTerrain::GroundAt(X, Y));
	if (!OffroadStyle::IsPhoto()) { return Own; }
	const float Wild = static_cast<float>(offroad::noise::Smooth(30.0, 110.0, offroad::valley::Outside(X, Y)));
	const float Track = static_cast<float>(1.0 - offroad::noise::Smooth(3.0, 5.0, World().NearPiste(X, Y).Off));
	FLinearColor Seen;
	if (Wild <= 0.0f || Track >= 1.0f || !World().IsLoaded()) { return Own; }
	if (!PhotoAt(X, Y, Seen)) { Seen = OuterColor(X, Y); }
	// Sous les arbres, la photo ne montre que les cimes : on garde la couleur du sol.
	const float Trees = static_cast<float>(World().ForestAt(X, Y));
	return FMath::Lerp(Own, Seen, 0.75f * Wild * (1.0f - Track) * (1.0f - 0.65f * Trees));
}

UTexture2D* OffroadMap::MakeColors(UObject* Owner)
{
	return Photo.IsEmpty() ? nullptr : MakeTexture(Owner, TEXT("CarteCouleurs"), Grid::SideY, Grid::SideX, PF_B8G8R8A8, 4, true, Photo);
}

UTexture2D* OffroadMap::MakeNormals(UObject* Owner)
{
	const offroad::World& Map = OffroadMap::World();
	if (!Map.IsLoaded()) { return nullptr; }
	TArray64<uint8> Pixels;
	Pixels.SetNumUninitialized(static_cast<int64>(Grid::SideX) * Grid::SideY * 2);
	ParallelFor(Grid::SideX, [&](int32 X)
	{
		const int32 X0 = FMath::Max(X - 1, 0), X1 = FMath::Min(X + 1, Grid::SideX - 1);
		for (int32 Y = 0; Y < Grid::SideY; ++Y)
		{
			const int32 Y0 = FMath::Max(Y - 1, 0), Y1 = FMath::Min(Y + 1, Grid::SideY - 1);
			const double PX = Grid::MinX + X * Grid::StepM, PY = Grid::MinY + Y * Grid::StepM;
			const bool bValley = offroad::valley::Outside(PX, PY) < 100.0;
			const auto H = [&](int32 I, int32 J) { return bValley ? Map.HeightM(Grid::MinX + I * Grid::StepM, Grid::MinY + J * Grid::StepM) : static_cast<double>(Map.Heights[static_cast<size_t>(I) * Grid::SideY + J]); };
			const FVector N = FVector((H(X0, Y) - H(X1, Y)) / ((X1 - X0) * Grid::StepM), (H(X, Y0) - H(X, Y1)) / ((Y1 - Y0) * Grid::StepM), 1.0).GetSafeNormal();
			uint8* Out = &Pixels[(static_cast<int64>(X) * Grid::SideY + Y) * 2];
			Out[0] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(N.X * 127.0 + 128.0), 0, 255));
			Out[1] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(N.Y * 127.0 + 128.0), 0, 255));
		}
	});
	return MakeTexture(Owner, TEXT("CarteNormales"), Grid::SideY, Grid::SideX, PF_R8G8, 2, false, Pixels);
}

UTexture2D* OffroadMap::MakeOuterColors(UObject* Owner)
{
	if (!World().IsLoaded()) { return nullptr; }
	TArray64<uint8> Pixels;
	Pixels.SetNumUninitialized(static_cast<int64>(Grid::OuterX) * Grid::OuterY * 4);
	ParallelFor(Grid::OuterX, [&](int32 I)
	{
		for (int32 J = 0; J < Grid::OuterY; ++J)
		{
			const double X = Grid::OuterMinX + I * Grid::OuterStepM, Y = Grid::OuterMinY + J * Grid::OuterStepM;
			const FColor C = (Grid::OutsideM(X, Y) > 0.0 ? OuterColor(X, Y) : FLinearColor(0.09f, 0.09f, 0.06f)).ToFColor(true);
			reinterpret_cast<FColor*>(Pixels.GetData())[static_cast<int64>(I) * Grid::OuterY + J] = C;
		}
	});
	return MakeTexture(Owner, TEXT("PourtourCouleurs"), Grid::OuterY, Grid::OuterX, PF_B8G8R8A8, 4, true, Pixels);
}

UTexture2D* OffroadMap::MakeOuterNormals(UObject* Owner)
{
	if (!World().IsLoaded()) { return nullptr; }
	TArray64<uint8> Pixels;
	Pixels.SetNumUninitialized(static_cast<int64>(Grid::OuterX) * Grid::OuterY * 2);
	ParallelFor(Grid::OuterX, [&](int32 I)
	{
		for (int32 J = 0; J < Grid::OuterY; ++J)
		{
			const auto H = [&](int32 DI, int32 DJ) { return static_cast<double>(World().Outer[static_cast<size_t>(FMath::Clamp(I + DI, 0, Grid::OuterX - 1)) * Grid::OuterY + FMath::Clamp(J + DJ, 0, Grid::OuterY - 1)]); };
			const FVector N = FVector((H(-1, 0) - H(1, 0)) / (2.0 * Grid::OuterStepM), (H(0, -1) - H(0, 1)) / (2.0 * Grid::OuterStepM), 1.0).GetSafeNormal();
			uint8* Out = &Pixels[(static_cast<int64>(I) * Grid::OuterY + J) * 2];
			Out[0] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(N.X * 127.0 + 128.0), 0, 255));
			Out[1] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(N.Y * 127.0 + 128.0), 0, 255));
		}
	});
	return MakeTexture(Owner, TEXT("PourtourNormales"), Grid::OuterY, Grid::OuterX, PF_R8G8, 2, false, Pixels);
}

TConstArrayView<OffroadMap::FPlace> OffroadMap::Places()
{
	const auto Put = [](const TCHAR* Name, double East, double North, float Yaw) { return FPlace{ Name, Grid::SouthOf(North), Grid::WestOf(East), Yaw }; };
	// Les essais se posent sur le trace lui-meme, a cette distance de son depart : jamais a cote.
	const auto On = [](const TCHAR* Name, int32 Piste, double S)
	{
		const offroad::World& Map = World();
		if (Piste < 0 || Piste >= static_cast<int32>(Map.Pistes.size())) { return FPlace{ Name, 0.0, 0.0, 0.0f }; }
		for (const offroad::TrailPoint& P : Map.Pistes[Piste]) { if (P.S >= S) { return FPlace{ Name, P.X, P.Y, 0.0f }; } }
		return FPlace{ Name, 0.0, 0.0, 0.0f };
	};
	// Sur le sentier d'un bisse, la ou l'eau coule a cote.
	const auto OnBisse = [](const TCHAR* Name, const char* Which, double Share)
	{
		for (const offroad::Bisse& One : World().Bisses)
		{
			if (One.Name.find(Which) == std::string::npos) { continue; }
			for (size_t I = static_cast<size_t>(Share * One.Way.size()); I + 1 < One.Way.size(); ++I)
			{
				const offroad::TrailPoint& A = One.Way[I];
				const offroad::TrailPoint& B = One.Way[I + 1];
				if (!One.Path[I] || A.Mud < 0.5f) { continue; }
				const FVector2D Along = FVector2D(B.X - A.X, B.Y - A.Y).GetSafeNormal();
				return FPlace{ Name, A.X - Along.Y * A.Rock * 2.45, A.Y + Along.X * A.Rock * 2.45, 0.0f };
			}
		}
		return FPlace{ Name, 0.0, 0.0, 0.0f };
	};
	static const FPlace All[] = {
		Put(TEXT("Vissoie"), 2611465, 1118147, 0), Put(TEXT("Zinal"), 2614529, 1109439, 0), Put(TEXT("St-Luc"), 2612138, 1118790, 0),
		Put(TEXT("Hôtel Weisshorn"), 2613790, 1117470, 0), Put(TEXT("Lac du Toûno"), 2616350, 1116440, 180), Put(TEXT("Grimentz"), 2610540, 1114400, 0),
		Put(TEXT("Barrage de Moiry"), 2610369, 1109583, 0), Put(TEXT("Glacier de Moiry"), 2611130, 1106120, 0), Put(TEXT("Sorebois"), 2612402, 1110513, 0),
		Put(TEXT("Glacier de Zinal"), 2614845, 1101778, 0), Put(TEXT("Tracuit"), 2618640, 1108770, -90), Put(TEXT("Bishorn"), 2621330, 1107440, 0),
		// La zone d'essai : le debut de la piste abimee, puis des deux sentiers au sud de Mission. Et la route en beton, la ou elle se gate.
		On(TEXT("Essai : piste abîmée"), 6, 262.0), On(TEXT("Essai : forêt"), World().PathOf(offroad::PathKind::Forest), 30.0), On(TEXT("Essai : pierrier"), World().PathOf(offroad::PathKind::Scree), 18.0), On(TEXT("Essai : béton"), 10, 700.0), OnBisse(TEXT("Essai : bisse"), "cher-Roux", 0.27) };
	return All;
}

FVector2D OffroadMap::Beside(int32 Piste, double Share)
{
	const offroad::World& Map = World();
	if (Piste < 0 || Piste >= static_cast<int32>(Map.Pistes.size()) || Map.Pistes[Piste].empty()) { return FVector2D::ZeroVector; }
	const offroad::Trail& Way = Map.Pistes[Piste];
	const double Middle = Share * Way.back().S;
	FVector2D Best(Way[0].X, Way[0].Y);
	double Least = 1.0e9;
	for (const offroad::TrailPoint& P : Way)
	{
		if (FMath::Abs(P.S - Middle) > 200.0) { continue; }
		for (int32 I = 0; I < 24; ++I)
		{
			const FVector2D At = FVector2D(P.X, P.Y) + FVector2D(I % 2 ? 7.5 : 10.0, 0).GetRotated(15.0 * I);
			if (Map.NearRoad(At.X, At.Y).Off < 6.0 || Map.WaterAt(At.X, At.Y).Found || Map.NearRiver(At.X, At.Y).Off < 14.0 || Map.ForestAt(At.X, At.Y) > 0.10) { continue; }
			double Low = 1.0e9, High = -1.0e9;
			for (int32 K = 0; K < 9; ++K) { const double H = Map.HeightM(At.X + 2.0 * (K % 3 - 1), At.Y + 2.0 * (K / 3 - 1), false); Low = FMath::Min(Low, H); High = FMath::Max(High, H); }
			const double Price = High - Low + 0.3 * FMath::Abs(0.5 * (High + Low) - P.Z) + 0.002 * FMath::Abs(P.S - Middle);
			if (Price < Least) { Least = Price; Best = At; }
		}
	}
	return Best;
}

namespace
{
	uint8 ToByte(double V) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(V * 255.0), 0, 255)); }

	// Trois par trois : le bord d'un pierrier n'est pas un escalier de 4 m.
	template <typename F> FColor CoverPixel(double X, double Y, double Step, const F& CoverOf)
	{
		int32 Scree = 0, Rock = 0, Snow = 0;
		for (int32 I = -1; I <= 1; ++I)
		{
			for (int32 J = -1; J <= 1; ++J)
			{
				switch (CoverOf(X + I * Step, Y + J * Step))
				{
				case offroad::Cover::Scree: ++Scree; break;
				case offroad::Cover::Rock: case offroad::Cover::Concrete: ++Rock; break;
				case offroad::Cover::Snow: ++Snow; break;
				default: break;
				}
			}
		}
		return FColor(ToByte(Scree / 9.0), ToByte(Rock / 9.0), ToByte(Snow / 9.0), ToByte(OffroadMap::World().ForestAt(X, Y)));
	}
}

UTexture2D* OffroadMap::MakeCover(UObject* Owner)
{
	if (!World().IsLoaded()) { return nullptr; }
	TArray64<uint8> Pixels;
	Pixels.SetNumUninitialized(static_cast<int64>(Grid::SideX) * Grid::SideY * 4);
	ParallelFor(Grid::SideX, [&](int32 I)
	{
		for (int32 J = 0; J < Grid::SideY; ++J)
		{
			FColor& Out = reinterpret_cast<FColor*>(Pixels.GetData())[static_cast<int64>(I) * Grid::SideY + J];
			ON_SCOPE_EXIT
			{
				// Le lit d'une riviere et ses bords : des galets, pas de l'herbe.
				const offroad::TrailSpot River = OffroadMap::World().NearRiver(Grid::MinX + I * Grid::StepM, Grid::MinY + J * Grid::StepM);
				if (River.Trail >= 0) { Out.R = FMath::Max(Out.R, ToByte(1.0 - offroad::noise::Smooth(River.Half + 0.4, River.Half + 3.4, River.Off))); }
			};
			Out = CoverPixel(Grid::MinX + I * Grid::StepM, Grid::MinY + J * Grid::StepM, Grid::StepM, [](double X, double Y) { return OffroadMap::World().CoverAt(X, Y); });
		}
	});
	return MakeTexture(Owner, TEXT("CarteSols"), Grid::SideY, Grid::SideX, PF_B8G8R8A8, 4, false, Pixels);
}

UTexture2D* OffroadMap::MakeMist(UObject* Owner)
{
	const Grid& Map = World();
	if (!Map.IsLoaded()) { return nullptr; }
	constexpr int32 Count = MistX * MistY;
	const double Began = FPlatformTime::Seconds();
	TArray<float> High, Floor, Mean, Wide, Woods, Wet;
	for (TArray<float>* One : { &High, &Floor, &Mean, &Wide, &Woods, &Wet }) { One->SetNumZeroed(Count); }
	ParallelFor(MistX, [&](int32 I)
	{
		for (int32 J = 0; J < MistY; ++J)
		{
			const double X = Grid::OuterMinX + I * MistStepM, Y = Grid::OuterMinY + J * MistStepM;
			const int32 At = I * MistY + J;
			High[At] = static_cast<float>(FMath::Max(Map.PreparedM(X, Y), Grid::SeaM));
			Woods[At] = static_cast<float>(Map.ForestAt(X, Y));
			const offroad::WaterSpot Water = Map.WaterAt(X, Y);
			if (High[At] <= Grid::SeaM + 1.0) { Wet[At] = 1.0f; }
			else if (Water.Found) { Wet[At] = Water.Lake ? 1.0f : 0.6f; }
		}
	});
	// Une passe le long de chaque axe : le plus bas, ou la moyenne, sur Reach points de chaque cote.
	const auto Pass = [](const TArray<float>& From, TArray<float>& To, int32 Reach, bool bLeast)
	{
		TArray<float> Half;
		Half.SetNumUninitialized(Count);
		const auto Run = [&](const TArray<float>& In, TArray<float>& Out, bool bAlongX)
		{
			ParallelFor(bAlongX ? MistY : MistX, [&](int32 Line)
			{
				const int32 Long = bAlongX ? MistX : MistY;
				for (int32 K = 0; K < Long; ++K)
				{
					float Best = 1.0e9f, Sum = 0.0f;
					for (int32 D = -Reach; D <= Reach; ++D)
					{
						const int32 M = FMath::Clamp(K + D, 0, Long - 1);
						const float V = In[bAlongX ? M * MistY + Line : Line * MistY + M];
						Best = FMath::Min(Best, V);
						Sum += V;
					}
					Out[bAlongX ? K * MistY + Line : Line * MistY + K] = bLeast ? Best : Sum / (2 * Reach + 1);
				}
			});
		};
		Run(From, Half, true);
		Run(Half, To, false);
	};
	TArray<float> Soft;
	Soft.SetNumUninitialized(Count);
	Pass(High, Floor, 5, true);
	Pass(Floor, Soft, 3, false);
	Pass(Soft, Floor, 3, false);
	Pass(High, Mean, 20, false);
	Pass(High, Wide, 30, true);
	Pass(Wet, Soft, 2, false);
	Wet = Soft;
	TArray64<uint8> Pixels;
	Pixels.SetNumUninitialized(static_cast<int64>(Count) * 8);
	uint16* Out = reinterpret_cast<uint16*>(Pixels.GetData());
	const auto Pack = [](double Share) { return static_cast<uint16>(FMath::RoundToInt32(FMath::Clamp(Share, 0.0, 1.0) * 65535.0)); };
	for (int32 At = 0; At < Count; ++At)
	{
		// Un fond de vallee : nettement plus bas que tout ce qui l'entoure, et sans rien de bien plus bas a deux kilometres.
		// Sur une pente, l'air froid s'en va : il n'y reste pas de nappe.
		const double Hollow = offroad::noise::Smooth(60.0, 260.0, Mean[At] - Floor[At]) * (1.0 - offroad::noise::Smooth(170.0, 420.0, Floor[At] - Wide[At]));
		Out[At * 4] = Pack((Floor[At] - MistLowM) / MistSpanM);
		Out[At * 4 + 1] = Pack(FMath::Max(Hollow, static_cast<double>(Wet[At])));
		Out[At * 4 + 2] = Pack((High[At] - MistLowM) / MistSpanM);
		Out[At * 4 + 3] = Pack(Woods[At]);
	}
	// Vue de loin ou de pres, un point de cette carte couvre toujours plusieurs pixels : pas besoin de versions reduites.
	UTexture2D* Texture = UTexture2D::CreateTransient(MistY, MistX, PF_R16G16B16A16_UNORM, TEXT("CarteBrume"), Pixels);
	if (!Texture) { return nullptr; }
	Texture->SRGB = false;
	Texture->Filter = TF_Bilinear;
	Texture->AddressX = Texture->AddressY = TA_Clamp;
	Texture->NeverStream = true;
	Texture->UpdateResource();
	UE_LOG(LogOffroad, Display, TEXT("Carte de la brume faite en %.0f ms"), (FPlatformTime::Seconds() - Began) * 1000.0);
	return Texture;
}

UTexture2D* OffroadMap::MakeOuterCover(UObject* Owner)
{
	if (!World().IsLoaded()) { return nullptr; }
	TArray64<uint8> Pixels;
	Pixels.SetNumUninitialized(static_cast<int64>(Grid::OuterX) * Grid::OuterY * 4);
	ParallelFor(Grid::OuterX, [&](int32 I)
	{
		for (int32 J = 0; J < Grid::OuterY; ++J)
		{
			reinterpret_cast<FColor*>(Pixels.GetData())[static_cast<int64>(I) * Grid::OuterY + J] = CoverPixel(Grid::OuterMinX + I * Grid::OuterStepM, Grid::OuterMinY + J * Grid::OuterStepM, 0.4 * Grid::OuterStepM, [](double X, double Y) { return OffroadMap::World().CoverAt(X, Y); });
		}
	});
	return MakeTexture(Owner, TEXT("PourtourSols"), Grid::OuterY, Grid::OuterX, PF_B8G8R8A8, 4, false, Pixels);
}

double OffroadMap::MiddleGrass(double X, double Y, const offroad::TrailSpot& Piste)
{
	if (Piste.Kind == offroad::PathKind::Scree || Piste.Kind == offroad::PathKind::Concrete || Piste.Kind == offroad::PathKind::Hike) { return 0.0; }
	return FMath::Min(1.0, Piste.Rough) * (Piste.Kind == offroad::PathKind::Forest ? 0.45 : 1.0) * (0.15 + 0.85 * offroad::World::SoftM(Piste)) * offroad::noise::Smooth(0.42, 0.58, offroad::noise::Fbm(X / 16.0, Y / 16.0, 2)) * (Piste.Mud > 0.2 ? 0.0 : 1.0);
}

double OffroadMap::EarthAt(double X, double Y)
{
	const offroad::TrailSpot Piste = World().NearPiste(X, Y);
	// Un vrai sentier prend la terre de la foret qu'il traverse.
	if (Piste.Kind == offroad::PathKind::Hike)
	{
		const double Woods = offroad::noise::Smooth(0.20, 0.45, World().ForestAt(X, Y)) * (1.0 - offroad::noise::Smooth(Piste.Half + 0.6, Piste.Half + 4.0, Piste.Off));
		// Dans un pre aussi, il est surtout en terre. Plus haut, dans les cailloux et le rocher, non.
		const double Bare = World().CoverAt(X, Y) == offroad::Cover::Grass ? (0.45 + 0.4 * offroad::noise::Smooth(0.35, 0.65, offroad::noise::Fbm(X / 9.0, Y / 9.0, 2))) * (1.0 - offroad::noise::Smooth(Piste.Half + 0.3, Piste.Half + 1.1, Piste.Off)) : 0.0;
		return FMath::Max(Woods, Bare);
	}
	return Piste.Kind == offroad::PathKind::Forest ? Piste.Own * (1.0 - offroad::noise::Smooth(Piste.Half + 5.0, Piste.Half + 18.0, Piste.Off)) : 0.0;
}

FVector2f OffroadMap::WayAt(double X, double Y, bool bFine)
{
	const offroad::TrailSpot Piste = World().NearPiste(X, Y);
	// La cour du garage est en gravier, comme une piste. Son bord ondule un peu : pas de rectangle au cordeau.
	const double Yard = offroad::yard::Outside(X, Y) * (0.6 + 1.2 * offroad::noise::Value(X / 2.3, Y / 2.3));
	// Dans le pierrier, aucun chemin : rien que des pierres.
	const double Drawn = Piste.Kind == offroad::PathKind::Scree ? 1.0 - Piste.Own : 1.0;
	// De loin, un point tous les 4 m : un passage etroit y disparaitrait. De pres, son bord est plus franc.
	const double Half = bFine ? Piste.Half : FMath::Max(Piste.Half, Piste.Kind == offroad::PathKind::Hike ? 1.2 : 2.0), Soft = bFine ? FMath::Clamp(Half / 2.1, 0.40, 1.0) : 1.0;
	double Way = FMath::Max(Drawn * (1.0 - offroad::noise::Smooth(Half - 0.4 * Soft, Half + 1.4 * Soft, Piste.Off)), 1.0 - offroad::noise::Smooth(0.0, 1.5, Yard)), Mud = Piste.Mud;
	if (bFine && Piste.Kind == offroad::PathKind::Concrete)
	{
		// En dessous de zero : du beton, d'autant plus marque que la route est vieille. Autour et dans les trous : gravier et terre.
		const offroad::World::Slab Slab = offroad::World::SlabOf(Piste, X, Y);
		const double Shoulder = 1.0 - offroad::noise::Smooth(Piste.Half + 0.25, Piste.Half + 0.80, Piste.Off + 0.5 * (offroad::noise::Value(X / 0.7, Y / 0.7) - 0.5));
		return FVector2f(static_cast<float>(FMath::Max(Shoulder, 1.0 - offroad::noise::Smooth(0.0, 1.5, Yard))), static_cast<float>(Slab.Whole > 0.5 ? -0.55 - 0.45 * Piste.Wear : Piste.Off < Piste.Half ? 0.20 : 0.0));
	}
	if (bFine && Piste.Rough > 0.0)
	{
		// Le fond des ornieres est en terre. Entre elles, l'herbe revient par endroits.
		const double Middle = FMath::Abs(Piste.Across - offroad::World::RutShiftM(Piste));
		const double Hollow = offroad::World::HollowM(Piste);
		Mud = FMath::Max3(Mud, 1.9 * offroad::World::RutM(Piste), 3.2 * Hollow);
		Way *= 1.0 - 0.85 * MiddleGrass(X, Y, Piste) * (1.0 - offroad::noise::Smooth(0.16, 0.44, Middle)) * (1.0 - offroad::noise::Smooth(0.01, 0.05, Hollow));
	}
	if (bFine)
	{
		// Le fond d'un bisse : de la terre mouillee.
		const offroad::BisseSpot Canal = World().NearBisse(X, Y);
		const double Bed = Canal.Open * (1.0 - offroad::noise::Smooth(0.42, 0.72, Canal.Off + 0.25 * (offroad::noise::Value(X / 0.4, Y / 0.4) - 0.5)));
		Way = FMath::Max(Way * (1.0 - Bed), Bed);
		Mud = FMath::Max(Mud, 0.85 * Bed);
	}
	return FVector2f(static_cast<float>(Way), static_cast<float>(Mud));
}

UTexture2D* OffroadMap::MakeWays(UObject* Owner)
{
	if (!World().IsLoaded()) { return nullptr; }
	TArray64<uint8> Pixels;
	// Rouge : la piste. Vert, jusqu'a la moitie : en terre de foret, seulement autour des sentiers. Au maximum : une route en beton.
	FBox2D Woods(ForceInit);
	if (const int32 Path = World().PathOf(offroad::PathKind::Forest); Path >= 0) { for (const offroad::TrailPoint& P : World().Pistes[Path]) { Woods += FVector2D(P.X, P.Y); } Woods = Woods.ExpandBy(24.0); }
	Pixels.SetNumUninitialized(static_cast<int64>(Grid::SideX) * Grid::SideY * 2);
	ParallelFor(Grid::SideX, [&](int32 I)
	{
		for (int32 J = 0; J < Grid::SideY; ++J)
		{
			const double X = Grid::MinX + I * Grid::StepM, Y = Grid::MinY + J * Grid::StepM;
			const float Way = WayAt(X, Y).X;
			uint8* Out = &Pixels[(static_cast<int64>(I) * Grid::SideY + J) * 2];
			Out[0] = ToByte(Way);
			Out[1] = Woods.bIsValid && Woods.IsInside(FVector2D(X, Y)) ? ToByte(0.45 * EarthAt(X, Y)) : 0;
			const offroad::PathKind Kind = Way > 0.0f ? World().NearPiste(X, Y).Kind : offroad::PathKind::Track;
			if (Kind == offroad::PathKind::Concrete) { Out[1] = 255; }
			else if (Kind == offroad::PathKind::Hike) { Out[1] = ToByte(0.45 * EarthAt(X, Y)); }
		}
	});
	return MakeTexture(Owner, TEXT("CartePistes"), Grid::SideY, Grid::SideX, PF_R8G8, 2, false, Pixels);
}

UTexture2D* OffroadMap::MakeStreams(UObject* Owner)
{
	if (!World().IsLoaded()) { return nullptr; }
	// Combien de chaque point de 4 m est sous l'eau courante. On ne regarde que les points proches d'une riviere.
	TArray64<uint8> Pixels;
	Pixels.SetNumZeroed(static_cast<int64>(Grid::SideX) * Grid::SideY);
	for (const offroad::Trail& Way : World().Rivers)
	{
		for (size_t K = 0; K < Way.size(); K += 2)
		{
			const offroad::TrailPoint& P = Way[K];
			const double Wide = FMath::Max(2.2, P.Half * (1.0 + 0.25 * P.Rock));
			const int32 CX = FMath::RoundToInt32((P.X - Grid::MinX) / Grid::StepM), CY = FMath::RoundToInt32((P.Y - Grid::MinY) / Grid::StepM), Reach = 3;
			for (int32 I = FMath::Max(0, CX - Reach); I <= FMath::Min(Grid::SideX - 1, CX + Reach); ++I)
			{
				for (int32 J = FMath::Max(0, CY - Reach); J <= FMath::Min(Grid::SideY - 1, CY + Reach); ++J)
				{
					const double Off = FMath::Sqrt(FMath::Square(Grid::MinX + I * Grid::StepM - P.X) + FMath::Square(Grid::MinY + J * Grid::StepM - P.Y));
					uint8& Out = Pixels[static_cast<int64>(I) * Grid::SideY + J];
					Out = FMath::Max(Out, ToByte(1.0 - offroad::noise::Smooth(Wide - 1.6, Wide + 2.6, Off)));
				}
			}
		}
	}
	return MakeTexture(Owner, TEXT("CarteTorrents"), Grid::SideY, Grid::SideX, PF_G8, 1, false, Pixels);
}
