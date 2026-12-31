// Les adresses de ce PC, a donner a un ami. Unreal ne liste que l'Ethernet et le Wi-Fi :
// il oublie les reseaux prives comme Tailscale, qui passent par une carte virtuelle.
#include "OffroadSession.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#include <winsock2.h>
#include <iphlpapi.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

TArray<uint32> UOffroadSession::ReadAddresses()
{
	TArray<uint32> Useful, Others;
	const ULONG Flags = GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_INCLUDE_GATEWAYS;
	ULONG Size = 32 * 1024;
	TArray<uint8> Room;
	ULONG Result = ERROR_BUFFER_OVERFLOW;
	for (int32 Try = 0; Try < 3 && Result == ERROR_BUFFER_OVERFLOW; ++Try)
	{
		Room.SetNumUninitialized(static_cast<int32>(Size));
		Result = GetAdaptersAddresses(AF_INET, Flags, nullptr, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(Room.GetData()), &Size);
	}
	if (Result != ERROR_SUCCESS) { return Useful; }
	for (const IP_ADAPTER_ADDRESSES* Card = reinterpret_cast<const IP_ADAPTER_ADDRESSES*>(Room.GetData()); Card; Card = Card->Next)
	{
		if (Card->OperStatus != IfOperStatusUp || Card->IfType == IF_TYPE_SOFTWARE_LOOPBACK) { continue; }
		for (const IP_ADAPTER_UNICAST_ADDRESS* A = Card->FirstUnicastAddress; A; A = A->Next)
		{
			if (!A->Address.lpSockaddr || A->Address.lpSockaddr->sa_family != AF_INET) { continue; }
			const uint32 Ip = ntohl(reinterpret_cast<const sockaddr_in*>(A->Address.lpSockaddr)->sin_addr.s_addr);
			// Une carte sans passerelle ne mene en general qu'a des machines virtuelles de ce PC.
			(Card->FirstGatewayAddress || IsTailscale(Ip) ? Useful : Others).AddUnique(Ip);
		}
	}
	return Useful.IsEmpty() ? Others : Useful;
}
#else
TArray<uint32> UOffroadSession::ReadAddresses() { return {}; }
#endif
