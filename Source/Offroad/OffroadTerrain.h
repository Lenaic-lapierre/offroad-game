#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Containers/Queue.h"
#include "HAL/CriticalSection.h"
#include "Misc/ScopeRWLock.h"
#include "OffroadSim/Daylight.h"
#include "OffroadSim/GroundField.h"
#include "OffroadSim/Link.h"
#include "OffroadSim/Pools.h"
#include "OffroadSim/Soil.h"
#include "OffroadSim/Weather.h"
#include "OffroadSim/World.h"

#include <atomic>

#include "OffroadTerrain.generated.h"

class AOffroadGroundView;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;

enum class EGround : uint8 { Dirt, Gravel, Rock, Mud, Sand, Wood, Snow, Count };

// Une tuile de 4 m de piste abimee, un point tous les 10 cm et un de marge : ornieres, trous, saignees.
struct FRoughTile
{
	static constexpr int32 Quads = 40, Wide = Quads + 3;
	TArray<float> Up;            // metres a ajouter au sol de 1 m
	TArray<FVector2f> Way;       // comme FGroundCell::Ways, en plus fin
	TArray<FVector2f> Line;      // distance le long de la route et position en travers, pour les dalles de beton. Vide ailleurs
	TArray<FVector2f> Pool;      // offroad::PoolMap : de combien l'eau recouvre le sol, creux plein, et profondeur du creux. Vide sans creux
	FVector2f LineAt(double X, double Y) const { return Line[(FMath::Clamp(FMath::RoundToInt32(X * 10.0), 0, Quads) + 1) * Wide + FMath::Clamp(FMath::RoundToInt32(Y * 10.0), 0, Quads) + 1]; }
	FVector2f PoolAt(double X, double Y) const
	{
		const double GX = FMath::Clamp(X * 10.0 + 1.0, 0.0, Wide - 1.001), GY = FMath::Clamp(Y * 10.0 + 1.0, 0.0, Wide - 1.001);
		const int32 I = static_cast<int32>(GX), J = static_cast<int32>(GY), A = I * Wide + J;
		return FMath::Lerp(FMath::Lerp(Pool[A], Pool[A + 1], static_cast<float>(GY - J)), FMath::Lerp(Pool[A + Wide], Pool[A + Wide + 1], static_cast<float>(GY - J)), static_cast<float>(GX - I));
	}
	// X et Y en metres depuis le coin de la tuile.
	double UpM(double X, double Y) const
	{
		const double GX = FMath::Clamp(X * 10.0 + 1.0, 0.0, Wide - 1.001), GY = FMath::Clamp(Y * 10.0 + 1.0, 0.0, Wide - 1.001);
		const int32 I = static_cast<int32>(GX), J = static_cast<int32>(GY), A = I * Wide + J;
		return FMath::Lerp(FMath::Lerp(static_cast<double>(Up[A]), static_cast<double>(Up[A + 1]), GY - J), FMath::Lerp(static_cast<double>(Up[A + Wide]), static_cast<double>(Up[A + Wide + 1]), GY - J), GX - I);
	}
	FVector2f WayAt(double X, double Y) const { return Way[(FMath::Clamp(FMath::RoundToInt32(X * 10.0), 0, Quads) + 1) * Wide + FMath::Clamp(FMath::RoundToInt32(Y * 10.0), 0, Quads) + 1]; }
};

// Un carre de 32 m de sol, un point par metre. Calcule une fois, puis lu sans rien changer.
struct FGroundCell
{
	static constexpr int32 SizeM = 32, Wide = SizeM + 3;      // un point de marge de chaque cote
	TArray<float> Heights;                                    // Wide x Wide, a partir de -1
	TArray<FColor> Colors;                                    // (SizeM + 1) x (SizeM + 1), racine carree de la couleur, humidite
	TArray<FVector3f> Normals;
	TArray<FVector2f> Ways;                                   // part de piste, boue. Vide dans le style « photo »
	TMap<int32, FRoughTile> Rough;                            // par tuile de 4 m : X * 8 + Y. Vide loin des pistes abimees
	std::vector<offroad::BedStone> Stones;                    // les pierres prises dans la piste, bords compris, rangees par metre carre
	TArray<int32> StoneFrom;                                  // premiere pierre de chaque metre carre. Vide sans pierres
	std::vector<offroad::Root> Roots;
	TArray<bool> Drains;                                      // SizeM x SizeM : sable, neige, pierres. L'eau n'y reste pas
	static constexpr int32 Bins = SizeM + 2;
	static constexpr double AroundM = 0.95;                   // aucune pierre n'est plus large
	static int32 BinOf(double Away) { return FMath::Clamp(FMath::FloorToInt32(Away) + 1, 0, Bins - 1); }
	void SortStones(double X0, double Y0);
	// Ce qui depasse du sol ici : pierres et racines. Positions du monde, coin du carre.
	double TopM(double X, double Y, double X0, double Y0) const
	{
		double Top = 0.0;
		if (!StoneFrom.IsEmpty())
		{
			const int32 I = BinOf(X - X0), J = BinOf(Y - Y0);
			for (int32 A = FMath::Max(0, I - 1); A <= FMath::Min(Bins - 1, I + 1); ++A)
			{
				const int32 Last = StoneFrom[A * Bins + FMath::Min(Bins - 1, J + 1) + 1];
				for (int32 K = StoneFrom[A * Bins + FMath::Max(0, J - 1)]; K < Last; ++K) { Top = FMath::Max(Top, Stones[K].TopM(X, Y)); }
			}
		}
		for (const offroad::Root& One : Roots) { Top = FMath::Max(Top, One.TopM(X, Y)); }
		return Top;
	}
	double HeightM(int32 X, int32 Y) const { return Heights[(X + 1) * Wide + Y + 1]; }
	// X et Y en metres depuis le coin du carre.
	const FRoughTile* RoughAt(double X, double Y) const { return Rough.IsEmpty() ? nullptr : Rough.Find(static_cast<int32>(X / 4.0) * 8 + static_cast<int32>(Y / 4.0)); }
	// Ce que l'eau peut recouvrir ici, creux plein, et la profondeur du creux. Dug : ce que les roues ont creuse en plus.
	FVector2f PoolAt(double X, double Y, double Dug) const
	{
		// Le bord du carre appartient encore a sa derniere tuile.
		const int32 TX = FMath::Clamp(static_cast<int32>(X / 4.0), 0, SizeM / 4 - 1), TY = FMath::Clamp(static_cast<int32>(Y / 4.0), 0, SizeM / 4 - 1);
		const FRoughTile* Tile = Rough.IsEmpty() ? nullptr : Rough.Find(TX * 8 + TY);
		FVector2f Best(offroad::PoolMap::None, 0.1f);
		if (Tile && !Tile->Pool.IsEmpty())
		{
			Best = Tile->PoolAt(X - 4.0 * TX, Y - 4.0 * TY);
			Best.X += static_cast<float>(Dug);
		}
		if (Dug > 0.03)
		{
			// Une orniere creusee par les joueurs garde l'eau aussi, si le sol est assez plat.
			const int32 IX = FMath::Clamp(static_cast<int32>(X), 0, SizeM - 1), IY = FMath::Clamp(static_cast<int32>(Y), 0, SizeM - 1);
			const FVector3f& Slope = Normals[IX * (SizeM + 1) + IY];
			const float Own = static_cast<float>(0.8 * Dug - 0.02 - 1.2 * FMath::Max(0.0, FMath::Sqrt(static_cast<double>(Slope.X * Slope.X + Slope.Y * Slope.Y)) - 0.02));
			if (Own > Best.X && !Drains[IX * SizeM + IY]) { Best = FVector2f(Own, static_cast<float>(0.8 * Dug)); }
		}
		return Best;
	}
	// Hauteur des triangles, coupes sur la diagonale. X et Y en metres depuis le coin du carre.
	double SurfaceM(double X, double Y) const
	{
		const int32 IX = FMath::Clamp(static_cast<int32>(X), 0, SizeM - 1), IY = FMath::Clamp(static_cast<int32>(Y), 0, SizeM - 1);
		const double U = X - IX, V = Y - IY, A = HeightM(IX, IY), C = HeightM(IX + 1, IY + 1);
		if (V > U) { const double D = HeightM(IX, IY + 1); return A + V * (D - A) + U * (C - D); }
		const double B = HeightM(IX + 1, IY);
		return A + U * (B - A) + V * (C - B);
	}
	static FIntPoint Of(double X, double Y) { return FIntPoint(FMath::FloorToInt32(X / SizeM), FMath::FloorToInt32(Y / SizeM)); }
};
using FGroundCellRef = TSharedPtr<const FGroundCell, ESPMode::ThreadSafe>;

// Le sol. Le relief d'origine vient de la carte (offroad::World), lisible sans risque depuis le calcul physique.
// Il est fabrique par carres de 32 m autour des joueurs et de la jeep. La vallee de depart reste toujours la.
// Par-dessus, Field garde tout ce que les roues ont creuse, et le temps qu'il fait change le sol.
UCLASS()
class AOffroadTerrain : public AActor
{
	GENERATED_BODY()

public:
	AOffroadTerrain();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	static AOffroadTerrain* Get(const UWorld* World);

	// La vallee de depart.
	static constexpr double MinX = offroad::valley::MinX, MaxX = offroad::valley::MaxX, MinY = offroad::valley::MinY, MaxY = offroad::valley::MaxY;

	// --- Relief d'origine, positions en metres.
	static double TrackY(double X);
	static double HeightM(double X, double Y);
	static EGround GroundAt(double X, double Y);
	// Humidite par temps sec, de 0 a 1.
	static double BaseMoisture(double X, double Y);
	// Point du sol, en cm.
	static FVector OnGround(double XM, double YM, double AboveCm = 0.0);
	// Hauteur des triangles du terrain, celle que les roues touchent vraiment.
	double MeshHeightM(double X, double Y) const;
	// Le petit relief que les roues sentent en plus : creux et bosses, avec ou sans les pierres.
	double GrainM(double X, double Y, bool bStones = true) const;
	std::atomic<bool> bNoGrain = false;           // pour les essais : la meme piste, lisse

	// Un carre deja calcule, ou rien. Need le calcule tout de suite, Ask en arriere-plan.
	FGroundCellRef FindCell(const FIntPoint& At) const;
	FGroundCellRef NeedCell(const FIntPoint& At);
	void AskCell(const FIntPoint& At);
	// Le sol solide autour d'un point, tout de suite : avant d'y poser quelqu'un.
	void Prepare(double X, double Y);
	int32 CellCount() const { return Cells.Num(); }
	int32 SolidCount() const { return Solid.Num(); }

	// --- Eau
	static double RiverX(double Y) { return offroad::valley::RiverX(Y); }   // le torrent de la vallee de depart
	static double FordY() { return offroad::valley::FordY(); }
	// Surface de l'eau en metres, crue comprise. Faux s'il n'y a ni riviere ni lac ici.
	bool WaterLevelM(double X, double Y, double& Level) const;
	double WaterDepthM(double X, double Y) const; // 0 si a sec
	FVector2D CurrentMs(double X, double Y) const;
	double RiverRiseM() const { return 0.38 * Water.load(); }
	// Profondeur d'une flaque ici, ornieres des joueurs comprises. 0 a sec, ou si le sol n'est pas encore calcule.
	// Pour les roues, les pas et le dessin seulement : le sol partage a deux passe par MoistureWhen, qui ne depend pas de ce qui est charge.
	double PuddleM(double X, double Y) const;

	// --- Sol vivant
	mutable FCriticalSection GroundLock;          // protege Field et Shared
	offroad::GroundField Field;                   // a lire. Pour le changer, toujours passer par Shared
	offroad::SharedGround Shared{ Field, [this](double X, double Y, const offroad::Wetness& Wet) { return SoilWhen(X, Y, Wet); } };
	offroad::Wetness Wet() const { return { Water.load(), Pools.load() }; }
	double MoistureAt(double X, double Y) const { return MoistureWhen(X, Y, Wet()); }
	double MoistureWhen(double X, double Y, const offroad::Wetness& Wet) const;
	offroad::Soil SoilAt(double X, double Y) const { return SoilWhen(X, Y, Wet()); }
	// Le sol pour une quantite d'eau donnee.
	offroad::Soil SoilWhen(double X, double Y, const offroad::Wetness& Wet) const;
	static const offroad::Soil& SoilOf(EGround Ground);   // sols durs, hors terrain

	// --- Temps qu'il fait
	void SetRaining(bool bWant);
	bool IsRaining() const { return Sky.IsRaining(); }
	// Chez un invite : le temps qu'il fait chez l'hote.
	void FollowWeather(double InRain, const offroad::Wetness& Wet, bool bRaining);
	// InPools negatif : autant d'eau dans les creux que dans le sol.
	void SoakForTest(double InWater, double InPools = -1.0) { Sky.Water = InWater; Water = static_cast<float>(InWater); Sky.Pools = InPools < 0.0 ? InWater : InPools; Pools = static_cast<float>(Sky.Pools); }
	double GetRain() const { return Rain.load(); }
	double GetWater() const { return Water.load(); }
	double GetPools() const { return Pools.load(); }

	// --- L'heure, la meme pour tous : l'hote decide, un invite la lui demande.
	void SetClock(double Hour, double Pace);
	void FollowClock(double Hour, double Pace) { Clock.Follow(Hour, Pace); }
	double GetHour() const { return Clock.Hour; }
	double GetPace() const { return Clock.Pace; }
	double GetNight() const { return offroad::NightAt(Clock.Hour); }
	// Vers l'astre qui eclaire : le soleil, puis la lune.
	FVector TowardLight() const;
	static FString HourText(double Hour);
	// L'heure de tous les essais automatiques : la lumiere de fin d'apres-midi avec laquelle les images ont ete reglees.
	static constexpr double TestHour = 17.7;

	// Aplatit les touffes d'herbe sous une roue.
	void Flatten(const FVector& Location);

	double WorstTickMs = 0.0;
	double TotalTickMs = 0.0;
	int32 Ticks = 0;
	AOffroadGroundView* GetView() const { return View; }

private:
	static FGroundCellRef MakeCell(const FIntPoint& At);
	static bool InValley(const FIntPoint& At);
	void Keep(const FIntPoint& At, const FGroundCellRef& Cell);
	void MakeSolid(const FIntPoint& At);
	// Garde du sol sous chaque joueur et sous la jeep.
	void Follow();
	void BuildScenery();

	mutable FRWLock CellsLock;                    // Cells est lu par le calcul physique
	TMap<FIntPoint, FGroundCellRef> Cells;
	TSet<FIntPoint> Waiting;
	TQueue<TPair<FIntPoint, FGroundCellRef>, EQueueMode::Mpsc> Finished;
	struct FSolid { UProceduralMeshComponent* Ground = nullptr; UInstancedStaticMeshComponent* Trunks = nullptr; UInstancedStaticMeshComponent* Blocks = nullptr; };
	TMap<FIntPoint, FSolid> Solid;
	double DropTimer = 0.0;

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;   // garde en vie, y compris ceux qui attendent
	TArray<UProceduralMeshComponent*> FreeMeshes;
	UPROPERTY()
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> TrunkMeshes;
	TArray<UInstancedStaticMeshComponent*> FreeTrunks, FreeBlocks;
	UPROPERTY()
	TObjectPtr<AOffroadGroundView> View;
	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> Tufts;

	TMap<FIntPoint, TArray<int32>> TuftCells;
	offroad::Weather Sky;
	offroad::DayClock Clock;
	std::atomic<float> Rain{ 0.0f };
	std::atomic<float> Water{ 0.0f };
	std::atomic<float> Pools{ static_cast<float>(offroad::Weather::StartPools) };
	FVector Focus = FVector::ZeroVector;
	double FlowTimer = 0.0;
	double TidyTimer = 0.0;
	double WakeTimer = 0.0;
};
