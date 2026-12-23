#include "lab.h"
#include <Multiverse.h>
#include <string.h>
#ifdef KIT_HTTPS
#include "secure/secure.h"
#else
#include "lab_ticket.h"
#endif

/* Open Transport's classic application ABI (not in Multiversal).
   The client record layout follows Aura's ot.h. See docs/credits.md. */
typedef void *Endpoint;
typedef struct {
    uint32_t max, len;
    void *data;
} OTBuffer;
typedef struct {
    OTBuffer addr, options, data;
    int32_t sequence;
} OTCall;
typedef struct {
    uint16_t family, port;
    uint32_t host;
    uint8_t unused[8];
} Inet;
typedef struct {
    OTBuffer addr;
    uint32_t queue;
} OTBinding;
typedef struct {
    uint32_t length, level, name, status, value;
} OTOption;
typedef struct {
    OTBuffer options;
    uint32_t flags;
} OTOptions;
typedef struct {
    uint32_t reserved[2], *words[3], pad[3];
    uint8_t application, tail[7];
} Client;
extern int32_t InitOpenTransportPriv(uint32_t, Client *);
extern void CloseOpenTransportPriv(Client *);
extern void *OTCreateConfiguration(const char *);
extern Endpoint OTOpenEndpointPriv(void *, uint32_t, void *, int32_t *, Client *);
extern int32_t OTCloseProviderPriv(Endpoint, Client *);
extern int32_t OTSetNonBlocking(Endpoint);
extern int32_t OTOptionManagement(Endpoint, OTOptions *, OTOptions *);
extern int32_t OTBind(Endpoint, OTBinding *, OTBinding *);
extern int32_t OTLook(Endpoint);
extern int32_t OTListen(Endpoint, OTCall *);
extern int32_t OTAccept(Endpoint, Endpoint, OTCall *);
extern int32_t OTSndDisconnect(Endpoint, OTCall *);
extern int32_t OTRcvDisconnect(Endpoint, void *);
extern int32_t OTSndOrderlyDisconnect(Endpoint);
extern int32_t OTRcvOrderlyDisconnect(Endpoint);
extern int32_t OTSnd(Endpoint, void *, uint32_t, uint32_t);
extern int32_t OTRcv(Endpoint, void *, uint32_t, uint32_t *);
enum { kListen = 1, kDisconnect = 16, kOrderly = 128, kFlow = -3161, kNoData = -3162 };

/* Open Transport supplies the interface IPv4 address followed by its subnet mask. */
typedef struct {
    uint32_t address, mask;
    uint8_t rest[544];
} Interface;
extern int32_t OTInetGetInterfaceInfo(Interface *, int32_t);

#ifdef CLASSIC_MCP
#ifndef KIT_HTTPS
#error Classic MCP requires the full MCP transport build
#endif
static uint32_t bound_address, bound_mask;
static char ip[32];
extern void OTInetHostToString(uint32_t, char *);
const char *bound_ip(void) {
    return ip;
}
bool address_current(void) {
    Interface now = {0};
    return bound_address && !OTInetGetInterfaceInfo(&now, -1) && now.address == bound_address &&
           now.mask == bound_mask;
}
#include "classic/lan.h"
#include "classic/classic.h"
static bool permitted_peer(uint32_t peer) {
    return same_lan(bound_address, bound_mask, peer);
}
#else
/* These addresses match only the private slirp setup in native-qemu.sh.
   They are guardrails, not proof of machine identity. The build is lab-only. */
enum { GuestIP = 0x0a00020f, Forwarder = 0x0a000202, Deadline = 180 };
static bool permitted_peer(uint32_t peer) {
    return peer == Forwarder;
}
#endif
static Client client;
static uint32_t words[3];
static bool initialized;
static Endpoint listener;
unsigned long accepted, rejected;
#ifndef KIT_HTTPS
static Exchange request;
_Static_assert(sizeof LAB_TICKET == TicketBytes + 1, "Missing throwaway lab ticket");
#endif

static Endpoint endpoint(int32_t *err) {
    void *config = OTCreateConfiguration("tcp");
    if (!config) {
        *err = memFullErr;
        return NULL;
    }
    return OTOpenEndpointPriv(config, 0, NULL, err, &client);
}

void stop_listener(void) {
    if (listener)
        OTCloseProviderPriv(listener, &client);
    listener = NULL;
    if (initialized)
        CloseOpenTransportPriv(&client);
    initialized = false;
}

/* Apple's NW28. A recently closed connection can otherwise keep the port
   unavailable on relaunch. We still require the exact interface and port. */
static int32_t enable_rebind(Endpoint ep) {
    enum { InetIP = 0, ReuseAddress = 4, Negotiate = 4, Success = 32 };
    OTOption opt = {sizeof opt, InetIP, ReuseAddress, 0, 1}, reply = {0};
    OTOptions req = {{sizeof opt, sizeof opt, &opt}, Negotiate};
    OTOptions ret = {{sizeof reply, 0, &reply}, 0};
    int32_t err = OTOptionManagement(ep, &req, &ret);
    if (err)
        return err;
    if (ret.flags != Success || ret.options.len < sizeof reply || reply.status != Success ||
        reply.level != InetIP || reply.name != ReuseAddress || reply.value != 1)
        return -4;
    return 0;
}

static int start_transport(void) {
    for (int i = 0; i < 3; ++i)
        client.words[i] = words + i;
    client.application = 1;
    int32_t err = InitOpenTransportPriv(3, &client);
    if (err)
        return err;
    initialized = true;
    return 0;
}
#ifdef CLASSIC_MCP
/* Query the private interface for Preferences without opening any port. */
bool lan_address(char *out) {
    *out = 0;
    bool temporary = !initialized;
    if (temporary && start_transport())
        return false;
    Interface iface = {0};
    bool ok = !OTInetGetInterfaceInfo(&iface, -1) && private_interface(iface.address, iface.mask);
    if (ok)
        OTInetHostToString(iface.address, out);
    if (temporary)
        stop_listener();
    return ok;
}
#endif
int start_listener(void) {
    if (initialized || listener)
        return -3;
    int32_t err = start_transport();
    if (err)
        return err;
    listener = endpoint(&err);
    if (err || !listener)
        return err ? err : -1;
    Interface iface = {0};
    if (OTInetGetInterfaceInfo(&iface, -1))
        return -2;
#ifdef CLASSIC_MCP
    if (!private_interface(iface.address, iface.mask))
        return -2;
    bound_mask = iface.mask;
    bound_address = iface.address;
    OTInetHostToString(bound_address, ip);
#else
    if (iface.address != GuestIP)
        return -2;
#endif
    err = enable_rebind(listener);
    if (err)
        return err;
#ifdef CLASSIC_MCP
    const uint16_t port = options.port;
    if (!port)
        return -3;
#else
    const uint16_t port = LabPort;
#endif
    Inet local = {2, port, iface.address, {0}}, bound = {0};
    OTBinding req = {{sizeof local, sizeof local, &local}, 1};
    OTBinding ret = {{sizeof bound, 0, &bound}, 0};
    err = OTBind(listener, &req, &ret);
    if (err)
        return err;
    if (bound.host != iface.address || bound.port != port || !ret.queue)
        return -3;
    return OTSetNonBlocking(listener);
}

#ifndef KIT_HTTPS
static bool retry(int32_t n) {
    return !n || n == kNoData || n == kFlow;
}

static int receive(Endpoint peer) {
    uint32_t start = TickCount();
    memset(&request, 0, sizeof request);
    while (!quitting) {
        if ((uint32_t)(TickCount() - start) >= Deadline)
            return 408;
        uint32_t flags = 0;
        size_t capacity = HeaderLimit + BodyLimit - request.used;
        if (!capacity)
            return 413;
        int32_t n = OTRcv(peer, request.input + request.used, capacity, &flags);
        if (n > 0) {
            request.used += (size_t)n;
            int status = handle_http(&request, LAB_TICKET);
            if (status)
                return status;
        } else if (retry(n))
            pump(1);
        else
            return 0;
    }
    return 0;
}

static bool send_all(Endpoint peer, const char *p, size_t left) {
    uint32_t start = TickCount();
    while (left && !quitting && (uint32_t)(TickCount() - start) < Deadline) {
        int32_t n = OTSnd(peer, (void *)p, left, 0);
        if (n > 0) {
            p += n;
            left -= (size_t)n;
        } else if (retry(n))
            pump(1);
        else
            return false;
    }
    return left == 0;
}

#endif
static void finish(Endpoint peer) {
    OTSndOrderlyDisconnect(peer);
    uint32_t start = TickCount();
    while (!quitting && (uint32_t)(TickCount() - start) < 20) {
        int32_t event = OTLook(peer);
#ifdef KIT_HTTPS
        /* Node may already have sent its encrypted close_notify. After our
           TLS shutdown, unread bytes can hide the orderly close in OTLook.
           Drain at most a small record per tick, never return it to HTTP. */
        if (event == 4) {
            uint8_t discard[256];
            uint32_t flags = 0;
            OTRcv(peer, discard, sizeof discard, &flags);
        }
#endif
        if (event == kOrderly) {
            OTRcvOrderlyDisconnect(peer);
            return;
        }
        if (event == kDisconnect) {
            OTRcvDisconnect(peer, NULL);
            return;
        }
        pump(1);
    }
}

void serve_once(void) {
    int32_t event = OTLook(listener);
    if (event == kDisconnect)
        OTRcvDisconnect(listener, NULL);
    if (event != kListen)
        return;
    Inet remote = {0};
    OTCall call = {{sizeof remote, 0, &remote}, {0}, {0}, 0};
    if (OTListen(listener, &call))
        return;
#ifdef CLASSIC_MCP
    activity_client(call.addr.len >= 8 && remote.family == 2 ? remote.host : 0);
#endif
    if (call.addr.len < 8 || remote.family != 2 || !permitted_peer(remote.host)) {
#ifdef CLASSIC_MCP
        activity_denied(LogPeer);
#endif
        OTSndDisconnect(listener, &call);
        ++rejected;
        return;
    }
    int32_t err = 0;
    Endpoint peer = endpoint(&err);
    if (!peer || err || OTAccept(listener, peer, &call)) {
        OTSndDisconnect(listener, &call);
        if (peer)
            OTCloseProviderPriv(peer, &client);
        ++rejected;
        return;
    }
#ifdef KIT_HTTPS
    int status = OTSetNonBlocking(peer) ? 0 : https_serve(peer);
    if (status && !quitting)
        finish(peer);
#else
    int status = OTSetNonBlocking(peer) ? 0 : receive(peer);
#endif
    if (status == 200 || status == 202)
        ++accepted;
    else
        ++rejected;
#ifndef KIT_HTTPS
    if (status && !quitting) {
        char headers[320];
        int n = response_headers(&request, status, headers, sizeof headers);
        if (n && send_all(peer, headers, n) && send_all(peer, request.reply, strlen(request.reply)))
            finish(peer);
    }
    memset(&request, 0, sizeof request);
#endif
    OTCloseProviderPriv(peer, &client);
}
