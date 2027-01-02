#include "OffroadSheet.h"

#include "Offroad.h"

namespace OffroadSheet
{
	namespace
	{
		constexpr float ToM = 0.01f;

		int32 Put(FOffroadMesh& M, const FVector3f& At, const FVector3f& Normal, float Edge = 0.0f) { return M.Add(At * ToM, Normal, FVector4f(Edge, 0, 0, 1)); }

		struct FPoint2 { FVector2f At; bool bFlush = false; };

		float Area(const TArray<FPoint2>& P)
		{
			float Sum = 0.0f;
			for (int32 I = 0; I < P.Num(); ++I) { Sum += FVector2f::CrossProduct(P[I].At, P[(I + 1) % P.Num()].At); }
			return 0.5f * Sum;
		}

		// Arrondit les coins. Les bords ouverts gardent leurs bouts.
		TArray<FPoint2> Rounded(const FOutline& Line, bool bClosed, int32 Turns = 0)
		{
			TArray<FPoint2> Out;
			const int32 Count = Line.Num();
			for (int32 I = 0; I < Count; ++I)
			{
				const FCorner& C = Line[I];
				const FVector2f P(C.U, C.V);
				const bool bEnd = !bClosed && (I == 0 || I == Count - 1);
				if (C.Round <= 0.0f || bEnd) { Out.Add({ P, C.bFlush }); continue; }
				const FCorner& Before = Line[(I + Count - 1) % Count];
				const FCorner& After = Line[(I + 1) % Count];
				const FVector2f In = P - FVector2f(Before.U, Before.V), To = FVector2f(After.U, After.V) - P;
				const FVector2f A = In.GetSafeNormal(), B = To.GetSafeNormal();
				const float Turn = FMath::Atan2(FVector2f::CrossProduct(A, B), FVector2f::DotProduct(A, B));
				if (Turns == 0 && FMath::Abs(Turn) < 0.02f) { Out.Add({ P, C.bFlush }); continue; }
				const float Half = FMath::Max(1.0e-4f, FMath::Tan(0.5f * FMath::Abs(Turn)));
				const float Cut = FMath::Min3(C.Round * Half, 0.49f * In.Size(), 0.49f * To.Size()), R = Cut / Half;
				const FVector2f Start = P - A * Cut;
				const FVector2f Side = FVector2f(-A.Y, A.X) * FMath::Sign(Turn);
				const FVector2f Middle = Start + Side * R;
				const int32 Steps = Turns > 0 ? Turns : FMath::Clamp(FMath::CeilToInt32(FMath::Abs(Turn) / 0.22f), 2, 24);
				for (int32 K = 0; K <= Steps; ++K)
				{
					const float Angle = Turn * K / Steps;
					const FVector2f Arm = -Side * R;
					const FVector2f Now(Arm.X * FMath::Cos(Angle) - Arm.Y * FMath::Sin(Angle), Arm.X * FMath::Sin(Angle) + Arm.Y * FMath::Cos(Angle));
					Out.Add({ Middle + Now, K == Steps && C.bFlush });
				}
			}
			return Out;
		}

		// Sens direct pour le contour, inverse pour un trou : la matiere est toujours a gauche.
		TArray<FPoint2> Prepared(const FOutline& Line, bool bHole)
		{
			TArray<FPoint2> Rough;
			for (const FCorner& C : Line) { Rough.Add({ FVector2f(C.U, C.V), C.bFlush }); }
			FOutline Turned = Line;
			if ((Area(Rough) < 0.0f) != bHole)
			{
				const int32 Count = Line.Num();
				for (int32 I = 0; I < Count; ++I)
				{
					Turned[I] = Line[Count - 1 - I];
					Turned[I].bFlush = Line[(2 * Count - 2 - I) % Count].bFlush;
				}
			}
			return Rounded(Turned, true);
		}

		struct FRim
		{
			TArray<FPoint2> P;
			TArray<FVector2f> Out;      // vers l'exterieur de la matiere, pour le bord qui part de chaque point

			explicit FRim(TArray<FPoint2>&& In) : P(MoveTemp(In))
			{
				for (int32 I = 0; I < P.Num(); ++I)
				{
					const FVector2f D = (P[(I + 1) % P.Num()].At - P[I].At).GetSafeNormal();
					Out.Add(FVector2f(D.Y, -D.X));
				}
			}
			// Le point recule vers la matiere.
			FVector2f Inset(int32 I, float By) const
			{
				const int32 Before = (I + P.Num() - 1) % P.Num();
				const FVector2f A = Out[Before], B = Out[I];
				const float DA = P[Before].bFlush ? 0.0f : By, DB = P[I].bFlush ? 0.0f : By;
				const float Det = FVector2f::CrossProduct(A, B);
				if (FMath::Abs(Det) < 0.12f)
				{
					const FVector2f Mean = 0.5f * (A + B);
					return P[I].At - Mean * (0.5f * (DA + DB) / FMath::Max(0.1f, Mean.SizeSquared()));
				}
				return P[I].At - FVector2f((DA * B.Y - DB * A.Y) / Det, (A.X * DB - B.X * DA) / Det);
			}
			// La direction du bord a l'un de ses bouts : adoucie si l'angle est faible.
			FVector2f Facing(int32 Edge, bool bEnd) const
			{
				const int32 Other = (Edge + (bEnd ? 1 : P.Num() - 1)) % P.Num();
				return FVector2f::DotProduct(Out[Edge], Out[Other]) > 0.80f ? (Out[Edge] + Out[Other]).GetSafeNormal() : Out[Edge];
			}
		};

		bool Crosses(const FVector2f& A, const FVector2f& B, const FVector2f& C, const FVector2f& D)
		{
			const auto Side = [](const FVector2f& P, const FVector2f& Q, const FVector2f& R) { return FVector2f::CrossProduct(Q - P, R - P); };
			const float S1 = Side(A, B, C), S2 = Side(A, B, D), S3 = Side(C, D, A), S4 = Side(C, D, B);
			return S1 * S2 < 0.0f && S3 * S4 < 0.0f;
		}

		// Decoupe en triangles un contour perce de trous.
		void Fill(TArray<FVector2f> Poly, TArray<TArray<FVector2f>> Holes, TArray<FVector2f>& Out)
		{
			const auto Far = [](const TArray<FVector2f>& H) { float X = -1.0e9f; for (const FVector2f& P : H) { X = FMath::Max(X, P.X); } return X; };
			Holes.Sort([&](const TArray<FVector2f>& A, const TArray<FVector2f>& B) { return Far(A) > Far(B); });
			while (Holes.Num() > 0)
			{
				const TArray<FVector2f> Hole = Holes[0];
				Holes.RemoveAt(0);
				int32 From = 0;
				for (int32 I = 1; I < Hole.Num(); ++I) { if (Hole[I].X > Hole[From].X) { From = I; } }
				// Un pont jusqu'au point le plus proche qui se voit.
				int32 Best = INDEX_NONE;
				float Least = 1.0e9f;
				for (int32 I = 0; I < Poly.Num(); ++I)
				{
					const float D = FVector2f::Distance(Poly[I], Hole[From]);
					if (D >= Least) { continue; }
					bool bClear = true;
					for (int32 K = 0; K < Poly.Num() && bClear; ++K) { bClear = !Crosses(Hole[From], Poly[I], Poly[K], Poly[(K + 1) % Poly.Num()]); }
					for (int32 K = 0; K < Hole.Num() && bClear; ++K) { bClear = !Crosses(Hole[From], Poly[I], Hole[K], Hole[(K + 1) % Hole.Num()]); }
					for (const TArray<FVector2f>& Other : Holes) { for (int32 K = 0; K < Other.Num() && bClear; ++K) { bClear = !Crosses(Hole[From], Poly[I], Other[K], Other[(K + 1) % Other.Num()]); } }
					// Entre deux copies du meme point, garder celle d'ou le trou est bien du cote de la matiere.
					const FVector2f Prev = Poly[(I + Poly.Num() - 1) % Poly.Num()], Next = Poly[(I + 1) % Poly.Num()], To = Hole[From] - Poly[I];
					const float InA = FVector2f::CrossProduct(Poly[I] - Prev, To), InB = FVector2f::CrossProduct(Next - Poly[I], To);
					const bool bConvex = FVector2f::CrossProduct(Poly[I] - Prev, Next - Poly[I]) >= 0.0f;
					bClear = bClear && (bConvex ? InA > 0.0f && InB > 0.0f : InA > 0.0f || InB > 0.0f);
					if (bClear) { Best = I; Least = D; }
				}
				if (Best == INDEX_NONE) { UE_LOG(LogOffroad, Error, TEXT("Tolerie : trou impossible a relier")); continue; }
				TArray<FVector2f> Joined;
				for (int32 I = 0; I <= Best; ++I) { Joined.Add(Poly[I]); }
				for (int32 K = 0; K <= Hole.Num(); ++K) { Joined.Add(Hole[(From + K) % Hole.Num()]); }
				for (int32 I = Best; I < Poly.Num(); ++I) { Joined.Add(Poly[I]); }
				Poly = MoveTemp(Joined);
			}
			while (Poly.Num() > 3)
			{
				// L'oreille la moins pointue : de beaux triangles, donc une lumiere propre.
				int32 Best = INDEX_NONE;
				float Most = -1.0f;
				const int32 Count = Poly.Num();
				// Au deuxieme passage, un point pose juste sur un bord ne gene plus.
				for (int32 Try = 0; Try < 2 * Count && (Try < Count || Best == INDEX_NONE || Try > Count); ++Try)
				{
					const int32 I = Try % Count;
					const float Edge = Try < Count ? 0.0f : 1.0e-3f;
					const FVector2f A = Poly[(I + Count - 1) % Count], B = Poly[I], C = Poly[(I + 1) % Count];
					const float Twice = FVector2f::CrossProduct(B - A, C - B);
					if (Twice < (Try < Count ? -1.0e-5f : -0.02f)) { continue; }
					const float Long = FMath::Max3((B - A).SizeSquared(), (C - B).SizeSquared(), (A - C).SizeSquared());
					const float Good = Twice / FMath::Max(1.0e-6f, Long);
					if (Good <= Most) { continue; }
					bool bEar = true;
					for (int32 K = 0; K < Count && bEar; ++K)
					{
						const FVector2f& P = Poly[K];
						if (P.Equals(A, 1.0e-5f) || P.Equals(B, 1.0e-5f) || P.Equals(C, 1.0e-5f)) { continue; }
						bEar = !(FVector2f::CrossProduct(B - A, P - A) >= Edge && FVector2f::CrossProduct(C - B, P - B) >= Edge && FVector2f::CrossProduct(A - C, P - C) >= Edge);
					}
					if (bEar) { Best = I; Most = Good; }
				}
				if (Best == INDEX_NONE)
				{
					// Une lame sans largeur, entre deux copies d'un pont : rien a remplir.
					float Left = 0.0f;
					for (int32 I = 0; I < Count; ++I) { Left += 0.5f * FVector2f::CrossProduct(Poly[I], Poly[(I + 1) % Count]); }
					if (FMath::Abs(Left) < 1.0f) { return; }
				}
				if (Best == INDEX_NONE) { UE_LOG(LogOffroad, Error, TEXT("Tolerie : plaque impossible a decouper (%d points restants, vers %.1f %.1f)"), Count, Poly[0].X, Poly[0].Y); return; }
				if (Most > 1.0e-5f) { Out.Append({ Poly[(Best + Count - 1) % Count], Poly[Best], Poly[(Best + 1) % Count] }); }
				Poly.RemoveAt(Best);
			}
			if (Poly.Num() == 3) { Out.Append(Poly); }
		}
	}

	FOutline Circle(float U, float V, float R, int32 Sides)
	{
		FOutline C;
		for (int32 I = 0; I < Sides; ++I) { const float A = UE_TWO_PI * I / Sides; C.Add({ U + R * FMath::Cos(A), V + R * FMath::Sin(A) }); }
		return C;
	}

	FOutline Oblong(float U, float V, float Wide, float Tall, float Round)
	{
		const float X = 0.5f * Wide, Y = 0.5f * Tall;
		return { { U - X, V - Y, Round }, { U + X, V - Y, Round }, { U + X, V + Y, Round }, { U - X, V + Y, Round } };
	}

	void Plate(FOffroadMesh& M, const FPlan& Plan, const FOutline& Outline, const TArray<FOutline>& Holes, float W0, float W1, float Bevel, bool bBothSides)
	{
		TArray<FRim> Rims;
		Rims.Emplace(Prepared(Outline, false));
		for (const FOutline& Hole : Holes) { Rims.Emplace(Prepared(Hole, true)); }
		const float Depth = FMath::Min(Bevel, (bBothSides ? 0.5f : 1.0f) * (W1 - W0));

		for (const bool bBack : { false, true })
		{
			const float By = !bBack || bBothSides ? Depth : 0.0f;
			TArray<TArray<FVector2f>> Lines;
			for (const FRim& Rim : Rims) { TArray<FVector2f>& Line = Lines.AddDefaulted_GetRef(); for (int32 I = 0; I < Rim.P.Num(); ++I) { Line.Add(Rim.Inset(I, By)); } }
			TArray<FVector2f> Flat;
			TArray<FVector2f> First = Lines[0];
			Lines.RemoveAt(0);
			Fill(MoveTemp(First), MoveTemp(Lines), Flat);
			const float W = bBack ? W0 : W1;
			const FVector3f N = Plan.Along(0, 0, bBack ? -1.0f : 1.0f);
			for (int32 I = 0; I + 2 < Flat.Num(); I += 3)
			{
				int32 At[3];
				for (int32 K = 0; K < 3; ++K) { At[K] = Put(M, Plan.At(Flat[I + K].X, Flat[I + K].Y, W), N); }
				M.Face(At[0], At[1], At[2]);
			}
		}

		// Les arretes arrondies, puis la tranche.
		struct FStep { float In, W, Up, Edge; };
		TArray<FStep> Steps;
		constexpr int32 Turns = 3;
		if (Depth > 0.0f) { for (int32 K = 0; K <= Turns; ++K) { const float A = UE_HALF_PI * K / Turns; Steps.Add({ Depth * (1.0f - FMath::Sin(A)), W1 - Depth * (1.0f - FMath::Cos(A)), FMath::Cos(A), K == 1 || K == 2 ? 1.0f : 0.0f }); } }
		else { Steps.Add({ 0.0f, W1, 0.0f, 0.0f }); }
		if (Depth > 0.0f && bBothSides) { for (int32 K = 0; K <= Turns; ++K) { const float A = UE_HALF_PI * (1.0f - static_cast<float>(K) / Turns); Steps.Add({ Depth * (1.0f - FMath::Sin(A)), W0 + Depth * (1.0f - FMath::Cos(A)), -FMath::Cos(A), K == 1 || K == 2 ? 1.0f : 0.0f }); } }
		else { Steps.Add({ 0.0f, W0, 0.0f, 0.0f }); }
		for (const FRim& Rim : Rims)
		{
			for (int32 I = 0; I < Rim.P.Num(); ++I)
			{
				if (Rim.P[I].bFlush) { continue; }
				const int32 J = (I + 1) % Rim.P.Num();
				const FVector2f NA = Rim.Facing(I, false), NB = Rim.Facing(I, true);
				int32 LastA = INDEX_NONE, LastB = INDEX_NONE;
				for (const FStep& S : Steps)
				{
					const float Flat = FMath::Sqrt(FMath::Max(0.0f, 1.0f - S.Up * S.Up));
					const FVector2f A = Rim.Inset(I, S.In), B = Rim.Inset(J, S.In);
					const int32 PA = Put(M, Plan.At(A.X, A.Y, S.W), Plan.Along(NA.X * Flat, NA.Y * Flat, S.Up), S.Edge);
					const int32 PB = Put(M, Plan.At(B.X, B.Y, S.W), Plan.Along(NB.X * Flat, NB.Y * Flat, S.Up), S.Edge);
					if (LastA != INDEX_NONE) { M.Quad(LastA, LastB, PB, PA); }
					LastA = PA;
					LastB = PB;
				}
			}
		}
	}

	TArray<FVector2f> Bend(const FOutline& Line, int32 Turns)
	{
		TArray<FVector2f> Out;
		for (const FPoint2& P : Rounded(Line, false, Turns)) { Out.Add(P.At); }
		return Out;
	}

	void Skin(FOffroadMesh& M, const TArray<FVector3f>& Grid, int32 Rows, int32 Columns, const FVector3f& Inside, float Thick)
	{
		check(Grid.Num() == Rows * Columns);
		const auto At = [&](int32 R, int32 C) { return Grid[FMath::Clamp(R, 0, Rows - 1) * Columns + FMath::Clamp(C, 0, Columns - 1)]; };
		TArray<FVector3f> Normals;
		float Outward = 0.0f;
		for (int32 R = 0; R < Rows; ++R)
		{
			for (int32 C = 0; C < Columns; ++C)
			{
				const FVector3f N = FVector3f::CrossProduct(At(R + 1, C) - At(R - 1, C), At(R, C + 1) - At(R, C - 1)).GetSafeNormal();
				Normals.Add(N);
				Outward += FVector3f::DotProduct(N, At(R, C) - Inside);
			}
		}
		if (Outward < 0.0f) { for (FVector3f& N : Normals) { N = -N; } }
		const auto Side = [&](float Back, float Way)
		{
			const int32 First = M.Points.Num();
			for (int32 I = 0; I < Grid.Num(); ++I) { Put(M, Grid[I] - Normals[I] * Back, Normals[I] * Way); }
			for (int32 R = 0; R + 1 < Rows; ++R) { for (int32 C = 0; C + 1 < Columns; ++C) { const int32 K = First + R * Columns + C; M.Quad(K, K + 1, K + Columns + 1, K + Columns); } }
		};
		Side(0.0f, 1.0f);
		if (Thick <= 0.0f) { return; }
		Side(Thick, -1.0f);
		const auto Border = [&](int32 I, int32 J, const FVector3f& Out)
		{
			const int32 K = M.Points.Num();
			for (const int32 P : { I, J }) { Put(M, Grid[P], Out, 0.7f); Put(M, Grid[P] - Normals[P] * Thick, Out, 0.7f); }
			M.Quad(K, K + 1, K + 3, K + 2);
		};
		for (int32 C = 0; C + 1 < Columns; ++C)
		{
			Border(C, C + 1, (At(0, C) - At(1, C)).GetSafeNormal());
			const int32 L = (Rows - 1) * Columns + C;
			Border(L, L + 1, (At(Rows - 1, C) - At(Rows - 2, C)).GetSafeNormal());
		}
		for (int32 R = 0; R + 1 < Rows; ++R)
		{
			Border(R * Columns, (R + 1) * Columns, (At(R, 0) - At(R, 1)).GetSafeNormal());
			Border(R * Columns + Columns - 1, (R + 1) * Columns + Columns - 1, (At(R, Columns - 1) - At(R, Columns - 2)).GetSafeNormal());
		}
	}

	void Tube(FOffroadMesh& M, const TArray<FVector3f>& Path, float Radius, int32 Sides, bool bClosed)
	{
		const int32 Count = Path.Num(), First = M.Points.Num();
		FVector3f Side = FVector3f::ZeroVector;
		for (int32 I = 0; I < Count; ++I)
		{
			const FVector3f Before = Path[bClosed ? (I + Count - 1) % Count : FMath::Max(I - 1, 0)], After = Path[bClosed ? (I + 1) % Count : FMath::Min(I + 1, Count - 1)];
			const FVector3f Way = (After - Before).GetSafeNormal();
			if (I == 0) { FVector3f Up; Way.FindBestAxisVectors(Side, Up); }
			Side = (Side - Way * FVector3f::DotProduct(Side, Way)).GetSafeNormal();
			const FVector3f Up = FVector3f::CrossProduct(Way, Side);
			for (int32 K = 0; K <= Sides; ++K)
			{
				const float A = UE_TWO_PI * K / Sides;
				const FVector3f N = Side * FMath::Cos(A) + Up * FMath::Sin(A);
				Put(M, Path[I] + N * Radius, N);
			}
			if (!bClosed && (I == 0 || I == Count - 1))
			{
				const FVector3f Out = I == 0 ? -Way : Way;
				const int32 Middle = Put(M, Path[I], Out);
				for (int32 K = 0; K <= Sides; ++K) { const float A = UE_TWO_PI * K / Sides; Put(M, Path[I] + (Side * FMath::Cos(A) + Up * FMath::Sin(A)) * Radius, Out); }
				for (int32 K = 0; K < Sides; ++K) { M.Face(Middle, Middle + 1 + K, Middle + 2 + K); }
			}
		}
		// Chaque anneau compte Sides + 1 points ; les bouchons s'intercalent apres le premier.
		const int32 Ring = Sides + 1, Cap = bClosed ? 0 : Sides + 2;
		const auto Start = [&](int32 I) { return First + I * Ring + (I > 0 ? Cap : 0); };
		for (int32 I = 0; I + (bClosed ? 0 : 1) < Count; ++I)
		{
			const int32 A = Start(I), B = Start((I + 1) % Count);
			for (int32 K = 0; K < Sides; ++K) { M.Quad(A + K, A + K + 1, B + K + 1, B + K); }
		}
	}

	void Lathe(FOffroadMesh& M, const FVector3f& Center, const FVector3f& Axis, const TArray<FVector2f>& Profile, int32 Sides)
	{
		FVector3f Side, Up;
		Axis.FindBestAxisVectors(Side, Up);
		const auto Facing = [&](int32 I) { const FVector2f D = (Profile[I + 1] - Profile[I]).GetSafeNormal(); return FVector2f(D.Y, -D.X); };
		for (int32 I = 0; I + 1 < Profile.Num(); ++I)
		{
			const FVector2f Own = Facing(I);
			const auto Soft = [&](int32 Other) { if (Other < 0 || Other + 1 >= Profile.Num()) { return Own; } const FVector2f N = Facing(Other); return FVector2f::DotProduct(N, Own) > 0.75f ? (N + Own).GetSafeNormal() : Own; };
			const FVector2f NA = Soft(I - 1), NB = Soft(I + 1);
			const int32 First = M.Points.Num();
			for (int32 K = 0; K <= Sides; ++K)
			{
				const float A = UE_TWO_PI * K / Sides;
				const FVector3f Out = Side * FMath::Cos(A) + Up * FMath::Sin(A);
				Put(M, Center + Out * Profile[I].X + Axis * Profile[I].Y, (Out * NA.X + Axis * NA.Y).GetSafeNormal());
				Put(M, Center + Out * Profile[I + 1].X + Axis * Profile[I + 1].Y, (Out * NB.X + Axis * NB.Y).GetSafeNormal());
			}
			for (int32 K = 0; K < Sides; ++K)
			{
				const int32 A = First + 2 * K;
				if (Profile[I].X > 1.0e-4f) { M.Face(A, A + 2, A + 3); }
				if (Profile[I + 1].X > 1.0e-4f) { M.Face(A, A + 3, A + 1); }
			}
		}
	}

	void Box(FOffroadMesh& M, const FVector3f& Center, const FVector3f& Size, float Round, const FRotator3f& Turn)
	{
		const FQuat4f Q(Turn);
		const float R = FMath::Min(Round, 0.49f * Size.GetMin());
		TArray<float, TInlineAllocator<8>> Angles;
		if (R <= 0.0f) { Angles = { 0.0f, 0.0f }; }
		else { constexpr int32 Steps = 2; for (int32 I = 0; I <= Steps; ++I) { Angles.Add(-0.25f * UE_PI * (1.0f - static_cast<float>(I) / Steps)); } for (int32 I = 0; I <= Steps; ++I) { Angles.Add(0.25f * UE_PI * I / Steps); } }
		const int32 Wide = Angles.Num();
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			for (const float Way : { -1.0f, 1.0f })
			{
				const int32 U = (Axis + 1) % 3, V = (Axis + 2) % 3, First = M.Points.Num();
				for (int32 I = 0; I < Wide; ++I)
				{
					for (int32 J = 0; J < Wide; ++J)
					{
						FVector3f N, At;
						N[Axis] = Way;
						N[U] = FMath::Tan(Angles[I]);
						N[V] = FMath::Tan(Angles[J]);
						N = N.GetSafeNormal();
						At[Axis] = Way * (0.5f * Size[Axis] - R) + N[Axis] * R;
						At[U] = (2 * I < Wide ? -1.0f : 1.0f) * (0.5f * Size[U] - R) + N[U] * R;
						At[V] = (2 * J < Wide ? -1.0f : 1.0f) * (0.5f * Size[V] - R) + N[V] * R;
						Put(M, Center + Q.RotateVector(At), Q.RotateVector(N));
					}
				}
				for (int32 I = 0; I + 1 < Wide; ++I) { for (int32 J = 0; J + 1 < Wide; ++J) { const int32 A = First + I * Wide + J; M.Quad(A, A + 1, A + Wide + 1, A + Wide); } }
			}
		}
	}

	FOffroadMesh Mirrored(const FOffroadMesh& M)
	{
		FOffroadMesh Out = M;
		for (FOffroadMesh::FPoint& P : Out.Points) { P.At.Y = -P.At.Y; P.Normal.Y = -P.Normal.Y; }
		for (int32 I = 0; I + 2 < Out.Corners.Num(); I += 3) { Swap(Out.Corners[I + 1], Out.Corners[I + 2]); }
		return Out;
	}

	void AddBoth(FOffroadMesh& M, const FOffroadMesh& Right)
	{
		M.Append(Right, FTransform3f::Identity);
		M.Append(Mirrored(Right), FTransform3f::Identity);
	}
}
