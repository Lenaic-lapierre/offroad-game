// Lit les carreaux swisstopo : relief swissALTI3D 2 m (TIFF, nombres a virgule compresses en LZW).
// Ces fichiers viennent d'ailleurs : chaque taille lue est controlee avant usage.
#pragma once
#define _CRT_SECURE_NO_WARNINGS

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace swiss
{
	constexpr int East0 = 2605000, North0 = 1097000, TilesEast = 18, TilesNorth = 23, TilePixels = 500;
	constexpr int Wide = TilesEast * TilePixels, High = TilesNorth * TilePixels;   // pixels de 2 m

	inline std::vector<std::uint8_t> ReadAll(const std::string& Name)
	{
		std::ifstream In(Name, std::ios::binary);
		return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(In)), std::istreambuf_iterator<char>());
	}

	// LZW de TIFF : bits de poids fort d'abord, codes de 9 a 12 bits.
	inline bool Unpack(const std::uint8_t* In, size_t Size, std::vector<std::uint8_t>& Out, size_t Expected)
	{
		struct Entry { int Prefix; std::uint8_t Last; int Length; };
		std::vector<Entry> Table(4096);
		for (int I = 0; I < 256; ++I) { Table[I] = { -1, static_cast<std::uint8_t>(I), 1 }; }
		int Next = 258, Bits = 9, Old = -1;
		std::uint32_t Buffer = 0;
		int Held = 0;
		Out.clear();
		Out.reserve(Expected);
		for (size_t P = 0;;)
		{
			while (Held < Bits) { if (P >= Size) { return Out.size() == Expected; } Buffer = (Buffer << 8) | In[P++]; Held += 8; }
			const int Code = static_cast<int>((Buffer >> (Held - Bits)) & ((1u << Bits) - 1));
			Held -= Bits;
			if (Code == 257) { return Out.size() == Expected; }
			if (Code == 256) { Next = 258; Bits = 9; Old = -1; continue; }
			if (Old < 0) { if (Code > 255) { return false; } Out.push_back(static_cast<std::uint8_t>(Code)); Old = Code; continue; }
			if (Code > Next || Next > 4095) { return false; }
			const int From = Code < Next ? Code : Old;
			const size_t At = Out.size(), Length = static_cast<size_t>(Table[From].Length);
			if (At + Length + 1 > Expected + 4096) { return false; }
			Out.resize(At + Length);
			int C = From;
			for (size_t I = Length; I-- > 0;) { Out[At + I] = Table[C].Last; C = Table[C].Prefix; }
			const std::uint8_t FirstByte = Out[At];
			if (Code == Next) { Out.push_back(FirstByte); }
			Table[Next] = { Old, FirstByte, Table[Old].Length + 1 };
			++Next;
			Old = Code;
			if (Next >= (1 << Bits) - 1 && Bits < 12) { ++Bits; }
		}
	}

	inline bool ReadTile(const std::string& Name, std::vector<float>& Pixels)
	{
		const std::vector<std::uint8_t> D = ReadAll(Name);
		const auto Whole = [&](size_t At, int Bytes) { std::uint32_t V = 0; if (At + Bytes <= D.size()) { std::memcpy(&V, D.data() + At, Bytes); } return V; };
		if (D.size() < 16 || Whole(0, 2) != 0x4949 || Whole(2, 2) != 42) { return false; }
		const size_t Dir = Whole(4, 4);
		size_t Offsets = 0, Counts = 0, Tiles = 0;
		int CountBytes = 4;
		const int Entries = static_cast<int>(Whole(Dir, 2));
		for (int I = 0; I < Entries; ++I)
		{
			const size_t At = Dir + 2 + 12 * static_cast<size_t>(I);
			const std::uint32_t Tag = Whole(At, 2), Count = Whole(At + 4, 4), Value = Whole(At + 2, 2) == 3 ? Whole(At + 8, 2) : Whole(At + 8, 4);
			if ((Tag == 256 || Tag == 257) && Value != TilePixels) { return false; }
			if ((Tag == 258 && Value != 32) || (Tag == 259 && Value != 5) || (Tag == 317 && Value != 1) || ((Tag == 322 || Tag == 323) && Value != 128)) { return false; }
			if (Tag == 324) { Offsets = Value; Tiles = Count; }
			if (Tag == 325) { Counts = Value; CountBytes = Whole(At + 2, 2) == 3 ? 2 : 4; }
		}
		if (Tiles != 16) { return false; }
		Pixels.assign(static_cast<size_t>(TilePixels) * TilePixels, 0.0f);
		std::vector<std::uint8_t> Raw;
		for (size_t T = 0; T < Tiles; ++T)
		{
			const size_t From = Whole(Offsets + 4 * T, 4);
			const size_t Size = Whole(Counts + CountBytes * T, CountBytes);
			if (From + Size > D.size() || !Unpack(D.data() + From, Size, Raw, 128 * 128 * 4)) { return false; }
			for (int Row = 0; Row < 128; ++Row)
			{
				const int PY = static_cast<int>(T / 4) * 128 + Row;
				if (PY >= TilePixels) { break; }
				const int PX = static_cast<int>(T % 4) * 128, Count = std::min(128, TilePixels - PX);
				std::memcpy(&Pixels[static_cast<size_t>(PY) * TilePixels + PX], Raw.data() + static_cast<size_t>(Row) * 512, static_cast<size_t>(Count) * 4);
			}
		}
		return true;
	}

	// Toute la carte, ligne 0 au nord, colonne 0 a l'ouest.
	inline bool ReadRelief(const std::string& Folder, std::vector<float>& All)
	{
		All.assign(static_cast<size_t>(Wide) * High, -9999.0f);
		int Good = 0;
		std::vector<float> Tile;
		for (const auto& File : std::filesystem::directory_iterator(Folder))
		{
			int Year = 0, E = 0, N = 0;
			if (std::sscanf(File.path().filename().string().c_str(), "swissalti3d_%d_%d-%d_2_", &Year, &E, &N) != 3) { continue; }
			const int TX = E - East0 / 1000, TY = TilesNorth - 1 - (N - North0 / 1000);
			if (TX < 0 || TY < 0 || TX >= TilesEast || TY >= TilesNorth) { continue; }
			if (!ReadTile(File.path().string(), Tile)) { std::printf("ILLISIBLE : %s\n", File.path().filename().string().c_str()); continue; }
			for (int Row = 0; Row < TilePixels; ++Row)
			{
				std::copy_n(&Tile[static_cast<size_t>(Row) * TilePixels], TilePixels, &All[(static_cast<size_t>(TY) * TilePixels + Row) * Wide + static_cast<size_t>(TX) * TilePixels]);
			}
			++Good;
		}
		return Good == TilesEast * TilesNorth;
	}

	inline void WriteBmp(const std::string& Name, int W, int H, const std::vector<std::uint8_t>& Bgr)
	{
		const int Line = (W * 3 + 3) / 4 * 4;
		std::vector<std::uint8_t> Out(54 + static_cast<size_t>(Line) * H, 0);
		const auto Put = [&](size_t At, std::uint32_t V) { std::memcpy(Out.data() + At, &V, 4); };
		Out[0] = 'B'; Out[1] = 'M';
		Put(2, static_cast<std::uint32_t>(Out.size())); Put(10, 54); Put(14, 40); Put(18, W); Put(22, H); Out[26] = 1; Out[28] = 24;
		for (int Y = 0; Y < H; ++Y) { std::memcpy(&Out[54 + static_cast<size_t>(H - 1 - Y) * Line], &Bgr[static_cast<size_t>(Y) * W * 3], static_cast<size_t>(W) * 3); }
		std::ofstream(Name, std::ios::binary).write(reinterpret_cast<const char*>(Out.data()), static_cast<std::streamsize>(Out.size()));
	}
}
