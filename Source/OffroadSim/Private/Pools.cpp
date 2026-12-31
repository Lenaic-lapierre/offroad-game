#include "OffroadSim/Pools.h"

#include <algorithm>
#include <functional>
#include <queue>

namespace offroad
{
	void PoolMap::Fill(const std::vector<float>& Heights, int Wide, int High, int LeastNodes, double Least)
	{
		const size_t Count = static_cast<size_t>(Wide) * High;
		Under.assign(Count, None);
		Deep.assign(Count, 0.1f);
		std::vector<float> Level(Count, Outside);
		std::vector<std::uint8_t> Done(Count, 0);
		const auto At = [High](int I, int J) { return static_cast<size_t>(I) * High + J; };
		const auto Inside = [&](int I, int J) { return I >= 0 && J >= 0 && I < Wide && J < High && Heights[At(I, J)] < Outside; };
		const auto Around = [&](size_t Here, const auto& Do)
		{
			const int I = static_cast<int>(Here / High), J = static_cast<int>(Here % High);
			for (int DI = -1; DI <= 1; ++DI) { for (int DJ = -1; DJ <= 1; ++DJ) { if (DI != 0 || DJ != 0) { Do(I + DI, J + DJ); } } }
		};

		// L'eau entre par les bords, du plus bas au plus haut. A hauteur egale, le numero decide : meme resultat partout.
		using Spot = std::pair<float, size_t>;
		std::priority_queue<Spot, std::vector<Spot>, std::greater<Spot>> Edge;
		for (size_t K = 0; K < Count; ++K)
		{
			if (Heights[K] >= Outside) { continue; }
			bool bRim = false;
			Around(K, [&](int I, int J) { bRim = bRim || !Inside(I, J); });
			if (bRim) { Level[K] = Heights[K]; Done[K] = 1; Edge.push({ Level[K], K }); }
		}
		while (!Edge.empty())
		{
			const Spot Lowest = Edge.top();
			Edge.pop();
			Around(Lowest.second, [&](int I, int J)
			{
				if (!Inside(I, J)) { return; }
				const size_t K = At(I, J);
				if (Done[K]) { return; }
				Done[K] = 1;
				Level[K] = std::max(Heights[K], Lowest.first);
				Edge.push({ Level[K], K });
			});
		}

		// Chaque flaque d'un seul tenant, avec son point le plus profond.
		std::vector<std::uint8_t> Seen(Count, 0);
		std::vector<size_t> Pool, Shore, Next;
		for (size_t K = 0; K < Count; ++K)
		{
			if (Seen[K] || !Done[K] || Level[K] - Heights[K] < 0.003f) { continue; }
			Pool.assign(1, K);
			Seen[K] = 1;
			float Most = 0.0f;
			for (size_t N = 0; N < Pool.size(); ++N)
			{
				Most = std::max(Most, Level[Pool[N]] - Heights[Pool[N]]);
				Around(Pool[N], [&](int I, int J)
				{
					if (!Inside(I, J)) { return; }
					const size_t Other = At(I, J);
					if (!Seen[Other] && Done[Other] && Level[Other] - Heights[Other] >= 0.003f) { Seen[Other] = 1; Pool.push_back(Other); }
				});
			}
			if (static_cast<int>(Pool.size()) < LeastNodes || Most < Least) { continue; }
			for (const size_t N : Pool) { Under[N] = Level[N] - Heights[N]; Deep[N] = Most; Shore.push_back(N); }
		}
		// La rive : le sol y depasse un peu. Ainsi le bord de l'eau est une ligne douce entre deux points, et la terre autour reste humide.
		for (int Round = 0; Round < 3; ++Round)
		{
			Next.clear();
			for (const size_t N : Shore)
			{
				const float Here = Under[N] + Heights[N];
				Around(N, [&](int I, int J)
				{
					if (!Inside(I, J)) { return; }
					const size_t Other = At(I, J);
					if (Under[Other] > None) { return; }
					// Au-dela du bord par ou l'eau s'en va, le sol redescend : il ne porte pas d'eau pour autant.
					Under[Other] = std::max(None + 0.001f, std::min(Here - Heights[Other], -0.002f - 0.02f * Round));
					Deep[Other] = Deep[N];
					Next.push_back(Other);
				});
			}
			std::swap(Shore, Next);
		}
	}
}
