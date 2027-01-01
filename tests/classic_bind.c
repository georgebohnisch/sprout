/* Host Open Transport fixture. Exercise the real start_listener path without
   opening any sockets or depending on a second service inside the guest. */
#include <assert.h>
#include <stdio.h>
typedef struct { unsigned long high, low; } ProcessSerialNumber;
static int wakes;
static int GetCurrentProcess(ProcessSerialNumber *psn) { psn->low = 73; return 0; }
static int WakeUpProcess(ProcessSerialNumber *psn) { assert(psn->low == 73); ++wakes; return 0; }
#include "../native/transport.c"

static OTNotify callback;
static void *target;
static bool refuse;
static Endpoint watched_peer;
int32_t OTInstallNotifier(Endpoint ep, OTNotify fn, void *context) {
    assert(ep && context);
    if (ep != listener) {
        assert(!watched_peer && fn == callback && context == target);
        watched_peer = ep;
        return 0;
    }
    assert(!callback);
    if (refuse)
        return -1;
    callback = fn;
    target = context;
    return 0;
}
void OTRemoveNotifier(Endpoint ep) {
    assert(ep && callback);
    if (ep == watched_peer) {
        watched_peer = NULL;
        return;
    }
    assert(ep == listener && !watched_peer);
    callback = NULL;
    target = NULL;
}

Options options = {.port = 60443};
static int attempts, opens, mode;
static bool expect_asset;
static Interface current = {.address = 0x0a00020f, .mask = 0xffffff00};
static int tasks, queued;
static bool due;
bool modal_due(void) { return due; }
bool https_pending(void) { return false; }
bool click_released(bool stopping) { return true; }
void https_drop(void) { assert(idle_peer && idle_peer == watched_peer); }
static void (*tick)(void *);
void modal_poll(void *unused) {}
uint32_t OTCreateSystemTaskPriv(void (*fn)(void *), void *data, uint32_t context) {
    assert(fn == modal_poll && !data && context == 42);
    if (mode == 5)
        return 0;
    ++tasks;
    return 17;
}
uint32_t OTCreateTimerTask(void (*fn)(void *), void *data) {
    assert(!data && tasks == 1);
    if (mode == 6)
        return 0;
    tick = fn;
    ++tasks;
    return 18;
}
uint8_t OTScheduleSystemTask(uint32_t id) {
    assert(id == 17 && tasks == 2);
    ++queued;
    return true;
}
uint8_t OTScheduleTimerTask(uint32_t id, uint32_t ms) {
    assert(id == 18 && tasks == 2 && ms > 0);
    return mode != 7;
}
void OTDestroyTimerTask(uint32_t id) {
    assert(id == 18 && tasks == 2);
    --tasks;
}
int32_t OTDestroySystemTask(uint32_t id) {
    assert(id == 17 && tasks == 1);
    --tasks;
    return 0;
}
int32_t InitOpenTransportPriv(uint32_t n, Client *c) {
    c->context = 42;
    return 0;
}
void CloseOpenTransportPriv(Client *c) {}
void *OTCreateConfiguration(const char *s) { return &current; }
Endpoint OTOpenEndpointPriv(void *p, uint32_t a, void *b, int32_t *err, Client *c) {
    ++opens;
    return p;
}
int32_t OTCloseProviderPriv(Endpoint p, Client *c) { --opens; return 0; }
int32_t OTInetGetInterfaceInfo(Interface *i, int32_t index) { *i = current; return mode == 8 ? -1 : 0; }
void OTInetHostToString(uint32_t ip, char *s) { strcpy(s, "10.0.2.15"); }
int32_t OTSetNonBlocking(Endpoint p) { return 0; }
int32_t OTOptionManagement(Endpoint p, OTOptions *req, OTOptions *ret) {
    ret->options.len = sizeof(OTOption);
    memcpy(ret->options.data, req->options.data, sizeof(OTOption));
    ((OTOption *)ret->options.data)->status = ret->flags = 32;
    return 0;
}
int32_t OTBind(Endpoint p, OTBinding *req, OTBinding *ret) {
    if (!req && !ret) {
        assert(p == outgoing);
        return 0;
    }
    Inet *in = req->addr.data, *out = ret->addr.data;
    assert(in->port == options.port && in->host == current.address);
    ++attempts;
    *out = *in;
    ret->queue = 1;
    if (mode == 1) return -3157; /* provider refused the requested address */
    if (mode == 2) out->port = DefaultPort;
    if (mode == 3) out->host = 0;
    if (mode == 4) ret->queue = 0;
    return 0;
}
uint32_t OTInitDNSAddress(void *addr, const char *name) {
    assert(!strcmp(name, expect_asset ? "release-assets.githubusercontent.com:443" : "api.github.com:443"));
    return 19;
}
int32_t OTConnect(Endpoint p, OTCall *call, OTCall *reply) {
    assert(p == outgoing && call->addr.len == 19 && !reply);
    return kNoData;
}
int32_t OTLook(Endpoint p) { assert(p == outgoing); return mode; }
int32_t OTRcvConnect(Endpoint p, OTCall *reply) { assert(p == outgoing && !reply); return 0; }
int main(void) {
    for (mode = 1; mode <= 4; mode++) {
        assert(start_listener() != 0);
        stop_listener();
        assert(attempts == mode && !opens);
    }
    options.port = 0;
    assert(start_listener() != 0 && attempts == 4);
    stop_listener();
    mode = 0;
    options.port = 65535;
    assert(!start_listener() && attempts == 5 && address_current());
    Interface snapshot = {0};
    assert(active_interface(&snapshot) && snapshot.address == current.address &&
           snapshot.mask == current.mask);
    mode = 8;
    assert(check_link(10) == LinkUncertain && !address_current());
    mode = 0;
    assert(check_link(70) == LinkReady);
    mode = 8;
    assert(check_link(1000) == LinkUncertain && check_link(1179) == LinkUncertain);
    assert(check_link(1180) == LinkOffline);
    stop_listener();
    int problem = -1;
    assert(resume_listener(&problem) == LinkOffline && !problem && !opens && !tasks);
    mode = 0;
    uint32_t original = current.address;
    current.address = 0;
    assert(resume_listener(&problem) == LinkOffline && !problem && !opens && !tasks);
    current.address = original;
    assert(resume_listener(&problem) == LinkReady && !problem && opens == 1 && tasks == 2);
    assert(address_current());
    current.mask = 0xffff0000;
    assert(!active_interface(&snapshot));
    current.mask = 0xffffff00;
    assert(check_link(1200) == LinkChanged); /* a confirmed mask change stays stopped */
    current.address++;
    assert(!address_current() && !active_interface(&snapshot));
    current.address--;
    stop_listener();
    assert(!active_interface(&snapshot) && !tasks);
    assert(resume_listener(&problem) == LinkChanged && !opens);
    assert(!start_listener());
    mode = 8;
    assert(check_link(UINT32_MAX - 100) == LinkUncertain && check_link(79) == LinkOffline);
    stop_listener();
    mode = 0;
    current.address++;
    assert(resume_listener(&problem) == LinkChanged && !problem && !opens);
    current.address--;
    assert(resume_listener(&problem) == LinkChanged && !opens);
    assert(!start_listener());
    stop_listener();
    mode = 1;
    assert(resume_listener(&problem) == LinkChanged && problem == -3157 && !opens && !tasks);
    uint8_t mac[6] = {2, 0, 0, 0, 0, 1};
    current.hardware = mac;
    current.hardwareLength = sizeof mac;
    mode = 0;
    assert(!start_listener());
    stop_listener();
    mac[5]++;
    assert(resume_listener(&problem) == LinkChanged && !opens && !tasks);
    puts("PASS sustained outage, missing lease, exact rebind, changed address/mask/adapter and port in use");
    for (mode = 5; mode <= 7; ++mode) {
        assert(start_listener() == memFullErr);
        stop_listener();
        assert(!tasks && !opens);
    }
    mode = 0;
    assert(!start_listener() && tasks == 2);
    assert(check_link(2000) == LinkReady);
    current.address++;
    assert(check_link(2001) == LinkChanged);
    current.address--;
    assert(!address_current());
    tick(NULL);
    assert(queued == 0);
    due = true;
    tick(NULL);
    assert(queued == 1);
    stop_listener();
    tick(NULL);
    assert(!tasks && !opens && queued == 1);
    Endpoint web = NULL, other = NULL;
    assert(update_connect(&web, false) == 1 && opens == 1 && initialized && !listener);
    assert(update_connect(&other, false) < 0 && !other && opens == 1);
    assert(update_connected(web) == 1);
    mode = 2;
    assert(!update_connected(web));
    mode = 0;
    assert(!start_listener() && tasks == 2 && opens == 2);
    update_close(web);
    assert(initialized && !outgoing && address_current() && opens == 1);
    expect_asset = true;
    assert(update_connect(&web, true) == 1 && opens == 2);
    stop_listener();
    assert(initialized && !tasks && opens == 1 && !listener);
    mode = 16;
    assert(update_connected(web) < 0);
    update_close(web);
    assert(!initialized && !opens);
    puts("PASS fixed release destination, concurrent listener, pending connection, failure and independent shutdown");
    mode = 0;
    current.address = 0x08080808;
    int prior_attempts = attempts;
    assert(start_listener() != 0 && attempts == prior_attempts);
    stop_listener();
    assert(!opens);
    assert(!callback);
    current.address = 0x0a00020f;
    assert(!start_listener() && callback && listener_wait(false) == 30 && listener_wait(true) == 1);
    callback(target, 32, 0, NULL);
    assert(!wakes);
    callback(target, kListen, 0, NULL);
    callback(target, 4, 0, NULL);
    assert(wakes == 1 && !listener_wait(false));
    callback(target, 4, 0, NULL);
    assert(wakes == 2 && !listener_wait(true));
    callback(target, kOrderly, 0, NULL);
    assert(wakes == 3 && !listener_wait(false));
    int dummy;
    idle_peer = &dummy;
    ++opens;
    assert(listener_wait(false) == 10);
    peer_notified = !OTInstallNotifier(idle_peer, notify, &server_process);
    assert(peer_notified && listener_wait(false) == 30);
    callback(target, kDisconnect, 0, NULL);
    assert(wakes == 4);
    stop_listener();
    assert(!callback && !watched_peer && !peer_notified && !idle_peer && !opens);
    refuse = true;
    assert(!start_listener() && !callback && listener_wait(false) == 10 && listener_wait(true) == 1);
    stop_listener();
    assert(!opens);
    puts("PASS OT notification filtering, coalescing, shutdown and polling fallback");
    puts("PASS bind refusal, wrong port/address, missing queue, zero, 65535, DHCP, non-private IP and modal task lifecycle");
}
