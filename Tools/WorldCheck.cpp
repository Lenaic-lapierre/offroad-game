// Compare la carte du jeu aux photos aeriennes : a gauche la photo, a droite ce que le jeu met au meme endroit.
// Lancer Tools/check-world.sh. Images dans Intermediate/Monde/compare-*.bmp.
#include "OffroadSim/World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace offroad;

namespace
{
	constexpr int Wide = 18 * 500, High = 23 * 500;   // photo.raw : 2 m par point, nord en haut
	std::vector<std::uint8_t> Read(const char* Name) { std::ifstream In(Name, std::ios::binary); return { std::istreambuf_iterator<char>(In), {} }; }

	void WriteBmp(const std::string& Name, int W, int H, const std::vector<std::uint8_t>& Bgr)
	{
		const int Row = (W * 3 + 3) / 4 * 4;
		std::vector<std::uint8_t> Out(54 + static_cast<size_t>(Row) * H, 0);
		const auto Put = [&Out](size_t At, std::uint32_t V) { for (int I = 0; I < 4; ++I) { Out[At + I] = static_cast<std::uint8_t>(V >> (8 * I)); } };
		Out[0] = 'B'; Out[1] = 'M';
		Put(2, static_cast<std::uint32_t>(Out.size())); Put(10, 54); Put(14, 40); Put(18, W); Put(22, H); Out[26] = 1; Out[28] = 24;
		for (int Y = 0; Y < H; ++Y) { std::copy_n(&Bgr[static_cast<size_t>(Y) * W * 3], W * 3, &Out[54 + static_cast<size_t>(H - 1 - Y) * Row]); }
		std::ofstream(Name, std::ios::binary).write(reinterpret_cast<const char*>(Out.data()), static_cast<std::streamsize>(Out.size()));
	}
}

int main()
{
	const std::vector<std::uint8_t> Photo = Read("Intermediate/Monde/photo.raw"), Map = Read("Monde/anniviers.bin");
	World& M = World::Get();
	if (Photo.size() != static_cast<size_t>(Wide) * High * 3 || !M.Load(Map.data(), Map.size())) { std::printf("photo ou carte absente\n"); return 1; }
	struct Site { const char* Name; double East, North; };
	const Site Sites[] = { { "st-luc", 2612900, 1119200 }, { "nava", 2613700, 1115700 }, { "touno", 2616300, 1116300 }, { "zinal", 2614400, 1109300 },
		{ "arpitettaz", 2617600, 1106100 }, { "moiry", 2611500, 1107270 }, { "sorebois", 2612700, 1111200 }, { "pinsec", 2610500, 1118100 },
		{ "glacier-de-moiry", 2611130, 1105300 }, { "pigne", 2611117, 1103060 }, { "tracuit", 2617259, 1111052 }, { "glacier-de-zinal", 2615298, 1100874 } };
	constexpr int W = 480, H = 400;                    // 960 x 800 m
	int N = 0;
	for (const Site& S : Sites)
	{
		std::vector<std::uint8_t> Out(static_cast<size_t>(W * 2 + 6) * H * 3, 255);
		for (int Y = 0; Y < H; ++Y)
		{
			for (int X = 0; X < W; ++X)
			{
				const double East = S.East + (X - W / 2) * 2.0, North = S.North - (Y - H / 2) * 2.0;
				const int Column = static_cast<int>((East - 2605000.0) / 2.0), Row = static_cast<int>((1120000.0 - North) / 2.0);
				if (Column < 0 || Row < 0 || Column >= Wide || Row >= High) { continue; }
				const std::uint8_t* P = &Photo[(static_cast<size_t>(Row) * Wide + Column) * 3];
				std::copy_n(P, 3, &Out[(static_cast<size_t>(Y) * (W * 2 + 6) + X) * 3]);
				const double GX = World::SouthOf(North), GY = World::WestOf(East);
				std::uint8_t C[3] = { 90, 165, 130 };
				switch (M.CoverAt(GX, GY))
				{
				case Cover::Rock: C[0] = 105; C[1] = 85; C[2] = 85; break;
				case Cover::Scree: C[0] = 130; C[1] = 170; C[2] = 200; break;
				case Cover::Snow: C[0] = 250; C[1] = 245; C[2] = 240; break;
				case Cover::Concrete: C[0] = C[1] = C[2] = 170; break;
				default: break;
				}
				const double Trees = M.ForestAt(GX, GY);
				for (int K = 0; K < 3; ++K) { C[K] = static_cast<std::uint8_t>(C[K] * (1.0 - Trees) + (K == 1 ? 70 : 20) * Trees); }
				const WaterSpot Water = M.WaterAt(GX, GY);
				if (Water.Found && (Water.Lake || Water.Off < Water.HalfWidth)) { C[0] = 220; C[1] = 130; C[2] = 40; }
				const TrailSpot Piste = M.NearPiste(GX, GY);
				if (Piste.Off < 4.0) { C[0] = 40; C[1] = 40; C[2] = 230; }
				std::copy_n(C, 3, &Out[(static_cast<size_t>(Y) * (W * 2 + 6) + W + 6 + X) * 3]);
			}
		}
		WriteBmp("Intermediate/Monde/compare-" + std::to_string(++N + 10) + "-" + S.Name + ".bmp", W * 2 + 6, H, Out);
	}
	std::printf("%d endroits compares\n", N);
	return 0;
}
