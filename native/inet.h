#ifndef CLASSIC_INET_H
#define CLASSIC_INET_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* OpenTransportProviders.h, InetInterfaceInfo, on 32-bit classic PowerPC.
   Leave room for the reserved pointers, domain, secondary count and padding.
   The hardware address is borrowed from Open Transport. */
typedef struct {
    uint32_t address, mask, broadcast, gateway, dns;
    uint16_t version, hardwareLength;
    const uint8_t *hardware;
    uint32_t mtu;
    uint8_t unused[520];
} Interface;
#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(Interface) == 552 && offsetof(Interface, hardware) == 24 &&
               offsetof(Interface, mtu) == 28, "Open Transport interface ABI");
#endif
extern int32_t OTInetGetInterfaceInfo(Interface *, int32_t);
extern void OTInetHostToString(uint32_t, char *);

#ifdef CLASSIC_MCP
bool active_interface(Interface *);
typedef struct {
    uint8_t tag, length, value[255];
} DHCPOption;
extern int32_t OTInetGetDHCPConfigInfo(DHCPOption *, uint32_t, int32_t, int32_t);
#endif
#endif
