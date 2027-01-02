#pragma once

#include "CoreMinimal.h"
#include "OffroadSim/Inventory.h"
#include "OffroadSim/Link.h"
#include "OffroadSim/Sound.h"

// Une action sur ce qui est commun : objets au sol, coffre, toit, pieces, etabli, chaine, pont, cric, capot, peinture.
// Elle part chez celui qui a la main. Il la fait une seule fois, dans l'ordre d'arrivee, puis repond.
// Deux joueurs ne peuvent donc pas prendre le meme objet.
struct FDeed
{
	enum class EKind : uint8 { PickUp, Drop, Roof, Work, Hoist, Lift, Jack, Hood, Move, Paint, Show, Count };
	EKind Kind = EKind::PickUp;
	uint8 Who = 0;               // numero du joueur
	uint16 Ticket = 0;
	FVector At = FVector::ZeroVector;
	double Yaw = 0.0;
	uint32 Uid = 0;              // l'objet a ramasser ; sur la place des pieces : le numero de la piece exposee
	uint8 Point = 0;             // FWorkPoint::EKind ; pour la peinture : la piece, ou toute la voiture
	uint8 Index = 0;             // emplacement ; pour le capot : 1 ouvrir, 0 fermer ; pour la peinture : teinte et fini
	bool bOnStand = false;
	offroad::MoveOrder Move;
	offroad::PlayerInventory Bag;

	// Ces gestes tiennent la jeep : seul l'hote les fait, quand personne n'est a bord.
	bool HoldsJeep() const { return Kind == EKind::Hoist || Kind == EKind::Lift || Kind == EKind::Jack; }
	void Write(offroad::Bytes& Out) const;
	bool Read(const offroad::Bytes& In);
};

// La reponse : ce que le joueur porte maintenant, et ce qu'il doit lire a l'ecran.
struct FDone
{
	uint8 Who = 0;
	uint16 Ticket = 0;
	bool bOk = false;
	offroad::PlayerInventory Bag;
	TArray<FString> Says;

	void Write(offroad::Bytes& Out) const;
	bool Read(const offroad::Bytes& In);
};
