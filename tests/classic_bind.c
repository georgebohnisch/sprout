/* Host Open Transport fixture. Exercise the real start_listener path without
   opening any sockets or depending on a second service inside the guest. */
#include <assert.h>
#include <stdio.h>
#include "../native/transport.c"

Options options = {.port = 60443};
static int attempts, opens, mode;
static Interface current = {.address = 0x0a00020f, .mask = 0xffffff00};
int32_t InitOpenTransportPriv(uint32_t n, Client *c) { return 0; }
void CloseOpenTransportPriv(Client *c) {}
void *OTCreateConfiguration(const char *s) { return &current; }
Endpoint OTOpenEndpointPriv(void *p, uint32_t a, void *b, int32_t *err, Client *c) {
    ++opens;
    return p;
}
int32_t OTCloseProviderPriv(Endpoint p, Client *c) { --opens; return 0; }
int32_t OTInetGetInterfaceInfo(Interface *i, int32_t index) { *i = current; return 0; }
void OTInetHostToString(uint32_t ip, char *s) { strcpy(s, "10.0.2.15"); }
int32_t OTSetNonBlocking(Endpoint p) { return 0; }
int32_t OTOptionManagement(Endpoint p, OTOptions *req, OTOptions *ret) {
    ret->options.len = sizeof(OTOption);
    memcpy(ret->options.data, req->options.data, sizeof(OTOption));
    ((OTOption *)ret->options.data)->status = ret->flags = 32;
    return 0;
}
int32_t OTBind(Endpoint p, OTBinding *req, OTBinding *ret) {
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
int main(void) {
    for (mode = 1; mode <= 4; mode++) {
        assert(start_listener() != 0);
        stop_listener();
        assert(attempts == mode && !opens);
    }
    options.port = 0;
    assert(start_listener() != 0 && attempts == 4);
    stop_listener();
    options.port = 65535;
    assert(!start_listener() && attempts == 5 && address_current());
    Interface snapshot = {0};
    assert(active_interface(&snapshot) && snapshot.address == current.address &&
           snapshot.mask == current.mask);
    current.mask = 0xffff0000;
    assert(!active_interface(&snapshot));
    current.mask = 0xffffff00;
    current.address++;
    assert(!address_current() && !active_interface(&snapshot));
    current.address--;
    stop_listener();
    assert(!active_interface(&snapshot));
    current.address = 0x08080808;
    assert(start_listener() != 0 && attempts == 5);
    stop_listener();
    assert(!opens);
    puts("PASS bind refusal, wrong port/address, missing queue, zero, 65535, DHCP and non-private IP");
}
