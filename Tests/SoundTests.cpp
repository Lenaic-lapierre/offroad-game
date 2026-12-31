// Verifie les sons sans Unreal et sans haut-parleur : hauteur, volume, saturation, cout.
// Ecrit aussi Saved/Sons/*.wav a ecouter, et sons.png : une image de chaque son (temps, hauteur).
#include "OffroadSim/Sound.h"
#include "SoundFiles.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace offroad;

namespace
{
	constexpr int Rate = 48000;
	int Checks = 0, Failures = 0;
	void Check(bool Ok, const std::string& What)
	{
		++Checks;
		if (!Ok) { ++Failures; std::printf("  ECHEC : %s\n", What.c_str()); }
	}

	using Sound = std::vector<float>;   // stereo entrelace
	std::shared_ptr<const SoundBank> Recordings;   // vide : tout est calcule

	// Tourne S secondes. Change est appele 60 fois par seconde, comme le jeu.
	Sound Record(double Seconds, const std::function<void(double, SoundState&, Soundscape&)>& Change, double WarmS = 0.6)
	{
		Soundscape Scape(Rate);
		Scape.Use(Recordings, 12345);
		SoundState State;
		const int Step = Rate / 60;
		Sound Out;
		Sound Piece(2 * Step);
		const int Warm = static_cast<int>(WarmS * 60);
		for (int I = 0; I < Warm + static_cast<int>(Seconds * 60); ++I)
		{
			Change((I - Warm) / 60.0, State, Scape);
			Scape.Set(State);
			Scape.Render(Piece.data(), Step);
			if (I >= Warm) { Out.insert(Out.end(), Piece.begin(), Piece.end()); }
		}
		return Out;
	}

	double Db(double V) { return 20.0 * std::log10(std::max(V, 1e-9)); }
	double Rms(const Sound& S) { double Sum = 0; for (float V : S) { Sum += double(V) * V; } return std::sqrt(Sum / std::max<size_t>(1, S.size())); }

	// Volume d'une seule frequence.
	double Tone(const Sound& S, double Hz)
	{
		std::complex<double> Sum = 0;
		const size_t N = S.size() / 2;
		for (size_t I = 0; I < N; ++I)
		{
			const double W = 0.5 - 0.5 * std::cos(6.283185307 * I / N);
			Sum += W * (S[2 * I] + S[2 * I + 1]) * std::polar(1.0, -6.283185307 * Hz * I / Rate);
		}
		return std::abs(Sum) / N;
	}

	constexpr int Window = 4096;
	std::vector<double> Spectrum(const Sound& S, size_t From)
	{
		soundfiles::Clip C; C.Rate = Rate; C.Channels = 2;
		C.Data.assign(S.begin() + std::min(S.size(), 2 * From), S.begin() + std::min(S.size(), 2 * (From + Window)));
		return soundfiles::Spectrum(C, 0, Window);
	}
	using soundfiles::Ear;

	struct Measure { double RmsDb = 0, EarDb = 0, Centre = 0, Peak = 0, Jump = 0, Mean = 0; bool Sane = true; };
	Measure Look(const Sound& S)
	{
		Measure M;
		M.RmsDb = Db(Rms(S));
		double Sum = 0, Weighted = 0, Heard = 0, Mean = 0;
		int Count = 0;
		for (size_t At = 0; At + Window < S.size() / 2; At += Window / 2, ++Count)
		{
			const std::vector<double> P = Spectrum(S, At);
			for (int I = 1; I < Window / 2; ++I)
			{
				const double F = double(I) * Rate / Window;
				Sum += P[I];
				Weighted += P[I] * F;
				Heard += P[I] * Ear(F) * Ear(F);
			}
		}
		M.Centre = Weighted / std::max(Sum, 1e-20);
		M.EarDb = 10.0 * std::log10(std::max(Heard / std::max(1, Count) * 1.333, 1e-18));
		for (size_t I = 0; I < S.size(); ++I)
		{
			if (!std::isfinite(S[I])) { M.Sane = false; continue; }
			M.Peak = std::max(M.Peak, std::fabs(double(S[I])));
			if (I >= 2) { M.Jump = std::max(M.Jump, std::fabs(double(S[I]) - S[I - 2])); }
			Mean += S[I];
		}
		M.Mean = Mean / std::max<size_t>(1, S.size());
		return M;
	}


	RollSound Rolling(GroundKind Kind, double Speed, double Slip = 0, double Moisture = 0.1, double Water = 0)
	{
		RollSound R; R.Grounded = true; R.Ground = Kind; R.SpeedMs = Speed; R.SlipMs = Slip; R.Moisture = Moisture; R.WaterM = Water; return R;
	}
	void Drive(SoundState& S, double Rpm, double Load, RollSound W) { S.Engine.Rpm = Rpm; S.Engine.Load = Load; S.Wheels.fill(W); S.InCab = 1; S.AirMs = W.SpeedMs; }
	std::string Num(double V) { char T[32]; std::snprintf(T, sizeof T, "%.1f", V); return T; }
}

int main()
{
	const auto Began = std::chrono::steady_clock::now();
	std::printf("Sons\n");

	{
		auto Bank = std::make_shared<SoundBank>();
		std::string Problem;
		const bool Loaded = Bank->Load([](const std::string& File, std::vector<std::uint8_t>& Bytes) { return soundfiles::ReadBytes("Sons/Prets/" + File, Bytes); }, Problem);
		Check(Loaded, "banque de sons : " + Problem);
		std::printf("  banque : %.0f Mo, %zu cycles de moteur\n", Bank->Bytes() / 1048576.0, Bank->EngineCycles().size());
		if (Loaded) { Recordings = Bank; }
	}

	// --- 1. Le moteur chante juste.
	const auto Engine = [](double Rpm, double Load, int Cylinders, int Dead)
	{
		return Record(2.0, [=](double, SoundState& S, Soundscape&)
		{
			S.Wind = 0; S.Engine.Rpm = Rpm; S.Engine.Load = Load; S.Engine.Cylinders = Cylinders;
			if (Dead >= 0) { S.Engine.Strength[Dead] = 0; }
		}, 1.2);
	};
	const Sound Four = Engine(3000, 0.8, 4, -1), Six = Engine(3000, 0.8, 6, -1), Lame = Engine(3000, 0.8, 4, 1), Idle = Engine(750, 0, 4, -1), Lift = Engine(3000, 0, 4, -1);
	std::printf("  4 cylindres a 3000 tr/min : 100 Hz %.1f dB, 150 Hz %.1f dB ; 6 cylindres : 100 Hz %.1f dB, 150 Hz %.1f dB\n",
		Db(Tone(Four, 100)), Db(Tone(Four, 150)), Db(Tone(Six, 100)), Db(Tone(Six, 150)));
	Check(Db(Tone(Four, 100)) > Db(Tone(Four, 150)) + 12, "4 cylindres : la note est a 100 Hz");
	Check(Db(Tone(Six, 150)) > Db(Tone(Six, 100)) + 12, "6 cylindres : la note est a 150 Hz");
	const double Limp = Db(Tone(Lame, 25) + Tone(Lame, 50) + Tone(Lame, 75)) - Db(Tone(Four, 25) + Tone(Four, 50) + Tone(Four, 75));
	std::printf("  piston mort : le boitement monte de %.1f dB\n", Limp);
	Check(Limp > 8, "un piston mort s'entend");
	Check(Db(Rms(Four)) > Db(Rms(Lift)) + 5, "accelerer est plus fort que lever le pied");
	Check(Db(Tone(Idle, 25)) > Db(Tone(Idle, 34)) + 12, "au ralenti, 25 bouffees par seconde");

	// Dans la cabine : ralenti, puis route a 34 km/h avec un filet de gaz.
	const auto Cabin = [](double Rpm, double Load, double Speed)
	{
		return Look(Record(2.0, [=](double, SoundState& S, Soundscape&) { S.Wind = 0.2; Drive(S, Rpm, Load, Rolling(GroundKind::Earth, Speed)); }, 1.2));
	};
	const Measure Rest = Cabin(750, 0, 0), Cruise = Cabin(2200, 0.3, 9.4);
	std::printf("  en cabine : ralenti %.1f dB, 34 km/h %.1f dB\n", Rest.RmsDb, Cruise.RmsDb);
	Check(Cruise.RmsDb > Rest.RmsDb + 4, "rouler est plus fort que le ralenti");
	Check(Rest.RmsDb > -34, "le ralenti s'entend en cabine");

	// --- 2. Distance, toit, sols.
	const auto Engines = [](double Far) { return Record(1.5, [=](double, SoundState& S, Soundscape&) { S.Wind = 0; S.Engine.Rpm = 2500; S.Engine.Load = 0.6; S.JeepDistanceM = Far; }); };
	const Measure Near = Look(Engines(3)), Away = Look(Engines(50));
	std::printf("  jeep a 3 m : %.1f dB ; a 50 m : %.1f dB\n", Near.EarDb, Away.EarDb);
	Check(Near.EarDb - Away.EarDb > 15 && Near.EarDb - Away.EarDb < 45, "la distance affaiblit la jeep");
	const Sound Off = Record(1.0, [](double T, SoundState& S, Soundscape&) { S.Wind = 0; S.Engine.Rpm = T < -0.6 ? 2500 : 0; }, 1.2);
	Check(Db(Rms(Sound(Off.end() - Rate / 2, Off.end()))) < -60, "moteur coupe : silence");

	// --- 3. Scenes a ecouter.
	struct Scene { const char* File; double Seconds; std::function<void(double, SoundState&, Soundscape&)> Play; };
	const auto Nature = [](SoundState& S) { S.Wind = 0.35; S.Birds = 1; };
	const std::vector<Scene> Scenes = {
		{ "01_demarrage_et_ralenti", 6, [&](double T, SoundState& S, Soundscape& X)
			{ Nature(S); S.InCab = 1; if (T > 0.3 && T < 0.32) { X.Play(Hit::Door); } S.Engine.Starter = T > 1.0 && T < 1.9; if (T > 1.0 && T < 1.016) { X.Play(Hit::EngineStart); } S.Engine.Rpm = T > 1.9 && T < 5.0 ? 750 : 0; if (T > 5.0 && T < 5.016) { X.Play(Hit::EngineStop); } } },
		{ "02_acceleration_sur_piste", 8, [&](double T, SoundState& S, Soundscape& X)
			{
				Nature(S);
				const double G = std::fmod(std::max(T, 0.0), 2.6); const int Gear = static_cast<int>(std::max(T, 0.0) / 2.6);
				const double V = 2 + T * 1.6;
				if (T > 0.1 && G < 0.017) { X.Play(Hit::Gear); }
				Drive(S, G < 0.2 ? 1800 : 1700 + 900 * G, G < 0.2 ? 0 : 1, Rolling(GroundKind::Gravel, V));
				S.Engine.GearHz = V * (90 - 14 * Gear);
			} },
		{ "03_patiner_dans_la_boue", 6, [&](double T, SoundState& S, Soundscape&) { Nature(S); Drive(S, 2300 + 500 * std::sin(T * 2), 0.9, Rolling(GroundKind::Earth, 0.8, 4 + 2 * std::sin(T * 3), 0.85)); } },
		{ "04_traverser_le_gue", 6, [&](double T, SoundState& S, Soundscape& X)
			{ Nature(S); S.Birds = 0.4; S.River = 1; const double Deep = T < 0.8 ? 0 : 0.36; if (T > 0.8 && T < 0.816) { X.Play(Hit::Splash); } Drive(S, 1500, 0.4, Rolling(GroundKind::Gravel, 2.4, 0.2, 1, Deep)); } },
		{ "05_au_bord_de_la_riviere", 6, [&](double, SoundState& S, Soundscape&) { Nature(S); S.River = 1; S.RiverPan = -0.4; } },
		{ "06_pluie_dehors", 5, [&](double, SoundState& S, Soundscape&) { S.Wind = 0.6; S.Rain = 1; } },
		{ "07_pluie_sur_le_toit", 5, [&](double, SoundState& S, Soundscape&) { S.Wind = 0.6; S.Rain = 1; S.InCab = 1; S.Covered = 1; S.Engine.Rpm = 750; } },
		{ "08_point_de_vue", 9, [&](double, SoundState& S, Soundscape&) { S.Wind = 0.75; S.Birds = 0.25; S.Evening = 1; } },
		{ "09_marcher", 6, [&](double T, SoundState& S, Soundscape& X)
			{ Nature(S); const int Beat = static_cast<int>(std::floor(T * 2)); if (T >= 0 && T * 2 - Beat < 0.033) { X.Play(static_cast<Hit>(std::min(4, Beat * 5 / 12)), 0.5, Beat % 2 ? 0.15 : -0.15); } } },
		{ "10_atelier", 6, [&](double T, SoundState& S, Soundscape& X)
			{ S.Wind = 0.1; S.Room = 1; S.Covered = 1; const int Beat = static_cast<int>(std::floor(T)); static const Hit Hits[] = { Hit::Hood, Hit::Tool, Hit::Tool, Hit::Chain, Hit::Thump, Hit::Gear }; if (T >= 0 && T - Beat < 0.016) { X.Play(Hits[Beat % 6]); } } },
		{ "11_moteur_noye", 5, [&](double T, SoundState& S, Soundscape& X) { S.River = 1; S.InCab = 1; if (T > 1 && T < 1.016) { X.Play(Hit::EngineDies); } S.Engine.Rpm = T < 1 ? 1800 : 0; S.Engine.Load = 0.5; } },
		{ "13_montee_en_regime", 8, [&](double T, SoundState& S, Soundscape&) { S.Wind = 0; const double U = std::clamp(T / 7.0, 0.0, 1.0); S.Engine.Rpm = 750 + 3850 * U; S.Engine.Load = 1; } },
		{ "12_six_cylindres_turbo", 6, [&](double T, SoundState& S, Soundscape&)
			{ Nature(S); const double C = std::fmod(std::max(T, 0.0), 3.0); Drive(S, 1500 + 1300 * std::min(C, 2.3), C < 2.3 ? 1 : 0, Rolling(GroundKind::Gravel, 6)); S.Engine.Cylinders = 6; S.Engine.BoostBar = C < 2.3 ? std::min(0.9, C * 0.5) : 0; } },
	};
	constexpr int Wide = 460, High = 150, Across = 3;
	const int Rows = (static_cast<int>(Scenes.size()) + Across - 1) / Across;
	std::vector<unsigned char> Sheet(size_t(Wide + 6) * Across * (High + 6) * Rows, 90);
	const int SheetWide = (Wide + 6) * Across;
	std::printf("  %-28s %8s %8s %8s %6s %6s\n", "scene", "volume", "oreille", "centre", "crete", "saut");
	std::vector<Measure> Seen;
	for (size_t I = 0; I < Scenes.size(); ++I)
	{
		const Sound S = Record(Scenes[I].Seconds, Scenes[I].Play);
		const Measure M = Look(S);
		Seen.push_back(M);
		std::printf("  %-28s %5.1f dB %5.1f dB %5.0f Hz %6.2f %6.2f\n", Scenes[I].File, M.RmsDb, M.EarDb, M.Centre, M.Peak, M.Jump);
		Check(M.Sane && M.Peak < 0.96, std::string(Scenes[I].File) + " : valeurs saines, crete " + Num(M.Peak));
		Check(std::fabs(M.Mean) < 0.005, std::string(Scenes[I].File) + " : pas de decalage");
		Check(M.EarDb > -62 && M.EarDb < -9, std::string(Scenes[I].File) + " : volume a l'oreille " + Num(M.EarDb));
		Check(soundfiles::WriteWav(std::string("Saved/Sons/") + Scenes[I].File + ".wav", S, Rate, 2), "ecriture");
		const int CX = static_cast<int>(I) % Across * (Wide + 6), CY = static_cast<int>(I) / Across * (High + 6);
		for (int X = 0; X < Wide; ++X)
		{
			const std::vector<double> P = Spectrum(S, (S.size() / 2 - Window) * X / Wide);
			for (int Y = 0; Y < High; ++Y)
			{
				// De 25 Hz en bas a 12 kHz en haut.
				const double A = 25.0 * std::pow(480.0, double(High - 1 - Y) / High), B = 25.0 * std::pow(480.0, double(High - Y) / High);
				const int From = std::max(1, int(A * Window / Rate)), To = std::max(From + 1, int(B * Window / Rate));
				double Sum = 0;
				for (int K = From; K < To && K < Window / 2; ++K) { Sum = std::max(Sum, P[K]); }
				Sheet[size_t(CY + Y) * SheetWide + CX + X] = static_cast<unsigned char>(std::clamp((10.0 * std::log10(Sum + 1e-12) + 100.0) * 3.2, 0.0, 255.0));
			}
		}
	}
	soundfiles::WritePng("Saved/Sons/sons.png", Sheet, SheetWide, (High + 6) * Rows);
	Check(Seen[6].Centre < Seen[5].Centre * 0.6, "sous un toit, la pluie est plus sourde");
	Check(Seen[2].Centre < Seen[1].Centre, "la boue est plus sourde que le gravier");
	Check(Seen[1].EarDb > Seen[7].EarDb + 10, "la jeep couvre le vent");

	// --- 3 ter. Chaque curseur agit sur son bruit, et sur lui seul. Avec les enregistrements, puis sans.
	for (const bool Recorded : { true, false })
	{
		const std::shared_ptr<const SoundBank> Kept = Recordings;
		if (!Recorded) { Recordings.reset(); }
		const auto Listen = [](Fader Which, const SoundLevels& Levels, float* Active = nullptr)
		{
			Soundscape Scape(Rate);
			Scape.Use(Recordings, 4321);
			SoundState State;
			State.Levels = Levels;
			const Hit Brief = SceneOf(Which, State);
			Sound S;
			std::vector<float> Piece(2 * 4800);
			// L'oiseau calcule attend un peu avant de chanter.
			const int Pieces = Which == Fader::Birds && !Recordings ? 60 : 14;
			for (int I = 0; I < Pieces; ++I)
			{
				Scape.Set(State);
				if (I % 6 == 2) { Scape.Play(Brief); }
				Scape.Render(Piece.data(), 4800);
				if (I >= 2) { S.insert(S.end(), Piece.begin(), Piece.end()); }
				if (Active) { *Active = std::max(*Active, Scape.ActivityOf(Which)); }
			}
			return Db(Rms(S));
		};
		double Quietest = 0;
		std::string Bad;
		for (int I = 1; I < FaderCount; ++I)
		{
			const Fader Which = static_cast<Fader>(I);
			const std::string Name = InfoOf(Which).Key;
			// Sans enregistrement, le palan, le sommet et le demarreur n'ont pas de version calculee.
			if (!Recorded && (Which == Fader::Hoist || Which == Fader::Summit || Which == Fader::Starter)) { continue; }
			SoundLevels Mute, Up, Others;
			Mute = Mute.Solo(Which);
			Mute.Set(Which, 0);
			Up.Set(Which, 2);
			Others.Gain.fill(4.0f);
			Others.Set(Fader::General, 1);
			Others.Set(Which, 0);
			float Active = 0;
			const double Alone = Listen(Which, SoundLevels().Solo(Which), &Active), Silent = Listen(Which, Mute), Double = Listen(Which, Up.Solo(Which));
			Quietest = std::min(Quietest, Alone);
			if (Alone < -52) { Bad += Name + " inaudible seul (" + Num(Alone) + ") "; }
			if (Silent > -90) { Bad += Name + " s'entend a zero (" + Num(Silent) + ") "; }
			if (Double < Alone + 3.5 || Double > Alone + 7) { Bad += Name + " double : " + Num(Double - Alone) + " dB "; }
			if (Active < 0.08f) { Bad += Name + " : voyant eteint "; }
			// Monter tous les autres ne doit rien ajouter a la scene d'un bruit bref.
			SoundState Probe;
			if (SceneOf(Which, Probe) != Hit::Count && Listen(Which, Others) > -90) { Bad += Name + " deborde sur un autre curseur "; }
		}
		Check(Bad.empty(), std::string(Recorded ? "curseurs, enregistrements : " : "curseurs, calcul : ") + Bad);
		std::printf("  %d curseurs (%s), le plus discret seul a %.0f dB\n", FaderCount - 1, Recorded ? "enregistrements" : "calcul", Quietest);
		Recordings = Kept;
	}
	{
		SoundLevels Loud, Half, Back;
		Loud.Set(Fader::Birds, 1.37f);
		Loud.Set(Fader::WheelMud, 0.0f);
		Loud.Set(Fader::Engine, 99.0f);
		Check(Loud.Of(Fader::Engine) == SoundLevels::Most, "un volume reste sous le maximum");
		Check(Back.Read(Loud.Write()) == FaderCount && Back.Of(Fader::WheelMud) == 0.0f && std::fabs(Back.Of(Fader::Birds) - 1.37f) < 0.006f, "les reglages se relisent");
		Check(Half.Read("# note\r\nmoteur=50\r\n  vent =  250 %\ninconnu = 3\noiseaux = beaucoup\n = 4\n===\n") == 2 && Half.Of(Fader::Engine) == 0.5f && Half.Of(Fader::Wind) == 2.5f && Half.Of(Fader::Birds) == 1.0f, "un fichier modifie a la main se lit, le reste est ignore");
	}

	// --- 3 bis. Rien ne se repete betement.
	if (Recordings)
	{
		Soundscape Scape(Rate);
		Scape.Use(Recordings, 777);
		Sound Piece(2 * 4800);
		struct Family { Hit What; Clip From; };
		const Family Families[] = { { Hit::StepEarth, Clip::StepGrass }, { Hit::StepGravel, Clip::StepGravel }, { Hit::StepMud, Clip::StepMud }, { Hit::StepWater, Clip::StepWater }, { Hit::Tool, Clip::Ratchet }, { Hit::Door, Clip::DoorClose } };
		for (const Family& F : Families)
		{
			const int Count = static_cast<int>(Recordings->Get(F.From).Takes.size());
			std::vector<int> Used(Count), Past;
			int Close = 0;
			for (int I = 0; I < 300; ++I)
			{
				Scape.Play(F.What);
				const int Take = Scape.LastTake(F.From);
				++Used[Take];
				for (size_t K = Past.size() > 3 ? Past.size() - 3 : 0; K < Past.size(); ++K) { Close += Past[K] == Take; }
				Past.push_back(Take);
			}
			Check(Close == 0, std::string(ClipName(F.From)) + " : aucune des trois dernieres prises ne revient");
			Check(*std::min_element(Used.begin(), Used.end()) > 0, std::string(ClipName(F.From)) + " : toutes les prises servent");
			std::printf("  %-14s %2d prises, 300 tirages : de %d a %d fois chacune\n", ClipName(F.From), Count, *std::min_element(Used.begin(), Used.end()), *std::max_element(Used.begin(), Used.end()));
		}
		// Le meme pas, joue deux fois, ne donne pas le meme son.
		SoundState Steady; Steady.Engine.Rpm = 1800; Steady.Engine.Load = 0.7; Steady.Wind = 0;
		Scape.Set(Steady);
		std::vector<int> Heard;
		for (int I = 0; I < 200; ++I) { Scape.Render(Piece.data(), 4800); if (Heard.empty() || Heard.back() != Scape.LastCycle()) { Heard.push_back(Scape.LastCycle()); } }
		std::vector<int> Unique = Heard;
		std::sort(Unique.begin(), Unique.end());
		Unique.erase(std::unique(Unique.begin(), Unique.end()), Unique.end());
		std::printf("  moteur stable pendant 20 s : %zu passages differents sur %zu entendus\n", Unique.size(), Heard.size());
		Check(Unique.size() > 40, "le moteur stable pioche dans beaucoup de passages");
	}

	// --- 4. Rien ne casse quand tout change d'un coup, ni avec des valeurs absurdes.
	const Sound Wild = Record(4.0, [](double T, SoundState& S, Soundscape& X)
	{
		const int K = static_cast<int>(T * 10) & 7;
		Drive(S, K & 1 ? 4600 : 750, K & 2 ? 1 : 0, Rolling(static_cast<GroundKind>(K % 5), K * 3, K, K / 7.0, K & 4 ? 0.8 : 0));
		S.Rain = K & 1; S.Covered = K & 2 ? 1 : 0; S.Room = K & 4 ? 1 : 0; S.JeepDistanceM = K * 9; S.Engine.Cylinders = 4 + K % 5; S.Engine.BoostBar = K * 0.2; S.River = K & 1;
		X.Play(static_cast<Hit>(static_cast<int>(T * 60) % static_cast<int>(Hit::Count)));
	});
	const Measure Bad = Look(Wild);
	Check(Bad.Sane && Bad.Peak < 0.96, "changements brusques : crete " + Num(Bad.Peak));
	const Sound Silly = Record(1.0, [](double, SoundState& S, Soundscape&)
	{
		S.Engine.Rpm = std::nan(""); S.Engine.Cylinders = 99; S.JeepDistanceM = -5; S.Wheels.fill(Rolling(GroundKind::Earth, 1e9, -1e9, 7, -3)); S.Wind = 40; S.JeepPan = std::nan("");
	});
	Check(Look(Silly).Sane && Look(Silly).Peak < 0.96, "valeurs absurdes supportees");
	const Sound Cut = Record(1.0, [](double T, SoundState& S, Soundscape&) { S.Wind = 0; S.Engine.Rpm = 2500; S.Engine.Load = T < 0.5 ? 1 : 0; S.JeepDistanceM = T < 0.5 ? 0 : 40; });
	std::printf("  coupure brusque : saut maximal %.2f\n", Look(Cut).Jump);
	Check(Look(Cut).Jump < 0.25, "pas de claquement");

	// --- 5. Cout.
	Soundscape Heavy(Rate);
	Heavy.Use(Recordings, 99);
	SoundState All;
	Drive(All, 3500, 1, Rolling(GroundKind::Earth, 9, 3, 0.8, 0.3));
	All.Rain = All.River = All.Birds = All.Covered = All.Room = 1;
	Heavy.Set(All);
	Sound Buffer(2 * 1024);
	const auto Start = std::chrono::steady_clock::now();
	for (int I = 0; I < 10 * Rate / 1024; ++I) { if (I % 10 == 0) { Heavy.Play(Hit::StepGravel); } Heavy.Render(Buffer.data(), 1024); }
	const double Cost = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count() / 10.0;
	std::printf("  cout : %.1f %% d'un coeur du processeur, tous les sons a la fois\n", Cost * 100.0);
	Check(Cost < 0.08, "le son coute peu");

	std::printf("%d verifications, %d echec(s), %.1f s\n", Checks, Failures, std::chrono::duration<double>(std::chrono::steady_clock::now() - Began).count());
	return Failures ? 1 : 0;
}
