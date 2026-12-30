/* Host Open Transport fixture. Exercise the real start_listener path without
   opening any sockets or depending on a second service inside the guest. */
#include <assert.h>
#include <stdio.h>
#include "../native/transport.c"

Options options = {.port = 60443};
static int attempts, opens, mode;
static bool expect_asset;
static Interface current = {.address = 0x0a00020f, .mask = 0xffffff00};
static int tasks, queued;
static bool due;
bool modal_due(void) { return due; }
bool click_released(bool stopping) { return true; }
void https_drop(void) { assert(0 && "unexpected idle connection"); }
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
    assert(check_link(1180) == LinkChanged);
    mode = 0;
    current.mask = 0xffff0000;
    assert(!active_interface(&snapshot));
    current.mask = 0xffffff00;
    assert(check_link(1200) == LinkChanged); /* a confirmed mask change stays stopped */
    current.address++;
    assert(!address_current() && !active_interface(&snapshot));
    current.address--;
    stop_listener();
    assert(!active_interface(&snapshot) && !tasks);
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
    assert(start_listener() != 0 && attempts == 10);
    stop_listener();
    assert(!opens);
    puts("PASS bind refusal, wrong port/address, missing queue, zero, 65535, DHCP, non-private IP and modal task lifecycle");
}
