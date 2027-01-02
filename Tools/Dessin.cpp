// Dessine la jeep avec le processeur seul : pour juger une forme sans deranger la carte graphique.
//   Dessin.exe jeep.dessin sortie.bmp largeur hauteur oeilX oeilY oeilZ butX butY butZ angle [sans-toit]
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

struct V3 { float X = 0, Y = 0, Z = 0; };
static V3 operator+(V3 A, V3 B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
static V3 operator-(V3 A, V3 B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
static V3 operator*(V3 A, float K) { return { A.X * K, A.Y * K, A.Z * K }; }
static float Dot(V3 A, V3 B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
static V3 Cross(V3 A, V3 B) { return { A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; }
static V3 Unit(V3 A) { return A * (1.0f / std::max(1e-12f, std::sqrt(Dot(A, A)))); }

struct Mesh { int Look = 0; std::vector<V3> P, N; std::vector<float> E; std::vector<int> C; };
struct View { V3 O, X, Y, Z; float Scale = 1; int W = 0, H = 0; bool Flat = false; };
struct Aspect { V3 Color; float Shine, Alpha; };
// Meme ordre que ELook dans OffroadBodyworkShapes.h.
static const Aspect Looks[] = { { { .03f, .10f, .05f }, .9f, 1 }, { { .025f, .025f, .027f }, .15f, 1 }, { { .06f, .06f, .063f }, .15f, 1 }, { { .16f, .16f, .165f }, .5f, 1 }, { { .42f, .42f, .43f }, .6f, 1 },
	{ { .6f, .6f, .62f }, 1, 1 }, { { .02f, .02f, .02f }, .08f, 1 }, { { .09f, .09f, .095f }, 0, 1 }, { { .012f, .012f, .012f }, 0, 1 }, { { .12f, .15f, .16f }, 1, .12f }, { { .10f, .12f, .13f }, 1, .25f }, { { .02f, .025f, .025f }, 1, .75f },
	{ { .85f, .82f, .7f }, .8f, 1 }, { { .5f, .02f, .02f }, .8f, 1 }, { { .75f, .75f, .72f }, .8f, 1 }, { { .8f, .3f, .02f }, .8f, 1 }, { { .7f, .7f, .65f }, 0, 1 } };

static View Look(V3 Eye, V3 At, float Fov, int W, int H)
{
	View V; V.O = Eye; V.X = Unit(At - Eye); V.Y = Unit(Cross({ 0, 0, 1 }, V.X)); V.Z = Cross(V.X, V.Y); V.W = W; V.H = H;
	V.Scale = Fov > 0 ? 0.5f * W / std::tan(Fov * 0.5f * 0.0174533f) : W / -Fov; V.Flat = Fov < 0;
	return V;
}
// x, y a l'ecran, puis 1/profondeur (ou -profondeur en vue plate).
static V3 To(const View& V, V3 P)
{
	const V3 D = P - V.O; const float F = Dot(D, V.X);
	if (V.Flat) { return { 0.5f * V.W + Dot(D, V.Y) * V.Scale, 0.5f * V.H - Dot(D, V.Z) * V.Scale, 10000.0f - F }; }
	const float K = V.Scale / F;
	return { 0.5f * V.W + Dot(D, V.Y) * K, 0.5f * V.H - Dot(D, V.Z) * K, 1.0f / F };
}

template <typename TPaint> static void Fill(const View& V, const Mesh& M, int Y0, int Y1, TPaint&& Paint)
{
	for (size_t I = 0; I + 2 < M.C.size(); I += 3)
	{
		V3 Q[8]; float B[8][3]; int Count = 0;
		const int C[3] = { M.C[I], M.C[I + 1], M.C[I + 2] };
		// Coupe ce qui passe derriere l'oeil.
		float F[3]; for (int K = 0; K < 3; ++K) { F[K] = V.Flat ? 1e9f : Dot(M.P[C[K]] - V.O, V.X) - 1.5f; }
		for (int K = 0; K < 3; ++K)
		{
			const int N = (K + 1) % 3;
			if (F[K] >= 0) { B[Count][0] = B[Count][1] = B[Count][2] = 0; B[Count][K] = 1; ++Count; }
			if ((F[K] >= 0) != (F[N] >= 0)) { const float T = F[K] / (F[K] - F[N]); B[Count][0] = B[Count][1] = B[Count][2] = 0; B[Count][K] = 1 - T; B[Count][N] = T; ++Count; }
		}
		if (Count < 3) { continue; }
		for (int K = 0; K < Count; ++K) { Q[K] = To(V, M.P[C[0]] * B[K][0] + M.P[C[1]] * B[K][1] + M.P[C[2]] * B[K][2]); }
		for (int K = 1; K + 1 < Count; ++K)
		{
			const V3 A = Q[0], D = Q[K], G = Q[K + 1];
			const float Area = (D.X - A.X) * (G.Y - A.Y) - (D.Y - A.Y) * (G.X - A.X);
			if (std::fabs(Area) < 1e-9f) { continue; }
			const int X0 = std::max(0, (int)std::floor(std::min({ A.X, D.X, G.X }))), X1 = std::min(V.W - 1, (int)std::ceil(std::max({ A.X, D.X, G.X })));
			const int Top = std::max(Y0, (int)std::floor(std::min({ A.Y, D.Y, G.Y }))), Low = std::min(Y1 - 1, (int)std::ceil(std::max({ A.Y, D.Y, G.Y })));
			for (int Y = Top; Y <= Low; ++Y)
			{
				for (int X = X0; X <= X1; ++X)
				{
					const float PX = X + 0.5f, PY = Y + 0.5f;
					const float WG = ((D.X - A.X) * (PY - A.Y) - (D.Y - A.Y) * (PX - A.X)) / Area, WD = ((PX - A.X) * (G.Y - A.Y) - (PY - A.Y) * (G.X - A.X)) / Area, WA = 1 - WG - WD;
					if (WA < 0 || WD < 0 || WG < 0) { continue; }
					const float Z = WA * A.Z + WD * D.Z + WG * G.Z;
					float S[3]; float Sum = 0;
					const float KA = V.Flat ? WA : WA * A.Z, KD = V.Flat ? WD : WD * D.Z, KG = V.Flat ? WG : WG * G.Z;
					for (int J = 0; J < 3; ++J) { S[J] = KA * B[0][J] + KD * B[K][J] + KG * B[K + 1][J]; Sum += S[J]; }
					for (float& One : S) { One /= Sum; }
					Paint(X, Y, Z, C, S);
				}
			}
		}
	}
}

int main(int Count, char** Args)
{
	if (Count < 12) { return 1; }
	std::vector<Mesh> All;
	FILE* In = std::fopen(Args[1], "rb");
	if (!In) { return 2; }
	int Head[3]; size_t Triangles = 0; int Bad = 0;
	while (std::fread(Head, 4, 3, In) == 3)
	{
		Mesh M; M.Look = Head[0]; M.P.resize(Head[1]); M.N.resize(Head[1]); M.E.resize(Head[1]); M.C.resize(Head[2]);
		for (int I = 0; I < Head[1]; ++I) { float F[7]; if (std::fread(F, 4, 7, In) != 7) { return 3; } M.P[I] = V3{ F[0], F[1], F[2] } * 100.0f; M.N[I] = { F[3], F[4], F[5] }; M.E[I] = F[6]; for (float One : F) { Bad += !std::isfinite(One); } Bad += std::fabs(Dot(M.N[I], M.N[I]) - 1.0f) > 0.01f; }
		if (std::fread(M.C.data(), 4, Head[2], In) != (size_t)Head[2]) { return 3; }
		Triangles += Head[2] / 3; All.push_back(std::move(M));
	}
	std::fclose(In);
	std::printf("%zu pieces, %zu triangles, %d points douteux\n", All.size(), Triangles, Bad);
	constexpr int Fine = 2;
	const int W = std::atoi(Args[3]) * Fine, H = std::atoi(Args[4]) * Fine;
	const auto Num = [&](int I) { return (float)std::atof(Args[I]); };
	const View V = Look({ Num(5), Num(6), Num(7) }, { Num(8), Num(9), Num(10) }, Num(11), W, H);
	{ Mesh Ground; Ground.Look = -1; for (V3 P : { V3{ -1500, -1500, -79 }, V3{ 1500, -1500, -79 }, V3{ 1500, 1500, -79 }, V3{ -1500, 1500, -79 } }) { Ground.P.push_back(P); Ground.N.push_back({ 0, 0, 1 }); Ground.E.push_back(0); } Ground.C = { 0, 1, 2, 0, 2, 3 }; All.push_back(Ground); }
	const V3 Sun = Unit({ 0.45f, -0.55f, 0.85f });
	constexpr int Side = 1600;
	const View L = Look(Sun * 1000.0f, {}, -560.0f, Side, Side);
	std::vector<float> Shade(Side * Side, 0.0f), Depth(W * H, 0.0f);
	std::vector<V3> Pixels(W * H, V3{ .62f, .68f, .75f });
	const auto InRows = [](int Rows, auto&& Job) { constexpr int Hands = 4; std::vector<std::thread> T; for (int I = 0; I < Hands; ++I) { T.emplace_back([=, &Job] { Job(Rows * I / Hands, Rows * (I + 1) / Hands); }); } for (std::thread& One : T) { One.join(); } };
	InRows(Side, [&](int A, int B) { for (const Mesh& M : All) { if (M.Look >= 0 && Looks[M.Look].Alpha >= 0.7f) { Fill(L, M, A, B, [&](int X, int Y, float Z, const int*, const float*) { float& D = Shade[Y * Side + X]; D = std::max(D, Z); }); } } });
	InRows(H, [&](int A, int B)
	{
		for (const bool Glass : { false, true })
		{
			for (const Mesh& M : All)
			{
				const Aspect Mine = M.Look < 0 ? Aspect{ { .34f, .33f, .30f }, 0, 1 } : Looks[M.Look];
				if ((Mine.Alpha < 1) != Glass) { continue; }
				Fill(V, M, A, B, [&](int X, int Y, float Z, const int* C, const float* S)
				{
					float& D = Depth[Y * W + X];
					if (Z <= D) { return; }
					const V3 P = M.P[C[0]] * S[0] + M.P[C[1]] * S[1] + M.P[C[2]] * S[2], N = Unit(M.N[C[0]] * S[0] + M.N[C[1]] * S[1] + M.N[C[2]] * S[2]), Eye = Unit(V.O - P);
					if (Dot(N, Eye) < -0.05f && Mine.Alpha < 1) { return; }
					if (!Glass) { D = Z; }
					const V3 Q = To(L, P + N * 0.8f); float Lit = 0; int Seen = 0;
					for (int J = -1; J <= 1; ++J) { for (int K = -1; K <= 1; ++K) { const int U = (int)Q.X + 2 * K, R = (int)Q.Y + 2 * J; ++Seen; Lit += U < 0 || R < 0 || U >= Side || R >= Side || Shade[R * Side + U] < Q.Z + 0.6f; } }
					const float Direct = std::max(0.0f, Dot(N, Sun)) * Lit / Seen, Sky = 0.42f + 0.38f * N.Z, Edge = 1 - std::max(0.0f, Dot(N, Eye));
					const V3 R = N * (2 * Dot(N, Eye)) - Eye;
					const float Up = std::min(1.0f, std::max(0.0f, R.Z * 3.0f + 0.35f)), Gloss = Mine.Shine * ((0.05f + 0.6f * std::pow(Edge, 5.0f)) * (0.25f + 0.75f * Up) + 0.7f * std::pow(std::max(0.0f, Dot(R, Sun)), 90.0f) * Lit / Seen);
					const V3 Out = Mine.Color * (2.1f * Direct + 1.1f * Sky) + V3{ 1, 1, 1 } * Gloss;
					V3& T = Pixels[Y * W + X];
					const float Alpha = std::min(1.0f, Mine.Alpha + (Glass ? 0.6f * std::pow(Edge, 4.0f) : 0));
					T = Out * Alpha + T * (1 - Alpha);
				});
			}
		}
	});
	const int OW = W / Fine, OH = H / Fine, Row = (OW * 3 + 3) / 4 * 4;
	std::vector<uint8_t> File(54 + Row * OH, 0);
	const auto Whole = [&](int At, int Value) { for (int K = 0; K < 4; ++K) { File[At + K] = (uint8_t)(Value >> (8 * K)); } };
	File[0] = 'B'; File[1] = 'M'; Whole(2, (int)File.size()); Whole(10, 54); Whole(14, 40); Whole(18, OW); Whole(22, OH); File[26] = 1; File[28] = 24;
	for (int Y = 0; Y < OH; ++Y) { for (int X = 0; X < OW; ++X) { V3 T; for (int J = 0; J < Fine; ++J) { for (int K = 0; K < Fine; ++K) { T = T + Pixels[(Y * Fine + J) * W + X * Fine + K] * (1.0f / (Fine * Fine)); } } const float C[3] = { T.Z, T.Y, T.X }; for (int K = 0; K < 3; ++K) { File[54 + (OH - 1 - Y) * Row + X * 3 + K] = (uint8_t)(255.0f * std::pow(std::min(1.0f, std::max(0.0f, C[K])), 1 / 2.2f)); } } }
	FILE* Out = std::fopen(Args[2], "wb");
	if (!Out) { return 4; }
	std::fwrite(File.data(), 1, File.size(), Out);
	std::fclose(Out);
	return 0;
}
