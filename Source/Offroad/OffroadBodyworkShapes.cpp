// Le dessin de la jeep : une Wrangler JK a deux portes et toit dur, sans marque, aux mesures de la jeep simulee.
// Fixes, parce que la conduite et les gestes en dependent : roues a X = +-120 et Y = +-72,5, charniere du capot a (46, 0, 39), phares a (168, +-41, 24),
// feux a Y = +-58, poignees interieures a (14, +-63, 36), chargement du toit pose a Z = 116, objets du coffre a partir de Z = 14.
#include "OffroadBodyworkShapes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "OffroadSheet.h"
#include "OffroadStyle.h"
#include "UObject/StrongObjectPtr.h"

using namespace OffroadSheet;

namespace OffroadBodyworkShapes
{
	namespace
	{
		constexpr float Belt = 41.0f, Sill = -13.0f, Bottom = -20.0f, SideY = 69.0f, BackX = -177.0f, Corner = 4.0f;

		struct FKey
		{
			EPanel Panel; ELook Look; bool bBackGlass = false;
			bool operator==(const FKey& O) const { return Panel == O.Panel && Look == O.Look && bBackGlass == O.bBackGlass; }
			friend uint32 GetTypeHash(const FKey& K) { return static_cast<uint32>(K.Panel) * 64 + static_cast<uint32>(K.Look) * 2 + (K.bBackGlass ? 1 : 0); }
		};
		struct FShop
		{
			TMap<FKey, FOffroadMesh> Made;
			FShop() { Made.Reserve(static_cast<int32>(EPanel::Count) * static_cast<int32>(ELook::Count)); }   // on garde des references : la table ne doit pas demenager
			FOffroadMesh& On(EPanel Panel, ELook Look, bool bBackGlass = false) { return Made.FindOrAdd({ Panel, Look, bBackGlass }); }
		};

		// Le flanc droit : U vers l'avant, V vers le haut, W vers l'exterieur.
		FPlan Flank(float Y = SideY) { return { FVector3f(0, Y, 0) }; }
		// Au-dessus de la ceinture, les vitres penchent vers l'interieur. V se mesure le long de la vitre.
		constexpr float LeanY = 0.106f, LeanZ = 0.99437f;
		FPlan Glasshouse() { return { FVector3f(0, SideY, Belt), FVector3f(1, 0, 0), FVector3f(0, -LeanY, LeanZ), FVector3f(0, LeanZ, LeanY) }; }
		FPlan WindshieldPlan()
		{
			const FVector3f Up = FVector3f(-26.0f, 0, 60.5f).GetSafeNormal();
			return { FVector3f(46, 0, 43.5f), FVector3f(0, 1, 0), Up, FVector3f(Up.Z, 0, -Up.X) };
		}
		FPlan RearGlassPlan()
		{
			const FVector3f Up = FVector3f(6.3f, 0, 59.9f).GetSafeNormal();
			return { FVector3f(BackX, 0, 41.7f), FVector3f(0, 1, 0), Up, FVector3f(-Up.Z, 0, Up.X) };
		}
		FPlan Back(float X = BackX) { return { FVector3f(X, 0, 0), FVector3f(0, 1, 0), FVector3f(0, 0, 1), FVector3f(-1, 0, 0) }; }
		FPlan Front(float X) { return { FVector3f(X, 0, 0), FVector3f(0, 1, 0), FVector3f(0, 0, 1), FVector3f(1, 0, 0) }; }
		FPlan Above(float Z) { return { FVector3f(0, 0, Z), FVector3f(1, 0, 0), FVector3f(0, 1, 0), FVector3f(0, 0, 1) }; }

		// Demi-largeur du capot, et tout ce qui le longe.
		float HoodHalf(float X) { return FMath::Lerp(63.0f, 55.5f, FMath::Clamp((X - 46.0f) / 118.0f, 0.0f, 1.0f)); }

		// La vitre et son joint noir. Hole : le trou de la tole.
		void Pane(FOffroadMesh& Glass, FOffroadMesh& Seal, const FPlan& Plan, const FOutline& Hole, const FOutline& Clear, float W)
		{
			Plate(Glass, Plan, Hole, {}, W - 0.4f, W, 0.0f);
			Plate(Seal, Plan, Hole, { Clear }, W - 1.0f, W + 0.7f, 0.25f, true);
		}

		// Une aile : une tole pliee qui suit un arc au-dessus de la roue. Path : l'arc, en X et Z. Across : la largeur, en Y, et le retrait vers la roue.
		// Slim : la part de largeur gardee a chaque bout.
		void Arch(FOffroadMesh& M, const TArray<FVector2f>& Path, const TArray<FVector2f>& Across, float SlimStart, float SlimEnd, float Drop, float Thick)
		{
			const int32 Rows = Path.Num(), Columns = Across.Num();
			TArray<float> Run;
			float Long = 0.0f;
			for (int32 I = 0; I < Rows; ++I) { Long += I > 0 ? FVector2f::Distance(Path[I], Path[I - 1]) : 0.0f; Run.Add(Long); }
			TArray<FVector3f> Grid;
			FVector3f Middle = FVector3f::ZeroVector;
			for (int32 I = 0; I < Rows; ++I)
			{
				const FVector2f A = (Path[I] - Path[FMath::Max(I - 1, 0)]).GetSafeNormal(), B = (Path[FMath::Min(I + 1, Rows - 1)] - Path[I]).GetSafeNormal();
				const FVector2f Way = (A + B).GetSafeNormal();
				FVector2f Up(-Way.Y, Way.X);
				if (Path[0].X > Path.Last().X) { Up = -Up; }
				const float Part = Run[I] / Long;
				const float Width = FMath::Lerp(SlimStart, 1.0f, FMath::SmoothStep(0.0f, 0.28f, Part)) * FMath::Lerp(SlimEnd, 1.0f, FMath::SmoothStep(0.0f, 0.30f, 1.0f - Part));
				for (const FVector2f& C : Across)
				{
					const float Y = Across[0].X + (C.X - Across[0].X) * Width;
					const FVector2f P = Path[I] + Up * (C.Y - Drop);
					Grid.Add(FVector3f(P.X, Y, P.Y));
				}
				Middle += FVector3f(Path[I].X, Across[0].X, -40.0f) / static_cast<float>(Rows);
			}
			Skin(M, Grid, Rows, Columns, Middle, Thick);
		}

		TArray<FVector2f> FrontArc() { return Bend({ { 172.0f, 0.0f }, { 170.0f, 15.0f, 9.0f }, { 158.0f, 21.8f, 12.0f }, { 97.0f, 21.8f, 14.0f }, { 82.0f, 8.0f, 16.0f }, { 66.5f, -17.0f } }); }
		TArray<FVector2f> RearArc() { return Bend({ { -69.5f, -17.5f }, { -82.0f, 8.0f, 14.0f }, { -96.0f, 22.5f, 12.0f }, { -146.0f, 22.5f, 12.0f }, { -160.0f, 9.0f, 12.0f }, { -171.0f, -10.5f } }); }

		// Une suite de profils poses cote a cote : au tolier de les relier.
		void Strip(FOffroadMesh& M, const TArray<TArray<FVector3f>>& Lines, const FVector3f& Inside, float Thick)
		{
			TArray<FVector3f> Grid;
			for (const TArray<FVector3f>& Line : Lines) { Grid.Append(Line); }
			Skin(M, Grid, Lines.Num(), Lines[0].Num(), Inside, Thick);
		}

		void MakeTub(FShop& S)
		{
			FOffroadMesh Right, Dark;
			// Le flanc, avec l'ouverture de la portiere et le passage de roue.
			Plate(Right, Flank(), { { 64, Belt, 1.5f }, { 38, Belt }, { 38, Sill, 6 }, { -58, Sill, 9 }, { -58, Belt }, { -173, Belt, 0, true }, { -173, -12 }, { -168.5f, -12, 2 }, { -154, 17.5f, 9 }, { -88, 17.5f, 9 }, { -73, Bottom, 2 }, { 64, Bottom, 2 } }, {}, -2.6f, 0.0f, 0.7f);
			Plate(Right, Flank(), { { 63.5f, 40.5f }, { 35, 40.5f }, { 35, -9.6f, 6 }, { -55, -9.6f, 7 }, { -55, 40.5f }, { -172, 40.5f }, { -172, -11.5f }, { -168, -11.5f, 2 }, { -153.5f, 18, 9 }, { -88.5f, 18, 9 }, { -72.5f, -19.5f }, { 63.5f, -19.5f } }, {}, -5.6f, -2.6f, 0.4f);
			// Le coin arriere, arrondi.
			{
				TArray<TArray<FVector3f>> Lines;
				for (const FVector2f& Row : { FVector2f(-12, 0), FVector2f(40.2f, 0), FVector2f(40.8f, 0.25f), FVector2f(41, 0.8f) })
				{
					TArray<FVector3f>& Line = Lines.AddDefaulted_GetRef();
					for (int32 K = 0; K <= 7; ++K) { const float A = UE_HALF_PI * K / 7.0f, R = Corner - Row.Y; Line.Add(FVector3f(-173.0f - R * FMath::Sin(A), 65.0f + R * FMath::Cos(A), Row.X)); }
				}
				Strip(Right, Lines, FVector3f(-160, 55, 15), 2.0f);
			}
			// Charnieres de portiere, moitie caisse, et montant du pare-brise vu de cote.
			for (const float Z : { 29.0f, 1.0f }) { Box(Right, FVector3f(43.5f, 70.0f, Z), FVector3f(8, 2.2f, 4.6f), 0.7f); Lathe(Right, FVector3f(38.6f, 70.4f, Z - 3.6f), FVector3f(0, 0, 1), { { 0, 0 }, { 1.5f, 0 }, { 1.5f, 7.2f }, { 0, 7.2f } }, 12); }
			Plate(Right, Glasshouse(), { { 46.5f, 0.4f, 1 }, { 38.3f, 0.4f }, { 16.2f, 60.9f }, { 21.0f, 61.2f, 1 } }, {}, -4.2f, -0.2f, 0.7f);
			AddBoth(S.On(EPanel::Tub, ELook::Paint), Right);
			// Le joint de portiere, ouvert en bas : pas de jour autour de la vitre.
			FOffroadMesh Seal;
			Plate(Seal, Glasshouse(), { { 39.6f, 0.3f }, { 17.2f, 61.6f }, { -60.0f, 61.6f }, { -60.0f, 0.3f }, { -55.2f, 0.3f }, { -55.2f, 58.2f, 5 }, { 13.6f, 58.2f, 4 }, { 35.2f, 0.3f } }, {}, -5.2f, -3.9f, 0.4f);
			AddBoth(S.On(EPanel::Tub, ELook::Rubber), Seal);

			FOffroadMesh& Paint = S.On(EPanel::Tub, ELook::Paint);
			// Le panneau arriere, autour de la porte.
			Plate(Paint, Back(), { { 65, Belt, 0, true }, { 65, -12 }, { -65, -12, 0, true }, { -65, Belt }, { -46, Belt }, { -46, -7.5f, 4 }, { 46, -7.5f, 4 }, { 46, Belt } }, {}, -3.6f, 0.0f, 0.7f);
			// Le cadre du pare-brise.
			const FOutline Screen = { { -60.5f, 6.5f, 5 }, { 60.5f, 6.5f, 5 }, { 56.0f, 59.5f, 7 }, { -56.0f, 59.5f, 7 } };
			Plate(Paint, WindshieldPlan(), { { -66.3f, 0, 1.5f }, { 66.3f, 0, 1.5f }, { 61.3f, 64.6f, 4 }, { -61.3f, 64.6f, 4 } }, { Screen }, -4.2f, 0.0f, 1.1f, true);
			const FOutline Clear = { { -58.6f, 9.0f, 4 }, { 58.6f, 9.0f, 4 }, { 54.4f, 57.4f, 6 }, { -54.4f, 57.4f, 6 } };
			Pane(S.On(EPanel::Tub, ELook::Windshield), S.On(EPanel::Tub, ELook::Rubber), WindshieldPlan(), Screen, Clear, -1.4f);

			FOffroadMesh& Black = S.On(EPanel::Tub, ELook::Plastic);
			// L'auvent, ses fentes et les essuie-glaces.
			Box(Black, FVector3f(42.2f, 0, 40.7f), FVector3f(8.6f, 131, 4.0f), 1.0f);
			for (const float Y : { 7.0f, -47.0f })
			{
				const FPlan P = WindshieldPlan();
				Tube(Black, { FVector3f(47.5f, Y, 44.5f), P.At(Y + 6, 6.0f, 1.6f), P.At(Y + 44, 11.5f, 1.4f) }, 0.55f, 8);
				Tube(Black, { P.At(Y + 6, 9.8f, 0.7f), P.At(Y + 48, 11.2f, 0.7f) }, 0.5f, 6);
			}
			// Bas de caisse, reservoir, cadre et protections.
			FOffroadMesh& Under = S.On(EPanel::Tub, ELook::Liner);
			for (const float Side : { -1.0f, 1.0f })
			{
				Box(Under, FVector3f(-52, Side * 50, -21.5f), FVector3f(238, 7, 9), 1.0f);
				Box(Under, FVector3f(116, Side * 37, -20.5f), FVector3f(108, 7, 9), 1.0f);
				Box(Under, FVector3f(64, Side * 43.5f, -21), FVector3f(8, 20, 9), 1.0f);
				Box(Under, FVector3f(62.5f, Side * 55, 3), FVector3f(3, 27, 45));                 // le bout de la caisse, derriere la roue
				Box(Under, FVector3f(-172, Side * 53, 4), FVector3f(5, 20, 30));                  // derriere les feux
			}
			for (const float X : { -168.0f, -100.0f, 20.0f }) { Box(Under, FVector3f(X, 0, -21), FVector3f(9, 98, 7), 1.0f); }
			Box(Under, FVector3f(0, 0, -23.5f), FVector3f(24, 70, 11), 3.0f);
			// Le compartiment moteur.
			Box(Under, FVector3f(46.5f, 0, 24), FVector3f(3, 122, 29));
			Box(Under, FVector3f(60.5f, 0, -4), FVector3f(3, 128, 27));
			Box(Under, FVector3f(55, 0, 8.5f), FVector3f(18, 122, 2));
			Box(Under, FVector3f(158, 0, 15), FVector3f(3, 102, 42));
			for (const float Side : { -1.0f, 1.0f })
			{
				TArray<TArray<FVector3f>> Lines;
				for (const float X : { 47.0f, 80.0f, 120.0f, 163.0f }) { Lines.Add({ FVector3f(X, Side * (HoodHalf(X) - 4.0f), 5), FVector3f(X, Side * (HoodHalf(X) - 4.0f), 36), FVector3f(X, Side * (HoodHalf(X) - 1.6f), 36.5f) }); }
				Strip(Under, Lines, FVector3f(105, 0, 20), 0.8f);
			}
			Box(Black, FVector3f(63, 45, 24), FVector3f(17, 14, 16), 1.0f);                        // batterie
			Box(Black, FVector3f(63, -40, 24), FVector3f(20, 22, 14), 2.0f);                       // filtre a air
			// Le bouchon d'essence, l'antenne et les feux.
			Lathe(Black, FVector3f(-160, -SideY + 0.4f, 33.0f), FVector3f(0, -1, 0), { { 6.4f, 0 }, { 6.4f, 1.0f }, { 5.8f, 1.5f }, { 4.6f, 1.1f }, { 0, 1.1f } });
			Tube(Black, { FVector3f(57, 67.5f, 40), FVector3f(57, 67.5f, 45) }, 1.2f, 10);
			Tube(Black, { FVector3f(57, 67.5f, 45), FVector3f(50, 67.5f, 122) }, 0.28f, 6);
			for (const float Side : { -1.0f, 1.0f })
			{
				Plate(Black, Back(), Oblong(Side * 56.5f, 24.5f, 13.5f, 26, 2.4f), {}, -0.2f, 3.4f, 1.0f);
				Plate(S.On(EPanel::Tub, ELook::TailLens), Back(), Oblong(Side * 56.5f, 30.0f, 11.3f, 12.6f, 1.6f), {}, 3.0f, 5.0f, 0.9f);
				Plate(S.On(EPanel::Tub, ELook::ReverseLens), Back(), Oblong(Side * 56.5f, 20.0f, 11.3f, 6.2f, 1.4f), {}, 3.0f, 4.8f, 0.8f);
				Plate(S.On(EPanel::Tub, ELook::Amber), Back(), Oblong(Side * 56.5f, 14.6f, 11.3f, 3.6f, 1.2f), {}, 3.0f, 4.7f, 0.7f);
			}
			// Les passages de roue arriere, noirs.
			FOffroadMesh Liner;
			const TArray<FVector2f> Arc = Bend({ { -71.5f, -20 }, { -87.0f, 17.0f, 10 }, { -155.0f, 17.0f, 10 }, { -170, -14 } });
			Arch(Liner, Arc, { { 54.5f, 0 }, { 62, 0 }, { 68.4f, 0 } }, 1, 1, -0.4f, 0.8f);
			Plate(Liner, Flank(55.2f), { { -71.5f, -20 }, { -87.0f, 17.0f, 10 }, { -155.0f, 17.0f, 10 }, { -170, -14 } }, {}, -1.0f, 0.0f, 0.0f);
			AddBoth(Under, Liner);
		}

		void MakeHood(FShop& S)
		{
			FOffroadMesh& Paint = S.On(EPanel::Hood, ELook::Paint);
			TArray<TArray<FVector3f>> Lines;
			TArray<float> Along = { 46.8f, 47.2f, 48.0f, 56, 66, 76, 84, 90, 96, 102, 110, 120, 130, 140, 148, 153, 157, 160, 162, 163.2f, 163.9f, 164.2f };
			for (const float X : Along)
			{
				const float H = HoodHalf(X), Flat = FMath::Lerp(40.9f, 38.9f, (X - 46.0f) / 118.0f);
				const float Nose = X > 158.0f ? 6.4f - FMath::Sqrt(FMath::Max(0.0f, 41.0f - FMath::Square(X - 158.0f))) : X < 48.0f ? (48.0f - X) * (48.0f - X) * 0.5f : 0.0f;
				// Le bossage central, a peine marque, s'efface avant la calandre.
				const float Bulge = 1.5f * FMath::SmoothStep(0.0f, 1.0f, (152.0f - X) / 14.0f);
				TArray<FVector2f> Half = Bend({ { H, 21.9f }, { H - 0.6f, Flat - Nose, 4.2f }, { H * 0.60f, Flat - Nose + 0.55f } }, 7);
				Half.RemoveAt(Half.Num() - 1);
				for (const float Y : { 0.86f, 0.74f, 0.66f, 0.62f, 0.60f, 0.58f, 0.56f, 0.54f, 0.50f, 0.40f, 0.25f, 0.10f })
				{
					Half.Add(FVector2f(H * Y, Flat - Nose + 1.1f * (1.0f - Y * Y) + Bulge * FMath::SmoothStep(0.0f, 1.0f, (0.65f - Y) / 0.12f)));
				}
				TArray<FVector3f>& Line = Lines.AddDefaulted_GetRef();
				for (const FVector2f& P : Half) { Line.Add(FVector3f(X, P.X, P.Y)); }
				Line.Add(FVector3f(X, 0, Flat - Nose + 1.1f + Bulge));
				for (int32 I = Half.Num() - 1; I >= 0; --I) { Line.Add(FVector3f(X, -Half[I].X, Half[I].Y)); }
			}
			Strip(Paint, Lines, FVector3f(105, 0, 20), 0.9f);
			// Les renforts, visibles capot ouvert.
			for (const float Side : { -1.0f, 1.0f }) { Box(Paint, FVector3f(104, Side * 22, 38.2f), FVector3f(98, 5, 2.4f), 0.8f, FRotator3f(-1.0f, Side * 9.0f, 0)); }
			for (const float X : { 58.0f, 150.0f }) { Box(Paint, FVector3f(X, 0, 37.8f), FVector3f(5, 90, 2.0f), 0.8f); }
			// Charnieres du capot et attaches en caoutchouc.
			for (const float Side : { -1.0f, 1.0f }) { Box(Paint, FVector3f(51, Side * 46, 41.6f), FVector3f(11, 5, 1.6f), 0.6f); }
			FOffroadMesh& Black = S.On(EPanel::Hood, ELook::Rubber);
			for (const float Side : { -1.0f, 1.0f })
			{
				const float Y = Side * (HoodHalf(146) + 0.8f);
				Box(Black, FVector3f(146, Y, 34.0f), FVector3f(5.5f, 2.0f, 5.5f), 0.8f);
				Box(Black, FVector3f(146, Y + Side * 0.7f, 30.0f), FVector3f(3.2f, 1.6f, 8.0f), 0.6f);
				Lathe(Black, FVector3f(60, Side * 25, 40.5f), FVector3f(0, 0, 1), { { 0, 0 }, { 1.7f, 0 }, { 1.7f, 3.0f }, { 1.2f, 3.4f }, { 0, 3.4f } }, 14);
			}
		}

		void MakeGrille(FShop& S)
		{
			FPlan P = Front(168.0f);
			P.V = FVector3f(-0.045f, 0, 1).GetSafeNormal();
			P.W = FVector3f(P.V.Z, 0, -P.V.X);
			TArray<FOutline> Holes;
			for (int32 I = 0; I < 7; ++I) { Holes.Add(Oblong(-23.4f + 7.8f * I, 20.2f, 4.7f, 27.0f, 2.2f)); }
			for (const float Side : { -1.0f, 1.0f }) { Holes.Add(Circle(Side * 41.0f, 24.0f, 10.0f, 40)); Holes.Add(Circle(Side * 43.0f, 6.0f, 4.4f, 24)); }
			Plate(S.On(EPanel::Grille, ELook::Paint), P, { { -55.8f, 36.6f, 6 }, { 55.8f, 36.6f, 6 }, { 55.8f, 14, 8 }, { 50.5f, -4.5f, 5 }, { -50.5f, -4.5f, 5 }, { -55.8f, 14, 8 } }, Holes, -4.0f, 0.0f, 0.9f);

			FOffroadMesh& Black = S.On(EPanel::Grille, ELook::Plastic);
			// Le grillage derriere les fentes.
			for (int32 I = 0; I < 9; ++I) { Box(Black, FVector3f(162.0f, 0, 8.0f + 3.1f * I), FVector3f(0.7f, 54, 0.7f)); }
			for (int32 I = 0; I < 17; ++I) { Box(Black, FVector3f(162.3f, -26.0f + 3.25f * I, 20), FVector3f(0.7f, 0.6f, 28)); }
			for (const float Side : { -1.0f, 1.0f })
			{
				const FVector3f At(163.0f, Side * 41.0f, 24.0f), Way(1, 0, 0);
				// La cuve, l'ampoule derriere son cache, le cercle, puis le verre bombe.
				Lathe(S.On(EPanel::Grille, ELook::HeadLens), At, Way, { { 9.6f, 3.6f }, { 8.6f, 1.9f }, { 6.6f, 0.4f }, { 3.6f, -0.5f }, { 0, -0.6f } }, 40);
				Lathe(S.On(EPanel::Grille, ELook::Chrome), At, Way, { { 0, -0.6f }, { 2.3f, -0.6f }, { 2.3f, 1.6f }, { 1.7f, 2.4f }, { 0, 2.7f } }, 20);
				Lathe(S.On(EPanel::Grille, ELook::Chrome), At, Way, { { 10.1f, 2.4f }, { 10.1f, 4.8f }, { 9.7f, 5.3f }, { 9.2f, 5.0f }, { 9.2f, 3.0f } }, 40);
				Lathe(S.On(EPanel::Grille, ELook::Window), At, Way, { { 9.4f, 4.4f }, { 8.2f, 5.4f }, { 5.5f, 6.2f }, { 2.6f, 6.6f }, { 0, 6.7f } }, 40);
				Lathe(S.On(EPanel::Grille, ELook::Amber), FVector3f(164.6f, Side * 43.0f, 6.0f), Way, { { 4.3f, 0 }, { 4.3f, 2.4f }, { 3.4f, 3.5f }, { 1.6f, 4.0f }, { 0, 4.1f } }, 24);
				Box(Black, FVector3f(161.5f, Side * 41, 21), FVector3f(1.0f, 27, 32));
			}
		}

		void MakeFenders(FShop& S)
		{
			const TArray<FVector2f> Across = Bend({ { 67.0f, -0.9f }, { 69.0f, 0.0f, 1.0f }, { 85.6f, 0.0f, 3.2f }, { 86.6f, -6.0f, 0.8f }, { 85.2f, -6.4f } });
			FOffroadMesh Front, FrontDark, Rear;
			Arch(Front, FrontArc(), Across, 0.78f, 0.50f, 0.0f, 0.7f);
			// Entre l'aile et le capot, un peu plus bas : la marche se voit.
			{
				const TArray<FVector2f> Arc = FrontArc();
				TArray<FVector3f> Grid;
				for (int32 I = 0; I < Arc.Num(); ++I) { for (int32 K = 0; K < 3; ++K) { const float X = Arc[I].X - 0.4f; Grid.Add(FVector3f(X, FMath::Lerp(HoodHalf(X) + 0.5f, 68.6f, 0.5f * K), Arc[I].Y - 1.0f)); } }
				Skin(Front, Grid, Arc.Num(), 3, FVector3f(120, 60, -30), 0.7f);
			}
			Arch(FrontDark, FrontArc(), { { 52, 0 }, { 68, 0 }, { 84.6f, 0 } }, 0.9f, 0.6f, 2.0f, 0.8f);
			Plate(FrontDark, Flank(52.0f), { { 66, 3 }, { 161, 3 }, { 161, 19.5f, 6 }, { 90, 19.5f, 10 }, { 66, 6 } }, {}, -0.8f, 0.0f, 0.0f);
			// La tole entre le bas du capot et l'arriere de l'aile : elle fait partie de la caisse.
			FOffroadMesh Cowl;
			Plate(Cowl, Flank(66.5f), { { 64.4f, 40.2f, 1 }, { 64.4f, -16.0f }, { 68.0f, -15.0f }, { 82.0f, 7.5f, 16 }, { 98.0f, 21.4f, 10 }, { 108.0f, 21.6f }, { 72.0f, 40.2f, 2 } }, {}, -1.2f, 0.0f, 0.5f);
			AddBoth(S.On(EPanel::Tub, ELook::Paint), Cowl);
			Arch(Rear, RearArc(), Bend({ { 68.4f, 0.0f }, { 85.6f, 0.0f, 3.2f }, { 86.6f, -6.0f, 0.8f }, { 85.2f, -6.4f } }), 0.42f, 0.62f, 0.0f, 0.7f);
			S.On(EPanel::FenderFrontRight, ELook::Paint) = Front;
			S.On(EPanel::FenderFrontLeft, ELook::Paint) = Mirrored(Front);
			S.On(EPanel::FenderFrontRight, ELook::Liner) = FrontDark;
			S.On(EPanel::FenderFrontLeft, ELook::Liner) = Mirrored(FrontDark);
			S.On(EPanel::FenderRearRight, ELook::Paint) = Rear;
			S.On(EPanel::FenderRearLeft, ELook::Paint) = Mirrored(Rear);
		}

		void MakeDoor(FShop& S)
		{
			TMap<ELook, FOffroadMesh> Right;
			Right.Reserve(static_cast<int32>(ELook::Count));
			const auto On = [&Right](ELook Look) -> FOffroadMesh& { return Right.FindOrAdd(Look); };
			Plate(On(ELook::Paint), Flank(), { { 37.4f, 40.8f }, { 37.4f, -12.4f, 5.4f }, { -57.4f, -12.4f, 8.4f }, { -57.4f, 40.8f } }, {}, -2.5f, 0.0f, 0.8f);
			Plate(On(ELook::Paint), Flank(), { { 34.4f, 40.6f }, { 34.4f, -9.0f, 5.5f }, { -54.4f, -9.0f, 6.5f }, { -54.4f, 40.6f } }, {}, -5.2f, -2.5f, 0.0f);
			// Le cadre de la vitre.
			const FOutline Window = { { 30.8f, 5.6f, 2.5f }, { 12.4f, 55.8f, 3.5f }, { -52.8f, 55.8f, 4.5f }, { -52.8f, 5.6f, 2.5f } };
			const FOutline Clear = { { 28.8f, 7.0f, 2.0f }, { 11.4f, 54.4f, 3.0f }, { -51.4f, 54.4f, 4.0f }, { -51.4f, 7.0f, 2.0f } };
			Plate(On(ELook::Paint), Glasshouse(), { { 37.2f, 0.5f }, { 15.2f, 60.3f, 3 }, { -57.4f, 60.3f, 4 }, { -57.4f, 0.5f } }, { Window }, -3.8f, 0.0f, 0.9f, true);
			Pane(On(ELook::Window), On(ELook::Rubber), Glasshouse(), Window, Clear, -1.5f);
			Box(On(ELook::Rubber), FVector3f(-10, 67.6f, 41.2f), FVector3f(94.4f, 4.0f, 1.3f), 0.5f);
			// Dehors : poignee, serrure, charnieres, retroviseur.
			Plate(On(ELook::Plastic), Flank(), Oblong(-46.5f, 30.5f, 17, 6.4f, 2.4f), {}, -0.1f, 0.5f, 0.3f);
			Box(On(ELook::Plastic), FVector3f(-46.5f, 71.0f, 31.0f), FVector3f(14.5f, 1.8f, 2.6f), 0.8f);
			Lathe(On(ELook::Chrome), FVector3f(-46.5f, 69.2f, 24.6f), FVector3f(0, 1, 0), { { 1.3f, 0 }, { 1.3f, 0.6f }, { 0, 0.7f } }, 14);
			for (const float Z : { 29.0f, 1.0f }) { Box(On(ELook::Paint), FVector3f(31.0f, 70.0f, Z), FVector3f(13, 2.2f, 4.6f), 0.7f); }
			Box(On(ELook::Plastic), FVector3f(31.5f, 73.0f, 45.5f), FVector3f(6, 12, 5), 1.6f, FRotator3f(0, 0, 0));
			Box(On(ELook::Plastic), FVector3f(31.5f, 84.0f, 53.5f), FVector3f(9.5f, 20.5f, 15.5f), 3.2f);
			Box(On(ELook::Chrome), FVector3f(26.6f, 84.0f, 53.5f), FVector3f(0.5f, 17.5f, 12.5f), 0.2f);
			// Dedans : une garniture simple, l'accoudoir, la poignee qu'on regarde pour descendre.
			Plate(On(ELook::Plastic), Flank(63.7f), { { 33.4f, 40.6f, 1.5f }, { 33.4f, -8.0f, 5 }, { -53.4f, -8.0f, 6 }, { -53.4f, 40.6f, 1.5f } }, {}, -1.4f, 0.0f, 0.0f, false);
			Box(On(ELook::Trim), FVector3f(-14, 60.6f, 20.0f), FVector3f(44, 5.0f, 4.6f), 1.8f);
			Box(On(ELook::Trim), FVector3f(-6, 61.8f, 30.0f), FVector3f(70, 1.4f, 13.0f), 0.6f);
			Box(On(ELook::Chrome), FVector3f(14, 60.6f, 36.0f), FVector3f(13.5f, 1.4f, 2.8f), 0.6f);
			Box(On(ELook::Plastic), FVector3f(19.6f, 61.5f, 36.0f), FVector3f(3.0f, 3.0f, 3.4f), 0.6f);
			for (const TPair<ELook, FOffroadMesh>& One : Right) { S.On(EPanel::DoorRight, One.Key) = One.Value; S.On(EPanel::DoorLeft, One.Key) = Mirrored(One.Value); }
		}

		void MakeTailgate(FShop& S)
		{
			FOffroadMesh& Paint = S.On(EPanel::Tailgate, ELook::Paint);
			Plate(Paint, Back(), { { 45.4f, 40.8f }, { 45.4f, -6.9f, 3.5f }, { -45.4f, -6.9f, 3.5f }, { -45.4f, 40.8f } }, {}, -2.7f, 0.0f, 0.8f);
			Plate(Paint, Back(), Oblong(0, 17, 74, 34, 5), {}, -0.2f, 0.9f, 0.9f);
			for (const float Z : { 30.0f, 3.0f }) { Box(Paint, FVector3f(-178.4f, 42.5f, Z), FVector3f(2.4f, 17, 5), 0.8f); Lathe(Paint, FVector3f(-178.8f, 46.0f, Z - 3.8f), FVector3f(0, 0, 1), { { 0, 0 }, { 1.6f, 0 }, { 1.6f, 7.6f }, { 0, 7.6f } }, 12); }
			FOffroadMesh& Black = S.On(EPanel::Tailgate, ELook::Plastic);
			Box(Black, FVector3f(-178.2f, -39.5f, 31.5f), FVector3f(2.4f, 9.5f, 5.0f), 1.0f);
			Plate(Black, Back(), { { 44, 39.5f }, { 44, -5.5f }, { -44, -5.5f }, { -44, 39.5f } }, {}, -3.2f, -2.72f, 0.0f);
			// Le support de la roue de secours et le troisieme feu.
			Box(Black, FVector3f(-180.2f, 0, 33), FVector3f(5, 24, 24), 1.5f);
			for (const float Side : { -1.0f, 1.0f }) { Box(Black, FVector3f(-179.0f, Side * 17, 24), FVector3f(3, 5, 34), 1.0f, FRotator3f(0, 0, Side * 28.0f)); }
			Box(Black, FVector3f(-180.4f, 0, 58), FVector3f(2.6f, 5, 34), 0.9f);
			Box(Black, FVector3f(-181.0f, 0, 76.0f), FVector3f(5.0f, 17, 5.4f), 1.4f);
			Plate(S.On(EPanel::Tailgate, ELook::TailLens), Back(-183.2f), Oblong(0, 76.0f, 14.5f, 3.4f, 0.9f), {}, 0.0f, 0.9f, 0.4f);
		}

		void MakeRoof(FShop& S)
		{
			FOffroadMesh& Paint = S.On(EPanel::Roof, ELook::Paint);
			struct FStation { float X, Drop, Narrow; };
			const FStation Stations[] = { { 23.6f, 5.6f, 0 }, { 23.3f, 3.4f, 0 }, { 22.4f, 1.7f, 0 }, { 20.6f, 0.6f, 0 }, { 17, 0, 0 }, { 0, 0, 0 }, { -30, 0, 0 }, { -60, 0, 0 }, { -100, 0, 0 }, { -140, 0, 0 }, { -163, 0, 0 },
				{ -166.7f, 0.3f, 0 }, { -168.4f, 0.9f, 0.4f }, { -169.7f, 2.0f, 1.3f }, { -170.4f, 3.4f, 2.4f }, { -170.7f, 5.4f, 4.0f } };
			// Le tour du toit, vu de l'arriere, avec sa goutte d'eau.
			const auto Section = [](float Shrink, float Lower) { return Bend({ { 62.5f - Shrink, 101.6f }, { 61.9f - Shrink, 107.9f - Lower, 5.0f }, { 38, 108.7f - Lower }, { 0, 109.2f - Lower }, { -38, 108.7f - Lower }, { -61.9f + Shrink, 107.9f - Lower, 5.0f }, { -62.5f + Shrink, 101.6f } }, 7); };
			TArray<TArray<FVector3f>> Lines, Lining;
			for (const FStation& T : Stations)
			{
				TArray<FVector3f>& Line = Lines.AddDefaulted_GetRef();
				for (const FVector2f& P : Section(T.Narrow, 0.0f)) { Line.Add(FVector3f(T.X, P.X, 101.6f + (P.Y - 101.6f) * (1.0f - T.Drop / 7.6f))); }
			}
			Strip(Paint, Lines, FVector3f(-70, 0, 80), 1.0f);
			for (const float X : { 20.0f, -40.0f, -100.0f, -168.0f }) { TArray<FVector3f>& Line = Lining.AddDefaulted_GetRef(); for (const FVector2f& P : Section(1.4f, 1.8f)) { Line.Add(FVector3f(X, P.X, P.Y)); } }
			Strip(S.On(EPanel::Roof, ELook::Cloth), Lining, FVector3f(-70, 0, 150), 0.0f);
			// Les cotes et leurs grandes vitres fumees.
			FOffroadMesh Side, Glass, Seal;
			const FOutline Hole = { { -65.0f, 7.0f, 5 }, { -65.0f, 55.0f, 6 }, { -157.5f, 55.0f, 6 }, { -162.5f, 7.0f, 5 } };
			const FOutline Over = { { -63.5f, 5.5f, 6 }, { -63.5f, 56.5f, 7 }, { -158.9f, 56.5f, 7 }, { -164.1f, 5.5f, 6 } };
			const FOutline Clear = { { -67.0f, 9.0f, 4 }, { -67.0f, 53.0f, 5 }, { -155.6f, 53.0f, 5 }, { -160.3f, 9.0f, 4 } };
			Plate(Side, Glasshouse(), { { -58.6f, 0.6f }, { -58.6f, 61.0f }, { -166.7f, 61.0f, 0, true }, { -173.0f, 0.6f } }, { Hole }, -3.4f, 0.0f, 0.7f);
			Plate(Glass, Glasshouse(), Over, {}, 0.1f, 0.6f, 0.2f);
			Plate(Seal, Glasshouse(), Over, { Clear }, 0.0f, 0.14f, 0.0f);
			// L'angle arriere.
			{
				TArray<TArray<FVector3f>> Rows;
				for (int32 I = 0; I <= 6; ++I)
				{
					const float T = I / 6.0f;
					TArray<FVector3f>& Row = Rows.AddDefaulted_GetRef();
					for (int32 K = 0; K <= 7; ++K) { const float A = UE_HALF_PI * K / 7.0f; Row.Add(FVector3f(-173.0f + 6.3f * T - Corner * FMath::Sin(A), 65.0f - 6.45f * T + Corner * FMath::Cos(A), 41.6f + 60.2f * T)); }
				}
				Strip(Side, Rows, FVector3f(-150, 40, 70), 2.0f);
			}
			AddBoth(Paint, Side);
			AddBoth(S.On(EPanel::Roof, ELook::Privacy), Glass);
			AddBoth(S.On(EPanel::Roof, ELook::Plastic), Seal);
			// L'arriere, avec la vitre qui se leve.
			const FPlan P = RearGlassPlan();
			Plate(Paint, P, { { 65.0f, 0.0f, 0, true }, { 58.6f, 60.3f }, { -58.6f, 60.3f, 0, true }, { -65.0f, 0.0f } }, { { { 53.5f, 4.5f, 5 }, { 49.5f, 55.0f, 6 }, { -49.5f, 55.0f, 6 }, { -53.5f, 4.5f, 5 } } }, -3.0f, 0.0f, 0.0f);
			const FOutline Lift = { { 56.5f, 1.5f, 6 }, { 52.0f, 57.6f, 7 }, { -52.0f, 57.6f, 7 }, { -56.5f, 1.5f, 6 } };
			Plate(S.On(EPanel::Roof, ELook::Privacy, true), P, Lift, {}, 0.2f, 0.8f, 0.25f);
			Plate(S.On(EPanel::Roof, ELook::Plastic, true), P, Lift, { { { 51.0f, 7.0f, 4 }, { 47.2f, 52.5f, 5 }, { -47.2f, 52.5f, 5 }, { -51.0f, 7.0f, 4 } } }, 0.05f, 0.24f, 0.0f);
			for (const float Y : { -34.0f, 34.0f }) { Box(S.On(EPanel::Roof, ELook::Plastic, true), P.At(Y, 58.0f, 1.0f), FVector3f(2.0f, 7, 5), 0.7f); }
			// Les joints des panneaux de toit, la goutte d'eau, et deux barres simples pour attacher les objets.
			FOffroadMesh& Black = S.On(EPanel::Roof, ELook::Rubber);
			Tube(Black, { FVector3f(-24, -57, 107.95f), FVector3f(-24, -38, 108.6f), FVector3f(-24, 0, 109.1f), FVector3f(-24, 38, 108.6f), FVector3f(-24, 57, 107.95f) }, 0.4f, 6);
			Tube(Black, { FVector3f(-24, 0, 109.1f), FVector3f(20, 0, 109.0f) }, 0.4f, 6);
			for (const float Way : { -1.0f, 1.0f })
			{
				Box(Black, FVector3f(-20, Way * 62.7f, 101.3f), FVector3f(82, 1.0f, 0.9f), 0.3f);
				FOffroadMesh& Bars = S.On(EPanel::Roof, ELook::Plastic);
				Box(Bars, FVector3f(-42, Way * 46, 114.6f), FVector3f(172, 4.2f, 2.8f), 1.2f);
				for (const float X : { 12.0f, -42.0f, -98.0f }) { Box(Bars, FVector3f(X, Way * 46, 111.0f), FVector3f(9, 5, 6.0f), 1.2f); }
			}
		}

		void MakeBumpers(FShop& S)
		{
			FOffroadMesh& Front = S.On(EPanel::BumperFront, ELook::Plastic);
			Plate(Front, Above(-2.5f), { { 166, -66 }, { 166, 66 }, { 169, 81, 3 }, { 176.5f, 81.5f, 5 }, { 186, 55, 14 }, { 186, -55, 14 }, { 176.5f, -81.5f, 5 }, { 169, -81, 3 } }, {}, -16.5f, 0.0f, 2.6f, true);
			Plate(S.On(EPanel::BumperFront, ELook::Trim), OffroadBodyworkShapes::Front(185.4f), Oblong(0, -11.4f, 50, 8.0f, 2.5f), {}, -0.5f, 1.4f, 0.8f);
			Box(Front, FVector3f(166, 0, -5), FVector3f(9, 100, 5), 1.0f);
			for (const float Side : { -1.0f, 1.0f })
			{
				const FVector3f At(184.4f, Side * 40.0f, -10.8f);
				Lathe(S.On(EPanel::BumperFront, ELook::Trim), At, FVector3f(1, 0, 0), { { 6.4f, 0 }, { 6.4f, 2.0f }, { 5.8f, 2.6f }, { 5.0f, 2.2f }, { 4.8f, 1.2f } }, 28);
				Lathe(S.On(EPanel::BumperFront, ELook::Chrome), At, FVector3f(1, 0, 0), { { 4.9f, 1.6f }, { 3.4f, 0.7f }, { 0, 0.4f } }, 28);
				Lathe(S.On(EPanel::BumperFront, ELook::Window), At, FVector3f(1, 0, 0), { { 4.9f, 1.7f }, { 2.6f, 2.5f }, { 0, 2.7f } }, 28);
				// Les crochets de remorquage.
				TArray<FVector3f> Hook;
				for (int32 K = 0; K <= 10; ++K) { const float A = UE_PI * (1.0f - K / 10.0f); Hook.Add(FVector3f(179.0f + 5.4f * FMath::Cos(A), Side * 27.0f, -3.5f + 6.2f * FMath::Sin(A))); }
				Tube(S.On(EPanel::BumperFront, ELook::Metal), Hook, 1.1f, 10);
			}
			FOffroadMesh& Rear = S.On(EPanel::BumperRear, ELook::Plastic);
			Plate(Rear, Above(-9.5f), { { -174, -64 }, { -174, 64 }, { -172.5f, 80, 3 }, { -180, 81, 5 }, { -190, 66, 12 }, { -190, -66, 12 }, { -180, -81, 5 }, { -172.5f, -80, 3 } }, {}, -13.0f, 0.0f, 2.4f, true);
			for (const float Side : { -1.0f, 1.0f }) { Plate(S.On(EPanel::BumperRear, ELook::TailLens), Back(-189.6f), Oblong(Side * 52, -16.0f, 9, 4.0f, 1.0f), {}, -0.4f, 0.8f, 0.4f); }
		}

		void MakeInside(FShop& S)
		{
			FOffroadMesh& Carpet = S.On(EPanel::Inside, ELook::Liner);
			FOffroadMesh& Black = S.On(EPanel::Inside, ELook::Plastic);
			FOffroadMesh& Trim = S.On(EPanel::Inside, ELook::Trim);
			FOffroadMesh& Cloth = S.On(EPanel::Inside, ELook::Cloth);
			// Planchers : devant, sous la banquette, puis le coffre, ou se posent les objets.
			Box(Carpet, FVector3f(-20, 0, -15.5f), FVector3f(166, 127, 3));
			Box(Carpet, FVector3f(-139, 0, 12.0f), FVector3f(70, 110, 2.6f));
			Box(Carpet, FVector3f(-104, 0, -1), FVector3f(2, 126, 28));
			for (const float Side : { -1.0f, 1.0f }) { Box(Black, FVector3f(-116, Side * 62.6f, 31.5f), FVector3f(112, 2.0f, 19)); Box(Black, FVector3f(-116, Side * 60.5f, 23.5f), FVector3f(112, 10.0f, 2.0f), 0.8f); }
			Box(Carpet, FVector3f(6, 0, -5), FVector3f(110, 25, 20), 4.0f);                          // tunnel
			Box(Trim, FVector3f(-34, 0, 10), FVector3f(44, 19, 22), 2.5f);                           // console

			// Le tableau de bord, droit.
			Box(Black, FVector3f(37, 0, 37.0f), FVector3f(16, 124, 15), 2.2f);
			Box(Black, FVector3f(38.5f, 0, 25.0f), FVector3f(13, 122, 12), 2.2f);
			Box(Trim, FVector3f(29.2f, 0, 36.5f), FVector3f(1.6f, 34, 13), 0.7f);                    // la partie centrale
			Box(Trim, FVector3f(33.5f, 0, 20), FVector3f(14, 26, 22), 2.0f);
			Box(Black, FVector3f(28.2f, 0, 34.0f), FVector3f(1.6f, 18.5f, 6.0f), 0.5f);              // radio
			Box(S.On(EPanel::Inside, ELook::Dial), FVector3f(27.35f, 0, 34.8f), FVector3f(0.3f, 10.5f, 2.2f));
			for (const float Y : { -6.6f, 6.6f }) { Lathe(Black, FVector3f(27.6f, Y * 1.18f, 32.2f), FVector3f(-1, 0, 0), { { 1.1f, 0 }, { 1.0f, 1.2f }, { 0, 1.3f } }, 14); }
			for (const float Y : { -7.0f, 0.0f, 7.0f }) { Lathe(Black, FVector3f(26.6f, Y, 23.5f), FVector3f(-1, 0, 0), { { 2.4f, 0 }, { 2.1f, 1.7f }, { 0, 1.9f } }, 20); }
			for (const float Y : { -55.0f, -11.0f, 11.0f, 55.0f })                                   // aerateurs ronds
			{
				const FVector3f At(29.4f, Y, 40.2f);
				Lathe(Trim, At, FVector3f(-1, 0, 0), { { 4.2f, -0.4f }, { 4.2f, 1.2f }, { 3.7f, 1.7f }, { 3.2f, 1.1f }, { 3.2f, 0.2f } }, 24);
				Lathe(Carpet, At, FVector3f(-1, 0, 0), { { 3.3f, 0.5f }, { 0, 0.5f } }, 24);
				for (const float Up : { -1.5f, 0.0f, 1.5f }) { Box(Black, At + FVector3f(-0.9f, 0, Up), FVector3f(0.5f, 6.0f, 0.5f)); }
			}
			Box(Trim, FVector3f(28.8f, 34, 31), FVector3f(1.0f, 34, 10.5f), 0.5f);                   // boite a gants
			Box(Black, FVector3f(28.0f, 34, 34.4f), FVector3f(1.0f, 7, 1.6f), 0.4f);
			Tube(Black, { FVector3f(29, 23, 42.5f), FVector3f(26.4f, 24.5f, 42.5f), FVector3f(26.4f, 43.5f, 42.5f), FVector3f(29, 45, 42.5f) }, 1.1f, 10);
			// Les compteurs, sous leur visiere, face au conducteur.
			const FVector3f Eye(-12, -34, 78);
			{
				const FVector3f At(33.6f, -34, 50.0f), Way = (Eye - At).GetSafeNormal();
				TArray<TArray<FVector3f>> Hoods;
				for (const float X : { 28.0f, 29.0f, 34.0f, 41.0f, 44.0f })
				{
					TArray<FVector3f>& Line = Hoods.AddDefaulted_GetRef();
					const float Low = X > 34.0f ? (X - 34.0f) * 1.05f : 0.0f;
					for (const FVector2f& P : Bend({ { -17.5f, 43 }, { -16, 57.0f - Low, 6 }, { 16, 57.0f - Low, 6 }, { 17.5f, 43 } }, 7)) { Line.Add(FVector3f(X, -34 + P.X, P.Y)); }
				}
				Strip(Black, Hoods, FVector3f(36, -34, 40), 0.9f);
				const FVector3f Right(0, 1, 0), Up = FVector3f::CrossProduct(Right, Way).GetSafeNormal() * (FVector3f::CrossProduct(Right, Way).Z < 0 ? -1.0f : 1.0f);
				const FPlan Face{ At, Right, Up, Way };
				Plate(Carpet, Face, Oblong(0, 0, 32.5f, 13.5f, 3), {}, -0.6f, 0.0f, 0.0f);
				const float Radii[] = { 5.2f, 5.2f, 2.5f, 2.5f }, Places[] = { -5.7f, 5.7f, -13.4f, 13.4f }, Needles[] = { 215, 200, 150, 60 };
				for (int32 I = 0; I < 4; ++I)
				{
					const float R = Radii[I], U = Places[I];
					Lathe(S.On(EPanel::Inside, ELook::Chrome), Face.At(U, 0, 0), Way, { { R + 0.35f, 0 }, { R + 0.35f, 0.8f }, { R, 0.8f }, { R, 0.05f } }, 32);
					// Les graduations et l'aiguille, un peu lumineuses la nuit.
					for (int32 K = 0; K <= 10; ++K)
					{
						const float A = FMath::DegreesToRadians(225.0f - 27.0f * K), C = FMath::Cos(A), Sn = FMath::Sin(A), Half = K % 2 == 0 ? 0.17f : 0.10f, In = R * (K % 2 == 0 ? 0.74f : 0.82f), Out = R * 0.94f;
						Plate(S.On(EPanel::Inside, ELook::Dial), Face, { { U + C * In - Sn * Half, Sn * In + C * Half }, { U + C * In + Sn * Half, Sn * In - C * Half }, { U + C * Out + Sn * Half, Sn * Out - C * Half }, { U + C * Out - Sn * Half, Sn * Out + C * Half } }, {}, 0.02f, 0.1f, 0.0f);
					}
					const float A = FMath::DegreesToRadians(Needles[I]), C = FMath::Cos(A), Sn = FMath::Sin(A);
					Plate(S.On(EPanel::Inside, ELook::Amber), Face, { { U - C * R * 0.15f - Sn * 0.22f, -Sn * R * 0.15f + C * 0.22f }, { U - C * R * 0.15f + Sn * 0.22f, -Sn * R * 0.15f - C * 0.22f }, { U + C * R * 0.8f, Sn * R * 0.8f } }, {}, 0.25f, 0.4f, 0.0f);
					Lathe(Black, Face.At(U, 0, 0), Way, { { R * 0.14f, 0 }, { R * 0.14f, 0.6f }, { 0, 0.65f } }, 14);
				}
			}
			Tube(Black, { FVector3f(22, -34, 47), FVector3f(38, -34, 39) }, 2.8f, 14);              // colonne de direction
			Tube(Black, { FVector3f(25.5f, -38, 45.5f), FVector3f(22, -51, 47) }, 0.7f, 8);
			Tube(Black, { FVector3f(25.5f, -30, 45.5f), FVector3f(22, -17, 47) }, 0.7f, 8);

			// Leviers et frein a main.
			const auto Lever = [&](const FVector3f& Base, const FVector3f& Top, float Knob)
			{
				Lathe(S.On(EPanel::Inside, ELook::Rubber), Base, FVector3f(0, 0, 1), { { 5.2f, -1.5f }, { 4.6f, 0.4f }, { 3.6f, 1.8f }, { 3.2f, 3.2f }, { 1.6f, 5.4f }, { 0.8f, 6.0f } }, 20);
				Tube(S.On(EPanel::Inside, ELook::Metal), { Base, FMath::Lerp(Base, Top, 0.6f) + FVector3f(1.0f, 0, 0), Top }, 0.7f, 10);
				Lathe(Black, Top, (Top - Base).GetSafeNormal(), { { 0, -Knob }, { Knob * 0.7f, -Knob * 0.8f }, { Knob, 0 }, { Knob * 0.85f, Knob * 0.7f }, { 0, Knob } }, 18);
			};
			Lever(FVector3f(14, -1, 5), FVector3f(6, -2, 31), 2.6f);
			Lever(FVector3f(0, 6, 5), FVector3f(-4, 7, 22), 2.1f);
			Tube(Trim, { FVector3f(-12, -8, 17), FVector3f(-2, -8.5f, 24.5f), FVector3f(3, -8.5f, 27) }, 1.4f, 12);
			Tube(S.On(EPanel::Inside, ELook::Metal), { FVector3f(3, -8.5f, 27), FVector3f(4.4f, -8.5f, 27.7f) }, 0.8f, 10);
			for (const float Y : { -46.0f, -36.0f, -25.0f }) { Box(S.On(EPanel::Inside, ELook::Rubber), FVector3f(47, Y, -3), FVector3f(1.6f, Y > -30 ? 5.0f : 7.0f, Y > -30 ? 12.0f : 6.5f), 0.5f, FRotator3f(-25, 0, 0)); }

			// Sieges avant et banquette.
			const auto Seat = [&](float X, float Y, float Wide, bool bFront)
			{
				const float Up = bFront ? 0.0f : -1.0f;
				Box(Cloth, FVector3f(X, Y, 16.5f + Up), FVector3f(46, Wide * 0.60f, 12), 4.5f, FRotator3f(4, 0, 0));
				for (const float Side : { -1.0f, 1.0f }) { Box(Cloth, FVector3f(X, Y + Side * Wide * 0.385f, 17.5f + Up), FVector3f(45, Wide * 0.21f, 13.5f), 4.5f, FRotator3f(4, 0, 0)); }
				const float BackX0 = X - 22.0f;
				const FRotator3f Tilt(11, 0, 0);
				Box(Cloth, FVector3f(BackX0 - 6.0f, Y, 47), FVector3f(10, Wide * 0.60f, 56), 4.0f, Tilt);
				for (const float Side : { -1.0f, 1.0f }) { Box(Cloth, FVector3f(BackX0 - 4.8f, Y + Side * Wide * 0.375f, 44), FVector3f(12.5f, Wide * 0.21f, 48), 4.5f, Tilt); }
				if (!bFront) { return; }
				Box(Cloth, FVector3f(BackX0 - 12.8f, Y, 83), FVector3f(8.5f, 25, 15), 4.0f, Tilt);
				for (const float Side : { -5.0f, 5.0f }) { Tube(S.On(EPanel::Inside, ELook::Metal), { FVector3f(BackX0 - 11, Y + Side, 72), FVector3f(BackX0 - 12.5f, Y + Side, 80) }, 0.6f, 8); }
				Box(Black, FVector3f(X, Y, 0), FVector3f(40, Wide * 0.7f, 26), 2.0f);
			};
			Seat(-28, -34, 48, true);
			Seat(-28, 34, 48, true);
			Box(Cloth, FVector3f(-82, 0, 12), FVector3f(34, 100, 13), 4.5f, FRotator3f(4, 0, 0));
			for (const float Side : { -1.0f, 1.0f }) { Box(Cloth, FVector3f(-101, Side * 25, 38), FVector3f(9, 49, 46), 4.0f, FRotator3f(10, 0, 0)); }
			Box(Black, FVector3f(-82, 0, -3), FVector3f(32, 96, 20));

			// L'arceau, gaine de mousse.
			TArray<FVector3f> Hoop;
			for (const FVector2f& P : Bend({ { -56, -8 }, { -54.5f, 40, 30 }, { -50, 97, 12 }, { 50, 97, 12 }, { 54.5f, 40, 30 }, { 56, -8 } })) { Hoop.Add(FVector3f(-63, P.X, P.Y)); }
			Tube(Black, Hoop, 3.0f, 12);
			for (const float Side : { -1.0f, 1.0f })
			{
				Tube(Black, { FVector3f(-63, Side * 49, 96.5f), FVector3f(-20, Side * 52, 98.0f), FVector3f(17, Side * 54, 97.0f) }, 2.6f, 12);
				Tube(Black, { FVector3f(-63, Side * 49, 96), FVector3f(-120, Side * 53, 88), FVector3f(-160, Side * 56, 40) }, 2.8f, 12);
			}
			// Le retroviseur interieur.
			Box(Black, FVector3f(21.5f, 0, 90.5f), FVector3f(2.4f, 22, 6), 1.1f);
			Box(S.On(EPanel::Inside, ELook::Chrome), FVector3f(20.2f, 0, 90.5f), FVector3f(0.3f, 20, 4.6f));
			Tube(Black, { FVector3f(22.5f, 0, 91), FVector3f(25.5f, 0, 95) }, 0.7f, 8);
		}

		void MakeWheel(TMap<ELook, FOffroadMesh>& Out)
		{
			const FVector3f Axis(0, 1, 0), O = FVector3f::ZeroVector;
			Out.Reserve(static_cast<int32>(ELook::Count));
			FOffroadMesh& Tire = Out.FindOrAdd(ELook::Rubber);
			// Diametre 74, largeur 20 : la roue de la simulation, crampons compris.
			Lathe(Tire, O, Axis, { { 20.6f, -7.6f }, { 21.6f, -8.8f }, { 24.0f, -9.6f }, { 28.0f, -9.9f }, { 31.5f, -9.6f }, { 34.0f, -8.8f }, { 35.4f, -7.6f }, { 35.7f, -4 }, { 35.7f, 4 }, { 35.4f, 7.6f }, { 34.0f, 8.8f }, { 31.5f, 9.6f }, { 28.0f, 9.9f }, { 24.0f, 9.6f }, { 21.6f, 8.8f }, { 20.6f, 7.6f } }, 56);
			const auto Block = [&Tire](float Degrees, float Y, const FVector3f& Size, float R, float Skew, float Fall)
			{
				const FQuat4f Turn = FQuat4f(FVector3f(0, 1, 0), FMath::DegreesToRadians(Degrees));
				FOffroadMesh One;
				Box(One, FVector3f(0, Y, R - 0.5f * Size.Z), Size, 0.0f, FRotator3f(0, Skew, Fall));
				Tire.Append(One, FTransform3f(Turn));
			};
			constexpr int32 Pitches = 30;
			for (int32 I = 0; I < Pitches; ++I)
			{
				const float A = 360.0f * I / Pitches;
				Block(A, -2.7f, FVector3f(5.6f, 4.0f, 2.2f), 37.0f, 14, 0);
				Block(A + 6.0f, 2.7f, FVector3f(5.6f, 4.0f, 2.2f), 37.0f, 14, 0);
				Block(A + 3.0f, 7.6f, FVector3f(5.2f, 4.4f, 2.6f), 36.8f, 0, -13);
				Block(A + 9.0f, -7.6f, FVector3f(5.2f, 4.4f, 2.6f), 36.8f, 0, 13);
			}
			// La jante a cinq branches.
			FOffroadMesh& Rim = Out.FindOrAdd(ELook::Rim);
			Lathe(Rim, O, Axis, { { 19.4f, -8.4f }, { 21.7f, -8.4f }, { 21.7f, -7.6f }, { 20.3f, -6.8f }, { 19.6f, 0 }, { 20.3f, 6.8f }, { 21.7f, 7.6f }, { 21.7f, 8.4f }, { 20.9f, 8.8f }, { 20.1f, 8.4f }, { 19.3f, 6.0f }, { 18.9f, 2.0f }, { 18.4f, -7.0f }, { 19.4f, -8.4f } }, 48);
			const FPlan Face{ O, FVector3f(1, 0, 0), FVector3f(0, 0, 1), Axis };
			TArray<FOutline> Holes;
			for (int32 I = 0; I < 5; ++I)
			{
				const float A = UE_TWO_PI * I / 5.0f + UE_HALF_PI;
				const auto Point = [A](float Off, float R, float Round) { return FCorner{ R * FMath::Cos(A + Off), R * FMath::Sin(A + Off), Round }; };
				Holes.Add({ Point(-0.24f, 9.0f, 1.8f), Point(-0.40f, 17.2f, 2.0f), Point(-0.15f, 18.0f, 6), Point(0.15f, 18.0f, 6), Point(0.40f, 17.2f, 2.0f), Point(0.24f, 9.0f, 1.8f) });
			}
			Plate(Rim, Face, Circle(0, 0, 19.8f, 48), Holes, 2.6f, 5.4f, 0.9f);
			Lathe(Rim, O, Axis, { { 4.0f, 5.0f }, { 3.8f, 6.8f }, { 3.2f, 7.3f }, { 0, 7.5f } }, 24);
			FOffroadMesh& Metal = Out.FindOrAdd(ELook::Metal);
			for (int32 I = 0; I < 5; ++I) { const float A = UE_TWO_PI * (I + 0.5f) / 5.0f + UE_HALF_PI; Lathe(Metal, FVector3f(6.3f * FMath::Cos(A), 5.2f, 6.3f * FMath::Sin(A)), Axis, { { 1.0f, 0 }, { 1.0f, 1.0f }, { 0.6f, 1.4f }, { 0, 1.4f } }, 6); }
			Lathe(Metal, O, Axis, { { 0, -3.0f }, { 14.0f, -3.0f }, { 14.0f, -1.4f }, { 7.5f, -1.4f }, { 7.0f, 2.5f }, { 0, 2.5f } }, 36);
		}

		void MakeSteeringWheel(TMap<ELook, FOffroadMesh>& Out)
		{
			FOffroadMesh& Black = Out.FindOrAdd(ELook::Plastic);
			TArray<FVector3f> Rim;
			for (int32 I = 0; I < 40; ++I) { const float A = UE_TWO_PI * I / 40.0f; Rim.Add(FVector3f(18.2f * FMath::Cos(A), 18.2f * FMath::Sin(A), 0)); }
			Tube(Black, Rim, 1.45f, 12, true);
			// Le moyeu et quatre branches.
			Plate(Black, Above(0), { { -5.5f, -8.0f, 3 }, { 5.0f, -7.0f, 3 }, { 6.5f, 0, 4 }, { 5.0f, 7.0f, 3 }, { -5.5f, 8.0f, 3 } }, {}, -5.0f, 1.0f, 1.8f);
			for (const float Way : { -1.0f, 1.0f })
			{
				Box(Black, FVector3f(-2.2f, Way * 12.0f, -1.0f), FVector3f(3.4f, 11.5f, 1.8f), 0.7f, FRotator3f(0, Way * 6.0f, 0));
				Box(Black, FVector3f(9.8f, Way * 7.4f, -1.0f), FVector3f(12.5f, 3.0f, 1.8f), 0.7f, FRotator3f(0, Way * 32.0f, 0));
			}
		}

		void MakeAll(FShop& S)
		{
			MakeTub(S);
			MakeHood(S);
			MakeGrille(S);
			MakeFenders(S);
			MakeDoor(S);
			MakeTailgate(S);
			MakeRoof(S);
			MakeBumpers(S);
			MakeInside(S);
		}

		// Genre dans la matiere M_Voiture : 0 peinture, 1 plastique, 2 metal, 3 caoutchouc, 4 tissu, 5 verre de feu, 6 chrome.
		struct FAspect { const TCHAR* Material; FLinearColor Color; float Kind; float Extra; bool bShadow; };
		const FAspect& AspectOf(ELook Look)
		{
			static const FAspect Table[] = {
				{ TEXT("Voiture"), FLinearColor(0.012f, 0.040f, 0.020f), 0, 0, true },      // Paint : la teinte vient de FJeepPaint
				{ TEXT("Voiture"), FLinearColor(0.016f, 0.016f, 0.017f), 1, 0, true },      // Plastic
				{ TEXT("Voiture"), FLinearColor(0.040f, 0.041f, 0.043f), 1, 0, true },      // Trim
				{ TEXT("Voiture"), FLinearColor(0.100f, 0.100f, 0.105f), 2, 0, true },      // Metal
				{ TEXT("Voiture"), FLinearColor(0.400f, 0.405f, 0.415f), 2, 0, true },      // Rim
				{ TEXT("Voiture"), FLinearColor(0.700f, 0.710f, 0.730f), 6, 0, true },      // Chrome
				{ TEXT("Voiture"), FLinearColor(0.017f, 0.017f, 0.018f), 3, 0, true },      // Rubber
				{ TEXT("Voiture"), FLinearColor(0.060f, 0.060f, 0.063f), 4, 0, true },      // Cloth
				{ TEXT("Voiture"), FLinearColor(0.010f, 0.010f, 0.010f), 1, 0, true },      // Liner
				{ TEXT("Vitre"), FLinearColor(0.010f, 0.014f, 0.013f), 0, 0.05f, false },   // Windshield : Extra est l'opacite de face
				{ TEXT("Vitre"), FLinearColor(0.010f, 0.014f, 0.013f), 0, 0.12f, false },   // Window
				{ TEXT("Vitre"), FLinearColor(0.004f, 0.005f, 0.005f), 0, 0.62f, false },   // Privacy
				{ TEXT("Voiture"), FLinearColor(0.850f, 0.800f, 0.620f), 6, 0, false },     // HeadLens
				{ TEXT("Voiture"), FLinearColor(0.420f, 0.010f, 0.008f), 5, 0, false },     // TailLens
				{ TEXT("Voiture"), FLinearColor(0.700f, 0.690f, 0.660f), 5, 0, false },     // ReverseLens
				{ TEXT("Voiture"), FLinearColor(0.750f, 0.200f, 0.008f), 5, 0, false },     // Amber
				{ TEXT("Voiture"), FLinearColor(0.700f, 0.690f, 0.640f), 5, 0.02f, false } };
			static_assert(UE_ARRAY_COUNT(Table) == static_cast<int32>(ELook::Count));
			return Table[static_cast<int32>(Look)];
		}

		// Les formes servent a toutes les parties : faites une seule fois par lancement.
		TArray<TStrongObjectPtr<UStaticMesh>> Kept;
		UStaticMesh* Finish(const FOffroadMesh& M)
		{
			UStaticMesh* Made = M.Make(TEXT("Carrosserie"), nullptr);
			Kept.Emplace(Made);
			return Made;
		}
	}

	FVector PivotOf(EPanel Panel)
	{
		switch (Panel)
		{
		case EPanel::Hood: return FVector(46, 0, 39);
		case EPanel::DoorLeft: return FVector(38.6, -70.4, 0);
		case EPanel::DoorRight: return FVector(38.6, 70.4, 0);
		case EPanel::Tailgate: return FVector(-178.8, 46, 0);
		case EPanel::Spare: return FVector(-191.5, 0, 33);
		default: return FVector::ZeroVector;
		}
	}

	const TArray<FPieceMesh>& All()
	{
		static const TArray<FPieceMesh> Pieces = []
		{
			FShop S;
			MakeAll(S);
			TArray<FPieceMesh> Out;
			for (TPair<FKey, FOffroadMesh>& One : S.Made)
			{
				const FVector3f Pivot(One.Key.bBackGlass ? BackGlassPivot : PivotOf(One.Key.Panel));
				for (FOffroadMesh::FPoint& P : One.Value.Points) { P.At -= Pivot * 0.01f; }
				Out.Add({ One.Key.Panel, One.Key.Look, One.Key.bBackGlass, FApp::CanEverRender() ? Finish(One.Value) : nullptr });
			}
			return Out;
		}();
		return Pieces;
	}

	bool Export(const FString& File)
	{
		TArray<uint8> Out;
		const auto Put = [&Out](const void* Data, int32 Size) { Out.Append(static_cast<const uint8*>(Data), Size); };
		const auto PutMesh = [&](ELook Look, const FOffroadMesh& M)
		{
			const int32 Head[3] = { static_cast<int32>(Look), M.Points.Num(), M.Corners.Num() };
			Put(Head, sizeof(Head));
			for (const FOffroadMesh::FPoint& P : M.Points) { const float V[7] = { P.At.X, P.At.Y, P.At.Z, P.Normal.X, P.Normal.Y, P.Normal.Z, P.Color.X }; Put(V, sizeof(V)); }
			Put(M.Corners.GetData(), M.Corners.Num() * sizeof(int32));
		};
		const auto PutMoved = [&](const TMap<ELook, FOffroadMesh>& Parts, const FTransform3f& Where, bool bMirror)
		{
			for (const TPair<ELook, FOffroadMesh>& One : Parts) { FOffroadMesh M; M.Append(bMirror ? Mirrored(One.Value) : One.Value, Where); PutMesh(One.Key, M); }
		};
		FShop S;
		MakeAll(S);
		for (const TPair<FKey, FOffroadMesh>& One : S.Made) { PutMesh(One.Key.Look, One.Value); }
		TMap<ELook, FOffroadMesh> Tire, Hand;
		MakeWheel(Tire);
		MakeSteeringWheel(Hand);
		for (const float X : { 1.2f, -1.2f }) { for (const float Y : { -0.725f, 0.725f }) { PutMoved(Tire, FTransform3f(FVector3f(X, Y, -0.42f)), Y < 0.0f); } }
		PutMoved(Tire, FTransform3f(FRotator3f(0, 90, 0), FVector3f(PivotOf(EPanel::Spare)) * 0.01f), false);
		PutMoved(Hand, FTransform3f(FRotator3f(-62, 0, 0), FVector3f(0.20f, -0.34f, 0.50f)), false);
		return FFileHelper::SaveArrayToFile(Out, *File);
	}

	const TArray<FPieceMesh>& SteeringWheel()
	{
		static const TArray<FPieceMesh> Pieces = [] {
			TMap<ELook, FOffroadMesh> Made;
			MakeSteeringWheel(Made);
			TArray<FPieceMesh> Out;
			for (const TPair<ELook, FOffroadMesh>& One : Made) { Out.Add({ EPanel::Inside, One.Key, false, FApp::CanEverRender() ? Finish(One.Value) : nullptr }); }
			return Out; }();
		return Pieces;
	}

	const TArray<FPieceMesh>& Wheel(bool bLeft)
	{
		static const TArray<FPieceMesh> Pieces[2] = { [] {
			TMap<ELook, FOffroadMesh> Made;
			MakeWheel(Made);
			TArray<FPieceMesh> Out;
			for (const TPair<ELook, FOffroadMesh>& One : Made) { Out.Add({ EPanel::Spare, One.Key, false, FApp::CanEverRender() ? Finish(One.Value) : nullptr }); }
			return Out; }(), [] {
			TMap<ELook, FOffroadMesh> Made;
			MakeWheel(Made);
			TArray<FPieceMesh> Out;
			for (const TPair<ELook, FOffroadMesh>& One : Made) { Out.Add({ EPanel::Spare, One.Key, false, FApp::CanEverRender() ? Finish(Mirrored(One.Value)) : nullptr }); }
			return Out; }() };
		return Pieces[bLeft ? 1 : 0];
	}

	UStaticMeshComponent* AddPiece(AActor* Owner, USceneComponent* Parent, const FPieceMesh& Piece)
	{
		const FAspect& Aspect = AspectOf(Piece.Look);
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Owner);
		Mesh->SetStaticMesh(Piece.Mesh);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetupAttachment(Parent);
		Mesh->SetCastShadow(Aspect.bShadow);
		Mesh->RegisterComponent();
		Owner->AddInstanceComponent(Mesh);
		if (UMaterialInterface* Base = OffroadStyle::Material(Aspect.Material))
		{
			UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Base, Mesh);
			Look->SetVectorParameterValue(TEXT("Color"), Aspect.Color);
			Look->SetScalarParameterValue(TEXT("Genre"), Aspect.Kind);
			Look->SetScalarParameterValue(TEXT("Opacite"), Aspect.Extra);
			if (Piece.Look == ELook::Dial) { Look->SetScalarParameterValue(TEXT("Lueur"), Aspect.Extra); }
			Look->SetVectorParameterValue(TEXT("Place"), FLinearColor(Piece.bBackGlass ? BackGlassPivot : PivotOf(Piece.Panel)));
			Mesh->SetMaterial(0, Look);
		}
		return Mesh;
	}
}
