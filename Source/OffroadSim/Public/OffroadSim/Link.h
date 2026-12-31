#pragma once

#include "OffroadSim/GroundField.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <utility>
#include <vector>

// Ce qu'il faut pour que deux jeux gardent la meme jeep et le meme sol. Aucun appel reseau ici :
// ces classes fabriquent et relisent des octets, le jeu les transporte.
namespace offroad
{
	using Bytes = std::vector<std::uint8_t>;

	class OFFROADSIM_API ByteWriter
	{
	public:
		explicit ByteWriter(Bytes& InOut) : Out(InOut) {}
		void Whole(std::int64_t Value, int Size);
		// Value / Unit, arrondi et borne a Size octets.
		void Scaled(double Value, double Unit, int Size, bool Signed);
		void F32(float Value);
		void F64(double Value);
	private:
		Bytes& Out;
	};

	class OFFROADSIM_API ByteReader
	{
	public:
		ByteReader(const std::uint8_t* InData, size_t InSize) : Data(InData), Size(InSize) {}
		std::int64_t Whole(int Count, bool Signed);
		double Scaled(double Unit, int Count, bool Signed) { return static_cast<double>(Whole(Count, Signed)) * Unit; }
		float F32();
		double F64();
		bool Done() const { return At >= Size; }
		bool Good() const { return !Broken; }
	private:
		const std::uint8_t* Data;
		size_t Size, At = 0;
		bool Broken = false;
	};

	// --- Le sol partage -----------------------------------------------------------
	// Une seule machine a la main sur le sol. Elle applique chaque geste arrondi, et le note. Les autres rejouent
	// la meme liste dans le meme ordre : elles obtiennent le meme sol, sans jamais recevoir le terrain.
	class OFFROADSIM_API SharedGround
	{
	public:
		using SoilWhen = std::function<Soil(double X, double Y, const Wetness& Wet)>;
		using Spot = std::pair<double, double>;

		SharedGround(GroundField& InField, SoilWhen InSoil) : Field(InField), SoilAt(std::move(InSoil)) {}

		bool HasHand() const { return Hand; }
		// Prendre la main pose aussitot les empreintes qui attendaient une reponse.
		void SetHand(bool bNow);
		// Seul : rien a noter, personne ne lit.
		void SetWatched(bool bNow) { Watched = bNow; if (!bNow) { Journal.clear(); } }

		// Une empreinte. Sans la main, elle est demandee a celui qui l'a.
		void Press(const Print& Mark, const Soil& Ground);
		// Le temps passe : la boue coule, les vieilles traces se simplifient. Seulement avec la main.
		void Step(double Dt, const Wetness& Wet, bool Wake, const std::vector<Spot>* Simplify);
		// Fait comparer le sol entier par les autres, a cet instant precis de la liste.
		void Compare();

		// Les gestes notes, ou les empreintes demandees, depuis le dernier appel.
		void TakeJournal(Bytes& Out);
		void TakeAsked(Bytes& Out);
		// Rejoue des gestes recus. Faux si les octets sont illisibles.
		bool Apply(const Bytes& In);
		// Avec la main : pose les empreintes demandees par un autre.
		bool ApplyAsked(const Bytes& In);

		// Tout le sol, pour quelqu'un qui arrive en cours de partie.
		void WriteAll(Bytes& Out) const;
		bool ReadAll(const Bytes& In);
		// Un seul carre, dans le meme format.
		static void WriteTile(ByteWriter& W, const GroundField::Tile& T);

		std::uint64_t Digest() const;
		int Compared = 0, Different = 0;

		// Reglages communs : detail garde autour des joueurs.
		static constexpr double KeepWithinM = 14.0;
		static constexpr double KeepForS = 25.0;
		static constexpr int MaxFine = 70;

	private:
		struct Stamp { Print Mark; double Repose = 1.0, PushedShare = 0.0; };
		static void Write(ByteWriter& W, const Print& Mark, double Repose, double PushedShare);
		static Stamp Read(ByteReader& R);
		bool Do(const Stamp& S);
		void DoStep(ByteReader& R);

		GroundField& Field;
		SoilWhen SoilAt;
		bool Hand = true, Watched = false;
		Bytes Journal, Asked;
	};

	// --- Le tuyau -----------------------------------------------------------------
	// Une file de messages coupee en petits paquets. On n'en laisse qu'une quantite limitee en route.
	class OFFROADSIM_API Pipe
	{
	public:
		static constexpr size_t PacketBytes = 900;
		static constexpr size_t WindowBytes = 64 * 1024;

		void Send(std::uint8_t Kind, const Bytes& Message);
		bool NextPacket(Bytes& Out);
		void OnReceived(std::uint32_t TheirTotal) { Confirmed = TheirTotal; }
		size_t Waiting() const { return Queue.size(); }
		std::uint64_t SentBytes() const { return Sent64; }

		void Receive(const std::uint8_t* Data, size_t Size);
		bool NextMessage(std::uint8_t& Kind, Bytes& Message);
		std::uint32_t Received() const { return Total; }

	private:
		std::deque<std::uint8_t> Queue, Inbox;
		std::uint32_t Sent = 0, Confirmed = 0, Total = 0;
		std::uint64_t Sent64 = 0;
	};

	// --- L'etat complet de la jeep ----------------------------------------------------
	// Pieces, usure, coffre, toit, moteur, temperature, roues : de quoi reprendre le calcul la ou l'autre l'a laisse.
	struct OFFROADSIM_API StateIO
	{
		static void Write(const Jeep& Car, Bytes& Out);
		static bool Read(Jeep& Car, const Bytes& In);
		// Ce qui se voit et ce qui pese : change seulement quand une piece ou un objet bouge.
		static std::uint64_t Layout(const Jeep& Car);
		// Montre un moteur et des roues calcules ailleurs.
		static void Follow(Jeep& Car, const struct JeepMove& Move);

		// Morceaux, pour les messages sur les objets.
		static void Put(ByteWriter& W, const std::optional<Item>& One);
		static bool Get(ByteReader& R, std::optional<Item>& One);
		static void PutMotor(ByteWriter& W, const EngineBuild& Motor);
		static bool GetMotor(ByteReader& R, EngineBuild& Motor);
		static void PutBag(ByteWriter& W, const PlayerInventory& Bag);
		static bool GetBag(ByteReader& R, PlayerInventory& Bag);
		// Change des qu'un octet change.
		static std::uint64_t Print(const Bytes& In);
		// Tous les objets de la jeep : pieces, moteur, coffre, toit.
		static std::vector<Item> Everything(const Jeep& Car);
		static std::vector<Item> Everything(const EngineBuild& Motor);
	private:
		static void PutGrid(ByteWriter& W, const Grid& G);
		static bool GetGrid(ByteReader& R, Grid& G);
	};

	// --- La jeep vue de loin --------------------------------------------------------
	struct OFFROADSIM_API JeepMove
	{
		double TimeS = 0.0;                       // horloge de celui qui conduit
		double Place[3] = {};                     // metres
		double Turn[4] = { 0, 0, 0, 1 };          // quaternion
		double Speed[3] = {};                     // m/s
		double Spin[3] = {};                      // rad/s
		double Strut[WheelCount] = {};
		double Sink[WheelCount] = {};
		double WheelSpin[WheelCount] = {};
		double Slip[WheelCount] = {};
		double SteerDeg = 0.0;
		double Rpm = 0.0;
		double BoostBar = 0.0;
		Controls Input;
		bool Grounded[WheelCount] = {};
		bool Drowned = false;
		bool HoodOpen = false;
		std::uint8_t Held = 0;                    // 0 au sol, 1 sur le pont, 2 au cric
		double LiftM = 0.0;
		std::uint8_t Jumps = 0;                   // change quand la jeep est replacee d'un coup
		std::uint8_t Hand = 0;                    // change quand un autre joueur prend le volant

		void Write(Bytes& Out) const;
		bool Read(const Bytes& In);
	};

	// Rejoue les positions recues avec un petit retard, pour rester fluide quand des paquets se perdent.
	class OFFROADSIM_API MoveTrack
	{
	public:
		void Push(const JeepMove& Move, double ArrivedS);
		bool Sample(double NowS, JeepMove& Out);
		void Clear();
		// L'instant montre, a l'horloge du conducteur. Le sol recu attend cet instant,
		// sinon l'orniere se creuserait devant les roues.
		bool PlayTime(double NowS, double& OutS) const { OutS = NowS - Lag; return Started; }
		// Retard ajoute au trajet le plus rapide.
		double DelayS() const { return Lag - Least; }

	private:
		struct Late { double ArrivedS, OverS; };
		std::deque<JeepMove> Moves;
		std::deque<Late> Recent;
		double Lag = 0.0, WantedLag = 0.0, Least = 0.0, Last = 0.0;
		bool Started = false;
	};
}
