#include "OffroadWaters.h"

#include "Async/Async.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Offroad.h"
#include "OffroadJeepPawn.h"
#include "OffroadMap.h"
#include "OffroadStyle.h"
#include "OffroadTerrain.h"
#include "ProceduralMeshComponent.h"
#include "Tasks/Task.h"

using offroad::TrailPoint;
using offroad::World;

AOffroadWaters::AOffroadWaters()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Rivers = CreateDefaultSubobject<USceneComponent>(TEXT("Rivieres"));
	Rivers->SetupAttachment(GetRootComponent());
	PrimaryActorTick.bCanEverTick = true;
}

UProceduralMeshComponent* AOffroadWaters::AddMesh(USceneComponent* Parent)
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->SetupAttachment(Parent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->RegisterComponent();
	Meshes.Add(Mesh);
	return Mesh;
}

void AOffroadWaters::Build(AOffroadTerrain* InTerrain, AOffroadJeepPawn* InJeep)
{
	Terrain = InTerrain;
	Jeep = InJeep;
	const auto Look = [this](const TCHAR* Name) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* Base = OffroadStyle::IsToon() ? OffroadStyle::Material(Name) : LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Materials/M_%s.M_%s"), Name, Name));
		if (Base) { return UMaterialInstanceDynamic::Create(Base, this); }
		UE_LOG(LogOffroad, Error, TEXT("Materiau M_%s absent : lancer Tools/make-materials.sh"), Name);
		return nullptr;
	};
	RiverLook = Look(TEXT("Riviere"));
	StillLook = Look(TEXT("Lac"));

	Ways = OffroadMap::World().Rivers;
	offroad::Trail Home;       // le torrent du terrain d'essai
	for (double Y = AOffroadTerrain::MinY - 1.0; offroad::valley::OnTestGround && Y <= AOffroadTerrain::MaxY + 1.0; Y += 2.0)
	{
		TrailPoint P;
		P.X = static_cast<float>(offroad::valley::RiverX(Y));
		P.Y = static_cast<float>(Y);
		P.Z = static_cast<float>(offroad::valley::RiverLevelM(Y));
		P.Half = static_cast<float>(offroad::valley::RiverHalfWidth);
		Home.push_back(P);
	}
	if (!Home.empty()) { Ways.push_back(Home); }
	constexpr int32 Every = 50;
	for (int32 W = 0; W < static_cast<int32>(Ways.size()); ++W)
	{
		const int32 Count = static_cast<int32>(Ways[W].size());
		for (int32 From = 0; From + 1 < Count; From += Every)
		{
			const int32 To = FMath::Min(From + Every, Count - 1);
			const TrailPoint& M = Ways[W][(From + To) / 2];
			Stretches.Add({ FVector2D(M.X, M.Y), W, From, To });
		}
	}
	// Les bisses, par troncons de 60 m : on ne les voit que de pres.
	FirstBisse = static_cast<int32>(Ways.size());
	for (const offroad::Bisse& One : OffroadMap::World().Bisses)
	{
		const int32 W = static_cast<int32>(Ways.size()), Count = static_cast<int32>(One.Way.size());
		Ways.push_back(One.Way);
		for (int32 From = 0; From + 1 < Count; From += 24)
		{
			const int32 To = FMath::Min(From + 24, Count - 1);
			const TrailPoint& M = One.Way[(From + To) / 2];
			Stretches.Add({ FVector2D(M.X, M.Y), W, From, To, true });
		}
	}
	// La vraie longueur de l'eau, chutes comprises : l'ecume garde sa taille meme quand l'eau tombe. Bend est libre sur une riviere.
	for (offroad::Trail& Way : Ways)
	{
		for (size_t I = 0; I < Way.size(); ++I) { Way[I].Bend = I == 0 ? 0.0f : Way[I - 1].Bend + static_cast<float>(FVector::Dist(FVector(Way[I].X, Way[I].Y, Way[I].Z), FVector(Way[I - 1].X, Way[I - 1].Y, Way[I - 1].Z))); }
	}
	for (int32 W = 0; W < static_cast<int32>(OffroadMap::World().Rivers.size()); ++W)
	{
		const offroad::Trail& Way = Ways[W];
		for (size_t I = 2; I < Way.size(); ++I)
		{
			const double High = Way[I - 2].Z - Way[I].Z;
			if (High < 0.75 || Way[I].S - Way[I - 2].S > 2.6) { continue; }
			Falls.Add({ FVector(Way[I].X, Way[I].Y, Way[I].Z), FVector2D(Way[I].X - Way[I - 2].X, Way[I].Y - Way[I - 2].Y).GetSafeNormal(), High, Way[I].Half });
			++I;
		}
	}
	BuildStill();
}

void AOffroadWaters::BuildStill()
{
	const World& Map = OffroadMap::World();
	if (!Map.IsLoaded()) { return; }
	TArray<FVector> Vertices, Normals;
	TArray<int32> Triangles;
	TArray<FColor> Colors;
	// Rouge : lait de glacier. Vert : la mer.
	const auto Quad = [&](double X0, double Y0, double X1, double Y1, double Z, FColor Color)
	{
		for (int32 I = 0; I < 4; ++I) { Colors.Add(Color); }
		const int32 A = Vertices.Num();
		Vertices.Append({ FVector(X0, Y0, Z) * 100.0, FVector(X0, Y1, Z) * 100.0, FVector(X1, Y1, Z) * 100.0, FVector(X1, Y0, Z) * 100.0 });
		for (int32 I = 0; I < 4; ++I) { Normals.Add(FVector::UpVector); }
		Triangles.Append({ A, A + 1, A + 2, A, A + 2, A + 3 });
	};
	// Les lacs : une bande par ligne de la grille de 8 m.
	for (int32 X = 0; X + 1 < World::MapX; ++X)
	{
		for (int32 Y = 0; Y < World::MapY;)
		{
			const int32 Lake = Map.LakeMap[static_cast<size_t>(X) * World::MapY + Y];
			int32 End = Y + 1;
			while (End < World::MapY && Map.LakeMap[static_cast<size_t>(X) * World::MapY + End] == Lake) { ++End; }
			if (Lake > 0)
			{
				const double PX = World::MinX + X * World::MapStepM, PY = World::MinY + Y * World::MapStepM;
				const double Level = Map.LakeLevels[Lake - 1], Last = PY + (End - Y) * World::MapStepM - 4.0;
				const FColor Look(Lake == Map.Moiry ? 255 : 0, 0, 0);   // turquoise a Moiry, et nulle part ailleurs
				const auto IsShore = [&](int32 J)
				{
					for (int32 A = -1; A <= 1; ++A) { for (int32 B = -1; B <= 1; ++B) { if (X + A < 0 || J + B < 0 || X + A >= World::MapX || J + B >= World::MapY || Map.LakeMap[static_cast<size_t>(X + A) * World::MapY + J + B] != Lake) { return true; } } }
					return false;
				};
				// Rien de plus haut que l'eau entre ce point et une case du milieu du lac.
				const auto Reaches = [&](const FVector2D& P, int32 J)
				{
					for (int32 A = -1; A <= 1; ++A)
					{
						for (int32 B = -1; B <= 1; ++B)
						{
							if (X + A < 0 || J + B < 0 || X + A >= World::MapX || J + B >= World::MapY || !Map.LakeHeart[static_cast<size_t>(X + A) * World::MapY + J + B]) { continue; }
							const FVector2D Heart(PX + A * World::MapStepM, World::MinY + (J + B) * World::MapStepM);
							bool bFree = true;
							for (int32 K = 1; K <= 6 && bFree; ++K) { const FVector2D Q = FMath::Lerp(P, Heart, K / 6.0); bFree = Map.HeightM(Q.X, Q.Y) < Level + 0.05; }
							if (bFree) { return true; }
						}
					}
					return false;
				};
				if (Lake == Map.Moiry) { Quad(PX - 4.0, PY - 4.0, PX + 4.0, Last, Level, Look); }
				else
				{
					// Au large, une seule bande. Pres du bord, des carres de 2 m, et rien la ou le sol couvre deja l'eau : de loin, le sol est
					// dessine plus grossierement, et l'eau ressortait derriere la digue.
					for (int32 J = Y; J < End;)
					{
						int32 Open = J;
						while (Open < End && !IsShore(Open)) { ++Open; }
						const auto Side = [&](int32 K) { return PY + (K - Y) * World::MapStepM - 4.0; };
						if (Open > J) { Quad(PX - 4.0, Side(J), PX + 4.0, Side(Open), Level, Look); J = Open; continue; }
						for (int32 A = 0; A < 4; ++A)
						{
							const double X0 = PX - 4.0 + 2.0 * A;
							double From = 0.0;
							bool bWet = false;
							for (int32 B = 0; B <= 4; ++B)
							{
								const double Y0 = Side(J) + 2.0 * B;
								bool bSeen = false;
								if (B < 4) { for (const FVector2D& P : { FVector2D(0, 0), FVector2D(2, 0), FVector2D(0, 2), FVector2D(2, 2), FVector2D(1, 1) }) { bSeen = bSeen || Map.HeightM(X0 + P.X, Y0 + P.Y) < Level + 0.05; } }
								if (bSeen && !Map.LakeHeart[static_cast<size_t>(X) * World::MapY + J]) { bSeen = Reaches(FVector2D(X0 + 1.0, Y0 + 1.0), J); }
								if (bSeen && !bWet) { From = Y0; }
								if (!bSeen && bWet) { Quad(X0, From, X0 + 2.0, Y0, Level, Look); }
								bWet = bSeen;
							}
						}
						++J;
					}
				}
			}
			Y = End;
		}
	}
	// La mer, jusqu'a l'horizon.
	constexpr double Far = 150000.0, Piece = 10000.0;
	for (double X = -Far; X < Far; X += Piece) { for (double Y = -Far; Y < Far; Y += Piece) { Quad(X, Y, X + Piece, Y + Piece, World::SeaM, FColor(0, 255, 0)); } }
	UProceduralMeshComponent* Mesh = AddMesh(GetRootComponent());
	Mesh->CreateMeshSection(0, Vertices, Triangles, Normals, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
	if (StillLook) { Mesh->SetMaterial(0, StillLook); }
}

TSharedPtr<AOffroadWaters::FShape> AOffroadWaters::MakeRiver(const offroad::Trail& Way, int32 River, int32 From, int32 To, const FVector2D& Middle, bool bFine)
{
	const World& Map = OffroadMap::World();
	const TSharedPtr<FShape> Shape = MakeShared<FShape>();
	const int32 Across = bFine ? 24 : 10, Finer = bFine ? 2 : 1;
	const bool bOnMap = River < static_cast<int32>(Map.Rivers.size());   // le torrent du terrain d'essai est a part
	const auto Direction = [&Way](int32 I)
	{
		const TrailPoint& A = Way[FMath::Max(I - 2, 0)];
		const TrailPoint& B = Way[FMath::Min(I + 2, static_cast<int32>(Way.size()) - 1)];
		return FVector2D(B.X - A.X, B.Y - A.Y).GetSafeNormal();
	};
	// Le bruit de l'eau se repete tous les 64 m : un multiple de 64 en moins ne se voit pas, et garde des nombres petits.
	const double Whole = 64.0 * FMath::RoundToDouble(Way[(From + To) / 2].Bend / 64.0);
	const int32 Rows = (To - From) * Finer + 1, Wide = Across + 1;
	for (int32 J = 0; J < Rows; ++J)
	{
		const int32 I0 = FMath::Min(From + J / Finer, To - 1);
		const double T = static_cast<double>(J) / Finer - (I0 - From);
		const TrailPoint& A = Way[I0];
		const TrailPoint& B = Way[I0 + 1];
		const FVector2D At(FMath::Lerp(A.X, B.X, T), FMath::Lerp(A.Y, B.Y, T)), Flow = FMath::Lerp(Direction(I0), Direction(I0 + 1), T).GetSafeNormal(), Side(-Flow.Y, Flow.X);
		const double Level = FMath::Lerp(A.Z, B.Z, T), Half = FMath::Lerp(A.Half, B.Half, T), White = FMath::Lerp(A.Rock, B.Rock, T), Along = FMath::Lerp(A.Bend, B.Bend, T) - Whole;
		// Plus vite dans les pentes.
		const double Fall = FMath::Clamp((A.Z - B.Z) / FMath::Max(0.5, FVector2D(B.X - A.X, B.Y - A.Y).Size()) * 9.0, 0.0, 2.6);
		for (int32 I = 0; I <= Across; ++I)
		{
			// Des points serres dans le lit, quelques-uns seulement sous les rives, pour la crue.
			const double U = 2.0 * I / Across - 1.0, V = FMath::Abs(U), Off = FMath::Sign(U) * (V < 0.8 ? V / 0.8 * (Half + 0.8) : Half + 0.8 + (V - 0.8) / 0.2 * 4.2);
			const FVector2D P = At + Side * Off;
			const double Here = bOnMap && White > 0.10 ? Map.StreamZ(River, FMath::Lerp(A.S, B.S, T), Off, White) : Level;
			const double Depth = FMath::Clamp(Here - Map.HeightM(P.X, P.Y), 0.0, 2.0), Edge = Off / (Half + 2.0), Inside = 1.0 - offroad::noise::Smooth(0.75, 1.15, FMath::Abs(Off) / Half);
			const double Speed = (0.9 + Fall) * FMath::Max(0.15, 1.0 - Edge * Edge);
			// L'eau blanche n'est pas plate : elle bouillonne, et se gonfle au milieu.
			const double Boil = White * Inside * (0.62 * (offroad::noise::Fbm(P.X / 1.25, P.Y / 1.25, 2) - 0.48) + 0.12 * (1.0 - FMath::Square(Off / Half)));
			Shape->Vertices.Add(FVector((P - Middle) * 100.0, (Here + Boil) * 100.0));
			Shape->UV0.Add(FVector2D(Off, Along));
			Shape->Flow.Add(Flow);
			Shape->Colors.Add(FColor(static_cast<uint8>(Depth * 127.0), static_cast<uint8>(FMath::Min(1.0, Speed / 4.0) * 255.0), static_cast<uint8>(FMath::Clamp(White, 0.0, 1.0) * 255.0), 255));
			if (J + 1 < Rows && I < Across)
			{
				// Side pointe a gauche ou a droite selon le sens : le dessus doit rester visible.
				const int32 K = J * Wide + I, L = K + Wide;
				Shape->Triangles.Append({ K, K + 1, L + 1, K, L + 1, L });
			}
		}
	}
	// La pente de la surface : la lumiere accroche les chutes.
	Shape->Normals.SetNumUninitialized(Shape->Vertices.Num());
	for (int32 J = 0; J < Rows; ++J)
	{
		for (int32 I = 0; I <= Across; ++I)
		{
			const auto V = [&](int32 DI, int32 DJ) -> const FVector& { return Shape->Vertices[FMath::Clamp(J + DJ, 0, Rows - 1) * Wide + FMath::Clamp(I + DI, 0, Across)]; };
			FVector N = FVector::CrossProduct(V(1, 0) - V(-1, 0), V(0, 1) - V(0, -1)).GetSafeNormal();
			Shape->Normals[J * Wide + I] = N.Z < 0.0 ? -N : N;
		}
	}
	return Shape;
}

TSharedPtr<AOffroadWaters::FShape> AOffroadWaters::MakeBisse(const offroad::Trail& Way, int32, int32 From, int32 To, const FVector2D& Middle, bool)
{
	const TSharedPtr<FShape> Shape = MakeShared<FShape>();
	constexpr int32 Across = 4;
	const auto Direction = [&Way](int32 I)
	{
		const TrailPoint& A = Way[FMath::Max(I - 1, 0)];
		const TrailPoint& B = Way[FMath::Min(I + 1, static_cast<int32>(Way.size()) - 1)];
		return FVector2D(B.X - A.X, B.Y - A.Y).GetSafeNormal();
	};
	double Along = 0.0;
	for (int32 J = From; J <= To; ++J)
	{
		const TrailPoint& A = Way[J];
		const FVector2D Flow = Direction(J), Side(-Flow.Y, Flow.X);
		if (J > From) { Along += FVector2D(A.X - Way[J - 1].X, A.Y - Way[J - 1].Y).Size(); }
		for (int32 I = 0; I <= Across; ++I)
		{
			// Un peu plus large que le canal : les bords cachent le reste.
			const double Edge = 2.0 * I / Across - 1.0, Off = Edge * (offroad::Bisse::HalfM + 0.16);
			Shape->Vertices.Add(FVector((FVector2D(A.X, A.Y) + Side * Off - Middle) * 100.0, (A.Z - offroad::Bisse::WaterM) * 100.0));
			Shape->Normals.Add(FVector::UpVector);
			Shape->UV0.Add(FVector2D(Off, Along));
			Shape->Flow.Add(Flow);
			Shape->Colors.Add(FColor(static_cast<uint8>(0.15 * (1.0 - Edge * Edge) * 127.0), static_cast<uint8>(0.25 * (1.0 - 0.7 * Edge * Edge) * 255.0), 0, 255));
			if (J < To && I < Across && A.Mud > 0.5f && Way[J + 1].Mud > 0.5f)
			{
				const int32 K = (J - From) * (Across + 1) + I, L = K + Across + 1;
				Shape->Triangles.Append({ K, K + 1, L + 1, K, L + 1, L });
			}
		}
	}
	return Shape;
}

void AOffroadWaters::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Terrain) { return; }
	const double Rain = Terrain->GetRain(), Water = Terrain->GetWater();
	Rivers->SetRelativeLocation(FVector(0, 0, Terrain->RiverRiseM() * 100.0));
	if (StillLook) { StillLook->SetScalarParameterValue(TEXT("Pluie"), Rain); }
	if (RiverLook)
	{
		const FVector At = Jeep->GetActorLocation();
		const double Deep = Terrain->WaterDepthM(At.X * 0.01, At.Y * 0.01);
		// Le materiau compte les positions modulo 512 m, pour rester net loin du garage.
		const auto Wrap = [](double V) { constexpr double Period = 51200.0; return static_cast<float>(V - Period * FMath::FloorToDouble(V / Period)); };
		RiverLook->SetScalarParameterValue(TEXT("Eau"), Water);
		RiverLook->SetScalarParameterValue(TEXT("Pluie"), Rain);
		RiverLook->SetVectorParameterValue(TEXT("Jeep"), FLinearColor(Wrap(At.X), Wrap(At.Y), FMath::Abs(Jeep->SpeedMs()) + 0.4, Deep > 0.05 ? 1.0f : 0.0f));
	}

	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (!Local || !Local->PlayerCameraManager || !FApp::CanEverRender()) { return; }
	const FVector2D Eye = FVector2D(Local->PlayerCameraManager->GetCameraLocation()) * 0.01;
	int32 Budget = 2;
	for (int32 S = 0; S < Stretches.Num(); ++S)
	{
		const FStretch& Where = Stretches[S];
		const double Away = FVector2D::Distance(Where.Middle, Eye), Seen = Where.bBisse ? BisseNearM : NearM;
		if (Away > Seen * 1.22)
		{
			if (FPiece* Known = Pieces.Find(S); Known && !Known->bWaiting)
			{
				if (Known->Mesh) { Known->Mesh->ClearMeshSection(0); Free.Add(Known->Mesh); }
				Pieces.Remove(S);
			}
			continue;
		}
		FPiece* Known = Pieces.Find(S);
		if (Known ? Known->bWaiting : Away >= Seen) { continue; }
		// De pres, un dessin quatre fois plus fin. L'ancien reste jusqu'a ce que le nouveau soit pret.
		const int32 Fine = !Where.bBisse && Away < FineM * (Known && Known->Fine == 1 ? 1.25 : 1.0) ? 1 : 0;
		if (Budget <= 0 || (Known && Known->Fine == Fine)) { continue; }
		--Budget;
		FPiece& Next = Pieces.FindOrAdd(S);
		Next.bWaiting = true;
		Next.Fine = Fine;
		++Asked;
		TWeakObjectPtr<AOffroadWaters> Self(this);
		// Le trace est copie : l'acteur peut disparaitre avant la fin du calcul.
		const offroad::Trail& Line = Ways[Where.Way];
		UE::Tasks::Launch(UE_SOURCE_LOCATION, [Self, S, Where, Fine, Way = offroad::Trail(Line.begin() + FMath::Max(0, Where.From - 2), Line.begin() + FMath::Min(Where.To + 3, static_cast<int32>(Line.size())))]
		{
			const int32 First = FMath::Min(Where.From, 2);
			TSharedPtr<FShape> Shape = (Where.bBisse ? MakeBisse : MakeRiver)(Way, Where.Way, First, First + Where.To - Where.From, Where.Middle, Fine == 1);
			AsyncTask(ENamedThreads::GameThread, [Self, S, Shape, Middle = Where.Middle, bBisse = Where.bBisse]
			{
				AOffroadWaters* Waters = Self.Get();
				if (!Waters) { return; }
				--Waters->Asked;
				FPiece* Piece = Waters->Pieces.Find(S);
				if (!Piece) { return; }
				Piece->bWaiting = false;
				Piece->bReady = true;
				if (!Piece->Mesh) { Piece->Mesh = Waters->Free.Num() > 0 ? Waters->Free.Pop() : Waters->AddMesh(Waters->Rivers); }
				// La crue souleve les rivieres, pas les bisses.
				Piece->Mesh->AttachToComponent(bBisse ? Waters->GetRootComponent() : ToRawPtr(Waters->Rivers), FAttachmentTransformRules::KeepRelativeTransform);
				Piece->Mesh->SetRelativeLocation(FVector(Middle * 100.0, 0.0));
				if (Shape->Triangles.IsEmpty()) { return; }
				Piece->Mesh->CreateMeshSection(0, Shape->Vertices, Shape->Triangles, Shape->Normals, Shape->UV0, Shape->Flow, TArray<FVector2D>(), TArray<FVector2D>(), Shape->Colors, TArray<FProcMeshTangent>(), false);
				if (Waters->RiverLook) { Piece->Mesh->SetMaterial(0, Waters->RiverLook); }
			});
		}, UE::Tasks::ETaskPriority::BackgroundNormal);
	}
}
