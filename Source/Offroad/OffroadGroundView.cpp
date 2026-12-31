#include "OffroadGroundView.h"

#include "OffroadStyle.h"

#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Math/UnrealMathUtility.h"
#include "Misc/ScopeLock.h"
#include "Offroad.h"
#include "OffroadMap.h"
#include "OffroadTerrain.h"
#include "ProceduralMeshComponent.h"

using offroad::GroundField;
using offroad::GroundNode;

namespace
{
	FIntPoint ChunkOf(const FIntPoint& Tile) { return FIntPoint(FMath::FloorToInt32(Tile.X / 4.0), FMath::FloorToInt32(Tile.Y / 4.0)); }
	FIntPoint BlockOf(const FIntPoint& Tile) { return FIntPoint(FMath::FloorToInt32(Tile.X / 16.0), FMath::FloorToInt32(Tile.Y / 16.0)); }
	// Les petites coordonnees gardent un dessin net, meme a 20 km du garage.
	FVector ChunkOrigin(const FIntPoint& Chunk) { return FVector(Chunk.X, Chunk.Y, 0.0) * 1600.0; }

	double ChunkAway(const FIntPoint& Chunk, const FVector& Focus)
	{
		const double X = Focus.X * 0.01 - Chunk.X * 16.0, Y = Focus.Y * 0.01 - Chunk.Y * 16.0;
		return FVector2D(FMath::Max3(-X, X - 16.0, 0.0), FMath::Max3(-Y, Y - 16.0, 0.0)).Size();
	}

	double AwayFrom(const FIntPoint& Block, const FVector& Focus)
	{
		const double X = Focus.X * 0.01 - Block.X * AOffroadGroundView::BlockM, Y = Focus.Y * 0.01 - Block.Y * AOffroadGroundView::BlockM;
		return FVector2D(FMath::Max3(-X, X - AOffroadGroundView::BlockM, 0.0), FMath::Max3(-Y, Y - AOffroadGroundView::BlockM, 0.0)).Size();
	}
}

void AOffroadGroundView::FArrays::Reset()
{
	Vertices.Reset(); Normals.Reset(); UV0.Reset(); Tread.Reset(); State.Reset(); Ways.Reset(); Colors.Reset(); Triangles.Reset();
}

AOffroadGroundView::AOffroadGroundView()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UProceduralMeshComponent* AOffroadGroundView::TakeMesh(const FVector& Origin)
{
	UProceduralMeshComponent* Mesh = Free.Num() > 0 ? Free.Pop() : nullptr;
	if (!Mesh)
	{
		Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// Le materiau souleve la surface des flaques, tres lentement : inutile de refaire les ombres a chaque image.
		Mesh->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Static;
		Mesh->RegisterComponent();
		Meshes.Add(Mesh);
	}
	Mesh->SetVisibility(true);
	Mesh->SetWorldLocation(Origin);
	return Mesh;
}

void AOffroadGroundView::GiveBack(UProceduralMeshComponent* Mesh)
{
	Mesh->ClearMeshSection(0);
	Free.Add(Mesh);
}

void AOffroadGroundView::Build(AOffroadTerrain* Terrain, const FVector& Focus)
{
	UMaterialInterface* Base = OffroadStyle::IsPhoto() ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Sol.M_Sol")) : OffroadStyle::Material(TEXT("Sol"));
	if (!Base)
	{
		UE_LOG(LogOffroad, Error, TEXT("Materiau M_Sol absent : lancer Tools/make-materials.sh"));
		Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	Eye = Focus;
	Material = UMaterialInstanceDynamic::Create(Base, this);
	if (!OffroadStyle::IsPhoto()) { OffroadStyle::SetMaps(Material); }
	// Autour du depart, tout est la des la premiere image.
	const FIntPoint Here(FMath::FloorToInt32(Focus.X * 0.01 / BlockM), FMath::FloorToInt32(Focus.Y * 0.01 / BlockM));
	for (int32 X = -2; X <= 2; ++X)
	{
		for (int32 Y = -2; Y <= 2; ++Y)
		{
			const FIntPoint At = Here + FIntPoint(X, Y);
			if (AwayFrom(At, Focus) < NearM) { Advance(Terrain, At, Blocks.Add(At), true); }
		}
	}
}

bool AOffroadGroundView::Has(const FIntPoint& Tile) const
{
	const FBlock* B = Blocks.Find(BlockOf(Tile));
	return B && B->Built == 16 && B->LeaveFrame == 0;
}

bool AOffroadGroundView::Advance(AOffroadTerrain* Terrain, const FIntPoint& At, FBlock& Block, bool bNow)
{
	bool bReady = true;
	for (int32 X = 0; X < 2; ++X)
	{
		for (int32 Y = 0; Y < 2; ++Y)
		{
			const FIntPoint Cell(At.X * 2 + X, At.Y * 2 + Y);
			if (bNow) { Terrain->NeedCell(Cell); }
			else if (!Terrain->FindCell(Cell)) { Terrain->AskCell(Cell); bReady = false; }
		}
	}
	if (!bReady) { return false; }
	do
	{
		BuildChunk(Terrain, FIntPoint(At.X * BlockChunks + Block.Built / BlockChunks, At.Y * BlockChunks + Block.Built % BlockChunks));
		++Block.Built;
	} while (bNow && Block.Built < 16);
	if (Block.Built == 16) { Reveal(At); }
	return true;
}

void AOffroadGroundView::Reveal(const FIntPoint& At)
{
	for (int32 X = 0; X < BlockChunks; ++X) { for (int32 Y = 0; Y < BlockChunks; ++Y) { if (UProceduralMeshComponent* Mesh = Chunks.FindRef(FIntPoint(At.X * BlockChunks + X, At.Y * BlockChunks + Y))) { Mesh->SetVisibility(true); } } }
}

void AOffroadGroundView::Remove(const FIntPoint& At)
{
	for (int32 X = 0; X < BlockChunks; ++X)
	{
		for (int32 Y = 0; Y < BlockChunks; ++Y)
		{
			const FIntPoint Chunk(At.X * BlockChunks + X, At.Y * BlockChunks + Y);
			UProceduralMeshComponent* Mesh = nullptr;
			if (Chunks.RemoveAndCopyValue(Chunk, Mesh) && Mesh) { GiveBack(Mesh); }
			DirtyChunks.Remove(Chunk);
			RoughChunks.Remove(Chunk);
			for (int32 I = 0; I < ChunkTiles; ++I)
			{
				for (int32 J = 0; J < ChunkTiles; ++J)
				{
					const FIntPoint Tile(Chunk.X * ChunkTiles + I, Chunk.Y * ChunkTiles + J);
					FDetail Detail;
					if (Shown.RemoveAndCopyValue(Tile, Detail)) { GiveBack(Detail.Mesh); }
					OldVersions.Remove(Tile);
				}
			}
		}
	}
	Blocks.Remove(At);
}

void AOffroadGroundView::AddTile(const AOffroadTerrain* Terrain, const FGroundCell& Cell, int32 TX, int32 TY, int32 Step, bool bMarked, const FVector& Origin, FArrays& Out)
{
	const int32 Quads = GroundField::TileNodes / Step;
	const int32 Side = Quads + 1;
	const double Size = Step * GroundField::NodeM;
	const bool bFlat = !bMarked;
	const bool bWays = !Cell.Ways.IsEmpty(), bPhoto = OffroadStyle::IsPhoto();
	if (!bFlat)
	{
		FScopeLock Lock(&Terrain->GroundLock);
		Terrain->Field.CopyTile(TX, TY, Step, Nodes);
	}
	const int32 Ring = Quads + 3;
	const int32 First = Out.Vertices.Num();

	// Origine des distances roulees : garde des nombres petits, donc un dessin net.
	double Along0 = 0.0;
	if (Step == 1)
	{
		for (const GroundNode& N : Nodes) { if (N.Tread > 60) { Along0 = FMath::FloorToDouble(N.AlongM / 0.12) * 0.12; break; } }
	}

	// Position dans le carre de 32 m. Une tuile y tient toujours en entier.
	constexpr int32 CellM = FGroundCell::SizeM, CountY = CellM;
	const FIntPoint At = FGroundCell::Of((TX + 0.5) * GroundField::TileM, (TY + 0.5) * GroundField::TileM);
	const double CX = static_cast<double>(At.X) * CellM, CY = static_cast<double>(At.Y) * CellM;
	// Le petit relief, celui que les roues sentent. Hors des pistes abimees, un point tous les 20 cm suffit.
	const double Left = TX * GroundField::TileM - CX, Low = TY * GroundField::TileM - CY;
	const FRoughTile* Rough = Step < 20 ? Cell.RoughAt(Left + 0.1, Low + 0.1) : nullptr;
	constexpr int32 Coarse = 23;
	double Bumps[Coarse * Coarse];
	const bool bBumps = !Rough && Step == 1;
	if (bBumps)
	{
		const offroad::World& Map = OffroadMap::World();
		for (int32 I = 0; I < Coarse; ++I) { for (int32 J = 0; J < Coarse; ++J) { Bumps[I * Coarse + J] = Map.GrainM(CX + Left + 0.2 * (I - 1), CY + Low + 0.2 * (J - 1)); } }
	}
	const auto Grain = [&](double PX, double PY)
	{
		if (Rough) { return Rough->UpM(PX, PY); }
		if (!bBumps) { return 0.0; }
		const double BX = FMath::Clamp(PX * 5.0 + 1.0, 0.0, Coarse - 1.001), BY = FMath::Clamp(PY * 5.0 + 1.0, 0.0, Coarse - 1.001);
		const int32 I = static_cast<int32>(BX), J = static_cast<int32>(BY), At0 = I * Coarse + J;
		return FMath::Lerp(FMath::Lerp(Bumps[At0], Bumps[At0 + 1], BY - J), FMath::Lerp(Bumps[At0 + Coarse], Bumps[At0 + Coarse + 1], BY - J), BX - I);
	};
	// Les dalles de beton : la carte graphique arrondit ces nombres, donc on compte depuis un joint tout proche.
	// Le numero de la dalle, de 0 a 7, voyage avec la position en travers : 8 m par numero.
	const bool bLine = Rough && !Rough->Line.IsEmpty();
	const double Joint = bLine ? FMath::FloorToDouble(Rough->LineAt(0.5 * GroundField::TileM, 0.5 * GroundField::TileM).X / offroad::World::SlabLongM) : 0.0;
	const FVector2D FromJoint(-Joint * offroad::World::SlabLongM, 8.0 * (Joint - 8.0 * FMath::FloorToDouble(Joint / 8.0)));
	const TArray<FColor>& BaseColors = Cell.Colors;
	const TArray<FVector3f>& BaseNormals = Cell.Normals;
	for (int32 J = 0; J < Side; ++J)
	{
		for (int32 I = 0; I < Side; ++I)
		{
			const double X = TX * GroundField::TileM + I * Size, Y = TY * GroundField::TileM + J * Size;
			const GroundNode* N = bFlat ? nullptr : &Nodes[(J + 1) * Ring + I + 1];
			const double Depth = N ? N->DepthM : 0.0;

			// Couleur et pente d'origine, entre les quatre points de la grille de 1 m.
			const double GX = FMath::Clamp(X - CX, 0.0, CellM - 0.0001), GY = FMath::Clamp(Y - CY, 0.0, CellM - 0.0001);
			const int32 IX = static_cast<int32>(GX), IY = static_cast<int32>(GY);
			const float U = static_cast<float>(GX - IX), V = static_cast<float>(GY - IY);
			const int32 A = IX * (CountY + 1) + IY, B = A + CountY + 1;
			const float WA = (1 - U) * (1 - V), WB = U * (1 - V), WC = U * V, WD = (1 - U) * V;
			FVector Normal(BaseNormals[A] * WA + BaseNormals[B] * WB + BaseNormals[B + 1] * WC + BaseNormals[A + 1] * WD);
			const auto Mix = [&](uint8 FColor::* Part)
			{
				return static_cast<uint8>(BaseColors[A].*Part * WA + BaseColors[B].*Part * WB + BaseColors[B + 1].*Part * WC + BaseColors[A + 1].*Part * WD + 0.5f);
			};
			if (N)
			{
				Normal.X += (N[1].DepthM - N[-1].DepthM) / (2.0 * Size);
				Normal.Y += (N[Ring].DepthM - N[-Ring].DepthM) / (2.0 * Size);
			}
			double Up = 0.0;
			if (Rough || bBumps)
			{
				const double PX = I * Size, PY = J * Size, Reach = Rough ? 0.1 : 0.2;
				Up = Grain(PX, PY);
				// Une dalle de beton est plate : la petite marche d'un joint ne doit pas l'assombrir sur 20 cm.
				const auto OnSlab = [&](double SX, double SY) { return Rough->WayAt(SX, SY).Y < -0.4f; };
				const bool bSlab = bLine && OnSlab(PX, PY);
				if (!bSlab || !OnSlab(PX - Reach, PY) || !OnSlab(PX + Reach, PY)) { Normal.X += (Grain(PX - Reach, PY) - Grain(PX + Reach, PY)) / (2.0 * Reach); }
				if (!bSlab || !OnSlab(PX, PY - Reach) || !OnSlab(PX, PY + Reach)) { Normal.Y += (Grain(PX, PY - Reach) - Grain(PX, PY + Reach)) / (2.0 * Reach); }
			}
			Out.Vertices.Add(FVector(X * 100.0, Y * 100.0, (Cell.SurfaceM(X - CX, Y - CY) + Up - Depth) * 100.0) - Origin);
			Out.Normals.Add(Normal.GetSafeNormal());
			// Les flaques : de combien l'eau peut recouvrir ce point, et la profondeur du creux. Le materiau en deduit le niveau du moment.
			const bool bPool = Rough && !Rough->Pool.IsEmpty();
			Out.UV0.Add(bPhoto ? FVector2D(I, J) / Quads : bPool || Depth > 0.03 ? FVector2D(Cell.PoolAt(X - CX, Y - CY, Depth)) : FVector2D(offroad::PoolMap::None, 0.1));
			Out.Colors.Add(FColor(Mix(&FColor::R), Mix(&FColor::G), Mix(&FColor::B), Mix(&FColor::A)));
			double Along = N ? N->AlongM - Along0 : 0.0;
			if (Along > 20.48) { Along -= 40.96; }
			if (Along < -20.48) { Along += 40.96; }
			// Le long des traces pour le style « photo », le long des dalles de beton pour les autres. Sans dalle : le milieu d'une.
			Out.Tread.Add(bPhoto ? FVector2D(Along, N ? N->Lateral / 127.0 : 0.0) : bLine ? FVector2D(Rough->LineAt(I * Size, J * Size)) + FromJoint : FVector2D(2.5, 0.0));
			Out.State.Add(FVector2D(Step == 1 && N ? N->Tread / 255.0 : 0.0, Depth));
			if (bWays && Rough) { Out.Ways.Add(FVector2D(Rough->WayAt(I * Size, J * Size))); }
			else if (bWays) { const FVector2f Way = Cell.Ways[A] * WA + Cell.Ways[B] * WB + Cell.Ways[B + 1] * WC + Cell.Ways[A + 1] * WD; Out.Ways.Add(FVector2D(Way)); }
		}
	}
	for (int32 J = 0; J < Quads; ++J)
	{
		for (int32 I = 0; I < Quads; ++I)
		{
			const int32 A = First + J * Side + I, B = A + 1, D = A + Side, C = D + 1;
			Out.Triangles.Append({ A, D, C, A, C, B });
		}
	}

	// Jupes : un petit rideau sous chaque bord cache les fentes entre deux niveaux de detail.
	const auto Skirt = [&](int32 Start, int32 Stride, bool bFlip)
	{
		const int32 Low = Out.Vertices.Num();
		for (int32 I = 0; I < Side; ++I)
		{
			const int32 From = First + Start + I * Stride;
			Out.Vertices.Add(FVector(Out.Vertices[From]) - FVector(0, 0, 45.0));
			Out.Normals.Add(FVector(Out.Normals[From]));
			Out.UV0.Add(FVector2D(Out.UV0[From]));
			Out.Colors.Add(FColor(Out.Colors[From]));
			Out.Tread.Add(FVector2D(Out.Tread[From]));
			Out.State.Add(FVector2D(Out.State[From]));
			if (bWays) { Out.Ways.Add(FVector2D(Out.Ways[From])); }
		}
		for (int32 I = 0; I < Quads; ++I)
		{
			const int32 A = First + Start + I * Stride, B = A + Stride, C = Low + I, D = C + 1;
			if (bFlip) { Out.Triangles.Append({ A, B, D, A, D, C }); }
			else { Out.Triangles.Append({ A, D, B, A, C, D }); }
		}
	};
	Skirt(0, 1, true);
	Skirt(Quads * Side, 1, false);
	Skirt(0, Side, false);
	Skirt(Quads, Side, true);
}

void AOffroadGroundView::BuildChunk(const AOffroadTerrain* Terrain, const FIntPoint& Chunk)
{
	const FGroundCellRef Cell = Terrain->FindCell(FIntPoint(FMath::FloorToInt32(Chunk.X / 2.0), FMath::FloorToInt32(Chunk.Y / 2.0)));
	if (!Cell) { return; }
	const FVector Origin = ChunkOrigin(Chunk);
	Work.Reset();
	const bool bNear = ChunkAway(Chunk, Eye) < 34.0;
	bool bRough = false;
	for (int32 X = 0; X < ChunkTiles; ++X)
	{
		for (int32 Y = 0; Y < ChunkTiles; ++Y)
		{
			const FIntPoint Tile(Chunk.X * ChunkTiles + X, Chunk.Y * ChunkTiles + Y);
			if (Shown.Contains(Tile)) { continue; }
			bool bTouched = false;
			{
				FScopeLock Lock(&Terrain->GroundLock);
				if (const GroundField::Tile* T = Terrain->Field.FindTile(Tile.X, Tile.Y)) { bTouched = true; OldVersions.Add(Tile, T->Version); }
			}
			const bool bHere = Cell->RoughAt((Tile.X + 0.5) * GroundField::TileM - FMath::FloorToInt32(Chunk.X / 2.0) * FGroundCell::SizeM, (Tile.Y + 0.5) * GroundField::TileM - FMath::FloorToInt32(Chunk.Y / 2.0) * FGroundCell::SizeM) != nullptr;
			bRough |= bHere;
			AddTile(Terrain, *Cell, Tile.X, Tile.Y, bHere && bNear ? 2 : bTouched || bHere ? 4 : 20, bTouched, Origin, Work);
		}
	}
	if (bRough) { RoughChunks.Add(Chunk, bNear); }
	UProceduralMeshComponent*& Mesh = Chunks.FindOrAdd(Chunk);
	if (Work.Triangles.IsEmpty())
	{
		if (Mesh) { Mesh->ClearMeshSection(0); }
		return;
	}
	if (!Mesh)
	{
		Mesh = TakeMesh(Origin);
		// Cache jusqu'a ce que tout le bloc soit pret : le lointain est encore la.
		const FBlock* Block = Blocks.Find(FIntPoint(FMath::FloorToInt32(Chunk.X / 4.0), FMath::FloorToInt32(Chunk.Y / 4.0)));
		if (!Block || Block->Built < 16) { Mesh->SetVisibility(false); }
	}
	Mesh->CreateMeshSection(0, Work.Vertices, Work.Triangles, Work.Normals, Work.UV0, Work.Tread, Work.State, Work.Ways, Work.Colors, TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, Material);
}

void AOffroadGroundView::Refresh(AOffroadTerrain* Terrain, const FVector& Focus)
{
	++Frame;
	Eye = Focus;
	Material->SetScalarParameterValue(TEXT("Eau"), Terrain->GetWater());
	Material->SetScalarParameterValue(TEXT("Pluie"), Terrain->GetRain());
	Material->SetScalarParameterValue(TEXT("Flaques"), Terrain->GetPools());

	// Les blocs suivent la camera.
	const FIntPoint Here(FMath::FloorToInt32(Focus.X * 0.01 / BlockM), FMath::FloorToInt32(Focus.Y * 0.01 / BlockM));
	struct FWanted { FIntPoint At; double Away; };
	TArray<FWanted, TInlineAllocator<32>> Wanted;
	for (int32 X = -2; X <= 2; ++X)
	{
		for (int32 Y = -2; Y <= 2; ++Y)
		{
			const FIntPoint At = Here + FIntPoint(X, Y);
			const double Away = AwayFrom(At, Focus);
			const FBlock* B = Blocks.Find(At);
			if (Away < NearM && (!B || B->Built < 16)) { Wanted.Add({ At, Away }); }
		}
	}
	Wanted.Sort([](const FWanted& A, const FWanted& B) { return A.Away < B.Away; });
	// Un petit temps par image, plus long quand la cadence est deja basse : l'attente reste la meme.
	const double Start = FPlatformTime::Seconds(), Budget0 = FMath::Clamp(0.15 * FApp::GetDeltaTime(), 0.0025, 0.012);
	int32 Pieces = 0;
	for (const FWanted& W : Wanted)
	{
		while (Pieces < 1 || FPlatformTime::Seconds() - Start < Budget0)
		{
			FBlock& Block = Blocks.FindOrAdd(W.At);
			if (Block.Built == 16 || !Advance(Terrain, W.At, Block, false)) { break; }
			++Pieces;
		}
	}
	bComplete = Wanted.IsEmpty();
	TArray<FIntPoint, TInlineAllocator<16>> Gone;
	for (auto& Pair : Blocks)
	{
		const double Away = AwayFrom(Pair.Key, Focus);
		// Le lointain se montre d'abord, puis le bloc s'en va : jamais de trou.
		if (Away < NearM + 24.0) { Pair.Value.LeaveFrame = 0; }
		else if (Pair.Value.LeaveFrame == 0) { Pair.Value.LeaveFrame = Frame; }
		else if (Frame - Pair.Value.LeaveFrame > 4) { Gone.Add(Pair.Key); }
	}
	for (const FIntPoint& At : Gone) { Remove(At); }

	// Ce qui a change depuis la derniere image.
	struct FTask { FIntPoint Tile; double Score; };
	TArray<FTask> Tasks;
	TArray<FIntPoint> Faded;
	{
		FScopeLock Lock(&Terrain->GroundLock);
		for (const auto& Pair : Terrain->Field.AllTiles())
		{
			const GroundField::Tile& T = Pair.second;
			const FIntPoint Tile(T.X, T.Y);
			if (!Has(Tile)) { continue; }
			FDetail* Detail = Shown.Find(Tile);
			if (T.Fine)
			{
				if (Detail && Detail->Version == T.Version) { continue; }
				const double Away = FVector2D::Distance(FVector2D(T.X + 0.5, T.Y + 0.5) * GroundField::TileM, FVector2D(Focus) * 0.01);
				const double Waited = Detail ? Frame - Detail->Frame : 1000.0;
				Tasks.Add({ Tile, Waited / (1.0 + Away * 0.15) });
			}
			else if (Detail) { Faded.Add(Tile); }
			else if (OldVersions.FindRef(Tile) != T.Version) { DirtyChunks.Add(ChunkOf(Tile)); }
		}
	}

	Tasks.Sort([](const FTask& A, const FTask& B) { return A.Score > B.Score; });
	// Au plus une nouvelle tuile ou deux mises a jour par image, pour garder une image fluide.
	int32 Budget = 2;
	for (int32 I = 0; I < Tasks.Num() && Budget > 0; ++I)
	{
		const FIntPoint Tile = Tasks[I].Tile;
		uint32 Version = 0;
		{
			FScopeLock Lock(&Terrain->GroundLock);
			if (const GroundField::Tile* T = Terrain->Field.FindTile(Tile.X, Tile.Y)) { Version = T->Version; }
		}
		const FGroundCellRef Cell = Terrain->FindCell(FGroundCell::Of((Tile.X + 0.5) * GroundField::TileM, (Tile.Y + 0.5) * GroundField::TileM));
		if (!Cell) { continue; }
		const FVector Origin = ChunkOrigin(ChunkOf(Tile));
		Work.Reset();
		AddTile(Terrain, *Cell, Tile.X, Tile.Y, 1, true, Origin, Work);
		FDetail* Detail = Shown.Find(Tile);
		Budget -= Detail ? 1 : 2;
		if (Detail)
		{
			Detail->Mesh->UpdateMeshSection(0, Work.Vertices, Work.Normals, Work.UV0, Work.Tread, Work.State, Work.Ways, Work.Colors, TArray<FProcMeshTangent>());
			Detail->Version = Version;
			Detail->Frame = Frame;
			continue;
		}
		UProceduralMeshComponent* Mesh = TakeMesh(Origin);
		Mesh->CreateMeshSection(0, Work.Vertices, Work.Triangles, Work.Normals, Work.UV0, Work.Tread, Work.State, Work.Ways, Work.Colors, TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(0, Material);
		Shown.Add(Tile, { Mesh, Version, Frame });
		// Le sol grossier laisse la place dans la meme image.
		const FIntPoint Chunk = ChunkOf(Tile);
		BuildChunk(Terrain, Chunk);
		DirtyChunks.Remove(Chunk);
	}

	// Une piste abimee s'affine quand on approche. Un peu de marge, pour ne pas refaire sans cesse le meme morceau.
	for (const auto& Pair : RoughChunks)
	{
		const double Away = ChunkAway(Pair.Key, Focus);
		if (Pair.Value ? Away > 42.0 : Away < 34.0) { DirtyChunks.Add(Pair.Key); }
	}

	// Les vieilles traces passent dans le sol grossier, un morceau par image.
	for (const FIntPoint& Tile : Faded)
	{
		if (DirtyChunks.Num() > 0 && !DirtyChunks.Contains(ChunkOf(Tile))) { continue; }
		DirtyChunks.Add(ChunkOf(Tile));
		GiveBack(Shown.FindAndRemoveChecked(Tile).Mesh);
	}
	if (DirtyChunks.Num() > 0 && Budget > 0)
	{
		// Le plus proche d'abord.
		FIntPoint Chunk = *DirtyChunks.CreateConstIterator();
		for (const FIntPoint& One : DirtyChunks) { if (ChunkAway(One, Focus) < ChunkAway(Chunk, Focus)) { Chunk = One; } }
		DirtyChunks.Remove(Chunk);
		BuildChunk(Terrain, Chunk);
	}
}
