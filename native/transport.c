#include "lab.h"
#include "inet.h"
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
    uint32_t context, reserved, *words[3], pad[3];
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


#ifdef CLASSIC_MCP
#ifndef KIT_HTTPS
#error Sprout requires the full MCP transport build
#endif
static uint32_t bound_address, bound_mask, client_ip;
static bool changed, uncertain;
static uint8_t bound_hardware[6];
static bool have_hardware;
static uint32_t unavailable_since;
uint32_t peer_address(void) { return client_ip; }
static char ip[32];
const char *bound_ip(void) {
    return ip;
}
bool address_current(void) {
    Interface now = {0};
    return active_interface(&now);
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
static Endpoint outgoing;
#ifdef CLASSIC_MCP
static bool has_hardware(const Interface *iface) {
    return iface->hardwareLength == 6 && iface->hardware && !(iface->hardware[0] & 1) &&
           memcmp(iface->hardware, "\0\0\0\0\0\0", 6);
}
/* A missing DHCP lease is not evidence of a different network. Any
   confirmed change revokes the original local Start, even if later undone. */
static bool same_binding(const Interface *now) {
    bool hardware = has_hardware(now);
    if ((now->address && now->address != bound_address) || (now->mask && now->mask != bound_mask) ||
        (have_hardware && hardware && memcmp(bound_hardware, now->hardware, sizeof bound_hardware)))
        changed = true;
    return !changed && now->address && now->mask && (!have_hardware || hardware);
}
bool active_interface(Interface *now) {
    if (!initialized || !listener || !bound_address || changed || OTInetGetInterfaceInfo(now, -1))
        return false;
    return same_binding(now);
}
/* Suspend dispatch immediately. After three seconds close the listener
   and all peers, but keep the original binding for a local retry. */
enum LinkState check_link(uint32_t now) {
    if (address_current()) {
        uncertain = false;
        return LinkReady;
    }
    if (!uncertain) {
        uncertain = true;
        unavailable_since = now;
    }
    if (changed)
        return LinkChanged;
    return (uint32_t)(now - unavailable_since) >= 180 ? LinkOffline : LinkUncertain;
}
#endif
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

#ifdef CLASSIC_MCP
extern uint32_t OTCreateSystemTaskPriv(void (*)(void *), void *, uint32_t);
extern uint32_t OTCreateTimerTask(void (*)(void *), void *);
extern void OTDestroyTimerTask(uint32_t);
extern int32_t OTDestroySystemTask(uint32_t);
extern uint8_t OTScheduleSystemTask(uint32_t);
extern uint8_t OTScheduleTimerTask(uint32_t, uint32_t);
static volatile uint32_t timer, task;
static Endpoint idle_peer;
typedef void (*OTNotify)(void *, uint32_t, int32_t, void *);
extern int32_t OTInstallNotifier(Endpoint, OTNotify, void *);
extern void OTRemoveNotifier(Endpoint);
static ProcessSerialNumber server_process;
static bool listener_notified, peer_notified;
static volatile bool wake_pending;

/* Interrupt context. Leave all OT reads, Toolbox events and MCP dispatch to
   the existing service loop. Coalesce bursts until the next wait. */
static void notify(void *context, uint32_t event, int32_t result, void *cookie) {
    enum { kData = 4 };
    (void)result;
    (void)cookie;
    if (!wake_pending && (event == kListen || event == kData || event == kDisconnect || event == kOrderly)) {
        wake_pending = true;
        WakeUpProcess((ProcessSerialNumber *)context);
    }
}

int listener_wait(bool recent) {
    if (wake_pending) {
        wake_pending = false;
        return 0;
    }
    if (recent || https_pending())
        return 1;
    /* Retain periodic housekeeping, with the original polling interval
       whenever either endpoint lacks a working notifier. */
    return listener_notified && (!idle_peer || peer_notified) ? 30 : 10;
}

static void close_peer(Endpoint peer) {
    if (peer_notified)
        OTRemoveNotifier(peer);
    peer_notified = false;
    OTCloseProviderPriv(peer, &client);
}

/* A deferred timer may only request task time. The actual listener,
   TLS, QuickDraw and journal calls all stay at system task level. */
static void wake(void *unused) {
    (void)unused;
    if (task && modal_due())
        OTScheduleSystemTask(task);
    if (timer)
        OTScheduleTimerTask(timer, 75);
}
#endif
void stop_listener(void) {
#ifdef CLASSIC_MCP
    uint32_t old_timer = timer, old_task = task;
    timer = task = 0;
    if (old_timer)
        OTDestroyTimerTask(old_timer);
    if (old_task)
        OTDestroySystemTask(old_task);
    click_released(true);
    if (idle_peer) {
        https_drop();
        close_peer(idle_peer);
        idle_peer = NULL;
    }
    if (listener_notified)
        OTRemoveNotifier(listener);
    listener_notified = wake_pending = false;
#endif
    if (listener)
        OTCloseProviderPriv(listener, &client);
    listener = NULL;
    if (initialized && !outgoing) {
        CloseOpenTransportPriv(&client);
        initialized = false;
    }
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
#include "classic/updates.h"
extern uint32_t OTInitDNSAddress(void *, const char *);
extern int32_t OTConnect(Endpoint, OTCall *, OTCall *);
extern int32_t OTRcvConnect(Endpoint, OTCall *);

/* Open Transport accepts a host:port DNS address on a nonblocking endpoint.
   The listener and the update client share OT registration, never sockets. */
void update_close(void *ep) {
    if (ep && ep == outgoing) {
        OTCloseProviderPriv(outgoing, &client);
        outgoing = NULL;
    }
    if (initialized && !listener && !outgoing) {
        CloseOpenTransportPriv(&client);
        initialized = false;
    }
}

int update_connect(void **socket, bool asset) {
    if (outgoing)
        return -1;
    int32_t err = initialized ? 0 : start_transport();
    if (err)
        return err;
    *socket = outgoing = endpoint(&err);
    if (err || !outgoing)
        return err ? err : -1;
    if ((err = OTSetNonBlocking(outgoing)) || (err = OTBind(outgoing, NULL, NULL)))
        return err;
    OTCall call = {0};
    uint32_t dns[66];
    call.addr.data = dns;
#ifdef SPROUT_UPDATE_LAB
    call.addr.len = OTInitDNSAddress(dns, asset ? "10.0.2.101:443" : "10.0.2.100:443");
#else
    call.addr.len = OTInitDNSAddress(dns, asset ? ASSET_HOST ":443" : RELEASE_HOST ":443");
#endif
    err = OTConnect(outgoing, &call, NULL);
    return err == kNoData ? 1 : err;
}

int update_connected(void *ep) {
    int32_t event = OTLook(ep);
    if (!event)
        return 1;
    enum { ConnectEvent = 2 };
    return event == ConnectEvent ? OTRcvConnect(ep, NULL) : -1;
}
/* Only the first launch needs a stable machine identifier. Copy the
   borrowed address before closing the temporary Open Transport client. */
bool local_hardware(uint8_t address[6]) {
    bool temporary = !initialized;
    if (temporary && start_transport())
        return false;
    Interface iface = {0};
    bool ok = !OTInetGetInterfaceInfo(&iface, -1) && has_hardware(&iface);
    if (ok)
        memcpy(address, iface.hardware, 6);
    if (temporary)
        stop_listener();
    return ok;
}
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
static int open_listener(bool resume) {
    if (listener || (initialized && !outgoing))
        return -3;
    int32_t err = initialized ? 0 : start_transport();
    if (err)
        return err;
    listener = endpoint(&err);
    if (err || !listener)
        return err ? err : -1;
    Interface iface = {0};
    if (OTInetGetInterfaceInfo(&iface, -1))
        return -2;
#ifdef CLASSIC_MCP
    /* Compare the exact values passed to OTBind, not a previous probe. */
    if ((resume && !same_binding(&iface)) || !private_interface(iface.address, iface.mask))
        return -2;
    changed = uncertain = false;
    bound_mask = iface.mask;
    bound_address = iface.address;
    have_hardware = has_hardware(&iface);
    if (have_hardware)
        memcpy(bound_hardware, iface.hardware, sizeof bound_hardware);
    OTInetHostToString(bound_address, ip);
#else
    (void)resume;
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
    err = OTSetNonBlocking(listener);
#ifdef CLASSIC_MCP
    if (!err) {
        /* The classic OpenTransportAppPPC glue passes the first word
           of the client record to this particular entry point. */
        task = OTCreateSystemTaskPriv(modal_poll, NULL, client.context);
        if (task)
            timer = OTCreateTimerTask(wake, NULL);
        if (!timer || !OTScheduleTimerTask(timer, 75))
            return memFullErr;
        listener_notified = !GetCurrentProcess(&server_process) &&
                            !OTInstallNotifier(listener, notify, &server_process);
    }
#endif
    return err;
}

int start_listener(void) {
    return open_listener(false);
}
#ifdef CLASSIC_MCP
enum LinkState resume_listener(int *problem) {
    *problem = 0;
    if (changed || !bound_address || listener)
        return LinkChanged;
    int err = open_listener(true);
    if (!err)
        return LinkReady;
    stop_listener();
    if (err == -2)
        return changed ? LinkChanged : LinkOffline;
    *problem = err;
    return LinkChanged; /* a bind failure requires local attention */
}
#endif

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
#ifdef CLASSIC_MCP
        if (modal_service && (uint32_t)(TickCount() - start) >= 3)
            break;
        idle_pump(1);
#else
        pump(1);
#endif
    }
}

#ifdef CLASSIC_MCP
static void exchange_peer(Endpoint peer) {
    int status = https_serve(peer);
    if (https_pending()) {
        idle_peer = peer;
        return;
    }
    if (status == 200 || status == 202)
        ++accepted;
    else if (status >= 0)
        ++rejected;
    if (https_idle()) {
        idle_peer = peer;
        return;
    }
    if (status && !quitting)
        finish(peer);
    close_peer(peer);
}
#endif

void serve_once(void) {
#ifdef CLASSIC_MCP
    if (!click_released(false))
        return;
    if (idle_peer) {
        /* Finish an action on its original socket before considering
           queued data, idle expiry or a competing connection. */
        Endpoint peer = idle_peer;
        bool data = https_pending() || OTLook(peer) || https_buffered();
        if (!data && !https_expired() && OTLook(listener) != kListen)
            return;
        idle_peer = NULL;
        if (data) {
            exchange_peer(peer);
            return;
        }
        https_drop();
        finish(peer);
        close_peer(peer);
        /* finish() yields. Stop or a network change cancels the handoff. */
        if (!remote_consent())
            return;
    }
#endif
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
#ifdef CLASSIC_MCP
    client_ip = remote.host;
    if (OTSetNonBlocking(peer)) {
        ++rejected;
        OTCloseProviderPriv(peer, &client);
    } else {
        peer_notified = listener_notified && !OTInstallNotifier(peer, notify, &server_process);
        exchange_peer(peer);
    }
#else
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
#endif
}
