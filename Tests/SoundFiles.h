#pragma once
// Lire et ecrire des WAV, regarder un son : partage par les essais et la preparation des sons.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace soundfiles
{
	struct Clip
	{
		int Rate = 0;
		int Channels = 0;
		std::vector<float> Data;   // entrelace
		size_t Frames() const { return Channels ? Data.size() / Channels : 0; }
		double Seconds() const { return Rate ? double(Frames()) / Rate : 0.0; }
		float Mono(size_t I) const { float S = 0; for (int C = 0; C < Channels; ++C) { S += Data[I * Channels + C]; } return S / Channels; }
	};

	inline bool ReadBytes(const std::string& Path, std::vector<unsigned char>& Out)
	{
		FILE* F = nullptr;
		if (fopen_s(&F, Path.c_str(), "rb") != 0 || !F) { return false; }
		std::fseek(F, 0, SEEK_END);
		Out.resize(static_cast<size_t>(std::ftell(F)));
		std::fseek(F, 0, SEEK_SET);
		const size_t Got = std::fread(Out.data(), 1, Out.size(), F);
		std::fclose(F);
		return Got == Out.size();
	}

	inline bool WriteBytes(const std::string& Path, const std::vector<unsigned char>& B)
	{
		FILE* F = nullptr;
		if (fopen_s(&F, Path.c_str(), "wb") != 0 || !F) { return false; }
		const size_t Put = std::fwrite(B.data(), 1, B.size(), F);
		std::fclose(F);
		return Put == B.size();
	}

	inline unsigned Le(const unsigned char* P, int Bytes) { unsigned V = 0; for (int I = 0; I < Bytes; ++I) { V |= unsigned(P[I]) << (8 * I); } return V; }

	inline bool ReadWav(const std::string& Path, Clip& Out)
	{
		std::vector<unsigned char> B;
		if (!ReadBytes(Path, B) || B.size() < 44 || std::memcmp(B.data(), "RIFF", 4) != 0) { return false; }
		int Kind = 0, Bits = 0;
		for (size_t At = 12; At + 8 <= B.size();)
		{
			const size_t Size = Le(&B[At + 4], 4), Body = At + 8;
			if (std::memcmp(&B[At], "fmt ", 4) == 0 && Body + 16 <= B.size())
			{
				Kind = static_cast<int>(Le(&B[Body], 2));
				Out.Channels = static_cast<int>(Le(&B[Body + 2], 2));
				Out.Rate = static_cast<int>(Le(&B[Body + 4], 4));
				Bits = static_cast<int>(Le(&B[Body + 14], 2));
				if (Kind == 0xFFFE && Size >= 26) { Kind = static_cast<int>(Le(&B[Body + 24], 2)); }
			}
			else if (std::memcmp(&B[At], "data", 4) == 0)
			{
				const size_t End = std::min(B.size(), Body + Size);
				const int Step = Bits / 8;
				if (!Step || !Out.Channels || (Kind != 1 && Kind != 3)) { return false; }
				Out.Data.clear();
				Out.Data.reserve((End - Body) / Step);
				for (size_t I = Body; I + Step <= End; I += Step)
				{
					if (Kind == 3) { float V; std::memcpy(&V, &B[I], 4); Out.Data.push_back(V); }
					else { const int V = static_cast<int>(Le(&B[I], Step) << (32 - Bits)); Out.Data.push_back(static_cast<float>(V / 2147483648.0)); }
				}
				return Out.Frames() > 0;
			}
			At = Body + Size + (Size & 1);
		}
		return false;
	}

	inline void Put32(std::vector<unsigned char>& B, unsigned V) { for (int I = 0; I < 4; ++I) { B.push_back((V >> (8 * I)) & 255); } }
	inline void Put16(std::vector<unsigned char>& B, unsigned V) { B.push_back(V & 255); B.push_back((V >> 8) & 255); }
	inline void PutText(std::vector<unsigned char>& B, const char* T) { while (*T) { B.push_back(static_cast<unsigned char>(*T++)); } }

	inline bool WriteWav(const std::string& Path, const std::vector<float>& S, int Rate, int Channels)
	{
		std::vector<unsigned char> B;
		const unsigned Bytes = static_cast<unsigned>(S.size() * 2);
		B.reserve(Bytes + 44);
		PutText(B, "RIFF"); Put32(B, 36 + Bytes); PutText(B, "WAVEfmt "); Put32(B, 16); Put16(B, 1); Put16(B, Channels);
		Put32(B, Rate); Put32(B, Rate * Channels * 2); Put16(B, Channels * 2); Put16(B, 16); PutText(B, "data"); Put32(B, Bytes);
		for (float V : S) { Put16(B, static_cast<unsigned>(static_cast<int>(std::lround(std::clamp(V, -1.0f, 1.0f) * 32767.0f)) & 0xFFFF)); }
		return WriteBytes(Path, B);
	}

	// PNG en niveaux de gris, sans compression.
	inline bool WritePng(const std::string& Path, const std::vector<unsigned char>& Pixels, int W, int H)
	{
		const auto Big = [](std::vector<unsigned char>& B, unsigned V) { for (int I = 3; I >= 0; --I) { B.push_back((V >> (8 * I)) & 255); } };
		unsigned Table[256];
		for (unsigned N = 0; N < 256; ++N) { unsigned C = N; for (int K = 0; K < 8; ++K) { C = C & 1 ? 0xEDB88320u ^ (C >> 1) : C >> 1; } Table[N] = C; }
		std::vector<unsigned char> Out{ 137, 80, 78, 71, 13, 10, 26, 10 };
		const auto Chunk = [&](const char* Type, const std::vector<unsigned char>& Data)
		{
			Big(Out, static_cast<unsigned>(Data.size()));
			const size_t From = Out.size();
			PutText(Out, Type);
			Out.insert(Out.end(), Data.begin(), Data.end());
			unsigned C = 0xFFFFFFFFu;
			for (size_t I = From; I < Out.size(); ++I) { C = Table[(C ^ Out[I]) & 255] ^ (C >> 8); }
			Big(Out, C ^ 0xFFFFFFFFu);
		};
		std::vector<unsigned char> Head;
		Big(Head, W); Big(Head, H);
		Head.insert(Head.end(), { 8, 0, 0, 0, 0 });
		std::vector<unsigned char> Data{ 0x78, 0x01 };
		unsigned A = 1, B = 0;
		for (int Y = 0; Y < H; ++Y)
		{
			Data.push_back(Y == H - 1 ? 1 : 0);
			Put16(Data, W + 1); Put16(Data, ~static_cast<unsigned>(W + 1) & 0xFFFF);
			Data.push_back(0);
			B = (B + A) % 65521;
			for (int X = 0; X < W; ++X) { const unsigned char V = Pixels[size_t(Y) * W + X]; Data.push_back(V); A = (A + V) % 65521; B = (B + A) % 65521; }
		}
		Big(Data, (B << 16) | A);
		Chunk("IHDR", Head); Chunk("IDAT", Data); Chunk("IEND", {});
		return WriteBytes(Path, Out);
	}

	inline void Fft(std::vector<std::complex<double>>& A)
	{
		const size_t N = A.size();
		for (size_t I = 1, J = 0; I < N; ++I)
		{
			size_t Bit = N >> 1;
			for (; J & Bit; Bit >>= 1) { J ^= Bit; }
			J ^= Bit;
			if (I < J) { std::swap(A[I], A[J]); }
		}
		for (size_t Len = 2; Len <= N; Len <<= 1)
		{
			const std::complex<double> Turn = std::polar(1.0, -6.283185307179586 / Len);
			for (size_t I = 0; I < N; I += Len)
			{
				std::complex<double> W = 1;
				for (size_t K = 0; K < Len / 2; ++K, W *= Turn)
				{
					const auto U = A[I + K], V = A[I + K + Len / 2] * W;
					A[I + K] = U + V;
					A[I + K + Len / 2] = U - V;
				}
			}
		}
	}

	// Puissance par bande autour de l'instant At (en trames).
	inline std::vector<double> Spectrum(const Clip& C, size_t At, int Window)
	{
		std::vector<std::complex<double>> A(Window);
		for (int I = 0; I < Window; ++I) { A[I] = (At + I < C.Frames() ? C.Mono(At + I) : 0.0) * (0.5 - 0.5 * std::cos(6.283185307 * I / Window)); }
		Fft(A);
		std::vector<double> P(Window / 2);
		for (int I = 0; I < Window / 2; ++I) { P[I] = std::norm(A[I]) * 4.0 / (double(Window) * Window); }
		return P;
	}

	inline double Ear(double F)
	{
		const double F2 = F * F;
		return 1.2589 * 12194.0 * 12194.0 * F2 * F2 / ((F2 + 424.36) * std::sqrt((F2 + 11599.29) * (F2 + 544496.41)) * (F2 + 12194.0 * 12194.0));
	}

	// Ajoute l'image d'un son a une planche : temps de gauche a droite, graves en bas.
	inline void Draw(const Clip& C, std::vector<unsigned char>& Sheet, int SheetWide, int X0, int Y0, int W, int H, double LowHz, double HighHz, int Window, double FromS = 0.0, double ToS = -1.0)
	{
		const double End = ToS > 0.0 ? ToS : C.Seconds();
		for (int X = 0; X < W; ++X)
		{
			const std::vector<double> P = Spectrum(C, static_cast<size_t>((FromS + (End - FromS) * X / W) * C.Rate), Window);
			for (int Y = 0; Y < H; ++Y)
			{
				const double A = LowHz * std::pow(HighHz / LowHz, double(H - 1 - Y) / H), B = LowHz * std::pow(HighHz / LowHz, double(H - Y) / H);
				const int From = std::max(1, int(A * Window / C.Rate)), To = std::max(From + 1, int(B * Window / C.Rate));
				double Top = 0;
				for (int K = From; K < To && K < Window / 2; ++K) { Top = std::max(Top, P[K]); }
				Sheet[size_t(Y0 + Y) * SheetWide + X0 + X] = static_cast<unsigned char>(std::clamp((10.0 * std::log10(Top + 1e-12) + 105.0) * 3.0, 0.0, 255.0));
			}
		}
	}
}
