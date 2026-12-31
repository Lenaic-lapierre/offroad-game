#include "OffroadSim/Sound.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>
#include <vector>

namespace offroad
{
	namespace
	{
		constexpr float TwoPi = 6.28318531f;
		constexpr int BlockFrames = 64;

		float Clamp01(double V) { return static_cast<float>(std::clamp(std::isfinite(V) ? V : 0.0, 0.0, 1.0)); }
		float Bounded(double V, double Low, double High) { return static_cast<float>(std::clamp(std::isfinite(V) ? V : Low, Low, High)); }
		float Ease(float A, float B, float X) { const float T = std::clamp((X - A) / (B - A), 0.0f, 1.0f); return T * T * (3.0f - 2.0f * T); }
		float Mix(float A, float B, float T) { return A + (B - A) * T; }

		struct Dice
		{
			std::uint32_t Seed = 2463534242u;
			float One() { Seed ^= Seed << 13; Seed ^= Seed >> 17; Seed ^= Seed << 5; return static_cast<float>(Seed) * 2.3283064e-10f; }
			float Noise() { return 2.0f * One() - 1.0f; }
			float Range(float A, float B) { return A + (B - A) * One(); }
		};

		// Filtre a variables d'etat : reste stable quand on change sa frequence.
		struct Filter
		{
			float S1 = 0.0f, S2 = 0.0f, A1 = 1.0f, A2 = 0.0f, A3 = 0.0f, K = 1.0f, V1 = 0.0f, V2 = 0.0f;
			void Tune(float Hz, float Q, float Rate)
			{
				const float G = std::tan(0.5f * TwoPi * std::clamp(Hz, 10.0f, 0.42f * Rate) / Rate);
				K = 1.0f / Q;
				A1 = 1.0f / (1.0f + G * (G + K));
				A2 = G * A1;
				A3 = G * A2;
			}
			void Push(float X)
			{
				const float V3 = X - S2;
				V1 = A1 * S1 + A2 * V3;
				V2 = S2 + A2 * S1 + A3 * V3;
				S1 = 2.0f * V1 - S1;
				S2 = 2.0f * V2 - S2;
			}
			float Low(float X) { Push(X); return V2; }
			float Band(float X) { Push(X); return K * V1; }   // gain de 1 au centre
			float High(float X) { Push(X); return X - K * V1 - V2; }
		};

		// Un reglage qui glisse vers sa cible : pas de claquement quand le jeu change d'avis.
		struct Glide
		{
			float Now = 0.0f, Step = 0.0f;
			void Aim(float Target, float Share) { Step = (Target - Now) * Share / BlockFrames; }
			float Next() { return Now += Step; }
		};

		// Bulle : une note breve qui monte. L'eau qui coule en est pleine.
		struct Bubble { float Phase = 0.0f, Hz = 0.0f, Amp = 0.0f, Fade = 0.0f, Left = 0.0f, Right = 0.0f; };

		struct HitRecipe
		{
			float Body[3];            // Hz des resonances
			float BodyAmp[3];
			float BodyS;              // duree
			float NoiseHz, NoiseQ, NoiseAmp, NoiseS;
			int Repeat;               // clics d'un cliquet, maillons d'une chaine
			float EveryS;
			float Grain;              // 0 lisse, 1 craquant
			int Bubbles;
		};

		const HitRecipe& RecipeOf(Hit Kind)
		{
			static const HitRecipe Recipes[] = {
				{ { 72, 0, 0 }, { 0.30f, 0, 0 }, 0.035f, 420, 0.7f, 0.50f, 0.045f, 1, 0, 0.3f, 0 },            // pas sur la terre
				{ { 80, 0, 0 }, { 0.15f, 0, 0 }, 0.030f, 2600, 0.8f, 0.70f, 0.070f, 1, 0, 1.0f, 0 },           // gravier
				{ { 160, 900, 0 }, { 0.18f, 0.06f, 0 }, 0.018f, 1500, 0.9f, 0.35f, 0.020f, 1, 0, 0, 0 },       // rocher
				{ { 60, 0, 0 }, { 0.22f, 0, 0 }, 0.060f, 480, 1.3f, 0.75f, 0.110f, 1, 0, 0.5f, 3 },            // boue
				{ { 0, 0, 0 }, { 0, 0, 0 }, 0.010f, 1300, 0.6f, 0.60f, 0.130f, 1, 0, 0.3f, 6 },                // eau
				{ { 170, 940, 2150 }, { 0.40f, 0.12f, 0.05f }, 0.040f, 700, 0.9f, 0.40f, 0.022f, 2, 0.075f, 0, 0 },   // levier de vitesses
				{ { 96, 240, 1850 }, { 0.70f, 0.25f, 0.05f }, 0.070f, 420, 0.7f, 0.50f, 0.045f, 1, 0, 0, 0 },  // portiere
				{ { 142, 335, 790 }, { 0.45f, 0.28f, 0.14f }, 0.180f, 900, 0.7f, 0.25f, 0.040f, 1, 0, 0, 0 },  // capot
				{ { 2900, 4300, 0 }, { 0.10f, 0.06f, 0 }, 0.012f, 3200, 1.2f, 0.25f, 0.008f, 7, 0.055f, 0, 0 },// cle a cliquet
				{ { 2350, 3720, 5240 }, { 0.10f, 0.07f, 0.04f }, 0.050f, 3000, 1.0f, 0.08f, 0.010f, 3, 0.050f, 0, 0 },// chaine
				{ { 68, 130, 0 }, { 0.70f, 0.25f, 0 }, 0.060f, 300, 0.7f, 0.45f, 0.040f, 1, 0, 0.2f, 0 },      // objet pose
				{ { 54, 118, 410 }, { 0.90f, 0.45f, 0.10f }, 0.090f, 260, 0.7f, 0.50f, 0.050f, 1, 0, 0, 0 },   // choc de suspension
				{ { 620, 1430, 2260 }, { 0.08f, 0.06f, 0.04f }, 0.160f, 1250, 1.4f, 0.55f, 0.200f, 1, 0, 0.8f, 0 },   // caisse qui frotte
				{ { 0, 0, 0 }, { 0, 0, 0 }, 0.010f, 950, 0.5f, 0.90f, 0.280f, 1, 0, 0.2f, 14 },                // gerbe d'eau
				{ { 46, 92, 0 }, { 0.90f, 0.35f, 0 }, 0.070f, 240, 0.8f, 0.55f, 0.080f, 5, 0.150f, 0.4f, 9 },  // le moteur s'etouffe
				{ { 210, 1200, 0 }, { 0.30f, 0.08f, 0 }, 0.030f, 1500, 0.8f, 0.35f, 0.030f, 2, 0.180f, 0, 0 },  // portiere qu'on ouvre
				{ { 1900, 0, 0 }, { 0.10f, 0, 0 }, 0.012f, 2400, 1.0f, 0.30f, 0.010f, 5, 0.045f, 0, 0 },        // frein a main
				{ { 240, 900, 0 }, { 0.30f, 0.08f, 0 }, 0.030f, 900, 0.8f, 0.30f, 0.020f, 1, 0, 0, 0 },
				{ { 0, 0, 0 }, { 0, 0, 0 }, 0.010f, 600, 0.8f, 0.10f, 0.050f, 1, 0, 0, 0 },                     // demarrage : voir Starter
				{ { 52, 104, 0 }, { 0.50f, 0.20f, 0 }, 0.080f, 260, 0.8f, 0.30f, 0.080f, 3, 0.110f, 0.3f, 0 },  // moteur coupe
				{ { 0, 0, 0 }, { 0, 0, 0 }, 0.010f, 600, 0.8f, 0.10f, 0.050f, 1, 0, 0, 0 },
				{ { 210, 1200, 0 }, { 0.30f, 0.08f, 0 }, 0.030f, 1500, 0.8f, 0.35f, 0.030f, 2, 0.180f, 0, 0 },  // capot qu'on ouvre
			};
			static_assert(sizeof(Recipes) / sizeof(Recipes[0]) == static_cast<size_t>(Hit::Count));
			return Recipes[static_cast<int>(Kind)];
		}

		struct Knock
		{
			const HitRecipe* Recipe = nullptr;
			Filter Noise;
			float Phase[3] = {};
			float BodyEnv = 0.0f, NoiseEnv = 0.0f, BodyFade = 0.0f, NoiseFade = 0.0f;
			float Rough = 1.0f, Wait = 0.0f, Tone = 1.0f, Amp = 0.0f, Left = 0.0f, Right = 0.0f;
			int LeftToPlay = 0;
			bool Busy = false;
		};

		// Une prise en cours de lecture.
		struct Playing
		{
			const SoundBank::Recording* From = nullptr;
			double At = 0.0, End = 0.0;
			float Speed = 1.0f, Left = 0.0f, Right = 0.0f, FadeIn = 0.0f, Echo = 0.0f;
			bool Jeep = false;        // passe par la distance et la cabine
			bool UntilEngine = false; // s'efface quand le moteur tourne
		};

		struct Looping { double At = 0.0; float Drift = 0.0f, DriftTo = 0.0f, Wait = 0.0f; };

		float ReadAt(const SoundBank::Recording& R, double At, int Channel)
		{
			const std::uint32_t I = static_cast<std::uint32_t>(At), Next = I + 1 < R.Frames() ? I + 1 : 0;
			const float T = static_cast<float>(At - I), A = R.Data[size_t(I) * R.Channels + Channel], B = R.Data[size_t(Next) * R.Channels + Channel];
			return (A + (B - A) * T) * (1.0f / 32768.0f);
		}
	}

	struct Soundscape::Mixer
	{
		explicit Mixer(double SampleRate) : Rate(static_cast<float>(SampleRate))
		{
			Pipe.assign(static_cast<size_t>(0.0076 * SampleRate), 0.0f);
			const float Lengths[] = { 0.0297f, 0.0371f, 0.0411f, 0.0437f };
			for (int I = 0; I < 4; ++I) { Combs[I].assign(static_cast<size_t>(Lengths[I] * Rate), 0.0f); }
			const float Spread[] = { 0.0050f, 0.0017f, 0.0059f, 0.0021f };
			for (int I = 0; I < 4; ++I) { Passes[I].assign(static_cast<size_t>(Spread[I] * Rate), 0.0f); }

			Body[0].Tune(96, 1.8f, Rate);
			Body[1].Tune(196, 2.2f, Rate);
			Tick.Tune(2700, 5.0f, Rate);
			KnockTone.Tune(640, 4.0f, Rate);
			Rumble.Tune(70, 0.8f, Rate);
			GrainTone[0].Tune(1150, 2.0f, Rate);
			GrainTone[1].Tune(2300, 2.5f, Rate);
			GrainTone[2].Tune(3900, 3.0f, Rate);
			Spray.Tune(3000, 0.7f, Rate);
			Squeal.Tune(760, 11.0f, Rate);
			Wade.Tune(1100, 0.5f, Rate);
			HighPass[0].Tune(28, 0.7f, Rate);
			HighPass[1].Tune(28, 0.7f, Rate);
			for (int Side = 0; Side < 2; ++Side)
			{
				RainFloor[Side].Tune(1100, 0.7f, Rate);
				DropTone[Side].Tune(Side ? 3900.0f : 3300.0f, 4.0f, Rate);
				RiverLow[Side].Tune(Side ? 520.0f : 460.0f, 0.6f, Rate);
				RiverHigh[Side].Tune(Side ? 1750.0f : 1500.0f, 0.7f, Rate);
			}
			RoofTone[0].Tune(205, 3.0f, Rate);
			RoofTone[1].Tune(560, 5.0f, Rate);
			RoofTone[2].Tune(1300, 4.0f, Rate);
			BirdWait = 1.5f;
			for (std::array<int, 3>& Past : Recent) { Past.fill(-1); }
			PastCycles.fill(-100);
		}

		// --- Curseurs -------------------------------------------------------------
		float Slider(Fader Which) const { return State.Levels.Of(Which); }
		void Notice(Fader Which, float Force)
		{
			float& Now = Activity[static_cast<size_t>(Which)];
			Now = std::max(Now, Force);
		}

		// --- Enregistrements ------------------------------------------------------
		// Tire une prise au hasard, jamais une des trois dernieres, avec un peu de jeu sur la hauteur et la force.
		void PlayTake(Clip Which, float Force, float Left, float Right, float Pitch, float Spread, bool FromJeep, float Echo, bool UntilEngine = false)
		{
			const SoundBank::Recording& R = Bank->Get(Which);
			const int Count = static_cast<int>(R.Takes.size());
			std::array<int, 3>& Past = Recent[static_cast<size_t>(Which)];
			const int Avoid = std::min(3, Count - 1);
			int Pick = 0;
			for (int Try = 0; Try < 24; ++Try)
			{
				Pick = std::min(Count - 1, static_cast<int>(Random.One() * static_cast<float>(Count)));
				bool Heard = false;
				for (int I = 0; I < Avoid; ++I) { Heard = Heard || Past[I] == Pick; }
				if (!Heard) { break; }
			}
			Past = { Pick, Past[0], Past[1] };

			Playing& P = Takes[NextTake++ % Takes.size()];
			P.From = &R;
			P.At = R.Takes[Pick].From;
			P.End = P.At + R.Takes[Pick].Long - 2.0;
			// Une seule prise : on varie au moins l'endroit ou elle commence.
			if (Count == 1 && Spread > 0.1f) { P.At += Random.Range(0.0f, 0.25f) * R.Takes[Pick].Long; }
			P.Speed = Pitch * std::exp2(Random.Range(-Spread, Spread));
			const float Loud = Force * Random.Range(0.78f, 1.12f);
			P.Left = Left * Loud;
			P.Right = Right * Loud;
			P.FadeIn = 0.0f;
			P.Echo = Echo;
			P.Jeep = FromJeep;
			P.UntilEngine = UntilEngine;
		}

		void AddTakes(float (*Out)[BlockFrames], float* Jeep, float* Echo)
		{
			for (Playing& P : Takes)
			{
				if (!P.From) { continue; }
				for (int N = 0; N < BlockFrames; ++N)
				{
					if (P.At >= P.End) { P.From = nullptr; break; }
					P.FadeIn = std::min(1.0f, P.FadeIn + 1.0f / 96.0f);
					float X = ReadAt(*P.From, P.At, 0) * P.FadeIn;
					if (P.UntilEngine) { X *= 1.0f - Alive.Now; }
					P.At += P.Speed;
					if (P.Jeep) { Jeep[N] += X * P.Left; continue; }
					Out[0][N] += X * P.Left;
					Out[1][N] += X * P.Right;
					Echo[N] += X * (P.Left + P.Right) * 0.5f * P.Echo;
				}
			}
		}

		// La vitesse derive doucement : l'oreille ne retrouve pas le debut de la boucle.
		double LoopSpeed(Looping& L, float Speed)
		{
			if ((L.Wait -= BlockFrames / Rate) < 0.0f) { L.Wait = Random.Range(2.0f, 6.0f); L.DriftTo = Random.Range(-0.035f, 0.035f); }
			L.Drift += (L.DriftTo - L.Drift) * 0.002f;
			return Speed * (1.0f + L.Drift);
		}

		void AddLoop(Clip Which, float Level, float Left, float Right, float (*Out)[BlockFrames])
		{
			const size_t Id = static_cast<size_t>(Which);
			LoopAmp[Id].Aim(Level, 0.05f);
			if (Level < 0.0005f && LoopAmp[Id].Now < 0.0005f) { LoopAmp[Id].Now = 0.0f; return; }
			const SoundBank::Recording& R = Bank->Get(Which);
			Looping& L = Loops[Id];
			const double Speed = LoopSpeed(L, 1.0f), Size = R.Frames();
			for (int N = 0; N < BlockFrames; ++N)
			{
				const float Amp = LoopAmp[Id].Next();
				// Un son mono est lu a deux endroits : chaque oreille entend une autre pluie.
				double Other = L.At + (R.Channels == 1 ? Size * 0.5 : 0.0);
				if (Other >= Size) { Other -= Size; }
				Out[0][N] += ReadAt(R, L.At, 0) * Amp * Left;
				Out[1][N] += ReadAt(R, Other, R.Channels - 1) * Amp * Right;
				if ((L.At += Speed) >= Size) { L.At -= Size; }
			}
		}

		void AddJeepLoop(Clip Which, float Level, float Speed, float* Out)
		{
			const size_t Id = static_cast<size_t>(Which);
			LoopAmp[Id].Aim(Level, 0.08f);
			if (Level < 0.0005f && LoopAmp[Id].Now < 0.0005f) { LoopAmp[Id].Now = 0.0f; return; }
			const SoundBank::Recording& R = Bank->Get(Which);
			Looping& L = Loops[Id];
			const double Go = LoopSpeed(L, Speed), Size = R.Frames();
			for (int N = 0; N < BlockFrames; ++N)
			{
				Out[N] += ReadAt(R, L.At, 0) * LoopAmp[Id].Next();
				if ((L.At += Go) >= Size) { L.At -= Size; }
			}
		}

		// Le cycle enregistre qui ressemble le plus a ce qu'on veut, en evitant ceux qu'on vient d'entendre.
		int PickCycle(float WantHz, float Load, int Length)
		{
			const std::vector<SoundBank::Cycle>& All = Bank->EngineCycles();
			const float Want = std::clamp(WantHz, 34.0f, 70.0f);
			int Best = 0;
			float BestCost = 1.0e9f;
			for (int I = 1; I + Length + 2 < static_cast<int>(All.size()); ++I)
			{
				const SoundBank::Cycle& C = All[I + Length / 2];
				float Cost = 5.0f * std::fabs(std::log2(C.Hz / Want)) + 1.2f * (1.0f - std::min(All[I].Clean, All[I + Length].Clean)) + 0.45f * Random.One();
				Cost += Load > 0.35f ? (C.Slope > 12.0f ? 0.0f : 0.5f) : (C.Slope > 12.0f ? 0.7f : 0.0f);
				for (const int Old : PastCycles) { if (std::abs(Old - I) < Length + 1) { Cost += 0.8f; } }
				if (Cost < BestCost) { BestCost = Cost; Best = I; }
			}
			PastCycles[NextPast++ % PastCycles.size()] = Best;
			return Best;
		}

		// Lit un cycle : sa position ne depend que de la phase, donc la note suit exactement le compte-tours.
		float ReadCycle(int Index, float U) const
		{
			const std::vector<SoundBank::Cycle>& All = Bank->EngineCycles();
			const SoundBank::Cycle &A = All[Index], &B = All[Index + 1];
			return ReadAt(Bank->Get(Clip::Engine), A.At + (B.At - A.At) * U, 0) / std::max(0.35f, A.Loud / 0.16f * (1.0f - U) + B.Loud / 0.16f * U);
		}

		float RecordedEngine(float FireHz, float Load)
		{
			TapePhase += FireHz / 4.0f / Rate;
			if (TapePhase >= 1.0f)
			{
				TapePhase -= 1.0f;
				++TapeCycle;
				if (Fading) { TapeCycle = NextCycle + 1; TapeLeft = TapeLength; Fading = false; }
				else if (--TapeLeft <= 0)
				{
					// Environ un dixieme de seconde du meme enregistrement, puis un autre.
					TapeLength = std::clamp(static_cast<int>(std::ceil(Random.Range(0.10f, 0.22f) * FireHz / 4.0f)), 2, 9);
					NextCycle = PickCycle(FireHz, Load, TapeLength + 2);
					Fading = true;
				}
			}
			const float X = ReadCycle(TapeCycle, TapePhase);
			if (!Fading) { return X; }
			const float T = 0.5f - 0.5f * std::cos(0.5f * TwoPi * TapePhase);
			return X * (1.0f - T) + ReadCycle(NextCycle, TapePhase) * T;
		}

		// --- Moteur ---------------------------------------------------------------
		// Chaque cylindre lache une bouffee de gaz par cycle, soit deux tours. Le reste vient du pot.
		void AddEngine(const EngineSound& E, float* Out)
		{
			const float WantRpm = Bounded(E.Rpm, 0.0, 9000.0);
			const float Load = Clamp01(E.Load);
			const int Count = std::clamp(E.Cylinders, 0, 8);
			const bool Turns = WantRpm > 60.0f && Count > 0;
			if (Turns && Alive.Now < 0.02f) { Rpm = WantRpm * 1.5f; }   // un demarrage s'emballe un peu
			Rpm += (Turns ? WantRpm - Rpm : -Rpm * 0.4f) * 0.045f;
			Alive.Aim(Turns ? 1.0f : 0.0f, Turns ? 0.05f : 0.02f);
			Power.Aim(Load, 0.07f);

			const float PerSample = Rpm / 120.0f / Rate;
			const float Width = 0.105f + 0.120f * std::min(1.0f, Rpm / 4000.0f);
			const float Lumpy = Mix(0.13f, 0.04f, Ease(700, 1900, Rpm));
			Muffler.Tune(330.0f + 950.0f * Power.Now + 0.10f * Rpm, 0.8f, Rate);
			Intake.Tune(330.0f + 0.045f * Rpm, 1.5f, Rate);
			Grit.Tune(900.0f + 900.0f * Power.Now, 0.6f, Rate);

			const float Boost = Bounded(E.BoostBar, 0.0, 2.5);
			Spool += (Boost - Spool) * 0.05f;
			if (LastLoad - Load > 0.25f && Spool > 0.15f) { BlowOff = std::min(1.0f, Spool); }
			LastLoad += (Load - LastLoad) * 0.05f;
			const float Whistle = 2300.0f + 3400.0f * std::min(1.0f, Spool) + 0.25f * Rpm;
			const float Wear = Clamp01(E.Wear);

			StarterOn.Aim(E.Starter && !Bank ? 1.0f : 0.0f, 0.10f);
			const float WantGear = Bounded(std::fabs(E.GearHz), 0.0, 4000.0);
			GearHz += (WantGear - GearHz) * 0.06f;
			GearAmp.Aim(Ease(60, 600, GearHz) * (0.35f + 0.65f * Load), 0.06f);

			// Bas regime : surtout l'enregistrement. Haut regime : il est trop etire, le calcul prend sa part.
			const float FireHz = Rpm * static_cast<float>(std::max(1, Count)) / 120.0f;
			// Les cycles sont tous ramenes a la meme force : c'est ici que le moteur enfle avec le regime.
			const float Rise = Mix(0.50f, 1.0f, Ease(700, 2400, Rpm));
			const float Stretch = std::max(1.0f, FireHz / 70.0f);
			const float Taped = Bank ? Mix(1.0f, 0.50f, Ease(1.0f, 2.3f, Stretch)) : 0.0f;
			const float Made = Bank ? Mix(0.22f, 0.70f, Ease(0.9f, 2.2f, Stretch)) : 1.0f;
			TapeTone.Tune((1500.0f + 5200.0f * Power.Now + 0.4f * Rpm) / std::sqrt(Stretch), 0.7f, Rate);

			EngineLevel.Aim(Slider(Fader::Engine), 0.10f);
			const float TurboLevel = Slider(Fader::Turbo), GearsLevel = Slider(Fader::Gears), StarterLevel = Slider(Fader::Starter);
			Notice(Fader::Engine, Alive.Now * JeepGain.Now * (0.4f + 0.6f * Rise));
			Notice(Fader::Turbo, std::max(std::min(1.0f, Spool) * Power.Now, BlowOff) * Alive.Now * JeepGain.Now);
			Notice(Fader::Gears, GearAmp.Now * JeepGain.Now);

			for (int N = 0; N < BlockFrames; ++N)
			{
				Phase += PerSample;
				if (Phase >= 1.0f) { Phase -= 1.0f; }
				const float Gas = Power.Next();
				float Push = 0.0f, Click = 0.0f, Bang = 0.0f;
				for (int C = 0; C < Count; ++C)
				{
					float U = Phase - static_cast<float>(C) / static_cast<float>(Count);
					if (U < 0.0f) { U += 1.0f; }
					if (U < LastU[C])
					{
						Uneven[C] = 1.0f + Lumpy * Random.Noise();
						Click += 0.6f + 0.4f * Random.One();
						if (Random.One() < Wear * 0.6f) { Bang += Wear; }
					}
					LastU[C] = U;
					const float S = U / Width;
					if (S < 1.0f)
					{
						const float Rest = 1.0f - S;
						const float Strong = Clamp01(E.Strength[C]);
						Push += 9.48f * S * Rest * Rest * Rest * Uneven[C] * (0.06f + 0.94f * Strong) * (0.32f + 0.68f * Gas);
					}
				}
				const float Hiss = Random.Noise();
				float X = std::tanh(Push * (1.1f + 1.3f * Gas));
				// Le tuyau renvoie l'onde, inversee.
				const float Back = Pipe[PipeAt];
				PipeSoft += (Back - PipeSoft) * 0.15f;
				X -= 0.52f * PipeSoft;
				Pipe[PipeAt] = X;
				PipeAt = PipeAt + 1 < static_cast<int>(Pipe.size()) ? PipeAt + 1 : 0;

				float Sum = 0.80f * Muffler.Low(X) + 0.55f * Body[0].Band(X) + 0.40f * Body[1].Band(X);
				Sum += Intake.Band(X) * 0.75f * Gas;
				Sum += Grit.Band(Hiss * Push) * (0.08f + 0.42f * Gas);
				Sum += Tick.Band(Click * 3.0f) * 0.10f + KnockTone.Band(Bang * 6.0f) * 0.55f;
				const float Running = Alive.Next();
				Sum *= 0.50f * Made;
				if (Bank && Running > 0.001f)
				{
					// Un cylindre mort laisse un trou dans l'enregistrement aussi.
					const float Turn = Phase * static_cast<float>(Count);
					const int C = std::min(Count - 1, static_cast<int>(Turn));
					const float Hole = Count > 0 ? (1.0f - Clamp01(E.Strength[C])) * std::sin(0.5f * TwoPi * (Turn - static_cast<float>(C))) : 0.0f;
					Sum += TapeTone.Low(RecordedEngine(std::max(8.0f, FireHz), Gas)) * Taped * (1.0f - 0.88f * Hole) * (0.080f + 0.110f * Gas) * Rise * (0.80f + 0.12f * Stretch) / 0.16f;
				}
				Sum *= Running * EngineLevel.Next();

				// Turbo : un sifflement fin, puis le soupir quand on leve le pied.
				WhistlePhase += TwoPi * Whistle / Rate;
				if (WhistlePhase > TwoPi) { WhistlePhase -= TwoPi; }
				Sum += std::sin(WhistlePhase) * 0.030f * std::min(1.0f, Spool) * Gas * TurboLevel;
				BlowOff *= 1.0f - 7.0f / Rate;
				Sum += (Hiss - LastHiss) * 0.10f * BlowOff * BlowOff * TurboLevel;
				LastHiss = Hiss;

				// Pignons.
				GearPhase += TwoPi * GearHz / Rate;
				if (GearPhase > TwoPi) { GearPhase -= TwoPi; }
				Sum += (std::sin(GearPhase) + 0.4f * std::sin(2.0f * GearPhase)) * 0.022f * GearAmp.Next() * GearsLevel;

				// Demarreur : le moteur electrique peine a chaque compression.
				const float Start = StarterOn.Next();
				if (Start > 0.001f)
				{
					StarterPhase += 1.0f / Rate;
					const float Effort = 0.62f + 0.38f * std::sin(TwoPi * 8.5f * StarterPhase);
					StarterSaw += (165.0f + 45.0f * Effort) / Rate;
					if (StarterSaw >= 1.0f) { StarterSaw -= 1.0f; }
					const float Whirr = std::sin(TwoPi * StarterSaw) + 0.5f * std::sin(2.0f * TwoPi * StarterSaw) + 0.35f * std::sin(5.0f * TwoPi * StarterSaw);
					Sum += Whirr * Effort * Start * 0.13f * StarterLevel;
				}
				else { StarterPhase = 0.0f; }
				Out[N] += Sum;
			}
		}

		// --- Roues ----------------------------------------------------------------
		void AddWheels(const std::array<RollSound, 4>& Wheels, float* Out)
		{
			float StonesNow = 0.0f, EarthNow = 0.0f, Low = 0.0f, Grains = 0.0f, Thrown = 0.0f, Cry = 0.0f, Sticky = 0.0f, Wet = 0.0f, Fast = 0.0f;
			float GrainsHeard = 0.0f;
			const float MudLevel = Slider(Fader::WheelMud), WaterLevel = Slider(Fader::WheelWater);
			for (const RollSound& W : Wheels)
			{
				if (!W.Grounded) { continue; }
				const float V = Bounded(std::fabs(W.SpeedMs), 0.0, 40.0), Slip = Bounded(std::fabs(W.SlipMs), 0.0, 20.0);
				const float M = Clamp01(W.Moisture), Deep = Ease(0.03f, 0.40f, Bounded(W.WaterM, 0.0, 2.0));
				const float Dry = 1.0f - 0.7f * Deep, Go = std::min(1.0f, V / 13.0f);
				float Rough = 0.5f, Pebbles = 0.0f, Loose = 0.0f;
				const float Rub = std::min(1.0f, (V + 1.2f * Slip) / 9.0f);
				const float Mud = W.Ground == GroundKind::Earth ? Ease(0.42f, 0.85f, M) : 0.0f;
				const Fader Under = W.Ground == GroundKind::Gravel ? Fader::WheelGravel : W.Ground == GroundKind::Rock ? Fader::WheelRock
					: W.Ground == GroundKind::Sand ? Fader::WheelSand : W.Ground == GroundKind::Wood ? Fader::WheelWood : Fader::WheelEarth;
				const float Own = Mix(Slider(Under), MudLevel, Mud);
				Notice(Under, Rub * Dry * (1.0f - Mud) * JeepGain.Now);
				Notice(Fader::WheelMud, Rub * Dry * Mud * JeepGain.Now);
				Notice(Fader::WheelWater, Deep * std::min(1.0f, (V + 0.4f * Slip) / 3.5f) * JeepGain.Now);
				switch (W.Ground)
				{
				case GroundKind::Gravel: Rough = 0.80f; Pebbles = 26.0f; Loose = 1.0f; StonesNow += Rub * Dry * Own; break;
				case GroundKind::Rock: Rough = 0.95f; Pebbles = 2.5f; Loose = 0.12f; StonesNow += 0.25f * Rub * Dry * Own; Cry += Ease(0.8f, 4.0f, Slip) * (1.0f - 0.8f * M) * Dry * Own; break;
				case GroundKind::Sand: Rough = 0.30f; Pebbles = 0.0f; Loose = 0.75f; Thrown += 0.10f * Go * Own; break;
				case GroundKind::Wood: Rough = 0.70f; Pebbles = 0.0f; Loose = 0.05f; Cry += 0.5f * Ease(0.8f, 4.0f, Slip) * Dry * Own; break;
				default:
					Rough = Mix(0.60f, 0.28f, M);
					EarthNow += Rub * Dry * (1.0f - 0.75f * Ease(0.4f, 0.8f, M)) * Own;
					Pebbles = 7.0f * (1.0f - Ease(0.2f, 0.6f, M));
					Loose = Mix(0.55f, 0.15f, M);
					Sticky += Mud * std::min(1.0f, 0.22f * V + 0.30f * Slip) * Dry;
					break;
				}
				const float Stones = Pebbles * (V + 1.5f * Slip) * Dry;
				Low += Rough * std::pow(Go, 0.8f) * Dry * Own;
				Grains += Stones;
				GrainsHeard += Stones * Own;
				Thrown += Loose * std::min(1.0f, Slip / 6.0f) * Dry * Own;
				Wet += Deep * std::min(1.0f, (V + 0.4f * Slip) / 3.5f);
				Fast = std::max(Fast, Go);
			}
			Rumble.Tune(55.0f + 95.0f * Fast, 0.8f, Rate);
			RumbleAmp.Aim(0.25f * Low, 0.06f);
			SprayAmp.Aim(0.25f * Thrown * (Bank ? 0.45f : 1.0f), 0.10f);
			SquealAmp.Aim(0.25f * Cry, 0.10f);
			MudAmp.Aim(0.25f * Sticky, 0.07f);
			WadeAmp.Aim(0.25f * Wet, 0.05f);
			const float Share = Bank ? 0.30f : 1.0f;   // ce que le calcul garde quand il y a des enregistrements
			const float GrainOdds = std::min(0.2f, Share * Grains / Rate);
			const float GrainLevel = Grains > 0.0f ? GrainsHeard / Grains : 1.0f;
			const float MudNow = MudAmp.Now, WadeNow = WadeAmp.Now;
			// La boue change de voix sans arret : elle colle, puis lache.
			if ((SuckWait -= BlockFrames / Rate) < 0.0f) { SuckWait = Random.Range(0.05f, 0.16f); SuckHz = Random.Range(180.0f, 760.0f); SuckLevel = Random.Range(0.25f, 1.0f); }
			SuckHzNow += (SuckHz - SuckHzNow) * 0.05f;
			Suck.Tune(SuckHzNow, 2.2f, Rate);
			SuckAmp.Aim(SuckLevel, 0.06f);

			for (int N = 0; N < BlockFrames; ++N)
			{
				const float A = Random.Noise(), B = Random.Noise();
				float Sum = Rumble.Low(A) * 2.2f * RumbleAmp.Next();
				const float Pebble = Random.One() < GrainOdds ? Random.Range(0.3f, 1.0f) * (A > 0.0f ? 6.0f : -6.0f) * GrainLevel : 0.0f;
				Sum += (GrainTone[0].Band(Pebble) + 0.8f * GrainTone[1].Band(Pebble) + 0.5f * GrainTone[2].Band(Pebble)) * 0.55f;
				Sum += Spray.Band(B) * 0.42f * SprayAmp.Next();
				Sum += Squeal.Band(B) * 1.3f * SquealAmp.Next();
				Sum += Suck.Band(A) * (Bank ? 0.75f : 1.5f) * MudAmp.Next() * SuckAmp.Next() * MudLevel;
				Sum += Wade.Band(B) * (Bank ? 0.42f : 0.62f) * WadeAmp.Next() * WaterLevel;
				Out[N] += Sum;
			}
			if (Bank)
			{
				// Une voiture n'est pas un velo : lecture plus lente, donc plus grave.
				AddJeepLoop(Clip::GravelRoll, 0.25f * StonesNow * 1.05f, 0.62f + 0.50f * Fast, Out);
				AddJeepLoop(Clip::EarthRoll, 0.25f * EarthNow * 0.80f, 0.55f + 0.45f * Fast, Out);
				// La boue et l'eau : des prises de pas, ralenties, lancees au hasard.
				if (Random.One() < 9.0f * MudNow * BlockFrames / Rate) { PlayTake(Clip::StepMud, (0.16f + 0.42f * MudNow) * MudLevel, 1.0f, 0.0f, 0.62f, 0.30f, true, 0.0f); }
				if (Random.One() < 11.0f * WadeNow * BlockFrames / Rate) { PlayTake(Clip::StepWater, (0.14f + 0.40f * WadeNow) * WaterLevel, 1.0f, 0.0f, 0.72f, 0.28f, true, 0.0f); }
			}
			Blow(9.0f * MudNow, 110.0f, 380.0f, 0.20f * MudLevel, 0.05f, true);
			Blow(42.0f * WadeNow, 260.0f, 1300.0f, 0.10f * WaterLevel, 0.03f, true);
		}

		// Lance des bulles, en moyenne PerSecond.
		void Blow(float PerSecond, float LowHz, float HighHz, float Amp, float LastsS, bool FromJeep)
		{
			float Expected = PerSecond * BlockFrames / Rate;
			while (Expected > 0.0f)
			{
				if (Random.One() < Expected)
				{
					Bubble& B = Bubbles[NextBubble++ % Bubbles.size()];
					const float Pitch = LowHz * std::pow(HighHz / LowHz, Random.One());
					B.Phase = 0.0f;
					B.Hz = Pitch;
					B.Amp = Amp * Random.Range(0.25f, 1.0f);
					B.Fade = 1.0f / (LastsS * Random.Range(0.6f, 1.6f) * Rate);
					const float Side = FromJeep ? JeepSide : std::clamp(RiverSide + 0.7f * Random.Noise(), -1.0f, 1.0f);
					const float Gain = FromJeep ? JeepGain.Now : 1.0f;
					Place(Side, B.Left, B.Right);
					B.Left *= Gain;
					B.Right *= Gain;
				}
				Expected -= 1.0f;
			}
		}

		static void Place(float Pan, float& Left, float& Right)
		{
			const float Angle = (std::clamp(Pan, -1.0f, 1.0f) + 1.0f) * TwoPi / 8.0f;
			Left = std::cos(Angle);
			Right = std::sin(Angle);
		}

		// --- Nature ---------------------------------------------------------------
		void AddNature(const SoundState& S, float (*Out)[BlockFrames], float* Echo)
		{
			const float Covered = Clamp01(S.Covered), Room = Clamp01(S.Room);
			const float Open = 1.0f - 0.55f * std::max(Covered * 0.4f, Room);

			// Le vent souffle par rafales.
			if ((GustWait -= BlockFrames / Rate) < 0.0f) { GustWait = Random.Range(1.2f, 4.5f); Gust = Random.Range(0.25f, 1.0f); }
			GustNow += (Gust - GustNow) * 0.0022f;
			const float Air = Ease(2.0f, 24.0f, Bounded(S.AirMs, 0.0, 40.0));
			const float Blowing0 = Clamp01(S.Wind) * GustNow * GustNow * Open;
			WindAmp.Aim((Bank ? 0.10f : 0.42f) * Blowing0 * Slider(Fader::Wind) + Air * 0.36f * Slider(Fader::AirRush), 0.05f);
			Notice(Fader::AirRush, Air);
			Notice(Fader::Wind, Blowing0);
			for (int Side = 0; Side < 2; ++Side) { Wind[Side].Tune((Side ? 235.0f : 205.0f) + 330.0f * GustNow * Clamp01(S.Wind) + 420.0f * Air, 0.9f, Rate); }

			const float Falls = Clamp01(S.Rain), Rain = Bank ? 0.0f : Falls;
			const float RainLevel = Slider(Fader::Rain), RoofLevel = Slider(Fader::RoofRain), RiverLevel = Slider(Fader::River);
			Notice(Fader::Rain, Falls * (1.0f - 0.7f * Covered));
			Notice(Fader::RoofRain, Falls * Covered);
			Notice(Fader::River, Clamp01(S.River));
			Notice(Fader::Birds, Clamp01(S.Birds));
			Notice(Fader::Summit, Clamp01(S.Evening));
			Notice(Fader::Hoist, Clamp01(S.Hoist));
			RainAmp.Aim(Rain * Mix(0.115f, 0.050f, Covered) * RainLevel, 0.05f);
			RoofAmp.Aim(Rain * Covered, 0.08f);
			const float RainCut = Mix(7500.0f, 2200.0f, std::max(Covered * 0.6f, Room));
			for (Filter& F : RainCeiling) { F.Tune(RainCut, 0.6f, Rate); }
			const float DropOdds = Rain * (1.0f - 0.8f * Covered) * 110.0f / Rate, RoofOdds = Rain * Covered * 170.0f / Rate;

			const float River = Clamp01(S.River), Flood = Clamp01(S.Flood);
			RiverSide = Bounded(S.RiverPan, -1.0, 1.0);
			RiverAmp.Aim(River * Open * (Bank ? 0.55f * Flood : 0.75f + 0.9f * Flood) * RiverLevel, 0.05f);
			float Bank0[2];
			Place(RiverSide * 0.8f, Bank0[0], Bank0[1]);
			SwirlPhase += TwoPi * 0.23f * BlockFrames / Rate;
			if (SwirlPhase > TwoPi) { SwirlPhase -= TwoPi; }
			const float Swirl = 1.0f + 0.16f * std::sin(SwirlPhase);

			for (int N = 0; N < BlockFrames; ++N)
			{
				const float Blowing = WindAmp.Next(), Falling = RainAmp.Next(), Drumming = RoofAmp.Next(), Running = RiverAmp.Next();
				const float RoofDrop = Random.One() < RoofOdds ? Random.Range(0.15f, 1.0f) * 5.0f * RoofLevel : 0.0f;
				const float Drum = (RoofTone[0].Band(RoofDrop) + 0.8f * RoofTone[1].Band(RoofDrop) + 0.6f * RoofTone[2].Band(RoofDrop)) * (Drumming > 0.001f ? 0.85f : 0.0f);
				for (int Side = 0; Side < 2; ++Side)
				{
					const float A = Random.Noise(), B = Random.Noise();
					float Sum = Wind[Side].Band(A) * Blowing;
					Sum += RainCeiling[Side].Low(RainFloor[Side].High(B)) * Falling;
					const float Drop = Random.One() < DropOdds ? Random.Range(0.2f, 1.0f) * 2.4f * RainLevel : 0.0f;
					Sum += DropTone[Side].Band(Drop) * 0.60f;
					Sum += (RiverLow[Side].Low(A) * 0.34f * (1.0f + 1.2f * Flood) + RiverHigh[Side].Band(B) * 0.13f) * Running * Swirl * Bank0[Side];
					Out[Side][N] += Sum + Drum;
				}
			}
			if (Bank)
			{
				AddLoop(Clip::Rain, Falls * Mix(0.46f, 0.15f, Covered) * (1.0f - 0.4f * Room) * RainLevel, 1.0f, 1.0f, Out);
				AddLoop(Clip::RoofRain, Falls * Covered * Mix(0.46f, 0.28f, Room) * RoofLevel, 1.0f, 1.0f, Out);
				AddLoop(Clip::River, River * Open * (0.34f + 0.24f * Flood) * RiverLevel, Bank0[0], Bank0[1], Out);
				AddLoop(Clip::Wind, (0.52f * Blowing0 * (0.55f + 0.45f * GustNow) + 0.02f * Clamp01(S.Wind)) * Slider(Fader::Wind), 1.0f, 1.0f, Out);
				AddLoop(Clip::Birds, Clamp01(S.Birds) * Open * 0.20f * Slider(Fader::Birds), 1.0f, 1.0f, Out);
				AddLoop(Clip::Evening, Clamp01(S.Evening) * Open * 0.15f * Slider(Fader::Summit), 1.0f, 1.0f, Out);
				float Hook[2];
				Place(Bounded(S.HoistPan, -1.0, 1.0), Hook[0], Hook[1]);
				AddLoop(Clip::Hoist, Clamp01(S.Hoist) * 0.34f * Slider(Fader::Hoist), Hook[0], Hook[1], Out);
				return;
			}
			Blow(75.0f * River * (1.0f - 0.35f * Flood), 380.0f, 2100.0f, 0.060f * River * Open * RiverLevel, 0.022f, false);
			AddBirds(Clamp01(S.Birds) * Open, Out, Echo);
		}

		// Trois oiseaux : une cascade de notes, un trille, un sifflement qui ondule.
		void AddBirds(float Presence, float (*Out)[BlockFrames], float* Echo)
		{
			if (NotesLeft == 0 && NoteAmp < 0.0005f)
			{
				BirdWait -= BlockFrames / Rate * (0.15f + 0.85f * Presence);
				if (BirdWait < 0.0f && Presence > 0.05f)
				{
					BirdWait = Random.Range(1.6f, 7.5f);
					Species = static_cast<int>(Random.One() * 2.999f);
					NotesLeft = Species == 0 ? 4 + static_cast<int>(Random.One() * 5.0f) : Species == 1 ? 1 : 2 + static_cast<int>(Random.One() * 2.0f);
					BirdHz = Species == 0 ? Random.Range(3600.0f, 4700.0f) : Species == 1 ? Random.Range(4300.0f, 5600.0f) : Random.Range(2000.0f, 2700.0f);
					Place(Random.Range(-0.9f, 0.9f), BirdPan[0], BirdPan[1]);
					BirdLoud = Random.Range(0.25f, 1.0f) * Presence * Slider(Fader::Birds);
					NoteAge = NoteS = NoteGap = 0.0f;
				}
			}
			for (int N = 0; N < BlockFrames; ++N)
			{
				if (NoteAge >= NoteS + NoteGap)
				{
					if (NotesLeft == 0) { NoteAmp = 0.0f; continue; }
					--NotesLeft;
					NoteAge = 0.0f;
					NoteS = Species == 0 ? 0.075f : Species == 1 ? Random.Range(0.6f, 1.1f) : Random.Range(0.20f, 0.34f);
					NoteGap = Species == 0 ? 0.045f : Species == 1 ? 0.02f : 0.10f;
					NoteFrom = Species == 0 ? BirdHz * 1.18f : Species == 1 ? BirdHz : BirdHz * Random.Range(0.86f, 1.0f);
					NoteTo = Species == 0 ? BirdHz * 0.84f : Species == 1 ? BirdHz * 0.95f : BirdHz * Random.Range(1.0f, 1.22f);
					BirdHz *= Species == 0 ? 0.965f : 1.0f;
				}
				NoteAge += 1.0f / Rate;
				const float T = std::min(1.0f, NoteAge / NoteS);
				float Env = std::sin(0.5f * TwoPi * T);
				if (Species == 1) { Env *= 0.5f + 0.5f * std::sin(TwoPi * 26.0f * NoteAge); }
				const float Bend = Species == 2 ? 0.06f * std::sin(TwoPi * 1.5f * T) : 0.0f;
				BirdPhase += TwoPi * (NoteFrom + (NoteTo - NoteFrom) * T) * (1.0f + Bend) / Rate;
				if (BirdPhase > TwoPi) { BirdPhase -= TwoPi; }
				NoteAmp = Env * BirdLoud * 0.040f;
				const float Sing = std::sin(BirdPhase) * NoteAmp;
				Out[0][N] += Sing * BirdPan[0];
				Out[1][N] += Sing * BirdPan[1];
				Echo[N] += Sing * 1.4f;
			}
		}

		// --- Bruits brefs ---------------------------------------------------------
		void Strike(Knock& K)
		{
			const HitRecipe& R = *K.Recipe;
			K.Tone = Random.Range(0.93f, 1.07f);
			K.BodyEnv = K.Amp * Random.Range(0.85f, 1.0f);
			K.NoiseEnv = K.Amp * Random.Range(0.8f, 1.0f);
			K.BodyFade = std::exp(-1.0f / (R.BodyS * Rate));
			K.NoiseFade = std::exp(-1.0f / (R.NoiseS * Rate));
			K.Noise.Tune(R.NoiseHz * K.Tone, R.NoiseQ, Rate);
			K.Wait = R.EveryS * Random.Range(0.85f, 1.15f);
			for (float& P : K.Phase) { P = 0.0f; }
			--K.LeftToPlay;
			if (R.Bubbles > 0) { Splashing += static_cast<float>(R.Bubbles) / static_cast<float>(R.Repeat) * K.Amp; }
		}

		void AddKnocks(float (*Out)[BlockFrames], float* Echo, float Room)
		{
			for (Knock& K : Knocks)
			{
				if (!K.Busy) { continue; }
				const HitRecipe& R = *K.Recipe;
				for (int N = 0; N < BlockFrames; ++N)
				{
					if (K.LeftToPlay > 0 && (K.Wait -= 1.0f / Rate) <= 0.0f) { Strike(K); }
					float Sum = 0.0f;
					for (int B = 0; B < 3; ++B)
					{
						if (R.BodyAmp[B] <= 0.0f) { continue; }
						K.Phase[B] += TwoPi * R.Body[B] * K.Tone / Rate;
						if (K.Phase[B] > TwoPi) { K.Phase[B] -= TwoPi; }
						Sum += std::sin(K.Phase[B]) * R.BodyAmp[B];
					}
					Sum *= K.BodyEnv;
					const float Hiss = Random.Noise();
					if (R.Grain > 0.0f && Random.One() < 0.012f) { K.Rough = Random.Range(1.0f - R.Grain, 1.0f + R.Grain); }
					Sum += K.Noise.Band(Hiss) * K.NoiseEnv * R.NoiseAmp * K.Rough;
					K.BodyEnv *= K.BodyFade;
					K.NoiseEnv *= K.NoiseFade;
					Out[0][N] += Sum * K.Left;
					Out[1][N] += Sum * K.Right;
					Echo[N] += Sum * Room * 0.5f;
				}
				if (K.LeftToPlay <= 0 && K.BodyEnv < 0.0004f && K.NoiseEnv < 0.0004f) { K.Busy = false; }
			}
			if (Splashing > 0.0f)
			{
				// Quelques gouttes retombent apres le bruit.
				const float Now = std::min(Splashing, 0.12f);
				Splashing -= Now;
				Blow(Now * Rate / BlockFrames, 300.0f, 1500.0f, 0.09f, 0.03f, false);
			}
		}

		// Rend faux si le bruit calcule doit jouer aussi, ou seul.
		bool PlayRecorded(Hit Kind, float Force, float Pan)
		{
			float L = 0.0f, R = 0.0f;
			Place(Pan, L, R);
			const float Echo = 0.05f + 0.45f * RoomNow;
			const auto Take = [&](Clip Which, float Loud, float Pitch, float Spread) { PlayTake(Which, Force * Loud, L, R, Pitch, Spread, false, Echo); };
			switch (Kind)
			{
			case Hit::StepEarth: Take(Clip::StepGrass, 0.50f, 0.96f, 0.14f); return true;
			case Hit::StepGravel: Take(Clip::StepGravel, 0.46f, 0.97f, 0.12f); return true;
			case Hit::StepRock: Take(Clip::StepGravel, 0.14f, 1.15f, 0.12f); return false;
			case Hit::StepMud: Take(Clip::StepMud, 0.55f, 0.95f, 0.16f); return true;
			case Hit::StepWater: Take(Clip::StepWater, 0.55f, 0.96f, 0.14f); return true;
			case Hit::Gear: Take(Clip::Impact, 0.13f, 0.62f, 0.12f); return false;
			case Hit::Door: Take(Clip::DoorClose, 0.62f, 0.94f, 0.05f); return true;
			case Hit::DoorOpen: Take(Clip::DoorOpen, 0.50f, 0.94f, 0.05f); return true;
			case Hit::HandbrakeOn: Take(Clip::HandbrakeOn, 0.42f, 0.95f, 0.06f); return true;
			case Hit::HandbrakeOff: Take(Clip::HandbrakeOff, 0.36f, 0.95f, 0.06f); return true;
			case Hit::HoodOpen: Take(Clip::DoorOpen, 0.42f, 0.80f, 0.06f); return true;
			case Hit::Hood: Take(Clip::Hood, 0.62f, 0.90f, 0.05f); return true;
			case Hit::Tool: Take(Clip::Ratchet, 0.42f, 1.0f, 0.10f); return true;
			case Hit::Chain: Take(Clip::Chain, 0.40f, 0.95f, 0.22f); return true;
			case Hit::Thump: Take(Clip::Impact, 0.30f, 0.66f, 0.20f); return false;
			case Hit::Clunk: Take(Clip::Impact, 0.34f, 0.44f, 0.18f); return false;
			case Hit::Scrape: Take(Clip::Impact, 0.24f, 0.55f, 0.25f); return false;
			case Hit::Splash: Take(Clip::Splash, 0.75f, 0.86f, 0.14f); return true;
			case Hit::EngineStart: PlayTake(Clip::EngineStart, Force * 0.62f, 1.0f, 0.0f, 1.0f, 0.02f, true, 0.0f, true); return true;
			case Hit::WetStart: PlayTake(Clip::WetStart, Force * 0.55f, 1.0f, 0.0f, 0.94f, 0.03f, true, 0.0f, true); return true;
			case Hit::EngineStop: PlayTake(Clip::EngineStop, Force * 0.50f, 1.0f, 0.0f, 1.0f, 0.03f, true, 0.0f); return true;
			default: return false;
			}
		}

		void AddBubbles(float (*Out)[BlockFrames])
		{
			for (Bubble& B : Bubbles)
			{
				if (B.Amp <= 0.0f) { continue; }
				for (int N = 0; N < BlockFrames; ++N)
				{
					B.Phase += TwoPi * B.Hz / Rate;
					if (B.Phase > TwoPi) { B.Phase -= TwoPi; }
					B.Hz *= 1.0f + 0.35f * B.Fade;
					B.Amp *= 1.0f - B.Fade;
					const float Pop = std::sin(B.Phase) * B.Amp;
					Out[0][N] += Pop * B.Left;
					Out[1][N] += Pop * B.Right;
				}
				if (B.Amp < 0.0003f) { B.Amp = 0.0f; }
			}
		}

		// Petite reverberation : discrete dehors, nette dans le garage.
		void AddEcho(const float* In, float (*Out)[BlockFrames], float Room)
		{
			const float Keep = Mix(0.60f, 0.80f, Room);
			for (int N = 0; N < BlockFrames; ++N)
			{
				float Sum = 0.0f;
				for (int C = 0; C < 4; ++C)
				{
					float& Cell = Combs[C][CombAt[C]];
					const float Tail = Cell;
					Damp[C] += (Tail - Damp[C]) * 0.45f;
					Cell = In[N] + Damp[C] * Keep;
					CombAt[C] = CombAt[C] + 1 < static_cast<int>(Combs[C].size()) ? CombAt[C] + 1 : 0;
					Sum += Tail;
				}
				for (int Side = 0; Side < 2; ++Side)
				{
					float X = Sum * 0.25f;
					for (int P = Side * 2; P < Side * 2 + 2; ++P)
					{
						float& Cell = Passes[P][PassAt[P]];
						const float Late = Cell;
						Cell = X + 0.6f * Late;
						X = Late - 0.6f * Cell;
						PassAt[P] = PassAt[P] + 1 < static_cast<int>(Passes[P].size()) ? PassAt[P] + 1 : 0;
					}
					Out[Side][N] += X;
				}
			}
		}

		void Block(float* Interleaved)
		{
			const SoundState& S = State;
			float Jeep[BlockFrames] = {}, Echo[BlockFrames] = {}, Mixed[2][BlockFrames] = {};
			const float Far = Bounded(S.JeepDistanceM, 0.0, 2000.0), Cab = Clamp01(S.InCab), Room = Clamp01(S.Room);
			RoomNow += (Room - RoomNow) * 0.02f;
			JeepSide += (Bounded(S.JeepPan, -1.0, 1.0) * (1.0f - Cab) - JeepSide) * 0.08f;
			JeepGain.Aim(1.0f / (1.0f + std::pow(Far / 5.5f, 1.35f)), 0.10f);
			for (float& Now : Activity) { Now *= 0.9965f; }
			// L'air mange les aigus au loin, et le tablier les retient dans la cabine.
			Distance.Tune(std::min(Mix(9000.0f, 2600.0f, Cab), 9000.0f / (1.0f + Far / 28.0f)), 0.7f, Rate);

			AddEngine(S.Engine, Jeep);
			AddWheels(S.Wheels, Jeep);
			float Takes0[2][BlockFrames] = {}, Echo0[BlockFrames] = {};
			if (Bank) { AddTakes(Takes0, Jeep, Echo0); }
			float Pan[2];
			Place(JeepSide, Pan[0], Pan[1]);
			for (int N = 0; N < BlockFrames; ++N)
			{
				const float X = Distance.Low(Jeep[N]) * JeepGain.Next();
				Mixed[0][N] = X * Pan[0] * 1.2f;
				Mixed[1][N] = X * Pan[1] * 1.2f;
				Mixed[0][N] += Takes0[0][N];
				Mixed[1][N] += Takes0[1][N];
				Echo[N] = X * (0.05f + 0.40f * RoomNow) + Echo0[N];
			}
			AddNature(S, Mixed, Echo);
			AddKnocks(Mixed, Echo, 0.08f + RoomNow);
			AddBubbles(Mixed);
			AddEcho(Echo, Mixed, RoomNow);

			Volume.Aim(Clamp01(S.Volume), 0.05f);
			GeneralLevel.Aim(Slider(Fader::General), 0.08f);
			for (int N = 0; N < BlockFrames; ++N)
			{
				const float Loud = Volume.Next(), Push = 1.15f * GeneralLevel.Next();
				for (int Side = 0; Side < 2; ++Side) { Interleaved[2 * N + Side] = 0.95f * std::tanh(HighPass[Side].High(Mixed[Side][N]) * Push) * Loud; }
			}
		}

		float Rate;
		SoundState State;
		std::array<float, FaderCount> Activity{};
		Glide EngineLevel, GeneralLevel;
		// Enregistrements
		std::shared_ptr<const SoundBank> Bank;
		std::array<Playing, 24> Takes;
		unsigned NextTake = 0;
		std::array<std::array<int, 3>, static_cast<size_t>(Clip::Count)> Recent;
		std::array<Looping, static_cast<size_t>(Clip::Count)> Loops;
		std::array<Glide, static_cast<size_t>(Clip::Count)> LoopAmp;
		Filter TapeTone;
		float TapePhase = 0.0f;
		int TapeCycle = 1, NextCycle = 1, TapeLeft = 2, TapeLength = 2;
		bool Fading = false;
		std::array<int, 14> PastCycles;
		unsigned NextPast = 0;
		Dice Random;
		float Ready[2 * BlockFrames] = {};
		int ReadyAt = BlockFrames;

		// Moteur
		float Phase = 0.0f, Rpm = 0.0f, PipeSoft = 0.0f, Spool = 0.0f, BlowOff = 0.0f, LastLoad = 0.0f, LastHiss = 0.0f;
		float WhistlePhase = 0.0f, GearPhase = 0.0f, GearHz = 0.0f, StarterPhase = 0.0f, StarterSaw = 0.0f;
		float LastU[8] = {}, Uneven[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
		Glide Alive, Power, GearAmp, StarterOn;
		std::vector<float> Pipe;
		int PipeAt = 0;
		Filter Muffler, Intake, Grit, Body[2], Tick, KnockTone, Distance;
		// Roues
		Filter Rumble, GrainTone[3], Spray, Squeal, Suck, Wade;
		Glide RumbleAmp, SprayAmp, SquealAmp, MudAmp, WadeAmp, SuckAmp, JeepGain;
		float SuckWait = 0.0f, SuckHz = 300.0f, SuckHzNow = 300.0f, SuckLevel = 0.5f, JeepSide = 0.0f;
		// Nature
		Filter Wind[2], RainFloor[2], RainCeiling[2], DropTone[2], RoofTone[3], RiverLow[2], RiverHigh[2];
		Glide WindAmp, RainAmp, RoofAmp, RiverAmp, Volume;
		float GustWait = 0.0f, Gust = 0.5f, GustNow = 0.4f, SwirlPhase = 0.0f, RiverSide = 0.0f, RoomNow = 0.0f;
		float BirdWait = 0.0f, BirdHz = 4000.0f, BirdPhase = 0.0f, BirdLoud = 0.0f, BirdPan[2] = {};
		float NoteAge = 0.0f, NoteS = 0.0f, NoteGap = 0.0f, NoteFrom = 0.0f, NoteTo = 0.0f, NoteAmp = 0.0f;
		int NotesLeft = 0, Species = 0;
		std::array<Bubble, 40> Bubbles;
		unsigned NextBubble = 0;
		// Bruits brefs et reverberation
		std::array<Knock, 14> Knocks;
		unsigned NextKnock = 0;
		float Splashing = 0.0f;
		std::vector<float> Combs[4], Passes[4];
		int CombAt[4] = {}, PassAt[4] = {};
		float Damp[4] = {};
		Filter HighPass[2];
	};

	Soundscape::Soundscape(double SampleRate) : Inside(std::make_unique<Mixer>(std::clamp(SampleRate, 8000.0, 192000.0))) {}
	Soundscape::~Soundscape() = default;

	void Soundscape::Use(std::shared_ptr<const SoundBank> Bank, std::uint32_t Seed)
	{
		Mixer& M = *Inside;
		M.Random.Seed = Seed ? Seed : 1u;
		for (int I = 0; I < 8; ++I) { M.Random.One(); }
		M.Bank = std::move(Bank);
		if (!M.Bank) { return; }
		// Chaque boucle commence ailleurs a chaque partie.
		for (size_t I = 0; I < M.Loops.size(); ++I) { M.Loops[I].At = M.Random.One() * 0.999 * M.Bank->Get(static_cast<Clip>(I)).Frames(); }
	}

	float Soundscape::ActivityOf(Fader Which) const { return Inside->Activity[static_cast<size_t>(Which)]; }
	int Soundscape::LastTake(Clip Which) const { return Inside->Recent[static_cast<size_t>(Which)][0]; }
	int Soundscape::LastCycle() const { return Inside->TapeCycle; }

	void Soundscape::Set(const SoundState& State) { Inside->State = State; }

	void Soundscape::Play(Hit Kind, double Volume, double Pan)
	{
		if (Kind >= Hit::Count || !(Volume > 0.001)) { return; }
		const Fader Which = FaderOf(Kind);
		const float Force = static_cast<float>(std::min(Volume, 2.0)) * Inside->Slider(Which);
		Inside->Notice(Which, static_cast<float>(std::min(Volume, 1.0)));
		if (Inside->Bank && Inside->PlayRecorded(Kind, Force, Bounded(Pan, -1.0, 1.0))) { return; }
		Knock& K = Inside->Knocks[Inside->NextKnock++ % Inside->Knocks.size()];
		K.Recipe = &RecipeOf(Kind);
		K.Amp = Force * 0.42f;
		K.LeftToPlay = K.Recipe->Repeat;
		K.Rough = 1.0f;
		K.Busy = true;
		Mixer::Place(Bounded(Pan, -1.0, 1.0), K.Left, K.Right);
		Inside->Strike(K);
	}

	void Soundscape::Render(float* Out, int Frames)
	{
		Mixer& M = *Inside;
		for (int N = 0; N < Frames; ++N)
		{
			if (M.ReadyAt >= BlockFrames) { M.Block(M.Ready); M.ReadyAt = 0; }
			Out[2 * N] = M.Ready[2 * M.ReadyAt];
			Out[2 * N + 1] = M.Ready[2 * M.ReadyAt + 1];
			++M.ReadyAt;
		}
	}
}
