#include "OffroadSession.h"

#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "IPAddress.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Offroad.h"
#include "OffroadGameState.h"
#include "OffroadLink.h"

namespace
{
	constexpr int32 UsualPort = 7777;
	FString AddressFile() { return FPaths::ProjectSavedDir() / TEXT("derniere-adresse.txt"); }
}

UOffroadSession* UOffroadSession::Get(const UWorld* World)
{
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	return Game ? Game->GetSubsystem<UOffroadSession>() : nullptr;
}

void UOffroadSession::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FFileHelper::LoadFileToString(LastAddress, *AddressFile());
	LastAddress.TrimStartAndEndInline();
	if (!IsAddress(LastAddress)) { LastAddress.Reset(); }
	bToldToOpen = FParse::Param(FCommandLine::Get(), TEXT("OffroadOuvrir"));
	FParse::Value(FCommandLine::Get(), TEXT("OffroadRejoindre="), ToldToJoin);
	if (GEngine) { Failure = GEngine->OnNetworkFailure().AddUObject(this, &UOffroadSession::OnFailure); }
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOffroadSession::Watch));
}

void UOffroadSession::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	if (GEngine) { GEngine->OnNetworkFailure().Remove(Failure); }
	Super::Deinitialize();
}

UOffroadSession::EState UOffroadSession::GetState() const
{
	const UWorld* World = GetWorld();
	if (!World || !GEngine) { return EState::Alone; }
	const FWorldContext* Context = GEngine->GetWorldContextFromWorld(World);
	if (Context && Context->PendingNetGame) { return EState::Joining; }
	switch (World->GetNetMode())
	{
	case NM_Client: return EState::Visiting;
	case NM_ListenServer: return EState::Open;
	default: return EState::Alone;
	}
}

bool UOffroadSession::IsAddress(const FString& Text)
{
	// Une adresse, un nom de machine, et peut-etre un port. Rien qui ressemble a une option.
	if (Text.IsEmpty() || Text.Len() > 80) { return false; }
	bool bUseful = false;
	for (const TCHAR C : Text)
	{
		const bool bPlain = (C >= '0' && C <= '9') || (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z');
		if (!bPlain && C != '.' && C != '-' && C != ':' && C != '[' && C != ']') { return false; }
		bUseful |= bPlain;
	}
	return bUseful;
}

int32 UOffroadSession::PortOf() const
{
	const UWorld* World = GetWorld();
	UNetDriver* Driver = World ? World->GetNetDriver() : nullptr;
	const TSharedPtr<const FInternetAddr> Here = Driver ? Driver->GetLocalAddr() : nullptr;
	return Here.IsValid() ? Here->GetPort() : UsualPort;
}

TArray<FString> UOffroadSession::LocalAddresses() const
{
	TArray<FString> Out;
	const int32 Port = PortOf();
	for (const uint32 Ip : ReadAddresses())
	{
		// 127 : ce PC seulement. 169.254 : pas de reseau.
		if ((Ip >> 24) == 127 || (Ip >> 16) == 0xA9FE || Ip == 0) { continue; }
		FString Text = FString::Printf(TEXT("%d.%d.%d.%d"), Ip >> 24, (Ip >> 16) & 255, (Ip >> 8) & 255, Ip & 255);
		if (Port != UsualPort) { Text += FString::Printf(TEXT(":%d"), Port); }
		Out.AddUnique(IsTailscale(Ip) ? Text + TEXT(" (Tailscale)") : Text);
	}
	return Out;
}

void UOffroadSession::Open()
{
	UWorld* World = GetWorld();
	if (!World || GetState() != EState::Alone) { return; }
	FURL Url = World->URL;
	Url.Port = UsualPort;
	FParse::Value(FCommandLine::Get(), TEXT("OffroadPort="), Url.Port);
	// En cas d'echec, Unreal voudrait recharger la carte : on garde la partie en cours.
	bStayHere = true;
	if (!World->Listen(Url)) { Tell(TEXT("Impossible d'ouvrir la partie : le réseau ne répond pas")); return; }
	bStayHere = false;
	UE_LOG(LogOffroad, Display, TEXT("Partie ouverte sur le port %d"), PortOf());
	Tell(TEXT("Ta partie est ouverte. Donne ton adresse à ton ami"));
}

void UOffroadSession::Join(const FString& Address)
{
	UWorld* World = GetWorld();
	APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	const FString Wanted = Address.TrimStartAndEnd();
	if (!Player || GetState() != EState::Alone) { return; }
	if (!IsAddress(Wanted)) { Tell(TEXT("Écris d'abord l'adresse de ton ami, par exemple 192.168.1.20")); return; }
	LastAddress = Wanted;
	FFileHelper::SaveStringToFile(LastAddress, *AddressFile());
	JoinStarted = FPlatformTime::Seconds();
	bWelcomed = false;
	Player->ClientTravel(Wanted, TRAVEL_Absolute);
}

void UOffroadSession::Leave()
{
	UWorld* World = GetWorld();
	if (!World || !GEngine) { return; }
	switch (GetState())
	{
	case EState::Joining:
		GEngine->CancelPending(World);
		Tell(TEXT("Tu restes dans ta partie"));
		break;
	case EState::Visiting:
		Leaving = World;
		Tell(TEXT("Tu as quitté la partie de ton ami. Te revoilà dans la tienne"));
		GEngine->HandleDisconnect(World, World->GetNetDriver());
		break;
	case EState::Open:
		GEngine->ShutdownWorldNetDriver(World);
		UE_LOG(LogOffroad, Display, TEXT("Partie fermee"));
		Tell(TEXT("Ta partie est fermée. Tu continues seul"));
		break;
	default: break;
	}
}

FString UOffroadSession::Describe() const
{
	switch (GetState())
	{
	case EState::Joining:
		return FString::Printf(TEXT("Connexion à %s… (%d s)"), *LastAddress, FMath::Max(0, FMath::CeilToInt32(JoinPatienceS - (FPlatformTime::Seconds() - JoinStarted))));
	case EState::Visiting: return TEXT("Tu es dans la partie de ton ami.");
	case EState::Open:
	{
		const TArray<FString> Mine = LocalAddresses();
		const int32 Others = GetWorld()->GetNumPlayerControllers() - 1;
		return FString::Printf(TEXT("Partie ouverte, %s.\nTon adresse : %s"), Others > 0 ? *FString::Printf(TEXT("%d ami%s ici"), Others, Others > 1 ? TEXT("s") : TEXT("")) : TEXT("personne pour l'instant"),
			Mine.IsEmpty() ? TEXT("ce PC n'est relié à aucun réseau") : *FString::Join(Mine, TEXT("  ou  ")));
	}
	default: return TEXT("Tu joues seul.");
	}
}

void UOffroadSession::OnFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Kind, const FString& Error)
{
	UE_LOG(LogOffroad, Display, TEXT("Reseau : %s (%s)"), ENetworkFailure::ToString(Kind), *Error);
	if (Kind == ENetworkFailure::PendingConnectionFailure)
	{
		bStayHere = true;
		Tell(TEXT("Connexion impossible. Vérifie l'adresse, et que ton ami a ouvert sa partie"));
		return;
	}
	const UWorld* Mine = GetWorld();
	if (!Mine || World != Mine) { return; }
	// Unreal previent parfois deux fois pour la meme coupure.
	if (Mine->GetNetMode() == NM_Client && Leaving.Get() != Mine) { Leaving = World; Tell(TEXT("La partie de ton ami est finie, ou la connexion est coupée. Te revoilà dans la tienne")); }
}

TArray<FString> UOffroadSession::TakeNews()
{
	if (Leaving.IsValid() && Leaving.Get() == GetWorld()) { return {}; }
	return MoveTemp(News);
}

void UOffroadSession::FollowCommandLine()
{
	if (!bToldToOpen && ToldToJoin.IsEmpty()) { return; }
	const EState Now = GetState();
	if (Now == EState::Visiting || Now == EState::Open) { bToldToOpen = false; ToldToJoin.Reset(); return; }
	const AOffroadGameState* Valley = GetWorld()->GetGameState<AOffroadGameState>();
	const double Time = FPlatformTime::Seconds();
	if (Now != EState::Alone || !Valley || !Valley->Link || Time < RetryAt) { return; }
	if (bToldToOpen) { bToldToOpen = false; Open(); return; }
	// L'autre fenetre n'est peut-etre pas encore prete : on insiste un peu.
	RetryAt = Time + 3.0;
	if (++Tries > 6) { ToldToJoin.Reset(); return; }
	Join(ToldToJoin);
}

bool UOffroadSession::Watch(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || !GEngine) { return true; }
	if (bStayHere)
	{
		bStayHere = false;
		if (FWorldContext* Context = GEngine->GetWorldContextFromWorld(World)) { Context->TravelURL.Reset(); }
	}
	FollowCommandLine();
	const EState Now = GetState();
	if (Now == EState::Joining && FPlatformTime::Seconds() - JoinStarted > JoinPatienceS)
	{
		GEngine->CancelPending(World);
		Tell(TEXT("Personne ne répond à cette adresse"));
	}
	if (Now == EState::Visiting && !bWelcomed)
	{
		const AOffroadGameState* Valley = World->GetGameState<AOffroadGameState>();
		if (Valley && Valley->Link && Valley->Link->IsLinked())
		{
			bWelcomed = true;
			Tell(TEXT("Te voilà chez ton ami. Vous partagez la jeep, les objets et l'atelier"));
		}
	}
	return true;
}
