// Prepare les enregistrements du dossier Sons pour le jeu : Sons/Prets/*.wav et banque.txt.
//  - boucles : un morceau calme, referme sur lui-meme par un fondu ;
//  - prises : chaque pas, chaque clic, chaque porte est coupe a part ;
//  - moteur : la note est suivie cycle par cycle, pour pouvoir rejouer n'importe quel regime.
// banque.txt : une ligne par son, "nom fichier canaux debut:longueur ..." en echantillons.
#include "../Tests/SoundFiles.h"

#include <filesystem>
#include <functional>

using namespace soundfiles;

namespace
{
	constexpr int Rate = 48000;
	std::string Index;
	std::vector<unsigned char> Sheet;
	constexpr int Wide = 1240, High = 96, MaxRows = 26;
	int Row = 0, Problems = 0;

	Clip Open(const char* Id)
	{
		Clip C;
		for (const auto& E : std::filesystem::directory_iterator("Sons"))
		{
			const std::string Name = E.path().string();
			if (Name.find(std::string("(ID ") + Id + ")") != std::string::npos && ReadWav(Name, C)) { break; }
		}
		if (!C.Rate) { std::printf("ABSENT : son %s\n", Id); ++Problems; return C; }
		if (C.Rate != Rate)
		{
			// 44,1 kHz vers 48 kHz, interpolation de Hermite.
			Clip N; N.Rate = Rate; N.Channels = C.Channels;
			const double Step = double(C.Rate) / Rate;
			const auto At = [&](long long I, int Ch) { I = std::clamp<long long>(I, 0, (long long)C.Frames() - 1); return C.Data[size_t(I) * C.Channels + Ch]; };
			for (double P = 0; P < double(C.Frames()) - 1; P += Step)
			{
				const long long I = (long long)P; const float T = float(P - double(I));
				for (int Ch = 0; Ch < C.Channels; ++Ch)
				{
					const float A = At(I - 1, Ch), B = At(I, Ch), D = At(I + 1, Ch), E = At(I + 2, Ch);
					const float M0 = 0.5f * (D - A), M1 = 0.5f * (E - B);
					N.Data.push_back(((2 * B - 2 * D + M0 + M1) * T + (-3 * B + 3 * D - 2 * M0 - M1)) * T * T + M0 * T + B);
				}
			}
			C = N;
		}
		return C;
	}

	Clip Cut(const Clip& C, double From, double To)
	{
		Clip N; N.Rate = C.Rate; N.Channels = C.Channels;
		const size_t A = std::min(C.Frames(), size_t(From * Rate)), B = std::min(C.Frames(), size_t(To * Rate));
		N.Data.assign(C.Data.begin() + A * C.Channels, C.Data.begin() + B * C.Channels);
		return N;
	}

	// Coupe-bas : enleve le grondement du vent dans le micro.
	void CutLows(Clip& C, double Hz)
	{
		const double W = 6.283185307 * Hz / Rate, Al = std::sin(W) / 1.414, Co = std::cos(W), A0 = 1 + Al;
		const double B0 = (1 + Co) / 2 / A0, B1 = -(1 + Co) / A0, A1 = -2 * Co / A0, A2 = (1 - Al) / A0;
		for (int Ch = 0; Ch < C.Channels; ++Ch)
		{
			double X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
			for (size_t I = Ch; I < C.Data.size(); I += C.Channels)
			{
				const double X = C.Data[I], Y = B0 * X + B1 * X1 + B0 * X2 - A1 * Y1 - A2 * Y2;
				X2 = X1; X1 = X; Y2 = Y1; Y1 = Y; C.Data[I] = float(Y);
			}
		}
	}

	double Rms(const Clip& C) { double S = 0; for (float V : C.Data) { S += double(V) * V; } return std::sqrt(S / std::max<size_t>(1, C.Data.size())); }
	void Level(Clip& C, double WantRms)
	{
		const double G = WantRms / std::max(1e-6, Rms(C));
		for (float& V : C.Data) { const double X = V * G; V = float(std::fabs(X) < 0.7 ? X : std::copysign(0.7 + 0.28 * std::tanh((std::fabs(X) - 0.7) / 0.28), X)); }
	}

	void Picture(const Clip& C, const std::vector<std::pair<size_t, size_t>>& Cuts)
	{
		if (Row >= MaxRows) { return; }
		Draw(C, Sheet, Wide, 0, Row * (High + 4), Wide, High, 40, 14000, 2048);
		for (const auto& [From, Long] : Cuts)
		{
			for (const size_t Edge : { From, From + Long })
			{
				const int X = std::clamp(int(double(Edge) / C.Frames() * Wide), 0, Wide - 1);
				for (int Y = 0; Y < High; ++Y) { Sheet[size_t(Row * (High + 4) + Y) * Wide + X] = Edge == From ? 255 : 150; }
			}
		}
		++Row;
	}

	void Keep(const std::string& Name, const Clip& C, const std::vector<std::pair<size_t, size_t>>& Cuts, const std::string& Note)
	{
		if (!WriteWav("Sons/Prets/" + Name + ".wav", C.Data, Rate, C.Channels)) { std::printf("ECRITURE IMPOSSIBLE : %s\n", Name.c_str()); ++Problems; return; }
		Index += Name + " " + std::to_string(C.Channels);
		for (const auto& [From, Long] : Cuts) { Index += " " + std::to_string(From) + ":" + std::to_string(Long); }
		Index += "\n";
		std::printf("%2d %-16s %5.1f s, %zu prise(s)  %s\n", Row, Name.c_str(), C.Seconds(), Cuts.size(), Note.c_str());
		Picture(C, Cuts);
	}

	void Loop(const char* Name, const char* Id, double From, double To, double LowCut, double WantRms)
	{
		Clip C = Open(Id);
		if (!C.Rate) { return; }
		CutLows(C, LowCut);
		C = Cut(C, From, To);
		// La fin se fond dans le debut : la boucle n'a plus de raccord.
		const size_t Fade = size_t(1.2 * Rate), N = C.Frames() - Fade;
		for (size_t I = 0; I < Fade; ++I)
		{
			const double T = double(I) / Fade, In = std::sin(1.570796 * T), Out = std::cos(1.570796 * T);
			for (int Ch = 0; Ch < C.Channels; ++Ch) { C.Data[I * C.Channels + Ch] = float(C.Data[I * C.Channels + Ch] * In + C.Data[(N + I) * C.Channels + Ch] * Out); }
		}
		C.Data.resize(N * C.Channels);
		Level(C, WantRms);
		Keep(Name, C, { { 0, N } }, "boucle");
	}

	// Coupe un enregistrement en prises separees. QuietS : silence qui termine une prise.
	void Takes(const char* Name, const char* Id, double From, double To, double LowCut, double OpenDb, double QuietS, double MinS, double MaxS, size_t Most, double KeepFromS = 0.0, double KeepToS = 99.0, double WantPeak = 0.75)
	{
		Clip C = Open(Id);
		if (!C.Rate) { return; }
		if (C.Channels == 2) { Clip M; M.Rate = Rate; M.Channels = 1; for (size_t I = 0; I < C.Frames(); ++I) { M.Data.push_back(C.Mono(I)); } C = M; }
		CutLows(C, LowCut);
		C = Cut(C, From, To);
		const int Hop = Rate / 200;
		std::vector<double> Env;
		for (size_t I = 0; I + Hop <= C.Frames(); I += Hop) { double S = 0; for (int K = 0; K < Hop; ++K) { S += double(C.Data[I + K]) * C.Data[I + K]; } Env.push_back(10 * std::log10(S / Hop + 1e-10)); }
		std::vector<double> Sorted = Env;
		std::sort(Sorted.begin(), Sorted.end());
		const double Floor = Sorted[Sorted.size() / 5], Top = Sorted[Sorted.size() * 99 / 100];
		const double Start = Floor + (Top - Floor) * OpenDb, Stop = Floor + (Top - Floor) * OpenDb * 0.55;
		struct Take { size_t A, B; double Loud; };
		std::vector<Take> Found;
		for (size_t I = 1; I < Env.size(); ++I)
		{
			if (Env[I] < Start) { continue; }
			size_t A = I; while (A > 0 && Env[A - 1] > Stop && I - A < 8) { --A; }
			size_t B = I, Quiet = 0;
			while (B < Env.size() && Quiet < size_t(QuietS * 200) && B - A < size_t(MaxS * 200)) { Quiet = Env[B] < Stop ? Quiet + 1 : 0; ++B; }
			const double S = double(B - A) / 200;
			if (S >= MinS && S >= KeepFromS && S < KeepToS) { double P = -200; for (size_t K = A; K < B; ++K) { P = std::max(P, Env[K]); } Found.push_back({ A, B, P }); }
			I = B;
		}
		const size_t All = Found.size();
		// Garder les prises de force moyenne : ni les ratees, ni les trop fortes.
		std::vector<double> Loud;
		for (const Take& T : Found) { Loud.push_back(T.Loud); }
		std::sort(Loud.begin(), Loud.end());
		const double Middle = Loud.empty() ? 0 : Loud[Loud.size() * 6 / 10];
		std::sort(Found.begin(), Found.end(), [&](const Take& L, const Take& R) { return std::fabs(L.Loud - Middle) < std::fabs(R.Loud - Middle); });
		if (Found.size() > Most) { Found.resize(Most); }
		std::sort(Found.begin(), Found.end(), [](const Take& L, const Take& R) { return L.A < R.A; });

		Clip Out; Out.Rate = Rate; Out.Channels = 1;
		std::vector<std::pair<size_t, size_t>> Cuts;
		for (const Take& T : Found)
		{
			const size_t A = T.A * Hop, N = (T.B - T.A) * Hop;
			double Peak = 1e-6;
			for (size_t I = 0; I < N; ++I) { Peak = std::max(Peak, std::fabs(double(C.Data[A + I]))); }
			// Les ecarts de force sont reduits de moitie, pas effaces.
			const double G = WantPeak / Peak * std::pow(10.0, 0.5 * std::clamp(T.Loud - Middle, -6.0, 6.0) / 20.0);
			const size_t In = Rate / 400, End = std::min(N / 2, size_t(0.06 * Rate));
			const size_t At = Out.Data.size();
			for (size_t I = 0; I < N; ++I)
			{
				const double F = std::min({ 1.0, double(I) / In, double(N - I) / End });
				Out.Data.push_back(float(std::clamp(C.Data[A + I] * G * F * F * (3 - 2 * F), -0.98, 0.98)));
			}
			Cuts.push_back({ At, N });
		}
		if (Cuts.empty()) { std::printf("AUCUNE PRISE : %s\n", Name); ++Problems; return; }
		Keep(Name, Out, Cuts, "sur " + std::to_string(All) + " trouvees");
	}

	// Un passage choisi a la main.
	void Piece(const char* Name, const char* Id, double From, double To, double LowCut, double FadeIn, double FadeOut, double WantPeak)
	{
		Clip C = Open(Id);
		if (!C.Rate) { return; }
		if (C.Channels == 2) { Clip M; M.Rate = Rate; M.Channels = 1; for (size_t I = 0; I < C.Frames(); ++I) { M.Data.push_back(C.Mono(I)); } C = M; }
		CutLows(C, LowCut);
		C = Cut(C, From, To);
		double Peak = 1e-6;
		for (float V : C.Data) { Peak = std::max(Peak, std::fabs(double(V))); }
		const size_t N = C.Frames();
		for (size_t I = 0; I < N; ++I) { const double F = std::min({ 1.0, double(I) / (FadeIn * Rate), double(N - I) / (FadeOut * Rate) }); C.Data[I] = float(C.Data[I] * WantPeak / Peak * F); }
		Keep(Name, C, { { 0, N } }, "passage");
	}

	// Le moteur. Suit la frequence d'allumage, puis cale un repere par cycle complet (4 allumages).
	void Engine(const char* Name, const char* Id, double From, double To)
	{
		Clip C = Open(Id);
		if (!C.Rate) { return; }
		CutLows(C, 22);
		C = Cut(C, From, To);
		constexpr int Down = 12;
		const double R = double(Rate) / Down;
		std::vector<double> S;
		double L1 = 0, L2 = 0;
		for (size_t I = 0; I < C.Frames(); ++I) { L1 += 0.05 * (C.Data[I] - L1); L2 += 0.05 * (L1 - L2); if (I % Down == 0) { S.push_back(L2); } }

		constexpr int Notes = 160;
		constexpr double LowHz = 27.0, HighHz = 86.0;
		const auto HzOf = [](int K) { return LowHz * std::pow(HighHz / LowHz, double(K) / (Notes - 1)); };
		const int Hop = int(R / 100), Frames = int(S.size()) / Hop;
		std::vector<std::vector<float>> Score(Frames, std::vector<float>(Notes));
		const int Win = int(0.085 * R);
		const auto At = [&](double P) { const int I = int(std::floor(P)); if (I < 0 || I + 1 >= int(S.size())) { return 0.0; } const double T = P - I; return S[I] * (1 - T) + S[I + 1] * T; };
		for (int F = 0; F < Frames; ++F)
		{
			for (int K = 0; K < Notes; ++K)
			{
				const double Lag = R / HzOf(K), Mid = F * Hop;
				double XY = 0, XX = 0, YY = 0;
				for (int I = -Win / 2; I < Win / 2; ++I) { const double X = At(Mid + I - Lag / 2), Y = At(Mid + I + Lag / 2); XY += X * Y; XX += X * X; YY += Y * Y; }
				Score[F][K] = float(XY / std::sqrt(XX * YY + 1e-14));
			}
		}
		// Le chemin le plus net qui ne saute pas : un moteur ne change pas de regime d'un coup.
		const double Octaves = std::log2(HighHz / LowHz) / (Notes - 1);
		std::vector<double> Best(Score[0].begin(), Score[0].end());
		std::vector<std::vector<short>> Came(Frames, std::vector<short>(Notes));
		for (int F = 1; F < Frames; ++F)
		{
			std::vector<double> Next(Notes, -1e9);
			for (int K = 0; K < Notes; ++K)
			{
				for (int P = std::max(0, K - 14); P <= std::min(Notes - 1, K + 14); ++P)
				{
					const double V = Best[P] - 3.0 * Octaves * std::abs(K - P);
					if (V > Next[K]) { Next[K] = V; Came[F][K] = short(P); }
				}
				Next[K] += Score[F][K];
			}
			Best = Next;
		}
		std::vector<double> Hz(Frames);
		int K = int(std::max_element(Best.begin(), Best.end()) - Best.begin());
		for (int F = Frames - 1; F >= 0; --F) { Hz[F] = HzOf(K); if (F) { K = Came[F][K]; } }
		std::vector<double> Smooth(Frames);
		for (int F = 0; F < Frames; ++F) { double A = 0, B = 0; for (int D = -4; D <= 4; ++D) { if (F + D >= 0 && F + D < Frames) { const double W = 5 - std::abs(D); A += W * Hz[F + D]; B += W; } } Smooth[F] = A / B; }
		const auto HzAt = [&](double Sec) { const double P = std::clamp(Sec * 100, 0.0, Frames - 1.001); const int I = int(P); return Smooth[I] + (Smooth[I + 1] - Smooth[I]) * (P - I); };

		// Phase exacte : on compare le son a une note qui suit la courbe, et on corrige l'ecart.
		std::vector<std::complex<double>> Turned(S.size());
		std::vector<double> Theta(S.size());
		double Phase = 0;
		for (size_t I = 0; I < S.size(); ++I) { Phase += 6.283185307 * HzAt(I / R) / R; Theta[I] = Phase; Turned[I] = S[I] * std::polar(1.0, -Phase); }
		std::vector<std::complex<double>> Sum(S.size() + 1);
		for (size_t I = 0; I < S.size(); ++I) { Sum[I + 1] = Sum[I] + Turned[I]; }
		double Last = 0, Turns = 0;
		std::vector<double> Cycle(S.size());
		for (size_t I = 0; I < S.size(); ++I)
		{
			const int Half = int(R / HzAt(I / R));   // deux allumages
			const size_t A = I > size_t(Half) ? I - Half : 0, B = std::min(S.size(), I + Half);
			const double Now = std::arg(Sum[B] - Sum[A]);
			if (I) { double D = Now - Last; if (D > 3.14159265) { Turns -= 6.283185307; } if (D < -3.14159265) { Turns += 6.283185307; } }
			Last = Now;
			Cycle[I] = (Theta[I] + Now + Turns) / (4 * 6.283185307);
		}

		Level(C, 0.16);   // avant de mesurer la force des cycles : elle doit etre celle du fichier ecrit
		struct Mark { size_t At; double Hz, Slope, Loud, Clean; };
		std::vector<Mark> Marks;
		for (size_t I = 1; I < S.size(); ++I)
		{
			const double A = Cycle[I - 1], B = Cycle[I];
			if (std::floor(B) <= std::floor(A) || B - A > 0.5) { continue; }
			const double T = (std::floor(B) - A) / (B - A), Sec = (I - 1 + T) / R;
			const int F = std::clamp(int(Sec * 100), 8, Frames - 9);
			double E = 0; const size_t P = size_t(Sec * Rate), N = size_t(4 * Rate / HzAt(Sec));
			for (size_t J = P; J < std::min(C.Frames(), P + N); ++J) { E += double(C.Data[J]) * C.Data[J]; }
			int Q = int(std::lround(std::log(HzAt(Sec) / LowHz) / std::log(HighHz / LowHz) * (Notes - 1)));
			Marks.push_back({ P, HzAt(Sec), (Smooth[F + 8] - Smooth[F - 8]) / 0.16, std::sqrt(E / N), Score[F][std::clamp(Q, 0, Notes - 1)] });
		}
		// Bilan : les reperes doivent tomber sur le meme point du cycle.
		std::string Lines;
		int Clean = 0, Up = 0, Flat = 0, Fall = 0;
		double Slowest = 1e9, Fastest = 0, Alike = 0;
		for (size_t M = 0; M + 1 < Marks.size(); ++M)
		{
			const Mark& A = Marks[M];
			if (A.Clean > 0.5) { ++Clean; Slowest = std::min(Slowest, A.Hz); Fastest = std::max(Fastest, A.Hz); (A.Slope > 18 ? Up : A.Slope < -12 ? Fall : Flat)++; }
			if (M + 2 < Marks.size())
			{
				double XY = 0, XX = 0, YY = 0; const Mark& B = Marks[M + 1];
				for (int J = 0; J < 200; ++J) { const double X = At((A.At + (B.At - A.At) * J / 200.0) / Down), Y = At((B.At + (Marks[M + 2].At - B.At) * J / 200.0) / Down); XY += X * Y; XX += X * X; YY += Y * Y; }
				Alike += XY / std::sqrt(XX * YY + 1e-14);
			}
			char T[96];
			std::snprintf(T, sizeof T, "%zu:%.2f:%.0f:%.4f:%.2f ", A.At, A.Hz, A.Slope, A.Loud, A.Clean);
			Lines += T;
		}
		std::printf("moteur : %zu cycles, %d nets, de %.0f a %.0f tr/min ; montee %d, stable %d, descente %d ; ressemblance d'un cycle au suivant %.2f\n",
			Marks.size(), Clean, Slowest * 30, Fastest * 30, Up, Flat, Fall, Alike / Marks.size());
		// Image : la courbe suivie, sur le son.
		const int H2 = 200;
		std::vector<unsigned char> Zoom(size_t(Wide) * H2 * 3, 0);
		for (int Part = 0; Part < 3; ++Part)
		{
			for (int X = 0; X < Wide; ++X)
			{
				const double Sec = C.Seconds() * (Part + double(X) / Wide) / 3;
				const auto P = Spectrum(C, size_t(std::max(0.0, Sec * Rate - 4096)), 8192);
				for (int Y = 0; Y < H2; ++Y) { const double F = 300.0 * (H2 - Y) / H2 * 8192 / Rate; const int I = int(F); const double V = P[I] + (P[I + 1] - P[I]) * (F - I); Zoom[size_t(Part * H2 + Y) * Wide + X] = (unsigned char)std::clamp((10 * std::log10(V + 1e-12) + 72) * 3.4, 0.0, 200.0); }
				const int Y = H2 - int(HzAt(Sec) / 300 * H2);
				Zoom[size_t(Part * H2 + std::clamp(Y, 0, H2 - 1)) * Wide + X] = 255;
			}
		}
		WritePng("Saved/AnalyseSons/regime.png", Zoom, Wide, H2 * 3);
		WriteWav(std::string("Sons/Prets/") + Name + ".wav", C.Data, Rate, 1);
		Index += std::string(Name) + " 1 0:" + std::to_string(C.Frames()) + "\n";
		Index += "#cycles " + Lines + "\n";
		Picture(C, {});
	}
}

int main()
{
	std::filesystem::create_directories("Sons/Prets");
	std::filesystem::create_directories("Saved/AnalyseSons");
	Sheet.assign(size_t(Wide) * (High + 4) * MaxRows, 90);

	//       nom             son     de     a     coupe-bas  volume
	Loop("pluie",           "1290",   2.0,  50.0,  60, 0.12);
	Loop("pluie_toit",      "1294",   2.0,  34.0,  45, 0.14);
	Loop("riviere",         "3219",  20.0,  52.0,  60, 0.12);
	Loop("vent",            "0904",  17.0,  72.0,  50, 0.12);
	Loop("oiseaux",         "3085",   4.0,  64.0, 150, 0.09);
	Loop("soir",            "3203",   5.0,  60.0,  90, 0.09);
	Loop("roues_gravier",   "1284",   3.0,  16.5,  70, 0.12);
	Loop("roues_terre",     "1283",   5.0,  28.0,  70, 0.12);
	Loop("palan",           "1133",   2.0,  23.0,  90, 0.12);

	//        nom             son     de     a    bas  seuil silence  min   max  nombre
	Takes("pas_gravier",    "3202",   0.5,  72.0, 70, 0.45, 0.06, 0.12, 0.60, 14);
	Takes("pas_herbe",      "0854",   0.5,  29.5, 60, 0.50, 0.06, 0.12, 0.60, 12);
	Takes("pas_boue",       "0495",   0.0,   9.6, 45, 0.45, 0.07, 0.14, 0.80, 10);
	Takes("pas_eau",        "0690",   0.5,  52.0, 60, 0.50, 0.08, 0.20, 0.90, 14);
	Takes("cle",            "0795",   0.0,  27.7, 90, 0.45, 0.18, 0.15, 1.20,  8);
	Takes("choc",           "0796",   0.0,  35.1, 50, 0.60, 0.10, 0.06, 0.70, 10);
	// Meme enregistrement, deux gestes : le court et le long.
	Takes("frein_serre",    "0091",   0.0,   6.3, 60, 0.45, 0.20, 0.10, 0.90,  6, 0.0, 0.72);
	Takes("frein_lache",    "0091",   0.0,   6.3, 60, 0.45, 0.20, 0.10, 0.90,  6, 0.72);
	Takes("portiere_ferme", "0655",   0.0,  21.7, 35, 0.50, 0.15, 0.15, 1.00, 16, 0.0, 0.62);
	Takes("portiere_ouvre", "0655",   0.0,  21.7, 35, 0.50, 0.15, 0.15, 1.00, 16, 0.62);

	Piece("chaine",         "0360",   0.05,  1.50, 120, 0.005, 0.30, 0.70);
	Piece("capot",          "0119",   0.00,  0.36,  35, 0.002, 0.12, 0.85);
	Piece("plouf",          "1519",   0.05,  2.60,  35, 0.005, 0.60, 0.85);

	Engine("moteur", "0675", 1.9, 45.6);
	Piece("demarrage",      "0675",   0.30,  2.10,  22, 0.02, 0.25, 0.80);
	Piece("arret",          "0675",  45.20, 47.20,  22, 0.08, 0.30, 0.60);
	Piece("demarrage_noye", "0872",   6.50, 10.20,  30, 0.03, 0.50, 0.80);

	WriteBytes("Sons/Prets/banque.txt", std::vector<unsigned char>(Index.begin(), Index.end()));
	WritePng("Saved/AnalyseSons/prises.png", Sheet, Wide, (High + 4) * Row);
	if (Problems) { std::printf("%d probleme(s)\n", Problems); return 1; }
	std::printf("SONS PRETS\n");
	return 0;
}
