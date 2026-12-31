#include "OffroadScree.h"

#include "Async/Async.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Offroad.h"
#include "OffroadAlp.h"
#include "OffroadMap.h"
#include "OffroadMesh.h"
#include "OffroadStyle.h"
#include "StaticMeshAttributes.h"
#include "Tasks/Task.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	// Un bloc anguleux d'un metre : un icosaedre cabosse, a faces plates.
	UStaticMesh* MakeStone()
	{
		FMeshDescription Shape;
		FStaticMeshAttributes Attributes(Shape);
		Attributes.Register();
		const FPolygonGroupID Group = Shape.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Pierre");
		const float Gold = 1.618034f;
		const FVector3f Corners[12] = { { -1, Gold, 0 }, { 1, Gold, 0 }, { -1, -Gold, 0 }, { 1, -Gold, 0 }, { 0, -1, Gold }, { 0, 1, Gold }, { 0, -1, -Gold }, { 0, 1, -Gold }, { Gold, 0, -1 }, { Gold, 0, 1 }, { -Gold, 0, -1 }, { -Gold, 0, 1 } };
		const int32 Faces[20][3] = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
		FVector3f P[12];
		for (int32 I = 0; I < 12; ++I)
		{
			const auto Dice = [I](int32 K) { return static_cast<float>(offroad::noise::Lattice(I * 17 + K, I * 5 - K * 11)); };
			// Presque un pave : les coins sont tires vers une boite, puis cabosses.
			const FVector3f Round = Corners[I].GetSafeNormal();
			const FVector3f Boxy(FMath::Sign(Round.X) * FMath::Pow(FMath::Abs(Round.X), 0.6f), FMath::Sign(Round.Y) * FMath::Pow(FMath::Abs(Round.Y), 0.6f), FMath::Sign(Round.Z) * FMath::Pow(FMath::Abs(Round.Z), 0.6f));
			P[I] = Boxy * 0.5f * (0.80f + 0.34f * Dice(1)) + FVector3f(Dice(2) - 0.5f, Dice(3) - 0.5f, Dice(4) - 0.5f) * 0.16f;
		}
		for (int32 F = 0; F < 20; ++F)
		{
			const FVector3f A = P[Faces[F][0]], B = P[Faces[F][1]], C = P[Faces[F][2]];
			FVector3f N = FVector3f::CrossProduct(B - A, C - A).GetSafeNormal();
			const bool bTurn = FVector3f::DotProduct(N, A + B + C) > 0.0f;
			if (!bTurn) { N = -N; }
			const float Shade = 0.80f + 0.30f * static_cast<float>(offroad::noise::Lattice(F * 3 + 1, F * 7));
			TArray<FVertexInstanceID, TInlineAllocator<3>> Loop;
			for (const FVector3f& At : { A, bTurn ? C : B, bTurn ? B : C })
			{
				const FVertexID V = Shape.CreateVertex();
				Attributes.GetVertexPositions()[V] = At * 100.0f;
				const FVertexInstanceID Corner = Shape.CreateVertexInstance(V);
				Attributes.GetVertexInstanceNormals()[Corner] = N;
				Attributes.GetVertexInstanceTangents()[Corner] = (B - A).GetSafeNormal();
				Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
				Attributes.GetVertexInstanceColors()[Corner] = FVector4f(Shade, Shade, Shade, 1);
				Attributes.GetVertexInstanceUVs().Set(Corner, 0, FVector2f::ZeroVector);
				Loop.Add(Corner);
			}
			Shape.CreatePolygon(Group, Loop);
		}
		UStaticMesh* Mesh = NewObject<UStaticMesh>(GetTransientPackage(), TEXT("Pierre"), RF_Transient);
		UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Pierre.M_Pierre"));
		if (!Look) { UE_LOG(LogOffroad, Error, TEXT("Materiau M_Pierre absent : lancer Tools/make-materials.sh")); }
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Look, TEXT("Pierre"), TEXT("Pierre")));
		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bBuildSimpleCollision = false;
		Params.bFastBuild = true;
		Mesh->BuildFromMeshDescriptions({ &Shape }, Params);
		return Mesh;
	}

	// Les modeles de pierres du style choisi. Un carre prend toujours le meme.
	TConstArrayView<TStrongObjectPtr<UStaticMesh>> Stones()
	{
		static const TArray<TStrongObjectPtr<UStaticMesh>> Made = []
		{
			TArray<TStrongObjectPtr<UStaticMesh>> All;
			if (OffroadStyle::IsToon()) { for (int32 I = 0; I < 4; ++I) { All.Emplace(FOffroadMesh::Rock(I + 3, 3, 16.0f).Make(TEXT("Rocher"), OffroadStyle::Material(TEXT("Pierre")))); } }
			else if (OffroadStyle::IsReal())
			{
				for (const TCHAR* Name : { TEXT("boulder_01/boulder_01_2k_boulder_01_LOD0"), TEXT("rock_moss_set_01/rock_moss_set_01_2k_rock_moss_set_01_rock01"), TEXT("rock_moss_set_01/rock_moss_set_01_2k_rock_moss_set_01_rock02"), TEXT("rock_moss_set_01/rock_moss_set_01_2k_rock_moss_set_01_rock03") })
				{
					if (UStaticMesh* Mesh = OffroadStyle::Scan(Name)) { All.Emplace(Mesh); }
				}
			}
			if (All.IsEmpty()) { All.Emplace(MakeStone()); }
			return All;
		}();
		return Made;
	}

	// La meme pierre, trempee par le torrent : plus sombre et plus brillante.
	UMaterialInterface* Wet(UStaticMesh* Stone)
	{
		static TMap<UMaterialInterface*, TStrongObjectPtr<UMaterialInstanceDynamic>> Made;
		UMaterialInterface* Dry = Stone->GetMaterial(0);
		TStrongObjectPtr<UMaterialInstanceDynamic>& Look = Made.FindOrAdd(Dry);
		if (!Look)
		{
			Look.Reset(UMaterialInstanceDynamic::Create(Dry, GetTransientPackage()));
			FLinearColor Tint(1, 1, 1, 1);
			Dry->GetVectorParameterValue(FName(TEXT("Teinte")), Tint);
			Look->SetVectorParameterValue(TEXT("Teinte"), FLinearColor(Tint.R * 0.40f, Tint.G * 0.41f, Tint.B * 0.41f, FMath::Max(Tint.A, 0.45f)));
			Look->SetScalarParameterValue(TEXT("Mouille"), 1.0f);
		}
		return Look.Get();
	}

	// Un tronc mort : casse aux deux bouts, un peu courbe, avec ses chicots de branches. Le troisieme a garde sa souche et ses racines.
	UStaticMesh* MakeLog(int32 Which, UMaterialInterface* Bark)
	{
		FOffroadMesh M;
		const auto Luck = [Which](int32 K) { return static_cast<float>(offroad::noise::Lattice(Which * 31 + K, K * 7 - Which * 5)); };
		const FVector4f Color = OffroadStyle::IsToon() ? FVector4f(0.16f, 0.095f, 0.055f, 1) : FVector4f(1, 1, 1, 1);
		// Un baton le long de Path, d'epaisseur Thick.
		const auto Stick = [&](TFunctionRef<FVector3f(float)> Path, TFunctionRef<float(float)> Thick, int32 Rings, int32 Sides, float Long)
		{
			const int32 Base = M.Points.Num();
			for (int32 I = 0; I <= Rings; ++I)
			{
				const float U = static_cast<float>(I) / Rings;
				const FVector3f Fore = (Path(FMath::Min(1.0f, U + 0.01f)) - Path(FMath::Max(0.0f, U - 0.01f))).GetSafeNormal();
				const FVector3f Side = FVector3f::CrossProduct(FMath::Abs(Fore.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0), Fore).GetSafeNormal(), Up = FVector3f::CrossProduct(Fore, Side);
				for (int32 J = 0; J <= Sides; ++J)
				{
					const float Angle = 2.0f * UE_PI * J / Sides;
					const FVector3f Out = Side * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
					const float Knot = static_cast<float>(0.86 + 0.28 * offroad::noise::Value(U * Long * 2.3 + Which * 9.0 + Base, (J % Sides) * 0.9));
					M.Add(Path(U) + Out * (Thick(U) * Knot), Out, Color, FVector2f(static_cast<float>(J) / Sides, U * Long * 0.55f));
				}
			}
			for (int32 I = 0; I < Rings; ++I) { for (int32 J = 0; J < Sides; ++J) { const int32 A = Base + I * (Sides + 1) + J; M.Quad(A, A + 1, A + Sides + 2, A + Sides + 1); } }
			// Les bouts, casses en pointe.
			for (const bool bFar : { false, true })
			{
				const float U = bFar ? 1.0f : 0.0f;
				const FVector3f Fore = (Path(FMath::Min(1.0f, U + 0.01f)) - Path(FMath::Max(0.0f, U - 0.01f))).GetSafeNormal() * (bFar ? 1.0f : -1.0f);
				const int32 Tip = M.Add(Path(U) + Fore * Thick(U) * 0.7f, Fore, Color, FVector2f(0.5f, 0.0f)), Ring = Base + (bFar ? Rings * (Sides + 1) : 0);
				for (int32 J = 0; J < Sides; ++J) { M.Face(Ring + J, Ring + J + 1, Tip); }
			}
		};
		constexpr float Long = static_cast<float>(OffroadStones::LogM);
		const float Bow = 0.10f + 0.25f * Luck(1), Radius = static_cast<float>(OffroadStones::LogRadiusM);
		const auto Trunk = [&](float U) { return FVector3f((U - 0.5f) * Long, Bow * FMath::Sin(U * UE_PI) + 0.06f * FMath::Sin(U * 9.0f + Which), 0.05f * FMath::Sin(U * 7.0f + 2.0f * Which)); };
		const auto Girth = [&](float U) { return Radius * (1.12f - 0.52f * U) * (Which == 2 ? 1.0f + 1.1f * FMath::Exp(-U * 16.0f) : 1.0f); };
		Stick(Trunk, Girth, 26, 12, Long);
		for (int32 K = 0; K < 11; ++K)
		{
			const float U = 0.14f + 0.80f * (K + Luck(10 + K)) / 11.0f, Angle = 2.4f * K + Luck(30 + K), Reach = 0.18f + 0.95f * FMath::Square(Luck(50 + K));
			const FVector3f Root = Trunk(U), Out(0.45f, FMath::Cos(Angle), FMath::Sin(Angle));
			Stick([&](float V) { return Root + Out * (Reach * V) + FVector3f(0.20f * V * V, 0, 0.12f * V * V) * Reach; }, [&](float V) { return (0.045f - 0.028f * V) * (0.7f + 0.5f * Luck(70 + K)); }, 5, 6, Reach);
		}
		if (Which == 2)
		{
			for (int32 K = 0; K < 9; ++K)
			{
				const float Angle = 2.0f * UE_PI * (K + 0.6f * Luck(90 + K)) / 9.0f, Reach = 0.55f + 0.75f * Luck(100 + K);
				const FVector3f Root = Trunk(0.0f), Out(-0.35f - 0.4f * Luck(110 + K), FMath::Cos(Angle), FMath::Sin(Angle));
				Stick([&](float V) { return Root + Out * (Reach * V) + FVector3f(-0.15f, 0.22f * FMath::Sin(5.0f * V + K), 0.22f * FMath::Cos(4.0f * V + K)) * (V * Reach); }, [&](float V) { return 0.085f * (1.0f - 0.82f * V); }, 8, 7, Reach);
			}
		}
		return M.Make(TEXT("BoisMort"), Bark);
	}

	TConstArrayView<TStrongObjectPtr<UStaticMesh>> DeadWood()
	{
		static const TArray<TStrongObjectPtr<UStaticMesh>> Made = []
		{
			UMaterialInterface* Bark = OffroadStyle::IsToon() ? OffroadStyle::Material(TEXT("Arbre")) : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Decor/fir_tree_01/MI_fir_tree_01_bark.MI_fir_tree_01_bark"));
			if (OffroadStyle::IsReal() && Bark)
			{
				// Du bois mort, gris et mouille.
				UMaterialInstanceDynamic* Dead = UMaterialInstanceDynamic::Create(Bark, GetTransientPackage());
				Dead->SetVectorParameterValue(TEXT("Teinte"), FLinearColor(0.95f, 0.86f, 0.76f, 0.55f));
				Bark = Dead;
			}
			TArray<TStrongObjectPtr<UStaticMesh>> All;
			for (int32 I = 0; I < 3; ++I) { All.Emplace(MakeLog(I, Bark)); }
			return All;
		}();
		return Made;
	}

	// Un carre de 32 m : Sites x Sites places, dont une part recoit une pierre selon ce que la photo montre la.
	void Scatter(const FIntPoint& Cell, int32 Sites, int64 Salt, double Clear, double InScree, double Beside, double OnRock, TFunctionRef<FVector(double, double, double)> SizeOf, TArray<FOffroadStone>& Out)
	{
		const offroad::World& Map = OffroadMap::World();
		Out.Reset();
		if (!Map.IsLoaded()) { return; }
		const double Every = 32.0 / Sites;
		for (int32 I = 0; I < Sites; ++I)
		{
			for (int32 J = 0; J < Sites; ++J)
			{
				const int64 SX = static_cast<int64>(Cell.X) * Sites + I, SY = static_cast<int64>(Cell.Y) * Sites + J;
				const auto Dice = [&](int64 K) { return offroad::noise::Lattice(SX * 23 + K + Salt, SY * 29 - K * 7 + Salt); };
				const double X = (SX + Dice(1)) * Every, Y = (SY + Dice(2)) * Every;
				double Share = 0.0;
				switch (Map.CoverAt(X, Y))
				{
				case offroad::Cover::Scree: Share = InScree; break;
				case offroad::Cover::Rock: Share = OnRock; break;
				// Des pierres ont roule un peu plus loin que le pierrier.
				case offroad::Cover::Grass: { const FVector2D Way = FVector2D(9.0, 0).GetRotated(Dice(3) * 360.0); Share = Map.CoverAt(X + Way.X, Y + Way.Y) == offroad::Cover::Scree ? Beside : 0.0; break; }
				default: break;
				}
				if (Dice(4) >= Share || offroad::valley::Outside(X, Y) < 25.0) { continue; }
				const offroad::TrailSpot Piste = Map.NearPiste(X, Y);
				if (Piste.Off < Piste.Half + Clear) { continue; }
				const offroad::WaterSpot Water = Map.WaterAt(X, Y);
				if (Water.Found && (Water.Lake || Water.Off < Water.HalfWidth + 1.0)) { continue; }
				if (AOffroadAlp::IsYard(X, Y)) { continue; }
				FOffroadStone Stone;
				Stone.Size = SizeOf(Dice(5), Dice(6), Dice(7));
				// Un tiers dans le sol : une pierre posee sur la pointe n'existe pas.
				// Au point le plus bas sous elle, petit relief compris : sinon elle flotte au bord des chemins.
				double Low = 1.0e9;
				for (const FVector2D& Side : { FVector2D(0, 0), FVector2D(0.32, 0), FVector2D(-0.32, 0), FVector2D(0, 0.32), FVector2D(0, -0.32) }) { const double LX = X + Side.X * Stone.Size.X, LY = Y + Side.Y * Stone.Size.X; Low = FMath::Min(Low, Map.HeightM(LX, LY) + Map.GrainM(LX, LY)); }
				Stone.At = FVector(X, Y, Low + 0.22 * Stone.Size.Z);
				Stone.Turn = FRotator(26.0 * (Dice(8) - 0.5), 360.0 * Dice(9), 26.0 * (Dice(10) - 0.5));
				if (!OffroadStyle::IsPhoto() || !OffroadMap::PhotoAt(X, Y, Stone.Color)) { Stone.Color = FLinearColor(0.22f, 0.21f, 0.19f); }
				Stone.Color *= static_cast<float>(0.72 + 0.62 * Dice(11));
				Out.Add(Stone);
			}
		}
	}
}

void OffroadStones::Blocks(const FIntPoint& Cell, TArray<FOffroadStone>& Out)
{
	Scatter(Cell, 6, 1000, 1.8, 0.34, 0.10, 0.10, [](double A, double B, double C)
	{
		const double Large = 0.5 + 1.1 * A * A * A;
		return FVector(Large, Large * (0.65 + 0.35 * B), Large * (0.50 + 0.35 * C));
	}, Out);
}

void OffroadStones::Small(const FIntPoint& Cell, TArray<FOffroadStone>& Out)
{
	Scatter(Cell, 26, 5000, 0.4, 0.80, 0.18, 0.12, [](double A, double B, double C)
	{
		const double Large = 0.13 + 0.38 * A * A;
		return FVector(Large, Large * (0.6 + 0.4 * B), Large * (0.45 + 0.35 * C));
	}, Out);
}

void OffroadStones::Torrent(const FIntPoint& Cell, TArray<FOffroadStone>& Out)
{
	const offroad::World& Map = OffroadMap::World();
	Out.Reset();
	if (!Map.IsLoaded()) { return; }
	// Presque tous les carres de la carte sont loin de toute riviere.
	if (Map.NearRiver((Cell.X + 0.5) * 32.0, (Cell.Y + 0.5) * 32.0).Trail < 0) { return; }
	constexpr int32 Sites = 11;
	constexpr double Every = 32.0 / Sites;
	for (int32 I = 0; I < Sites; ++I)
	{
		for (int32 J = 0; J < Sites; ++J)
		{
			const int64 SX = static_cast<int64>(Cell.X) * Sites + I, SY = static_cast<int64>(Cell.Y) * Sites + J;
			const auto Dice = [&](int64 K) { return offroad::noise::Lattice(SX * 23 + K + 9000, SY * 29 - K * 7 + 9000); };
			const double X = (SX + Dice(1)) * Every, Y = (SY + Dice(2)) * Every;
			const offroad::TrailSpot River = Map.NearRiver(X, Y);
			if (River.Trail < 0 || River.Off > River.Half + 2.4 || offroad::valley::Outside(X, Y) < 25.0) { continue; }
			const double White = River.Rock, Edge = River.Off / River.Half;
			// Beaucoup sur les bords, moins au milieu : le courant y passe.
			if (Dice(4) >= (Edge < 0.65 ? 0.08 + 0.30 * White : 0.16 + 0.54 * White)) { continue; }
			const offroad::TrailSpot Piste = Map.NearPiste(X, Y);
			if (Piste.Off < Piste.Half + (Piste.Kind == offroad::PathKind::Hike ? 1.6 : 5.0)) { continue; }
			const offroad::WaterSpot Water = Map.WaterAt(X, Y);
			if (Water.Found && Water.Lake) { continue; }
			FOffroadStone Stone;
			// Dans l'eau, un bloc doit depasser : sinon, on ne voit que de l'ecume.
			const double Large = (Edge < 0.9 ? 1.1 : 0.55) + (0.5 + 1.7 * White) * FMath::Square(Dice(5));
			Stone.Size = FVector(Large, Large * (0.62 + 0.38 * Dice(6)), Large * (0.62 + 0.34 * Dice(7)));
			double Low = 1.0e9;
			for (const FVector2D& Side : { FVector2D(0, 0), FVector2D(0.32, 0), FVector2D(-0.32, 0), FVector2D(0, 0.32), FVector2D(0, -0.32) }) { Low = FMath::Min(Low, Map.HeightM(X + Side.X * Large, Y + Side.Y * Large)); }
			Stone.At = FVector(X, Y, Low + 0.26 * Stone.Size.Z);
			if (Edge < 0.9) { Stone.At.Z = FMath::Max(Stone.At.Z, Map.StreamZ(River.Trail, River.S, River.Across, White) + (0.22 * Dice(12) - 0.16) * Stone.Size.Z); }
			// Dans une chute, le pied reste sous l'eau du cote aval : sinon le bloc semble flotter.
			if (Edge < 1.1) { Stone.At.Z = FMath::Min(Stone.At.Z, Map.StreamZ(River.Trail, River.S + 0.55 * Large, River.Across, White) + 0.24 * Stone.Size.Z); }
			Stone.Turn = FRotator(30.0 * (Dice(8) - 0.5), 360.0 * Dice(9), 30.0 * (Dice(10) - 0.5));
			Stone.Color = FLinearColor(0.075f, 0.072f, 0.068f) * static_cast<float>(0.75 + 0.6 * Dice(11));
			Out.Add(Stone);
		}
	}
}

void OffroadStones::Shore(const FIntPoint& Cell, TArray<FOffroadStone>& Out)
{
	const offroad::World& Map = OffroadMap::World();
	Out.Reset();
	if (!Map.IsLoaded() || Map.NearRiver((Cell.X + 0.5) * 32.0, (Cell.Y + 0.5) * 32.0).Trail < 0) { return; }
	constexpr int32 Sites = 42;
	constexpr double Every = 32.0 / Sites;
	for (int32 I = 0; I < Sites; ++I)
	{
		for (int32 J = 0; J < Sites; ++J)
		{
			const int64 SX = static_cast<int64>(Cell.X) * Sites + I, SY = static_cast<int64>(Cell.Y) * Sites + J;
			const auto Dice = [&](int64 K) { return offroad::noise::Lattice(SX * 23 + K + 12000, SY * 29 - K * 7 + 12000); };
			const double X = (SX + Dice(1)) * Every, Y = (SY + Dice(2)) * Every;
			const offroad::TrailSpot River = Map.NearRiver(X, Y);
			// Serrees juste au bord, plus rares en s'eloignant.
			const double Out1 = River.Off - River.Half;
			if (River.Trail < 0 || Out1 < -0.9 || Out1 > 1.9 || offroad::valley::Outside(X, Y) < 25.0) { continue; }
			if (Dice(4) >= (0.30 + 0.50 * River.Rock) * (1.0 - 0.75 * offroad::noise::Smooth(0.3, 1.9, Out1))) { continue; }
			if (const offroad::TrailSpot Piste = Map.NearPiste(X, Y); Piste.Off < Piste.Half + 0.5) { continue; }
			const offroad::WaterSpot Water = Map.WaterAt(X, Y);
			if (Water.Found && Water.Lake) { continue; }
			FOffroadStone Stone;
			const double Large = 0.20 + (0.30 + 0.45 * River.Rock) * FMath::Square(Dice(5));
			Stone.Size = FVector(Large, Large * (0.60 + 0.40 * Dice(6)), Large * (0.45 + 0.35 * Dice(7)));
			Stone.At = FVector(X, Y, Map.HeightM(X, Y) + 0.18 * Stone.Size.Z);
			Stone.Turn = FRotator(34.0 * (Dice(8) - 0.5), 360.0 * Dice(9), 34.0 * (Dice(10) - 0.5));
			Stone.Color = FLinearColor(0.085f, 0.082f, 0.077f) * static_cast<float>(0.7 + 0.7 * Dice(11));
			Out.Add(Stone);
		}
	}
}

void OffroadStones::Logs(const FIntPoint& Cell, TArray<FOffroadStone>& Out)
{
	const offroad::World& Map = OffroadMap::World();
	Out.Reset();
	if (!Map.IsLoaded() || Map.NearRiver((Cell.X + 0.5) * 32.0, (Cell.Y + 0.5) * 32.0).Trail < 0) { return; }
	constexpr int32 Sites = 4;
	constexpr double Every = 32.0 / Sites;
	for (int32 I = 0; I < Sites; ++I)
	{
		for (int32 J = 0; J < Sites; ++J)
		{
			const int64 SX = static_cast<int64>(Cell.X) * Sites + I, SY = static_cast<int64>(Cell.Y) * Sites + J;
			const auto Dice = [&](int64 K) { return offroad::noise::Lattice(SX * 31 + K + 4000, SY * 37 - K * 7 + 4000); };
			const double X = (SX + Dice(1)) * Every, Y = (SY + Dice(2)) * Every;
			const offroad::TrailSpot River = Map.NearRiver(X, Y);
			if (River.Trail < 0 || River.Off > River.Half + 1.6 || River.Rock < 0.10 || offroad::valley::Outside(X, Y) < 40.0) { continue; }
			double Woods = 0.0;
			for (int32 K = 0; K < 12; ++K) { const FVector2D Way = FVector2D(K < 6 ? 16.0 : 34.0, 0).GetRotated(60.0 * K); Woods = FMath::Max(Woods, Map.ForestAt(X + Way.X, Y + Way.Y)); }
			if (Dice(3) >= 0.95 * offroad::noise::Smooth(0.03, 0.22, Woods)) { continue; }
			if (const offroad::TrailSpot Piste = Map.NearPiste(X, Y); Piste.Off < Piste.Half + 8.0) { continue; }
			// En biais dans le courant, pose d'une rive a l'autre ou d'un bloc a l'autre.
			const double Long = LogM * (0.70 + 0.65 * Dice(4)), Angle = (Dice(5) < 0.5 ? -1.0 : 1.0) * (18.0 + 52.0 * Dice(6));
			const FVector2D Way = FVector2D(River.DirX, River.DirY).GetRotated(Angle);
			const auto Rest = [&](double Side) { const FVector2D P = FVector2D(X, Y) + Way * Side * Long * 0.45; const offroad::TrailSpot Here = Map.NearRiver(P.X, P.Y); return FMath::Max(Map.HeightM(P.X, P.Y), Here.Trail >= 0 && Here.Off < Here.Half ? Map.StreamZ(Here.Trail, Here.S, Here.Across, Here.Rock) + 0.10 : -1.0e9); };
			const double A = Rest(-1.0), B = Rest(1.0);
			if (FMath::Abs(A - B) > 0.75 * Long) { continue; }
			FOffroadStone Log;
			Log.Size = FVector(Long, 1.0, 1.0);
			Log.At = FVector(X, Y, 0.5 * (A + B) + LogRadiusM * 0.6);
			double Lift = 0.0;
			for (double U = -0.45; U <= 0.46; U += 0.09)
			{
				const FVector2D P = FVector2D(X, Y) + Way * U * Long;
				const offroad::TrailSpot Here = Map.NearRiver(P.X, P.Y);
				const double Under = FMath::Max(Map.HeightM(P.X, P.Y), Here.Trail >= 0 && Here.Off < Here.Half ? Map.StreamZ(Here.Trail, Here.S, Here.Across, Here.Rock) + 0.10 : -1.0e9);
				Lift = FMath::Max(Lift, Under - FMath::Lerp(A, B, 0.5 + U / 0.9));
			}
			Log.At.Z += FMath::Min(Lift, 0.9);
			Log.Turn = FRotator(FMath::RadiansToDegrees(FMath::Atan2(B - A, Long * 0.9)), FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), 360.0 * Dice(7));
			Log.Color = FLinearColor(0.12f, 0.09f, 0.065f);
			Out.Add(Log);
		}
	}
}

int32 AOffroadScree::WetCount() const
{
	int32 Count = 0;
	for (const FLayer& Layer : Layers) { if (Layer.Kind >= FLayer::Torrent) { for (const auto& Pair : Layer.Patches) { Count += Pair.Value.Places.Num(); } } }
	return Count;
}

AOffroadScree::AOffroadScree()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	PrimaryActorTick.bCanEverTick = true;
}

int32 AOffroadScree::StoneCount() const
{
	int32 Count = 0;
	for (const FLayer& Layer : Layers) { for (const auto& Pair : Layer.Patches) { Count += Pair.Value.Places.Num(); } }
	return Count;
}

void AOffroadScree::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (!Local || !Local->PlayerCameraManager || !FApp::CanEverRender()) { return; }
	const FVector2D Eye = FVector2D(Local->PlayerCameraManager->GetCameraLocation()) * 0.01;
	for (int32 I = 0; I < 5; ++I) { Follow(Layers[I], I, Eye); }
}

void AOffroadScree::Follow(FLayer& Layer, int32 Which, const FVector2D& Eye)
{
	const double PatchM = Layer.Side * 32.0;
	const auto Away = [&](const FIntPoint& At) { return FVector2D::Distance(Eye, (FVector2D(At.X, At.Y) + 0.5) * PatchM); };
	// Les plus proches d'abord.
	const FIntPoint Here(FMath::FloorToInt32(Eye.X / PatchM), FMath::FloorToInt32(Eye.Y / PatchM));
	const int32 Reach = static_cast<int32>(Layer.FarM / PatchM) + 1;
	for (int32 Ring = 0; Ring <= Reach && Layer.Waiting < 6; ++Ring)
	{
		for (int32 X = -Ring; X <= Ring && Layer.Waiting < 6; ++X)
		{
			for (int32 Y = -Ring; Y <= Ring && Layer.Waiting < 6; Y += (FMath::Abs(X) == Ring ? 1 : FMath::Max(1, 2 * Ring)))
			{
				const FIntPoint At = Here + FIntPoint(X, Y);
				if (Layer.Patches.Contains(At) || Away(At) > Layer.FarM) { continue; }
				Layer.Patches.Add(At);
				++Layer.Waiting;
				TWeakObjectPtr<AOffroadScree> Self(this);
				UE::Tasks::Launch(UE_SOURCE_LOCATION, [Self, At, Which, Side = Layer.Side, Kind = Layer.Kind]
				{
					TArray<FTransform> Places;
					TArray<float> Colors;
					TArray<FOffroadStone> Stones;
					for (int32 I = 0; I < Side; ++I)
					{
						for (int32 J = 0; J < Side; ++J)
						{
							const FIntPoint Cell(At.X * Side + I, At.Y * Side + J);
							switch (Kind)
							{
							case FLayer::Blocks: OffroadStones::Blocks(Cell, Stones); break;
							case FLayer::Small: OffroadStones::Small(Cell, Stones); break;
							case FLayer::Torrent: OffroadStones::Torrent(Cell, Stones); break;
							case FLayer::Shore: OffroadStones::Shore(Cell, Stones); break;
							default: OffroadStones::Logs(Cell, Stones); break;
							}
							for (const FOffroadStone& Stone : Stones)
							{
								// Un tronc garde ses proportions : seule sa longueur dit sa taille.
								Places.Add(FTransform(Stone.Turn, Stone.At * 100.0, Kind == FLayer::Logs ? FVector(Stone.Size.X / OffroadStones::LogM) : Stone.Size));
								Colors.Append({ Stone.Color.R, Stone.Color.G, Stone.Color.B });
							}
						}
					}
					AsyncTask(ENamedThreads::GameThread, [Self, At, Which, Places = MoveTemp(Places), Colors = MoveTemp(Colors)]() mutable
					{
						AOffroadScree* Scree = Self.Get();
						if (!Scree) { return; }
						FLayer& Mine = Scree->Layers[Which];
						--Mine.Waiting;
						if (FPatch* Patch = Mine.Patches.Find(At)) { Patch->Places = MoveTemp(Places); Patch->Colors = MoveTemp(Colors); Patch->bReady = true; }
					});
				}, UE::Tasks::ETaskPriority::BackgroundLow);
			}
		}
	}

	Layer.bComplete = Layer.Waiting == 0;
	int32 Budget = 2;
	for (auto It = Layer.Patches.CreateIterator(); It; ++It)
	{
		FPatch& Patch = It.Value();
		if (!Patch.bReady) { continue; }
		if (Away(It.Key()) > Layer.FarM + PatchM)
		{
			if (Patch.Mesh) { Patch.Mesh->ClearInstances(); Layer.Free.Add(Patch.Mesh); }
			It.RemoveCurrent();
			continue;
		}
		if (Patch.Mesh || Budget <= 0 || Patch.Places.IsEmpty()) { continue; }
		--Budget;
		Layer.bComplete = false;
		if (Layer.Free.Num() > 0) { Patch.Mesh = Layer.Free.Pop(); }
		else
		{
			Patch.Mesh = NewObject<UInstancedStaticMeshComponent>(this);
			Patch.Mesh->SetNumCustomDataFloats(3);
			Patch.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			OffroadStyle::KeepOutOfLighting(Patch.Mesh);
			Patch.Mesh->SetupAttachment(GetRootComponent());
			Patch.Mesh->RegisterComponent();
			Meshes.Add(Patch.Mesh);
		}
		const bool bWood = Layer.Kind == FLayer::Logs;
		const TConstArrayView<TStrongObjectPtr<UStaticMesh>> Kinds = bWood ? DeadWood() : Stones();
		UStaticMesh* Kind = Kinds[GetTypeHash(It.Key()) % Kinds.Num()].Get();
		Patch.Mesh->SetStaticMesh(Kind);
		if ((Layer.Kind == FLayer::Torrent || Layer.Kind == FLayer::Shore) && OffroadStyle::IsReal()) { Patch.Mesh->SetMaterial(0, Wet(Kind)); }
		if (!OffroadStyle::IsPhoto() && !bWood)
		{
			// Chaque modele a sa taille et son centre : on les ramene a un metre.
			const FBoxSphereBounds Box = Kind->GetBounds();
			const FVector Fit = FVector(50.0) / Box.BoxExtent;
			for (FTransform& Place : Patch.Places) { const FVector Scale = Place.GetScale3D() * Fit; Place.SetScale3D(Scale); Place.AddToTranslation(-Place.GetRotation().RotateVector(Box.Origin * Scale)); }
		}
		Patch.Mesh->AddInstances(Patch.Places, false, true);
		Patch.Mesh->SetCustomData(0, Patch.Places.Num() - 1, Patch.Colors, true);
	}
}
