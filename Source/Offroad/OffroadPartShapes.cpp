#include "OffroadPartShapes.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "OffroadSheet.h"
#include "OffroadStyle.h"
#include "UObject/StrongObjectPtr.h"

using namespace offroad;
using namespace OffroadSheet;

namespace OffroadPartShapes
{
	namespace
	{
		// Le meme ordre que PIECES dans Tools/make_styles.py.
		enum EInk : int32 { Iron, Steel, Alloy, Chrome, Black, Rubber, BlackPaint, Red, Yellow, Blue, Gold, Carbon, Titanium, Copper, Orange, White, Hollow, Grey, Green, Cotton };

		const FVector3f O3(0, 0, 0), XX(1, 0, 0), YY(0, 1, 0), ZZ(0, 0, 1);

		struct FMaker
		{
			FOffroadMesh M;
			template <typename F> void In(EInk Ink, F Draw)
			{
				const int32 First = M.Points.Num();
				Draw(M);
				for (int32 I = First; I < M.Points.Num(); ++I) { M.Points[I].UV = FVector2f(static_cast<float>(Ink), 0.0f); }
			}
			void Lathed(EInk Ink, const FVector3f& At, const FVector3f& Axis, const TArray<FVector2f>& Profile, int32 Sides = 24) { In(Ink, [&](FOffroadMesh& X) { Lathe(X, At, Axis, Profile, Sides); }); }
			// Un cylindre plein, aux bords casses.
			void Cyl(EInk Ink, const FVector3f& At, const FVector3f& Axis, float R, float H0, float H1, int32 Sides = 24, float Bevel = 0.3f)
			{
				const float B = FMath::Min3(Bevel, 0.4f * R, 0.4f * (H1 - H0));
				Lathed(Ink, At, Axis, { { 0, H0 }, { R - B, H0 }, { R, H0 + B }, { R, H1 - B }, { R - B, H1 }, { 0, H1 } }, Sides);
			}
			void Ring(EInk Ink, const FVector3f& At, const FVector3f& Axis, float Rin, float Rout, float H0, float H1, int32 Sides = 32)
			{
				const float B = FMath::Min(0.25f, 0.3f * FMath::Min(Rout - Rin, H1 - H0));
				Lathed(Ink, At, Axis, { { Rin, H0 }, { Rout - B, H0 }, { Rout, H0 + B }, { Rout, H1 - B }, { Rout - B, H1 }, { Rin, H1 }, { Rin, H0 } }, Sides);
			}
			void Boxed(EInk Ink, const FVector3f& At, const FVector3f& Size, float Round = 0.4f, const FRotator3f& Turn = FRotator3f::ZeroRotator) { In(Ink, [&](FOffroadMesh& X) { Box(X, At, Size, Round, Turn); }); }
			void Tubed(EInk Ink, const TArray<FVector3f>& Path, float R, int32 Sides = 10, bool bClosed = false) { In(Ink, [&](FOffroadMesh& X) { Tube(X, Path, R, Sides, bClosed); }); }
			void Bolt(const FVector3f& At, const FVector3f& Axis, float R = 0.7f) { Lathed(Steel, At, Axis, { { R * 1.35f, 0 }, { R * 1.35f, 0.15f }, { R, 0.15f }, { R, 0.15f + R }, { R * 0.7f, 0.15f + 1.2f * R }, { 0, 0.15f + 1.2f * R } }, 6); }
			// Ce que dessine Draw, deplace.
			template <typename F> void Moved(const FTransform3f& Where, F Draw)
			{
				FMaker Other;
				Draw(Other);
				M.Append(Other.M, FTransform3f(Where.GetRotation(), Where.GetTranslation() * 0.01f));
			}
			void MirrorY() { M = Mirrored(M); }
		};

		TArray<FVector3f> Smoothed(const TArray<FVector3f>& Knots, int32 Steps = 5)
		{
			TArray<FVector3f> Out;
			for (int32 I = 0; I + 1 < Knots.Num(); ++I)
			{
				const FVector3f A = Knots[FMath::Max(0, I - 1)], B = Knots[I], C = Knots[I + 1], D = Knots[FMath::Min(Knots.Num() - 1, I + 2)];
				for (int32 K = 0; K < Steps; ++K)
				{
					const float T = static_cast<float>(K) / Steps;
					Out.Add(0.5f * ((2.0f * B) + (C - A) * T + (2.0f * A - 5.0f * B + 4.0f * C - D) * T * T + (3.0f * B - A - 3.0f * C + D) * T * T * T));
				}
			}
			Out.Add(Knots.Last());
			return Out;
		}

		// Un tube dont le rayon change : escargot de turbo, trompette d'admission.
		void Horn(FOffroadMesh& M, const TArray<FVector3f>& Path, const TFunctionRef<float(float)>& RadiusAt, int32 Sides)
		{
			const int32 First = M.Points.Num(), N = Path.Num();
			FVector3f Side = O3;
			for (int32 I = 0; I < N; ++I)
			{
				const FVector3f Way = (Path[FMath::Min(I + 1, N - 1)] - Path[FMath::Max(I - 1, 0)]).GetSafeNormal();
				if (I == 0) { FVector3f Up; Way.FindBestAxisVectors(Side, Up); }
				Side = (Side - Way * FVector3f::DotProduct(Side, Way)).GetSafeNormal();
				const FVector3f Up = FVector3f::CrossProduct(Way, Side);
				const float R = RadiusAt(static_cast<float>(I) / (N - 1));
				for (int32 K = 0; K <= Sides; ++K)
				{
					const float A = UE_TWO_PI * K / Sides;
					const FVector3f Out = Side * FMath::Cos(A) + Up * FMath::Sin(A);
					M.Add((Path[I] + Out * R) * 0.01f, Out, FVector4f(0, 0, 0, 1));
				}
			}
			for (int32 I = 0; I + 1 < N; ++I) { for (int32 K = 0; K < Sides; ++K) { const int32 A = First + I * (Sides + 1) + K; M.Quad(A, A + 1, A + Sides + 2, A + Sides + 1); } }
		}

		// --- Moteur ------------------------------------------------------------

		constexpr float CrankZ = -9.0f, Deck = 20.0f, HeadTop = 27.0f, CoverTop = 33.0f;

		struct FLayout
		{
			int32 Banks = 1, Per = 4;
			float Bore = 9.8f, Pitch = 12.5f, Length = 54.0f, Half = 7.6f;     // Half : demi-largeur d'un rang
		};
		FLayout LayoutOf(int32 Banks, int32 Cylinders, float Bore)
		{
			FLayout L;
			L.Banks = Banks;
			L.Per = Cylinders / Banks;
			L.Bore = Bore;
			L.Pitch = 1.27f * Bore;
			L.Length = L.Per * L.Pitch + (Banks == 2 ? 6.0f : 3.5f);
			L.Half = 0.62f * Bore + 1.5f;
			return L;
		}
		FLayout LayoutOf(const ItemSpec& Block) { return LayoutOf(Block.Banks, Block.Cylinders, 0.1f * Block.Bore); }

		// Un rang de cylindres : D vers le haut du cylindre, V vers l'exterieur du moteur.
		struct FBank
		{
			float S;
			FVector3f O, D, V;
			FPlan At() const { return { O, XX, V, D }; }
			FVector3f P(float X, float Out, float Up) const { return O + XX * X + V * Out + D * Up; }
		};
		TArray<FBank> BanksOf(const FLayout& L, bool bFlat = false)
		{
			TArray<FBank> Out;
			for (int32 I = 0; I < L.Banks; ++I)
			{
				const float S = L.Banks == 1 || I == 1 ? 1.0f : -1.0f;
				if (L.Banks == 1) { Out.Add({ S, FVector3f(0, 0, CrankZ), ZZ, YY }); continue; }
				if (bFlat) { Out.Add({ S, FVector3f(0, S * (L.Half + 3.0f), CrankZ), ZZ, YY * S }); continue; }
				constexpr float C = UE_INV_SQRT_2;
				Out.Add({ S, FVector3f(0, 0, CrankZ), FVector3f(0, S * C, C), FVector3f(0, S * C, -C) });
			}
			return Out;
		}
		float CylinderX(const FLayout& L, const FBank& B, int32 I) { return ((L.Per - 1) * 0.5f - I) * L.Pitch + (L.Banks == 2 ? B.S * 1.2f : 0.0f); }
		FOutline Rect(float U0, float U1, float V0, float V1, float R) { return { { U0, V0, R }, { U1, V0, R }, { U1, V1, R }, { U0, V1, R } }; }

		void DrawBlock(FMaker& K, const ItemSpec& Spec)
		{
			const FLayout L = LayoutOf(Spec);
			const bool bSport = Spec.Grade == 2;
			const EInk Cast = bSport ? Alloy : Iron;
			const float H = 0.5f * L.Length;
			const FPlan Front{ O3, YY, ZZ, XX };
			// Le carter : une section etiree le long du vilebrequin.
			const FOutline Case = L.Banks == 2
				? FOutline{ { -14, -15, 1 }, { 14, -15, 1 }, { 15, -9, 2 }, { 12, 0, 2 }, { 5, 4, 1 }, { -5, 4, 1 }, { -12, 0, 2 }, { -15, -9, 2 } }
				: FOutline{ { -11, -15, 1 }, { 11, -15, 1 }, { 12, -9, 2 }, { L.Half - 0.3f, -3, 2 }, { L.Half - 0.3f, 3, 1.0f }, { -L.Half + 0.3f, 3, 1.0f }, { -L.Half + 0.3f, -3, 2 }, { -12, -9, 2 } };
			K.In(Cast, [&](FOffroadMesh& M) { Plate(M, Front, Case, {}, -H, H, 0.7f, true); });
			// Le carter d'huile.
			K.In(bSport ? Alloy : BlackPaint, [&](FOffroadMesh& M) { Plate(M, Front, { { -10.5f, -24, 2.5f }, { 10.5f, -24, 2.5f }, { 12.5f, -15, 1.2f }, { -12.5f, -15, 1.2f } }, {}, -H + 1.0f, H - 1.0f, 1.0f, true); });
			if (bSport) { for (int32 I = 0; I < 7; ++I) { K.Boxed(Alloy, FVector3f((I - 3) * (L.Length - 8) / 7.0f, 0, -24.3f), FVector3f(0.6f, 17, 1.4f), 0.2f); } }
			for (int32 I = 0; I <= L.Per * 2; ++I) { for (const float S : { -1.0f, 1.0f }) { K.Bolt(FVector3f(-H + 2.5f + I * (L.Length - 5) / (L.Per * 2), S * 13.0f, -15.2f), -ZZ, 0.45f); } }

			for (const FBank& B : BanksOf(L))
			{
				TArray<FOutline> Holes;
				for (int32 I = 0; I < L.Per; ++I) { Holes.Add(Circle(CylinderX(L, B, I), 0, 0.5f * L.Bore, 28)); }
				const FOutline Edge = Rect(-H + 0.5f, H - 0.5f, -L.Half, L.Half, 1.2f);
				K.In(Cast, [&](FOffroadMesh& M) { Plate(M, B.At(), Edge, Holes, 9.0f, Deck - 0.9f, 0.3f); });
				// Le plan de joint, usine. Au fond des cylindres, le noir.
				K.In(Steel, [&](FOffroadMesh& M) { Plate(M, B.At(), Rect(-H + 0.3f, H - 0.3f, -L.Half - 0.2f, L.Half + 0.2f, 1.2f), Holes, Deck - 0.9f, Deck, 0.15f); });
				K.In(Hollow, [&](FOffroadMesh& M) { Plate(M, B.At(), Edge, {}, 8.0f, 9.1f, 0.0f); });
				for (int32 I = 0; I < L.Per; ++I)
				{
					const float X = CylinderX(L, B, I);
					// Chemise, nervures et pastille de dessablage.
					K.Lathed(bSport ? Chrome : Steel, B.P(X, 0, 0), B.D, { { 0.5f * L.Bore - 0.02f, Deck + 0.05f }, { 0.5f * L.Bore - 0.35f, Deck - 0.1f }, { 0.5f * L.Bore - 0.35f, 9.0f } }, 28);
					K.Cyl(bSport ? Gold : Steel, B.P(X, L.Half - 0.2f, 14.0f), B.V, 1.9f, 0, 0.5f, 16);
					for (const float D : { -0.5f, 0.5f })
					{
						K.In(Cast, [&](FOffroadMesh& M) { const FVector3f A = B.P(X + D * L.Pitch, L.Half, 9.5f), Z = B.P(X + D * L.Pitch, L.Half, Deck - 1.5f); Tube(M, { A, Z }, 0.7f, 8); });
					}
					for (const float Side : { -1.0f, 1.0f }) { K.Cyl(Hollow, B.P(X + 0.5f * L.Pitch, Side * (L.Half - 1.3f), Deck), B.D, 0.55f, -0.1f, 0.06f, 8, 0.0f); }
				}
			}
			// Devant : couvercle de distribution, poulies, courroie, alternateur. Derriere : la collerette de la boite.
			const float Top = L.Banks == 2 ? 6.0f : 9.0f;
			K.In(Alloy, [&](FOffroadMesh& M) { Plate(M, Front, { { -10, -15, 3 }, { 10, -15, 3 }, { 9, 0, 4 }, { 5, Top, 3 }, { -5, Top, 3 }, { -9, 0, 4 } }, {}, H, H + 2.2f, 0.8f); });
			K.Lathed(BlackPaint, FVector3f(H + 2.2f, 0, CrankZ), XX, { { 0, 0 }, { 6.6f, 0 }, { 7.2f, 0.5f }, { 6.2f, 1.2f }, { 7.2f, 1.9f }, { 6.2f, 2.5f }, { 3.0f, 2.3f }, { 2.6f, 3.0f }, { 0, 3.0f } }, 28);
			const FVector3f Alt(H - 5.0f, -14.5f, 1.0f), Pump(H + 2.2f, 2.0f, 1.0f);
			K.Cyl(Alloy, Alt, XX, 5.0f, -5, 4.5f, 24, 1.0f);
			K.Cyl(Steel, Alt, XX, 3.0f, 4.5f, 8.8f, 20);
			for (int32 I = 0; I < 8; ++I) { const float A = UE_TWO_PI * I / 8; K.Boxed(Hollow, Alt + FVector3f(4.5f, 3.6f * FMath::Cos(A), 3.6f * FMath::Sin(A)), FVector3f(0.15f, 1.1f, 1.1f), 0.0f); }
			K.Cyl(bSport ? Blue : Steel, Pump, XX, 4.6f, 0, 1.8f, 20);
			{
				// La courroie fait le tour des trois poulies.
				const FVector3f C[3] = { FVector3f(H + 3.4f, 0, CrankZ), FVector3f(H + 3.4f, Alt.Y, Alt.Z), FVector3f(H + 3.4f, Pump.Y, Pump.Z) };
				const float R[3] = { 7.2f, 3.3f, 4.8f };
				TArray<FVector3f> Loop;
				for (int32 I = 0; I < 48; ++I)
				{
					const float A = UE_TWO_PI * I / 48;
					const FVector3f Way(0, FMath::Cos(A), FMath::Sin(A));
					float Far = -1.0e9f;
					FVector3f Best = O3;
					for (int32 J = 0; J < 3; ++J) { const float D = FVector3f::DotProduct(C[J], Way) + R[J]; if (D > Far) { Far = D; Best = C[J] + Way * R[J]; } }
					Loop.Add(Best);
				}
				K.Tubed(Rubber, Loop, 0.55f, 6, true);
			}
			K.In(Cast, [&](FOffroadMesh& M) { Plate(M, Front, Circle(0, CrankZ + 1.0f, 15.5f, 30), {}, -H - 1.8f, -H + 0.2f, 0.4f, true); });
			K.Ring(Steel, FVector3f(-H - 1.8f, 0, CrankZ), XX, 3.0f, 11.0f, -1.2f, 0, 36);
			for (int32 I = 0; I < 8; ++I) { const float A = UE_TWO_PI * (I + 0.5f) / 8; K.Bolt(FVector3f(-H + 0.2f, 14.2f * FMath::Cos(A), CrankZ + 1.0f + 14.2f * FMath::Sin(A)), XX, 0.55f); }
			// Filtre a huile, demarreur, pattes.
			K.Cyl(bSport ? Red : Orange, FVector3f(0.15f * L.Length, 12.0f, -11.5f), YY, 3.8f, 0, 8.5f, 20, 0.8f);
			K.Cyl(BlackPaint, FVector3f(-H + 1.0f, -13.5f, -13.0f), XX, 3.4f, 0, 13.0f, 18, 0.5f);
			for (const float S : { -1.0f, 1.0f }) { K.Boxed(BlackPaint, FVector3f(-0.1f * L.Length, S * 15.5f, -8.0f), FVector3f(7, 5, 2), 0.5f, FRotator3f(0, 0, S * 30)); }
		}

		// Culasses, sur leur bloc ou posees a cote l'une de l'autre.
		void DrawHeads(FMaker& K, const ItemSpec& Spec, const FLayout& L, bool bLoose)
		{
			const bool bSport = Spec.Grade == 2;
			const float H = 0.5f * L.Length;
			for (const FBank& B : BanksOf(L, bLoose))
			{
				const FPlan Up = B.At();
				K.In(bSport ? Alloy : Iron, [&](FOffroadMesh& M) { Plate(M, Up, Rect(-H + 0.4f, H - 0.4f, -L.Half - 0.6f, L.Half + 0.6f, 1.0f), {}, Deck, HeadTop, 0.5f); });
				// Le cache-culbuteurs.
				const float W = L.Half - 0.6f;
				K.In(bSport ? Red : BlackPaint, [&](FOffroadMesh& M) { Plate(M, Up, Rect(-H + 1.2f, H - 1.2f, -W, W, 2.2f), {}, HeadTop, CoverTop, bSport ? 1.0f : 2.0f); });
				K.In(Steel, [&](FOffroadMesh& M) { Plate(M, Up, Rect(-H + 0.7f, H - 0.7f, -W - 0.5f, W + 0.5f, 2.2f), {}, HeadTop - 0.1f, HeadTop + 0.5f, 0.1f); });
				if (bSport) { for (int32 I = -2; I <= 2; ++I) { K.Boxed(Alloy, B.P(0, I * W * 0.30f, CoverTop), FVector3f(L.Length - 10, 0.5f, 0.7f), 0.1f, FRotator3f(0, 0, FMath::RadiansToDegrees(FMath::Atan2(-B.D.Y, B.D.Z)))); } }
				K.Cyl(bSport ? Gold : Black, B.P(-H + 6.0f, 0.3f * W, CoverTop - 0.3f), B.D, 2.2f, 0, 1.8f, 16);
				for (int32 I = 0; I < L.Per; ++I)
				{
					const float X = CylinderX(L, B, I);
					// Echappement dehors, admission dedans, et les bougies.
					K.Cyl(Hollow, B.P(X, L.Half + 0.6f, Deck + 3.4f), B.V, 1.7f, -0.2f, 0.12f, 16, 0.0f);
					K.Ring(Steel, B.P(X, L.Half + 0.6f, Deck + 3.4f), B.V, 1.7f, 2.5f, -0.1f, 0.35f, 16);
					K.Cyl(Hollow, B.P(X, -L.Half - 0.6f, Deck + 4.0f), -B.V, 1.9f, -0.2f, 0.12f, 16, 0.0f);
					K.Cyl(bSport ? Blue : Black, B.P(X + 0.33f * L.Pitch, L.Half - 0.2f, Deck + 5.0f), (B.V + B.D * 0.8f).GetSafeNormal(), 0.9f, 0, 4.2f, 10);
					for (const float D : { -0.5f, 0.5f }) { if (I == 0 || D < 0.0f) { K.Bolt(B.P(FMath::Clamp(X + D * L.Pitch, -H + 1.6f, H - 1.6f), W + 0.1f, HeadTop + 0.4f), B.D, 0.45f); } }
				}
			}
		}

		// Un piston debout sur sa bielle. Le dessus est a Z = 0.
		void DrawPiston(FMaker& K, const ItemSpec& Spec)
		{
			const float R = 0.05f * Spec.Bore - 0.15f;
			const EInk Body = Spec.Grade == 1 ? Steel : Alloy, Rod = Spec.Grade == 2 ? Titanium : Spec.Grade == 1 ? Steel : Iron;
			// La tete : plate, bombee ou creusee pour les soupapes.
			const float Bowl = Spec.Grade == 2 ? -0.5f : 0.0f;
			K.Lathed(Body, O3, ZZ, { { R - 0.3f, -7.6f }, { R, -7.4f }, { R, -2.9f }, { R - 0.35f, -2.85f }, { R - 0.35f, -2.5f }, { R, -2.45f }, { R, -2.0f }, { R - 0.35f, -1.95f }, { R - 0.35f, -1.65f }, { R, -1.6f }, { R, -1.15f }, { R - 0.35f, -1.1f }, { R - 0.35f, -0.85f }, { R, -0.8f }, { R, -0.15f }, { R - 0.15f, 0 }, { 0.7f * R, 0 }, { 0.6f * R, Bowl }, { 0, Bowl } }, 36);
			for (const float Z : { -2.7f, -1.8f, -0.98f }) { K.Ring(Spec.Grade == 2 ? Gold : Steel, O3, ZZ, R - 0.5f, R + 0.06f, Z - 0.13f, Z + 0.13f, 36); }
			// La jupe, au revetement noir sur les pieces sport.
			if (Spec.Grade > 0) { for (const float S : { -1.0f, 1.0f }) { K.In(Spec.Grade == 2 ? Black : Copper, [&](FOffroadMesh& M) { const FPlan P{ YY * (S * (R + 0.02f)), XX, ZZ, YY * S }; Plate(M, P, Oblong(0, -5.2f, 0.75f * R, 3.6f, 1.0f), {}, -0.6f, 0.04f, 0.02f); }); } }
			for (const float S : { -1.0f, 1.0f }) { K.Ring(Steel, XX * (S * (R - 0.9f)), XX * S, 0.6f, 1.15f, 0.0f, 1.0f, 18); K.Cyl(Hollow, XX * (S * (R - 0.4f)) - ZZ * 0.0f, XX * S, 0.6f, 0.0f, 0.3f, 12, 0.0f); }
			const FPlan Side{ FVector3f(0, 0, -5.0f), YY, ZZ, XX };
			K.In(Rod, [&](FOffroadMesh& M) { Plate(M, Side, Circle(0, -12.5f, 3.9f, 28), { Circle(0, -12.5f, 2.7f, 24) }, -1.1f, 1.1f, 0.2f, true); });
			K.In(Rod, [&](FOffroadMesh& M) { Plate(M, Side, { { -1.5f, -9.4f, 0.4f }, { 1.5f, -9.4f, 0.4f }, { 1.0f, 0.4f, 0.4f }, { -1.0f, 0.4f, 0.4f } }, {}, -0.45f, 0.45f, 0.1f, true); });
			for (const float S : { -1.0f, 1.0f }) { K.Boxed(Rod, FVector3f(0, S * 1.15f, -9.3f), FVector3f(1.9f, 0.5f, 8.6f), 0.15f, FRotator3f(0, 0, S * -2.5f)); K.Bolt(FVector3f(0, S * 3.3f, -19.4f), -ZZ, 0.5f); K.Cyl(Rod, FVector3f(0, S * 3.3f, -19.4f), ZZ, 0.85f, 0, 4.0f, 12); }
		}

		void DrawIntake(FMaker& K, const ItemSpec& Spec)
		{
			// Le dessous du collecteur est a Z = 0, le long du moteur.
			for (int32 I = 0; I < 4; ++I)
			{
				for (const float S : { -1.0f, 1.0f })
				{
					const float X = (I - 1.5f) * 8.0f;
					K.Tubed(Spec.Grade == 0 ? Iron : Alloy, Smoothed({ FVector3f(X, S * 9.0f, -1.0f), FVector3f(X, S * 7.5f, 3.0f), FVector3f(X, S * 3.0f, 5.5f) }, 4), 1.9f, 10);
				}
			}
			if (Spec.Grade == 0)
			{
				K.Boxed(Iron, FVector3f(0, 0, 5.0f), FVector3f(33, 8.5f, 5.5f), 1.5f);
				K.Cyl(Alloy, FVector3f(0, 0, 7.5f), ZZ, 4.5f, 0, 4.0f);
				// La casserole du filtre a air.
				K.Lathed(BlackPaint, FVector3f(0, 0, 11.0f), ZZ, { { 0, 0 }, { 12.0f, 0 }, { 13.0f, 0.8f }, { 13.0f, 1.6f }, { 12.2f, 1.8f }, { 12.2f, 5.0f }, { 13.0f, 5.2f }, { 13.0f, 6.0f }, { 11.0f, 7.0f }, { 0, 7.2f } }, 40);
				K.Cyl(Steel, FVector3f(0, 0, 18.1f), ZZ, 1.3f, 0, 1.4f, 6);
				K.Tubed(Black, { FVector3f(10, 0, 14.2f), FVector3f(21, 0, 14.0f) }, 2.8f, 14);
			}
			else if (Spec.Grade == 1)
			{
				K.Boxed(Alloy, FVector3f(0, 0, 7.5f), FVector3f(36, 11, 9), 3.0f);
				for (int32 I = 0; I < 6; ++I) { K.Boxed(Alloy, FVector3f((I - 2.5f) * 5.4f, 0, 12.2f), FVector3f(0.6f, 7.5f, 0.8f), 0.2f); }
				K.Cyl(Alloy, FVector3f(18, 0, 8), XX, 4.0f, 0, 5.0f);
				// Le filtre conique, en coton rouge.
				TArray<FVector2f> Cone = { { 0, 0 }, { 4.6f, 0 }, { 6.6f, 0.4f } };
				for (int32 I = 0; I < 14; ++I) { Cone.Add({ (I % 2 ? 5.6f : 6.4f) - 0.12f * I, 1.2f + 0.8f * I }); }
				Cone.Append({ { 4.4f, 12.6f }, { 0, 12.6f } });
				K.Lathed(Cotton, FVector3f(23, 0, 8), XX, Cone, 32);
				K.Cyl(Chrome, FVector3f(35.4f, 0, 8), XX, 4.5f, 0, 1.0f);
			}
			else
			{
				// Une trompette par conduit, sous une boite en carbone ouverte devant.
				K.Boxed(Alloy, FVector3f(0, 0, 5.2f), FVector3f(34, 10, 3), 0.8f);
				for (int32 I = 0; I < 4; ++I)
				{
					const float X = (I - 1.5f) * 8.0f;
					K.Cyl(Blue, FVector3f(X, 0, 6.5f), ZZ, 3.0f, 0, 1.6f, 20);
					K.Lathed(Alloy, FVector3f(X, 0, 8.0f), ZZ, { { 2.6f, 0 }, { 2.6f, 2.6f }, { 3.0f, 3.6f }, { 3.8f, 4.2f }, { 3.7f, 4.4f }, { 2.9f, 3.9f }, { 2.3f, 2.6f }, { 2.3f, 0 } }, 24);
					K.Cyl(Hollow, FVector3f(X, 0, 8.0f), ZZ, 2.3f, 0, 0.3f, 20, 0.0f);
				}
				K.Boxed(Carbon, FVector3f(-1.5f, 8.4f, 10.0f), FVector3f(38, 1.0f, 9.5f), 0.4f);
				K.Boxed(Carbon, FVector3f(-1.5f, -8.4f, 10.0f), FVector3f(38, 1.0f, 9.5f), 0.4f);
				K.Boxed(Carbon, FVector3f(-20.0f, 0, 10.0f), FVector3f(1.0f, 17.5f, 9.5f), 0.4f);
				K.Tubed(Red, { FVector3f(-15, 6.0f, 7.6f), FVector3f(15, 6.0f, 7.6f) }, 0.8f, 10);
			}
		}

		EInk PipeInk(const ItemSpec& Spec) { return Spec.Grade == 0 ? Iron : Spec.Grade == 1 ? Chrome : Titanium; }

		// Les collecteurs, sur le moteur : d'une culasse vers l'arriere, sous le plancher.
		void DrawHeaders(FMaker& K, const ItemSpec& Spec, const FLayout& L)
		{
			for (const FBank& B : BanksOf(L))
			{
				const float H = 0.5f * L.Length, Out = L.Half + 0.6f;
				const FVector3f End = B.P(-H + 1.0f, Out + 5.5f, Deck - 9.0f);
				for (int32 I = 0; I < L.Per; ++I)
				{
					const float X = CylinderX(L, B, I);
					const FVector3f A = B.P(X, Out, Deck + 3.4f), M = B.P(X - 1.5f, Out + 4.5f, Deck + 2.0f), C = B.P(FMath::Lerp(X, -H + 4.0f, 0.55f), Out + 5.5f + 0.5f * (I % 2), Deck - 4.5f);
					K.Tubed(PipeInk(Spec), Smoothed({ A, M, C, End }, 5), 1.75f, 12);
					K.Ring(Steel, A, B.V, 1.7f, 2.9f, 0, 0.8f, 18);
				}
				K.Cyl(PipeInk(Spec), End, -XX, 3.1f, -2.0f, 4.0f, 20);
				K.Tubed(PipeInk(Spec), Smoothed({ End - XX * 3.0f, End - XX * 8.0f, FVector3f(End.X - 14.0f, End.Y * 0.9f, -20.0f) }, 5), 2.4f, 14);
			}
		}

		// La ligne posee au sol : collecteur, tube et silencieux.
		void DrawExhaust(FMaker& K, const ItemSpec& Spec)
		{
			const EInk Pipe = PipeInk(Spec);
			for (int32 I = 0; I < 4; ++I)
			{
				const FVector3f A(44.0f - I * 9.5f, 7.0f, 8.0f);
				K.Tubed(Pipe, Smoothed({ A, A - YY * 4.0f, FVector3f(FMath::Lerp(A.X, 8.0f, 0.5f), 0.5f - 1.2f * (I % 2), 4.5f + 1.0f * (I % 2)), FVector3f(8.0f, 0, 4.0f) }, 5), 1.9f, 12);
				K.Boxed(Steel, A + YY * 0.3f, FVector3f(6.5f, 0.9f, 6.0f), 0.3f);
				K.Cyl(Hollow, A + YY * 0.6f, YY, 1.6f, 0, 0.3f, 14, 0.0f);
			}
			K.Cyl(Pipe, FVector3f(9, 0, 4), -XX, 3.3f, 0, 7.0f, 20);
			const float R = Spec.Grade == 0 ? 7.5f : Spec.Grade == 1 ? 5.6f : 4.8f;
			K.Tubed(Pipe, { FVector3f(3, 0, 4), FVector3f(-15, 0, 4), FVector3f(-48, 0, 4) }, Spec.Grade == 0 ? 2.2f : 2.9f, 14);
			K.Lathed(Spec.Grade == 2 ? Carbon : Pipe, FVector3f(-44, 0, 4), XX, { { 2.5f, 0 }, { R - 1.0f, 1.0f }, { R, 2.2f }, { R, 25.0f }, { R - 1.0f, 26.2f }, { 2.5f, 27.2f } }, 28);
			if (Spec.Grade == 0) { for (const float X : { -38.0f, -23.0f }) { K.Ring(Iron, FVector3f(X, 0, 4), XX, R, R + 0.4f, -0.8f, 0.8f, 28); } }
			if (Spec.Grade == 2) { for (const float X : { -43.0f, -18.5f }) { K.Ring(Titanium, FVector3f(X, 0, 4), XX, R - 0.2f, R + 0.3f, -0.8f, 0.8f, 28); } }
			K.Cyl(Hollow, FVector3f(-48.05f, 0, 4), XX, 1.9f, 0, 0.1f, 14, 0.0f);
		}

		void DrawTurbo(FMaker& K, const ItemSpec& Spec)
		{
			const float S = Spec.Id == "turbo_petit" ? 0.82f : Spec.Id == "turbo_gros" ? 1.25f : 1.0f;
			const bool bSport = Spec.Grade == 2;
			const auto Snail = [&](EInk Ink, float X, float R, float Thick, float Way)
			{
				K.In(Ink, [&](FOffroadMesh& M)
				{
					TArray<FVector3f> Path;
					for (int32 I = 0; I <= 40; ++I) { const float T = I / 40.0f, A = -UE_HALF_PI + Way * UE_TWO_PI * 0.93f * T; Path.Add(FVector3f(X, (R + 0.9f * T) * FMath::Cos(A), (R + 0.9f * T) * FMath::Sin(A))); }
					// La sortie part tout droit.
					const FVector3f Last = Path.Last(), Along = (Last - Path[Path.Num() - 2]).GetSafeNormal();
					for (int32 I = 1; I <= 4; ++I) { Path.Add(Last + Along * (1.6f * S * I)); }
					Horn(M, Path, [&](float T) { return Thick * (0.42f + 0.62f * FMath::Min(1.0f, T * 1.1f)); }, 14);
				});
			};
			// Compresseur devant, turbine derriere, paliers au milieu.
			const float Cold = 5.0f * S, Hot = 4.6f * S;
			Snail(bSport ? Alloy : Alloy, 5.0f * S, Cold, 2.5f * S, 1.0f);
			K.Lathed(Alloy, FVector3f(3.0f * S, 0, 0), XX, { { 0, 0 }, { Cold, 0.3f }, { Cold + 0.5f, 2.0f * S }, { Cold - 0.6f, 4.0f * S }, { 3.3f * S, 4.6f * S }, { 3.3f * S, 7.5f * S }, { 2.8f * S, 7.5f * S }, { 2.6f * S, 4.4f * S } }, 30);
			K.Cyl(Hollow, FVector3f(7.0f * S, 0, 0), XX, 2.7f * S, 0, 0.3f, 20, 0.0f);
			for (int32 I = 0; I < 9; ++I) { const float A = UE_TWO_PI * I / 9; K.Boxed(bSport ? Gold : Chrome, FVector3f(8.2f * S, 1.4f * S * FMath::Cos(A), 1.4f * S * FMath::Sin(A)), FVector3f(1.6f * S, 0.18f, 2.2f * S), 0.0f, FRotator3f(0, 25, 90 - FMath::RadiansToDegrees(A))); }
			K.Cyl(Chrome, FVector3f(8.0f * S, 0, 0), XX, 0.7f * S, 0, 1.8f * S, 10);
			Snail(bSport ? Titanium : Iron, -5.5f * S, Hot, 2.4f * S, -1.0f);
			K.Lathed(bSport ? Titanium : Iron, FVector3f(-3.5f * S, 0, 0), -XX, { { 0, 0 }, { Hot, 0.3f }, { Hot + 0.5f, 2.0f * S }, { Hot - 0.6f, 4.0f * S }, { 3.2f * S, 4.6f * S }, { 3.2f * S, 7.0f * S }, { 4.3f * S, 7.0f * S }, { 4.3f * S, 7.8f * S }, { 2.6f * S, 7.8f * S }, { 2.5f * S, 5.0f * S } }, 30);
			K.Cyl(Hollow, FVector3f(-8.5f * S, 0, 0), -XX, 2.6f * S, 0, 0.3f, 20, 0.0f);
			K.Cyl(bSport ? Blue : Iron, FVector3f(-3.6f * S, 0, 0), XX, 2.9f * S, 0, 6.8f * S, 20, 0.5f);
			// La soupape de decharge et sa tige.
			K.Cyl(bSport ? Gold : Steel, FVector3f(1.5f * S, 0, 8.6f * S), XX, 2.3f * S, 0, 2.8f * S, 20, 0.6f);
			K.Tubed(Steel, { FVector3f(1.5f * S, 0, 8.6f * S), FVector3f(-6.0f * S, 0, 7.6f * S) }, 0.3f, 6);
			if (bSport) { K.Tubed(Red, Smoothed({ FVector3f(4.3f * S, 0, 8.6f * S), FVector3f(7.0f * S, 2.0f, 9.5f * S), FVector3f(6.0f * S, 4.0f, 6.0f * S) }), 0.45f, 8); }
		}

		void DrawRadiator(FMaker& K, const ItemSpec& Spec)
		{
			// Debout, face vers +X. Le milieu a l'origine.
			const float Thick = Spec.Grade == 0 ? 3.0f : Spec.Grade == 1 ? 6.5f : 5.0f;
			const EInk Fins = Spec.Grade == 2 ? Alloy : Spec.Grade == 1 ? Copper : Grey, Tank = Spec.Grade == 0 ? Black : Spec.Grade == 1 ? Copper : Alloy;
			K.Boxed(Hollow, O3, FVector3f(Thick - 0.8f, 52, 40), 0.0f);
			for (int32 I = 0; I < 34; ++I) { K.Boxed(Fins, FVector3f(0, 0, -19.3f + I * 1.17f), FVector3f(Thick, 52, 0.42f), 0.0f); }
			for (int32 I = 0; I < 13; ++I) { K.Boxed(Spec.Grade == 1 ? Copper : Alloy, FVector3f(0, -25.0f + I * 50.0f / 12, 0), FVector3f(Thick - 0.3f, 0.45f, 40), 0.0f); }
			if (Spec.Grade == 2)
			{
				// Bacs de cote soudes, et deux ventilateurs derriere.
				for (const float S : { -1.0f, 1.0f })
				{
					K.Boxed(Tank, FVector3f(0, S * 28.0f, 0), FVector3f(Thick + 1.5f, 5.0f, 43), 1.2f);
					K.Ring(Black, FVector3f(-4.0f, S * 12.8f, 0), XX, 11.6f, 12.6f, -1.5f, 1.5f, 36);
					K.Cyl(Black, FVector3f(-4.0f, S * 12.8f, 0), XX, 3.2f, -1.8f, 1.2f, 18);
					for (int32 I = 0; I < 7; ++I) { const float A = UE_TWO_PI * I / 7; K.Boxed(Black, FVector3f(-4.0f, S * 12.8f + 7.0f * FMath::Cos(A), 7.0f * FMath::Sin(A)), FVector3f(0.5f, 9.4f, 3.0f), 0.1f, FRotator3f(0, 24, FMath::RadiansToDegrees(A))); }
				}
				for (const float Z : { -20.8f, 20.8f }) { K.Boxed(Tank, FVector3f(0, 0, Z), FVector3f(Thick, 53, 1.6f), 0.3f); }
			}
			else
			{
				for (const float S : { -1.0f, 1.0f }) { K.Boxed(Tank, FVector3f(0, 0, S * 22.0f), FVector3f(Thick + 2.5f, 54, 5.0f), 1.5f); K.Boxed(BlackPaint, FVector3f(0, S * 26.8f, 0), FVector3f(Thick + 0.6f, 1.2f, 41), 0.3f); }
				if (Spec.Grade == 1) { for (const float S : { -1.0f, 1.0f }) { K.Boxed(Steel, FVector3f(0, 0, S * 19.3f), FVector3f(Thick + 2.8f, 54.4f, 0.8f), 0.2f); } }
			}
			K.Cyl(Spec.Grade == 2 ? Blue : Steel, FVector3f(0, 17, 24.0f - (Spec.Grade == 2 ? 2.6f : 0.0f)), ZZ, 2.4f, 0, 2.0f, 18);
			K.Tubed(Tank, { FVector3f(-1, -18, 21.5f), FVector3f(-7, -18, 21.5f) }, 2.0f, 14);
			K.Tubed(Tank, { FVector3f(-1, 18, -21.0f), FVector3f(-7, 18, -21.0f) }, 2.0f, 14);
		}

		// Montes dans la jeep, la boite et le transfert n'ont pas leurs leviers : l'interieur a les siens.
		void DrawGearbox(FMaker& K, const ItemSpec& Spec, bool bLevers)
		{
			// L'entree est devant, a +X. L'axe passe par l'origine.
			const EInk Cast = Spec.Grade == 0 ? Iron : Spec.Grade == 1 ? Steel : Alloy;
			K.Lathed(Cast, O3, XX, { { 9.5f, 16.0f }, { 10.5f, 20.0f }, { 15.0f, 32.0f }, { 16.2f, 32.5f }, { 16.2f, 34.0f }, { 14.2f, 34.0f }, { 13.6f, 31.0f }, { 4.0f, 22.0f } }, 32);
			K.Cyl(Chrome, FVector3f(18, 0, 0), XX, 1.6f, 0, 18.0f, 14);
			for (int32 I = 0; I < 8; ++I) { const float A = UE_TWO_PI * (I + 0.5f) / 8; K.Bolt(FVector3f(32.5f, 15.2f * FMath::Cos(A), 15.2f * FMath::Sin(A)), -XX, 0.6f); }
			const FPlan Front{ O3, YY, ZZ, XX };
			const FOutline Shell{ { -9, -11, 3 }, { 8, -11, 3 }, { 10, -2, 3 }, { 7.5f, 9, 2 }, { -7.5f, 9, 2 }, { -10, -2, 3 } };
			K.In(Cast, [&](FOffroadMesh& M) { Plate(M, Front, Shell, {}, -14, 18, 1.0f, true); });
			const int32 Ribs = Spec.Grade == 0 ? 4 : Spec.Grade == 1 ? 7 : 9;
			for (int32 I = 0; I < Ribs; ++I) { K.In(Cast, [&](FOffroadMesh& M) { FOutline Out = Shell; for (FCorner& C : Out) { C.U *= 1.07f; C.V *= 1.06f; } const float X = -12.0f + I * 27.0f / FMath::Max(1, Ribs - 1); Plate(M, Front, Out, {}, X, X + 0.8f, 0.2f, true); }); }
			K.Lathed(Cast, O3, -XX, { { 8.0f, 13.5f }, { 7.0f, 18.0f }, { 5.2f, 30.0f }, { 6.5f, 31.0f }, { 6.5f, 34.0f }, { 3.0f, 34.0f } }, 28);
			K.Cyl(Chrome, FVector3f(-33, 0, 0), -XX, 2.0f, 0, 4.0f, 14);
			// Le couvercle et le levier.
			K.Boxed(Spec.Grade == 1 ? Blue : Spec.Grade == 2 ? Gold : Steel, FVector3f(0, 0, 9.8f), FVector3f(22, 12, 2.0f), 0.5f);
			for (const float X : { -9.5f, 0.0f, 9.5f }) { for (const float Y : { -5.0f, 5.0f }) { K.Bolt(FVector3f(X, Y, 10.8f), ZZ, 0.45f); } }
			if (!bLevers) {}
			else if (Spec.Grade == 2)
			{
				// Sequentielle : une grande tige droite, et un capteur.
				K.Tubed(Alloy, { FVector3f(-10, 0, 10), FVector3f(-10, 0, 27) }, 1.0f, 12);
				K.Cyl(Red, FVector3f(-10, 0, 26), ZZ, 2.0f, 0, 5.0f, 18, 1.2f);
				K.Cyl(Blue, FVector3f(4, 9.0f, 3), YY, 2.2f, 0, 3.0f, 16);
				K.Tubed(Red, Smoothed({ FVector3f(4, 11.5f, 3), FVector3f(-4, 13, 5), FVector3f(-14, 9, 8) }), 0.5f, 8);
			}
			else
			{
				K.Tubed(Steel, Smoothed({ FVector3f(-6, 0, 10), FVector3f(-7, 0, 18), FVector3f(-11, 0, 25) }), 0.75f, 10);
				K.Lathed(Black, FVector3f(-6, 0, 10), ZZ, { { 4.5f, 0 }, { 4.0f, 1.0f }, { 3.0f, 2.0f }, { 2.6f, 3.0f }, { 1.6f, 4.5f }, { 0, 4.6f } }, 18);
				K.Lathed(Black, FVector3f(-11, 0, 24.5f), ZZ, { { 0, 0 }, { 1.4f, 0.3f }, { 2.2f, 1.8f }, { 1.9f, 3.4f }, { 0, 4.2f } }, 18);
			}
			K.Cyl(Steel, FVector3f(-2, -9.6f, -5), -YY, 1.3f, 0, 0.8f, 6);
		}

		void DrawTransfer(FMaker& K, const ItemSpec& Spec, bool bLevers)
		{
			const EInk Cast = Spec.Grade == 0 ? Iron : Spec.Grade == 1 ? Steel : Alloy;
			const FPlan Front{ O3, YY, ZZ, XX };
			const FOutline Shell{ { -16, -9, 5 }, { -4, -10, 5 }, { 11, 1, 5 }, { 10, 10, 4 }, { -2, 10, 4 }, { -17, 2, 5 } };
			K.In(Cast, [&](FOffroadMesh& M) { Plate(M, Front, Shell, {}, -7, 7, 1.0f, true); });
			K.In(Cast, [&](FOffroadMesh& M) { FOutline Out = Shell; for (FCorner& C : Out) { C.U = (C.U + 3.0f) * 1.08f - 3.0f; C.V *= 1.1f; } Plate(M, Front, Out, {}, -0.9f, 0.9f, 0.2f, true); });
			for (const FVector2f& P : { FVector2f(-16.5f, -8.5f), FVector2f(-4, -10), FVector2f(10.5f, 1), FVector2f(10, 10), FVector2f(-2, 10), FVector2f(-17.5f, 2) }) { K.Bolt(FVector3f(0.9f, P.X * 0.98f, P.Y * 0.98f), XX, 0.5f); }
			if (Spec.Grade == 1) { for (int32 I = 0; I < 4; ++I) { K.Boxed(Cast, FVector3f(7.2f, -9.0f + I * 4.6f, 0.5f), FVector3f(1.4f, 0.8f, 13), 0.2f, FRotator3f(0, 0, -30)); } K.Boxed(Blue, FVector3f(7.5f, 4, 6), FVector3f(1.2f, 7, 4), 0.4f); }
			// Entree en haut, sorties avant et arriere plus bas.
			K.Lathed(Cast, FVector3f(6.5f, 4, 3), XX, { { 6.0f, 0 }, { 4.8f, 7.0f }, { 5.8f, 8.0f }, { 5.8f, 10.0f }, { 2.2f, 10.0f } }, 24);
			for (const float S : { -1.0f, 1.0f })
			{
				const FVector3f At(S * 6.5f, S > 0.0f ? -10.0f : 4.0f, S > 0.0f ? -3.0f : 3.0f);
				K.Lathed(Cast, At, XX * S, { { 5.0f, 0 }, { 4.0f, 6.0f }, { 2.0f, 6.0f } }, 24);
				K.Cyl(Spec.Grade == 2 ? Gold : Steel, At + XX * (S * 6.0f), XX * S, 4.6f, 1.0f, 2.6f, 20);
				K.Cyl(Chrome, At + XX * (S * 5.0f), XX * S, 1.8f, 0, 3.5f, 14);
			}
			if (!bLevers) { return; }
			K.Tubed(Steel, Smoothed({ FVector3f(-2, 2, 9), FVector3f(-3, 2, 15), FVector3f(-7, 2, 19) }), 0.6f, 8);
			K.Cyl(Spec.Grade == 2 ? Red : Black, FVector3f(-7.0f, 2, 18.6f), ZZ, 1.5f, 0, 2.6f, 14, 1.0f);
		}

		void DrawShaft(FMaker& K, const ItemSpec& Spec)
		{
			const float H = 0.5f * Spec.LengthCm - 6.0f, R = Spec.Grade == 1 ? 4.2f : Spec.Grade == 2 ? 4.0f : 3.2f;
			const EInk Body = Spec.Grade == 0 ? BlackPaint : Spec.Grade == 1 ? Steel : Carbon, Joint = Spec.Grade == 2 ? Alloy : Steel;
			K.Cyl(Body, O3, XX, R, -H + 4, H - 4, 24);
			if (Spec.Grade == 1) { for (const float X : { -0.5f * H, 0.5f * H }) { K.Ring(Yellow, FVector3f(X, 0, 0), XX, R, R + 0.06f, -1.6f, 1.6f, 24); } }
			for (const float S : { -1.0f, 1.0f })
			{
				K.Lathed(Joint, XX * (S * (H - 5.0f)), XX * S, { { R + 0.25f, 0 }, { R + 0.35f, 2.5f }, { 2.5f, 4.5f }, { 0, 4.5f } }, 24);
				// La fourche et son croisillon.
				for (const float Y : { -1.0f, 1.0f }) { K.Boxed(Joint, FVector3f(S * (H + 0.8f), Y * 2.9f, 0), FVector3f(4.6f, 1.3f, 3.4f), 0.5f); K.Boxed(Joint, FVector3f(S * (H + 4.0f), 0, Y * 2.9f), FVector3f(4.2f, 3.4f, 1.3f), 0.5f); }
				K.Cyl(Chrome, FVector3f(S * (H + 2.4f), 0, 0), YY, 0.9f, -3.8f, 3.8f, 12);
				K.Cyl(Chrome, FVector3f(S * (H + 2.4f), 0, 0), ZZ, 0.9f, -3.8f, 3.8f, 12);
				K.Cyl(Joint, XX * (S * (H + 5.2f)), XX * S, 4.6f, 0, 1.3f, 24);
			}
			// Le coulisseau.
			K.Cyl(Chrome, XX * (H - 14.0f), XX, R + 0.5f, 0, 7.0f, 20);
		}

		void DrawAxle(FMaker& K, const ItemSpec& Spec)
		{
			const bool bFront = Spec.Kind == ItemKind::FrontAxle;
			const EInk Body = Spec.Grade == 0 ? BlackPaint : Spec.Grade == 1 ? Steel : Alloy;
			const float R = Spec.Grade == 1 ? 5.0f : 4.0f, Nose = bFront ? -1.0f : 1.0f, At = bFront ? -10.0f : 0.0f;
			K.Cyl(Body, O3, YY, R, -64, 64, 22);
			// Le nez du pont, son couvercle et l'entree de l'arbre.
			K.Lathed(Body, YY * At, XX, { { 0, -11.0f }, { 8.0f, -10.0f }, { 11.5f, -6.0f }, { 12.5f, 0 }, { 11.5f, 6.0f }, { 8.0f, 10.0f }, { 0, 11.0f } }, 28);
			K.Lathed(Body, FVector3f(Nose * 8.0f, At, 0), XX * Nose, { { 7.5f, 0 }, { 5.0f, 7.0f }, { 4.4f, 13.0f }, { 2.0f, 13.0f } }, 22);
			K.Cyl(Steel, FVector3f(Nose * 21.0f, At, 0), XX * Nose, 4.6f, 0, 1.8f, 20);
			K.Lathed(Spec.Grade == 1 ? Red : Spec.Grade == 2 ? Gold : Iron, FVector3f(-Nose * 6.0f, At, 0), -XX * Nose, { { 12.6f, 0 }, { 12.6f, 1.0f }, { 10.5f, 2.0f }, { 8.0f, 5.2f }, { 0, 6.2f } }, 24);
			for (int32 I = 0; I < 10; ++I) { const float A = UE_TWO_PI * I / 10; K.Bolt(FVector3f(-Nose * 7.0f, At + 11.6f * FMath::Cos(A), 11.6f * FMath::Sin(A)), -XX * Nose, 0.5f); }
			if (Spec.Grade == 1)
			{
				// Un treillis de renfort par-dessus.
				for (const float S : { -1.0f, 1.0f }) { K.Tubed(Steel, { FVector3f(0, At + S * 16.0f, 12.5f), FVector3f(0, S * 52.0f, 4.0f) }, 1.6f, 12); K.Tubed(Steel, { FVector3f(0, At + S * 16.0f, 12.5f), FVector3f(0, At + S * 22.0f, 2.0f) }, 1.3f, 10); }
				K.Tubed(Steel, { FVector3f(0, At - 16.0f, 12.5f), FVector3f(0, At + 16.0f, 12.5f) }, 1.6f, 12);
			}
			if (Spec.Grade == 2) { for (int32 I = 0; I < 5; ++I) { K.Ring(Alloy, YY * (At + (I - 2) * 3.6f), YY, 8.0f, 13.4f, -0.3f, 0.3f, 28); } }
			for (const float S : { -1.0f, 1.0f })
			{
				K.Boxed(Body, FVector3f(0, S * 48.0f, R), FVector3f(13, 11, 2.0f), 0.5f);
				K.Boxed(Body, FVector3f(-6.0f, S * 42.0f, -R), FVector3f(5, 2.0f, 9), 0.5f);
				if (bFront) { K.Lathed(Spec.Grade == 2 ? Alloy : Iron, YY * (S * 60.0f), YY * S, { { 0, 0 }, { 6.0f, 1.0f }, { 8.0f, 4.0f }, { 7.0f, 8.0f }, { 4.0f, 10.0f }, { 0, 10.0f } }, 24); }
				K.Cyl(Steel, YY * (S * 64.0f), YY * S, 7.2f, 2, 4.2f, 28);
				K.Cyl(Chrome, YY * (S * 66.0f), YY * S, 3.0f, 0, 5.0f, 20);
				for (int32 I = 0; I < 5; ++I) { const float A = UE_TWO_PI * I / 5; K.Cyl(Chrome, FVector3f(5.6f * FMath::Cos(A), S * 67.5f, 5.6f * FMath::Sin(A)), YY * S, 0.6f, 0, 3.4f, 8); }
			}
		}

		// Un ressort debout, le bas a Z = 0. Mounted : comprime a la longueur donnee.
		float SpringFree(const ItemSpec& Spec) { return 36.0f + 100.0f * static_cast<float>(Spec.LiftM) + (Spec.SpringRate > 40000.0 && Spec.LiftM == 0.0 ? 1.0f : 0.0f); }
		void DrawSpring(FMaker& K, const ItemSpec& Spec)
		{
			const float Tall = SpringFree(Spec), Wire = 0.55f + 0.0000155f * Spec.SpringRate, Turns = Spec.SpringRate > 50000.0 ? 5.0f : Spec.SpringRate < 26000.0 ? 8.5f : 7.0f, R = 6.0f;
			const EInk Ink = Spec.Id == "ressort_origine" ? BlackPaint : Spec.Id == "ressort_souple" ? Grey : Spec.Id == "ressort_ferme" ? Blue : Spec.Id == "ressort_rehausse" ? Yellow : Spec.Id == "ressort_long" ? Orange : Red;
			TArray<FVector3f> Path;
			const int32 N = FMath::RoundToInt32(Turns * 20);
			for (int32 I = 0; I <= N; ++I)
			{
				// Les deux bouts sont a plat.
				const float T = static_cast<float>(I) / N, Lap = T * Turns, Flat = FMath::SmoothStep(0.0f, 1.0f, FMath::Min3(Lap, Turns - Lap, 1.0f));
				const float Z = FMath::Lerp(T < 0.5f ? 0.0f : 1.0f, FMath::Clamp((Lap - 0.6f) / (Turns - 1.2f), 0.0f, 1.0f), Flat);
				Path.Add(FVector3f(R * FMath::Cos(UE_TWO_PI * Lap), R * FMath::Sin(UE_TWO_PI * Lap), Wire + Z * (Tall - 2.0f * Wire)));
			}
			K.Tubed(Ink, Path, Wire, 10);
			if (Spec.Grade == 2) { for (const float Z : { 0.0f, Tall }) { K.Ring(Blue, ZZ * Z, ZZ, 4.0f, 7.6f, -0.6f, 0.6f, 32); } }
		}

		void DrawDamper(FMaker& K, const ItemSpec& Spec)
		{
			// Debout : l'oeil du bas a Z = 0, celui du haut a 50.
			const float R = Spec.Grade == 0 ? 2.5f : Spec.Grade == 1 ? 3.2f : 3.4f;
			const EInk Body = Spec.Grade == 0 ? BlackPaint : Spec.Grade == 1 ? Yellow : Gold;
			for (const float Z : { 0.0f, 48.0f }) { K.Ring(Steel, ZZ * Z, YY, 0.9f, 2.0f, -1.6f, 1.6f, 20); K.Ring(Rubber, ZZ * Z, YY, 0.6f, 1.2f, -1.9f, 1.9f, 16); }
			K.Cyl(Body, O3, ZZ, R, 1.8f, 27.0f, 26, 0.6f);
			K.Cyl(Chrome, O3, ZZ, 0.85f, 27.0f, 47.0f, 16);
			if (Spec.Grade == 0) { K.Lathed(BlackPaint, O3, ZZ, { { R + 0.35f, 24.0f }, { R + 0.35f, 44.5f }, { 1.0f, 45.5f }, { 0, 45.5f } }, 24); }
			if (Spec.Grade == 1)
			{
				TArray<FVector2f> Boot = { { 2.8f, 26.5f } };
				for (int32 I = 0; I < 15; ++I) { Boot.Add({ I % 2 ? 2.1f : 3.1f, 27.2f + 1.2f * I }); }
				Boot.Add({ 1.0f, 45.4f });
				K.Lathed(Red, O3, ZZ, Boot, 24);
			}
			if (Spec.Grade == 2)
			{
				// Le filetage, sa bague, et le reservoir a cote.
				TArray<FVector2f> Thread;
				for (int32 I = 0; I < 24; ++I) { Thread.Add({ R + (I % 2 ? 0.28f : 0.05f), 9.0f + 0.7f * I }); }
				K.Lathed(Gold, O3, ZZ, Thread, 26);
				K.Ring(Blue, ZZ * 20.0f, ZZ, R, R + 1.3f, -1.0f, 1.0f, 12);
				K.Cyl(Blue, O3, ZZ, R + 0.3f, 26.0f, 29.0f, 24);
				K.Cyl(Gold, FVector3f(7.2f, 0, 0), ZZ, 2.3f, 6, 22, 24, 0.5f);
				for (const float Z : { 5.0f, 21.5f }) { K.Cyl(Blue, FVector3f(7.2f, 0, Z), ZZ, 2.5f, 0, 1.8f, 24); }
				K.Tubed(Black, Smoothed({ FVector3f(7.2f, 0, 23), FVector3f(6.2f, 0, 28), FVector3f(3.0f, 0, 28) }), 0.6f, 10);
				K.Boxed(Alloy, FVector3f(5.0f, 0, 14), FVector3f(3.0f, 2.0f, 1.4f), 0.3f);
			}
		}

		// Un frein, l'axe de la roue selon Y, l'exterieur vers +Y.
		void DrawBrake(FMaker& K, const ItemSpec& Spec)
		{
			const float R = Spec.Grade == 0 ? 13.0f : Spec.Grade == 1 ? 14.6f : 16.0f;
			const int32 Holes = Spec.Grade == 2 ? 36 : 0;
			const FPlan Face{ O3, XX, ZZ, YY };
			TArray<FOutline> Cut = { Circle(0, 0, 0.52f * R, 30) };
			for (int32 I = 0; I < Holes; ++I) { const float A = UE_TWO_PI * I / Holes, Far = R * (0.62f + 0.11f * (I % 3) + 0.03f); Cut.Add(Circle(Far * FMath::Cos(A), Far * FMath::Sin(A), 0.55f, 8)); }
			const auto Disc = [&](float W0, float W1) { K.In(Spec.Grade == 2 ? Chrome : Steel, [&](FOffroadMesh& M) { Plate(M, Face, Circle(0, 0, R, 56), Cut, W0, W1, 0.1f, true); }); };
			if (Spec.Grade == 0) { Disc(-0.7f, 0.7f); }
			else
			{
				// Ventile : deux joues et des ailettes.
				Disc(0.6f, 1.4f);
				Disc(-1.4f, -0.6f);
				for (int32 I = 0; I < 36; ++I) { const float A = 10.0f * I; const FVector3f Out(FMath::Cos(FMath::DegreesToRadians(A)), 0, FMath::Sin(FMath::DegreesToRadians(A))); K.Boxed(Iron, Out * (0.77f * R), FVector3f(0.42f * R, 1.3f, 0.5f), 0.0f, FRotator3f(A, 0, 0)); }
			}
			if (Spec.Grade == 1) { for (int32 I = 0; I < 6; ++I) { const float A = 60.0f * I; for (const float S : { -1.0f, 1.0f }) { K.Boxed(Hollow, FQuat4f(FRotator3f(A, 0, 0)).RotateVector(FVector3f(0.76f * R, S * 1.41f, 0)), FVector3f(0.36f * R, 0.06f, 0.4f), 0.0f, FRotator3f(A + 35.0f, 0, 0)); } } }
			// Le bol et les goujons.
			K.Lathed(Spec.Grade == 2 ? Blue : Iron, O3, YY, { { 0.55f * R, -0.5f }, { 0.55f * R, 0.9f }, { 7.6f, 1.2f }, { 7.2f, 4.0f }, { 3.4f, 4.2f }, { 3.2f, 5.6f }, { 0, 5.8f } }, 32);
			for (int32 I = 0; I < 5; ++I) { const float A = UE_TWO_PI * I / 5 + UE_HALF_PI; K.Cyl(Chrome, FVector3f(5.6f * FMath::Cos(A), 4.0f, 5.6f * FMath::Sin(A)), YY, 0.6f, 0, 2.6f, 8); }
			// L'etrier, a l'arriere du disque.
			const float Arc = Spec.Grade == 0 ? 20.0f : Spec.Grade == 1 ? 27.0f : 36.0f, Out = R + 1.3f, In = 0.62f * R, Wide = Spec.Grade == 0 ? 3.2f : 4.4f;
			const EInk Ink = Spec.Grade == 0 ? Iron : Spec.Grade == 1 ? Blue : Gold;
			FOutline Shape;
			for (int32 I = 0; I <= 14; ++I) { const float A = UE_PI + FMath::DegreesToRadians(FMath::Lerp(-Arc, Arc, I / 14.0f)); Shape.Add({ Out * FMath::Cos(A), Out * FMath::Sin(A), 0.0f }); }
			for (int32 I = 8; I >= 0; --I) { const float A = UE_PI + FMath::DegreesToRadians(FMath::Lerp(-Arc, Arc, I / 8.0f)); Shape.Add({ In * FMath::Cos(A), In * FMath::Sin(A), 0.0f }); }
			for (const float S : { -1.0f, 1.0f }) { K.In(Ink, [&](FOffroadMesh& M) { Plate(M, Face, Shape, {}, S > 0.0f ? 1.7f : -Wide, S > 0.0f ? Wide : -1.7f, 0.5f, true); }); }
			const int32 Pots = Spec.Grade == 0 ? 1 : Spec.Grade == 1 ? 2 : 3;
			for (int32 I = 0; I < Pots; ++I) { const float A = UE_PI + FMath::DegreesToRadians((I - 0.5f * (Pots - 1)) * 22.0f); for (const float S : { -1.0f, 1.0f }) { K.Cyl(Ink, FVector3f(0.82f * R * FMath::Cos(A), S * (Wide - 0.2f), 0.82f * R * FMath::Sin(A)), YY * S, 2.1f, 0, 0.9f, 18); } }
			for (const float A : { -0.8f, 0.8f }) { const float B = UE_PI + FMath::DegreesToRadians(Arc * A); K.In(Ink, [&](FOffroadMesh& M) { Box(M, FVector3f(Out * 0.97f * FMath::Cos(B), 0, Out * 0.97f * FMath::Sin(B)), FVector3f(1.6f, 4.5f, 3.4f), 0.5f, FRotator3f(FMath::RadiansToDegrees(B), 0, 0)); }); }
		}

		// --- Roues ---------------------------------------------------------------

		struct FRow { float Y, Long, Wide, Tall, Skew; int32 Count; float Phase, Fall; };
		struct FTyre { TArray<FRow> Rows; float Height; EInk RimInk; int32 Spokes; float RimR; int32 Band; bool bBeadlock, bSteelRim, bStuds; };
		FTyre TyreOf(const ItemSpec& Spec)
		{
			// Y, Wide : part de la largeur. Long : part du pas entre deux pains.
			const std::string& Id = Spec.Id;
			if (Id == "roue_etroite") { return { { { -0.34f, 0.97f, 0.16f, 1, 0, 60, 0, 0 }, { -0.11f, 0.97f, 0.16f, 1, 0, 60, 0.5f, 0 }, { 0.11f, 0.97f, 0.16f, 1, 0, 60, 0, 0 }, { 0.34f, 0.97f, 0.16f, 1, 0, 60, 0.5f, 0 } }, 1.3f, BlackPaint, 8, 20.6f, -1, false, true, false }; }
			if (Id == "roue_large") { return { { { -0.40f, 0.62f, 0.17f, 1, 0, 28, 0, 1 }, { -0.20f, 0.66f, 0.17f, 1, 20, 28, 0.5f, 0 }, { 0.0f, 0.66f, 0.17f, 1, -20, 28, 0, 0 }, { 0.20f, 0.66f, 0.17f, 1, 20, 28, 0.5f, 0 }, { 0.40f, 0.62f, 0.17f, 1, 0, 28, 0, -1 } }, 1.9f, Alloy, 6, 20.6f, -1, false, false, false }; }
			if (Id == "roue_crampons") { return { { { -0.36f, 0.46f, 0.28f, 1, 8, 17, 0, 1 }, { -0.12f, 0.44f, 0.24f, 1, 32, 17, 0.35f, 0 }, { 0.12f, 0.44f, 0.24f, 1, -32, 17, 0.85f, 0 }, { 0.36f, 0.46f, 0.28f, 1, -8, 17, 0.5f, -1 } }, 3.4f, BlackPaint, 6, 20.6f, -1, true, false, false }; }
			if (Id == "roue_tendre") { return { { { -0.38f, 0.74f, 0.24f, 1, 0, 20, 0, 1 }, { -0.13f, 0.78f, 0.24f, 1, 12, 20, 0.5f, 0 }, { 0.13f, 0.78f, 0.24f, 1, 12, 20, 0, 0 }, { 0.38f, 0.74f, 0.24f, 1, 0, 20, 0.5f, -1 } }, 2.2f, Alloy, 5, 20.6f, Green, true, false, false }; }
			if (Id == "roue_hiver" || Id == "roue_cloutee") { return { { { -0.38f, 0.70f, 0.20f, 1, 10, 44, 0, 1 }, { -0.15f, 0.62f, 0.22f, 1, 38, 44, 0.3f, 0 }, { 0.15f, 0.62f, 0.22f, 1, -38, 44, 0.3f, 0 }, { 0.38f, 0.70f, 0.20f, 1, -10, 44, 0, -1 } }, 1.8f, Id == "roue_hiver" ? Grey : BlackPaint, 8, 20.6f, Id == "roue_hiver" ? Blue : White, false, true, Id == "roue_cloutee" }; }
			if (Id == "roue_rallye") { return { { { -0.39f, 0.72f, 0.18f, 1, 0, 32, 0, 1 }, { -0.195f, 0.72f, 0.165f, 1, 0, 32, 0.5f, 0 }, { 0.0f, 0.72f, 0.165f, 1, 0, 32, 0, 0 }, { 0.195f, 0.72f, 0.165f, 1, 0, 32, 0.5f, 0 }, { 0.39f, 0.72f, 0.18f, 1, 0, 32, 0, -1 } }, 1.5f, White, 9, 20.0f, Yellow, false, false, false }; }
			if (Id == "roue_slick") { return { {}, 0.0f, Gold, 10, 21.6f, Red, false, false, false }; }
			return { { { -0.135f, 0.72f, 0.20f, 1, 14, 30, 0, 0 }, { 0.135f, 0.72f, 0.20f, 1, 14, 30, 0.5f, 0 }, { 0.38f, 0.67f, 0.22f, 1, 0, 30, 0.25f, -1 }, { -0.38f, 0.67f, 0.22f, 1, 0, 30, 0.75f, 1 } }, 1.5f, Alloy, 5, 20.6f, -1, false, false, false };
		}

		void DrawWheel(FMaker& K, const ItemSpec& Spec, bool bWorn)
		{
			const FTyre T = TyreOf(Spec);
			const float R = 100.0f * Spec.RadiusM, W = 100.0f * Spec.WidthM, H = 0.5f * W, B = T.RimR, Base = R - FMath::Max(0.25f, T.Height), Tall = T.Height * (bWorn ? 0.38f : 1.0f);
			// La carcasse, flancs compris.
			const float Side = Base - B, C = H - 0.1f;
			K.Lathed(Rubber, O3, YY, { { B, -0.78f * C }, { B + 0.06f * Side, -0.88f * C }, { B + 0.24f * Side, -0.97f * C }, { B + 0.50f * Side, -C }, { B + 0.74f * Side, -0.97f * C }, { B + 0.92f * Side, -0.90f * C }, { Base, -0.78f * C }, { Base + 0.25f, -0.4f * C }, { Base + 0.25f, 0.4f * C }, { Base, 0.78f * C }, { B + 0.92f * Side, 0.90f * C }, { B + 0.74f * Side, 0.97f * C }, { B + 0.50f * Side, C }, { B + 0.24f * Side, 0.97f * C }, { B + 0.06f * Side, 0.88f * C }, { B, 0.78f * C } }, 64);
			for (const FRow& Row : T.Rows)
			{
				const float Step = 360.0f / Row.Count, Long = Row.Long * UE_TWO_PI * R / Row.Count;
				K.In(Rubber, [&](FOffroadMesh& M)
				{
					for (int32 I = 0; I < Row.Count; ++I)
					{
						FOffroadMesh One;
						const float Top = Base + 0.2f + Tall - (Row.Fall != 0.0f ? 0.25f : 0.0f);
						Box(One, FVector3f(0, Row.Y * W, Top - 0.5f * (Tall + 0.9f)), FVector3f(Long, Row.Wide * W, Tall + 0.9f), 0.0f, FRotator3f(0, Row.Skew, Row.Fall * 11.0f));
						M.Append(One, FTransform3f(FQuat4f(YY, FMath::DegreesToRadians(Step * (I + Row.Phase)))));
					}
				});
				if (T.bStuds)
				{
					for (int32 I = 0; I < Row.Count; I += 2)
					{
						const float A = FMath::DegreesToRadians(Step * (I + Row.Phase));
						const FVector3f Out(FMath::Sin(A), 0, FMath::Cos(A));
						K.Cyl(Chrome, Out * (Base + 0.1f + Tall) + YY * (Row.Y * W), Out, 0.42f, 0, 0.45f, 6, 0.1f);
					}
				}
			}
			if (T.Rows.IsEmpty() && !bWorn) { for (const float Y : { -0.22f, 0.22f }) { K.Ring(Hollow, YY * (Y * W), YY, Base, Base + 0.29f, -0.35f, 0.35f, 64); } }
			// Un anneau de couleur sur le flanc dit quel pneu c'est.
			if (T.Band >= 0) { K.Lathed(static_cast<EInk>(T.Band), O3, YY, { { B + 0.66f * Side, 0.985f * C + 0.10f }, { B + 0.56f * Side, C + 0.06f } }, 64); }
			// La jante.
			const float D = 0.80f * C;
			K.Lathed(T.RimInk, O3, YY, { { B - 1.2f, -D }, { B + 1.1f, -D }, { B + 1.1f, -D + 0.8f }, { B - 0.3f, -D + 1.6f }, { B - 1.0f, 0 }, { B - 0.3f, D - 1.6f }, { B + 1.1f, D - 0.8f }, { B + 1.1f, D }, { B + 0.3f, D + 0.4f }, { B - 0.5f, D }, { B - 1.3f, 0.7f * D }, { B - 1.7f, 0.2f * D }, { B - 2.1f, -0.8f * D }, { B - 1.2f, -D } }, 48);
			const FPlan Face{ O3, XX, ZZ, YY };
			const float Plane = 0.34f * D, RimIn = B - 1.0f;
			TArray<FOutline> Gaps;
			for (int32 I = 0; I < T.Spokes; ++I)
			{
				const float A = UE_TWO_PI * I / T.Spokes + UE_HALF_PI, Span = UE_PI / T.Spokes;
				const auto At = [A](float Off, float Far, float Round) { return FCorner{ Far * FMath::Cos(A + Off), Far * FMath::Sin(A + Off), Round }; };
				if (T.bSteelRim) { Gaps.Add(Circle(14.6f * FMath::Cos(A), 14.6f * FMath::Sin(A), 2.1f, 14)); }
				else { const float In = T.Spokes > 7 ? 8.4f : 9.0f, K0 = 0.40f * Span, K1 = 0.68f * Span; Gaps.Add({ At(-K0, In, 0.9f), At(-K1, RimIn - 2.0f, 1.2f), At(-0.25f * Span, RimIn - 1.3f, 5), At(0.25f * Span, RimIn - 1.3f, 5), At(K1, RimIn - 2.0f, 1.2f), At(K0, In, 0.9f) }); }
			}
			K.In(T.RimInk, [&](FOffroadMesh& M) { Plate(M, Face, Circle(0, 0, RimIn, 48), Gaps, Plane, Plane + (T.bSteelRim ? 1.4f : 2.6f), 0.6f); });
			K.Lathed(Spec.Grade == 2 ? Red : T.RimInk == BlackPaint ? Steel : T.RimInk, YY * Plane, YY, { { 4.0f, 2.2f }, { 3.8f, 4.0f }, { 3.2f, 4.5f }, { 0, 4.7f } }, 24);
			for (int32 I = 0; I < 5; ++I) { const float A = UE_TWO_PI * (I + 0.5f) / 5 + UE_HALF_PI; K.Bolt(FVector3f(6.0f * FMath::Cos(A), Plane + (T.bSteelRim ? 1.3f : 2.5f), 6.0f * FMath::Sin(A)), YY, 0.95f); }
			if (T.bBeadlock)
			{
				K.Ring(T.RimInk == BlackPaint ? Red : BlackPaint, YY * (D + 0.3f), YY, B - 1.2f, B + 1.6f, 0, 0.9f, 48);
				for (int32 I = 0; I < 20; ++I) { const float A = UE_TWO_PI * I / 20; K.Bolt(FVector3f((B + 0.2f) * FMath::Cos(A), D + 1.1f, (B + 0.2f) * FMath::Sin(A)), YY, 0.5f); }
			}
		}

		// --- Chaines ----------------------------------------------------------------

		// Des maillons le long d'un trace, un sur deux tourne d'un quart de tour. Out : de quel cote est le dehors.
		void Links(FMaker& K, EInk Ink, const TArray<FVector3f>& Path, float Long, float Wire, const TFunctionRef<FVector3f(const FVector3f&)>& Out, bool bClosed)
		{
			TArray<float> Far = { 0.0f };
			const int32 N = Path.Num();
			for (int32 I = 1; I < N + (bClosed ? 1 : 0); ++I) { Far.Add(Far.Last() + FVector3f::Dist(Path[I % N], Path[I - 1])); }
			const float Pitch0 = Long - 2.6f * Wire;
			int32 Count = FMath::Max(1, FMath::RoundToInt32(Far.Last() / Pitch0));
			if (bClosed) { Count += Count % 2; }
			const float Wide = 0.30f * Long;
			K.In(Ink, [&](FOffroadMesh& M)
			{
				int32 Near = 0;
				for (int32 I = 0; I < Count; ++I)
				{
					const float S = (I + 0.5f) * Far.Last() / Count;
					while (Near + 2 < Far.Num() && Far[Near + 1] < S) { ++Near; }
					const FVector3f A = Path[Near % N], B = Path[(Near + 1) % N], At = FMath::Lerp(A, B, (S - Far[Near]) / FMath::Max(0.001f, Far[Near + 1] - Far[Near])), Way = (B - A).GetSafeNormal();
					const FVector3f Up = Out(At), Side = FVector3f::CrossProduct(Way, Up).GetSafeNormal(), Flat = I % 2 ? (Side * 0.80f + Up * 0.60f) : (Side * 0.80f - Up * 0.60f);
					TArray<FVector3f> Loop;
					for (int32 J = 0; J < 8; ++J) { const float T = UE_TWO_PI * (J + 0.5f) / 8; Loop.Add(At + Way * ((0.5f * Long - Wire) * FMath::Clamp(1.25f * FMath::Cos(T), -1.0f, 1.0f)) + Flat * (Wide * FMath::Sin(T))); }
					Tube(M, Loop, Wire, 5, true);
				}
			});
		}

		constexpr float ChainR = 37.0f, ChainW = 20.0f;

		void DrawChain(FMaker& K, const ItemSpec& Spec, bool bLoose)
		{
			const bool bStrong = Spec.Grade > 0;
			const float Wire = bStrong ? 0.46f : 0.34f, Long = bStrong ? 4.0f : 3.4f, H = 0.5f * ChainW;
			const EInk Ink = Steel;
			if (bLoose)
			{
				// En tas, comme on la pose.
				TArray<FVector3f> Pile;
				for (int32 I = 0; I <= 210; ++I) { const float T = I / 210.0f, A = UE_TWO_PI * 6.0f * T, R = 5.0f + 9.0f * (0.5f + 0.5f * FMath::Sin(T * 17.0f)); Pile.Add(FVector3f(R * FMath::Cos(A), 0.9f * R * FMath::Sin(A), 0.8f + 7.0f * T * (1.25f - 0.055f * R))); }
				Links(K, Ink, Pile, Long, Wire, [](const FVector3f&) { return ZZ; }, false);
				K.Tubed(bStrong ? Orange : Red, Smoothed({ FVector3f(-9, 8, 3.5f), FVector3f(0, 14, 3.0f), FVector3f(11, 9, 3.5f), FVector3f(14, -2, 3.0f) }), 0.55f, 8);
				return;
			}
			const auto Ring = [&](float R, float Y) { TArray<FVector3f> P; for (int32 I = 0; I < 72; ++I) { const float A = UE_TWO_PI * I / 72; P.Add(FVector3f(R * FMath::Sin(A), Y, R * FMath::Cos(A))); } return P; };
			const auto Out = [](const FVector3f& P) { const FVector3f Radial = FVector3f(P.X, 0, P.Z).GetSafeNormal(); return (Radial + YY * (FMath::Abs(P.Y) > 8.5f ? FMath::Sign(P.Y) * 1.2f : 0.0f)).GetSafeNormal(); };
			for (const float S : { -1.0f, 1.0f }) { Links(K, Ink, Ring(ChainR - 6.5f, S * (H + 0.7f)), Long, 0.85f * Wire, [S](const FVector3f&) { return YY * S; }, true); }
			// En travers du pneu : droites, ou en zigzag pour la renforcee.
			const int32 Count = bStrong ? 20 : 16;
			for (int32 I = 0; I < Count; ++I)
			{
				const float Lean = bStrong ? (I % 2 ? -1.0f : 1.0f) * UE_PI / Count : 0.0f, Mid = UE_TWO_PI * (I + 0.5f) / Count;
				TArray<FVector3f> P;
				const FVector2f Knots[] = { { ChainR - 6.5f, -H - 0.7f }, { ChainR - 2.5f, -H - 0.5f }, { ChainR + 0.1f, -H + 1.6f }, { ChainR + 0.55f, -4 }, { ChainR + 0.55f, 4 }, { ChainR + 0.1f, H - 1.6f }, { ChainR - 2.5f, H + 0.5f }, { ChainR - 6.5f, H + 0.7f } };
				for (const FVector2f& Q : Knots) { const float A = Mid + Lean * Q.Y / H; P.Add(FVector3f(Q.X * FMath::Sin(A), Q.Y, Q.X * FMath::Cos(A))); }
				Links(K, Ink, P, Long, Wire, Out, false);
				if (bStrong) { for (const float Y : { -5.0f, 0.0f, 5.0f }) { const float A = Mid + Lean * Y / H; const FVector3f N(FMath::Sin(A), 0, FMath::Cos(A)); K.Cyl(Chrome, N * (ChainR + 0.5f) + YY * Y, N, 0.5f, 0, 1.0f, 6, 0.1f); } }
			}
			// Le tendeur de couleur, dehors.
			TArray<FVector3f> Pull;
			for (int32 I = 0; I < 5; ++I) { const float A = UE_TWO_PI * I * 2 / 5; Pull.Add(FVector3f((ChainR - 7.0f) * FMath::Sin(A), H + 1.1f, (ChainR - 7.0f) * FMath::Cos(A))); }
			TArray<FVector3f> Curve;
			for (int32 I = 0; I < 40; ++I) { const float A = UE_TWO_PI * I / 40, R = ChainR - 9.5f + 2.2f * FMath::Cos(A * (bStrong ? 10 : 8)); Curve.Add(FVector3f(R * FMath::Sin(A), H + 1.0f, R * FMath::Cos(A))); }
			K.Tubed(bStrong ? Orange : Red, Curve, 0.42f, 6, true);
		}

		// --- Assemblage ----------------------------------------------------------------

		// Un bloc qui va avec cette culasse : c'est lui qui donne les dimensions.
		FLayout HeadLayout(const ItemSpec& Head)
		{
			const ItemSpec* Block = FindSpec(Head.Fits);
			return Block ? LayoutOf(*Block) : FLayout();
		}

		FOffroadMesh Draw(const ItemSpec& Spec, bool bWorn, EPose Pose, bool bLeft, const FLayout* On)
		{
			FMaker K;
			switch (Spec.Kind)
			{
			case ItemKind::EngineBlock: DrawBlock(K, Spec); break;
			case ItemKind::CylinderHead: DrawHeads(K, Spec, HeadLayout(Spec), Pose == EPose::Loose); break;
			case ItemKind::Piston: DrawPiston(K, Spec); break;
			case ItemKind::Intake: DrawIntake(K, Spec); break;
			case ItemKind::Exhaust: if (Pose == EPose::Mounted && On) { DrawHeaders(K, Spec, *On); } else { DrawExhaust(K, Spec); } break;
			case ItemKind::Turbo: DrawTurbo(K, Spec); break;
			case ItemKind::Radiator: DrawRadiator(K, Spec); break;
			case ItemKind::Gearbox: DrawGearbox(K, Spec, Pose == EPose::Loose); break;
			case ItemKind::TransferCase: DrawTransfer(K, Spec, Pose == EPose::Loose); break;
			case ItemKind::FrontShaft: case ItemKind::RearShaft: DrawShaft(K, Spec); break;
			case ItemKind::FrontAxle: case ItemKind::RearAxle: DrawAxle(K, Spec); break;
			case ItemKind::Spring: DrawSpring(K, Spec); break;
			case ItemKind::Damper: DrawDamper(K, Spec); break;
			case ItemKind::Brake: DrawBrake(K, Spec); break;
			case ItemKind::Wheel: DrawWheel(K, Spec, bWorn); break;
			case ItemKind::Chain: DrawChain(K, Spec, Pose == EPose::Loose); break;
			case ItemKind::Misc: break;
			}
			if (bLeft) { K.MirrorY(); }
			return MoveTemp(K.M);
		}

		// Comment chaque piece se pose : debout, ou couchee.
		FRotator RestTurn(const ItemSpec& Spec)
		{
			switch (Spec.Kind)
			{
			case ItemKind::Wheel: return FRotator(0, 0, 90);              // a plat, le dehors vers le haut
			case ItemKind::Brake: return FRotator(0, 0, 90);
			case ItemKind::Damper: return FRotator(-90, 0, 0);
			case ItemKind::FrontAxle: case ItemKind::RearAxle: return FRotator(0, 90, 0);
			default: return FRotator::ZeroRotator;
			}
		}

		struct FKey
		{
			const ItemSpec* Spec;
			uint32 Form;     // usee, posee, gauche, et le moteur qui porte ces collecteurs
			bool operator==(const FKey& Other) const { return Spec == Other.Spec && Form == Other.Form; }
			friend uint32 GetTypeHash(const FKey& K) { return HashCombine(GetTypeHash(K.Spec), K.Form); }
		};
		struct FKept { FShape Shape; TStrongObjectPtr<UStaticMesh> Hold; };
		TMap<FKey, TUniquePtr<FKept>> Kept;

		FKey KeyOf(const ItemSpec& Spec, double Condition, EPose Pose, bool bLeft, const ItemSpec* On)
		{
			const bool bWheel = Spec.Kind == ItemKind::Wheel, bWorn = bWheel && Condition < 0.70;
			const bool bPose = Spec.Kind == ItemKind::CylinderHead || Spec.Kind == ItemKind::Exhaust || Spec.Kind == ItemKind::Chain || Spec.Kind == ItemKind::Gearbox || Spec.Kind == ItemKind::TransferCase;
			const bool bMounted = Pose == EPose::Mounted && bPose && (Spec.Kind != ItemKind::Exhaust || On);
			return { &Spec, (bWorn ? 1u : 0u) | (bMounted ? 2u : 0u) | (bLeft && (bWheel || Spec.Kind == ItemKind::Brake || Spec.Kind == ItemKind::Chain) ? 4u : 0u)
				| (On && Spec.Kind == ItemKind::Exhaust ? static_cast<uint32>(On->Bore * 64 + On->Cylinders * 2 + On->Banks - 1) << 3 : 0u) };
		}

		const FShape& Get(const ItemSpec& Spec, double Condition, EPose Pose, bool bLeft, const ItemSpec* On)
		{
			const FKey Key = KeyOf(Spec, Condition, Pose, bLeft, On);
			if (const TUniquePtr<FKept>* Found = Kept.Find(Key)) { return (*Found)->Shape; }
			const FLayout L = On ? LayoutOf(*On) : FLayout();
			const FOffroadMesh M = Draw(Spec, (Key.Form & 1) != 0, (Key.Form & 2) != 0 ? EPose::Mounted : EPose::Loose, (Key.Form & 4) != 0, On ? &L : nullptr);
			TUniquePtr<FKept> New = MakeUnique<FKept>();
			const FQuat Turn(RestTurn(Spec));
			FBox Around(ForceInit);
			for (const FOffroadMesh::FPoint& P : M.Points) { Around += Turn.RotateVector(FVector(P.At) * 100.0); }
			if (!Around.IsValid) { Around = FBox(FVector(-5), FVector(5)); }
			New->Shape.Size = Around.GetSize();
			for (const FOffroadMesh::FPoint& P : M.Points) { New->Shape.Around += FVector(P.At) * 100.0; }
			New->Shape.Rest = FTransform(Turn, -FVector(Around.GetCenter().X, Around.GetCenter().Y, Around.Min.Z));
			if (FApp::CanEverRender())
			{
				New->Shape.Mesh = M.Make(TEXT("Piece"), nullptr);
				New->Hold.Reset(New->Shape.Mesh);
			}
			return Kept.Add(Key, MoveTemp(New))->Shape;
		}

		UStaticMeshComponent* Put(AActor* Owner, USceneComponent* Parent, const FShape& Shape, double Condition, const FTransform& Where)
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Owner);
			Mesh->SetStaticMesh(Shape.Mesh);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetupAttachment(Parent);
			Mesh->SetRelativeTransform(Where);
			Mesh->RegisterComponent();
			Owner->AddInstanceComponent(Mesh);
			SetWear(Mesh, Condition);
			return Mesh;
		}
	}

	bool Draws(const ItemSpec& Spec) { return Spec.Kind != ItemKind::Misc; }

	const FShape& Of(const ItemSpec& Spec, double Condition, EPose Pose, bool bLeft) { return Get(Spec, Condition, Pose, bLeft, nullptr); }
	bool IsReady(const ItemSpec& Spec, double Condition, EPose Pose, bool bLeft) { return Kept.Contains(KeyOf(Spec, Condition, Pose, bLeft, nullptr)); }

	UStaticMeshComponent* Add(AActor* Owner, USceneComponent* Parent, const ItemSpec& Spec, double Condition, EPose Pose, const FTransform& Where, bool bLeft)
	{
		return Put(Owner, Parent, Get(Spec, Condition, Pose, bLeft, nullptr), Condition, Where);
	}

	void SetWear(UStaticMeshComponent* Mesh, double Condition)
	{
		// Par paliers : les pieces qui ont vecu pareil partagent la meme matiere.
		static TStrongObjectPtr<UMaterialInstanceDynamic> Looks[21];
		const int32 Step = FMath::Clamp(FMath::RoundToInt32(Condition * 20.0), 0, 20);
		if (!Looks[Step])
		{
			UMaterialInterface* Base = OffroadStyle::Material(TEXT("Piece"));
			if (!Base) { return; }
			UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Base, GetTransientPackage());
			// Neuve jusqu'a 90 %. En dessous, la rouille gagne vite.
			const float Old = FMath::Clamp((0.90f - 0.05f * Step) / 0.90f, 0.0f, 1.0f);
			Look->SetScalarParameterValue(TEXT("Usure"), FMath::Pow(Old, 0.75f));
			Look->SetScalarParameterValue(TEXT("Sale"), 0.12f + 0.95f * Old);
			Looks[Step].Reset(Look);
		}
		if (Mesh->GetMaterial(0) != Looks[Step].Get()) { Mesh->SetMaterial(0, Looks[Step].Get()); }
	}

	double EngineLength(const ItemSpec& Block) { return LayoutOf(Block).Length; }

	FVector PistonSpot(const ItemSpec& Block, int32 Cylinder)
	{
		const FLayout L = LayoutOf(Block);
		const TArray<FBank> Banks = BanksOf(L);
		const FBank& B = Banks[Cylinder % Banks.Num()];
		return FVector(B.P(CylinderX(L, B, Cylinder / Banks.Num()), 0, Deck - 0.4f));
	}

	FVector EngineSpot(const ItemSpec& Block, EngineSlot Where)
	{
		const FLayout L = LayoutOf(Block);
		const TArray<FBank> Banks = BanksOf(L);
		switch (Where)
		{
		case EngineSlot::Head: return FVector(Banks.Last().P(0, 0, CoverTop));
		case EngineSlot::Intake: return L.Banks == 2 ? FVector(0, 0, 19) : FVector(0, -L.Half - 11.0, 24);
		case EngineSlot::Exhaust: return FVector(Banks[0].P(0.25f * L.Length, L.Half + 5.0f, Deck - 2.0f));
		default: return FVector(Banks.Last().P(-0.5f * L.Length + 6.0f, L.Half + 11.0f, Deck + 1.0f));
		}
	}

	FVector ChainScale(const ItemSpec& Wheel) { return FVector(100.0 * Wheel.RadiusM / ChainR, 100.0 * Wheel.WidthM / ChainW, 100.0 * Wheel.RadiusM / ChainR); }

	void AddEngine(AActor* Owner, USceneComponent* Parent, const EngineBuild& Motor, TArray<TObjectPtr<UStaticMeshComponent>>& Out, double* Top)
	{
		if (!Motor.HasBlock()) { return; }
		const Item& Block = *Motor.Block();
		const ItemSpec& Base = *Block.Spec;
		const FLayout L = LayoutOf(Base);
		const TArray<FBank> Banks = BanksOf(L);
		const auto Own = [&](const Item& One, const FTransform& Where)
		{
			const FShape& Shape = Get(*One.Spec, One.Condition, EPose::Mounted, false, &Base);
			if (Top && Shape.Around.IsValid) { *Top = FMath::Max(*Top, Shape.Around.TransformBy(Where).Max.Z); }
			Out.Add(Put(Owner, Parent, Shape, One.Condition, Where));
		};
		Own(Block, FTransform::Identity);
		const auto& Head = Motor.Part(EngineSlot::Head);
		if (Head) { Own(*Head, FTransform::Identity); }
		else
		{
			// Sans culasse, on voit les pistons, chacun a sa hauteur.
			for (int32 I = 0; I < Motor.Cylinders(); ++I)
			{
				if (!Motor.Piston(I)) { continue; }
				const FBank& B = Banks[I % Banks.Num()];
				const float Down = 0.4f + 4.0f * FMath::Square(FMath::Sin(2.4f * I));
				Own(*Motor.Piston(I), FTransform(FRotationMatrix::MakeFromZX(FVector(B.D), FVector::XAxisVector).ToQuat(), FVector(B.P(CylinderX(L, B, I / Banks.Num()), 0, Deck - Down))));
			}
		}
		if (const auto& In = Motor.Part(EngineSlot::Intake)) { Own(*In, L.Banks == 2 ? FTransform(FVector(0, 0, 7.5)) : FTransform(FRotator::ZeroRotator, FVector(0, -L.Half - 11.0, 12.0))); }
		if (const auto& Pipe = Motor.Part(EngineSlot::Exhaust)) { Own(*Pipe, FTransform::Identity); }
		if (const auto& Turbo = Motor.Part(EngineSlot::Turbo))
		{
			const FBank& B = Banks.Last();
			Own(*Turbo, FTransform(FVector(B.P(-0.5f * L.Length + 6.0f, L.Half + 11.0f, Deck + 1.0f))));
		}
	}

	uint32 EngineLook(const EngineBuild& Motor)
	{
		uint32 H = 17;
		const auto Mix = [&H](const std::optional<Item>& One) { H = HashCombine(H, One ? HashCombine(GetTypeHash(One->Spec), GetTypeHash(FMath::RoundToInt32(One->Condition * 20.0))) : 3u); };
		Mix(Motor.Block());
		for (int32 I = 0; I < EngineSlotCount; ++I) { Mix(Motor.Part(static_cast<EngineSlot>(I))); }
		if (!Motor.Part(EngineSlot::Head)) { for (int32 I = 0; I < Motor.Cylinders(); ++I) { Mix(Motor.Piston(I)); } }
		return H;
	}
}
