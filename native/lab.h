#ifndef NATIVE_LAB_H
#define NATIVE_LAB_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Deliberately a different program, port and vocabulary from the paired agent. */
#ifdef KIT_HTTPS
#ifdef CLASSIC_MCP
#include "classic/activity.h"
#include "classic/classic.h"
/* Installed certificates and DNS mappings depend on this machine name. */
#define CLASSIC_HOST "pink-mac.home.arpa"
const char *bound_ip(void);
int classic_authorize(const char *auth);
bool address_current(void);
uint32_t peer_address(void);
enum LinkState { LinkReady, LinkUncertain, LinkChanged };
enum LinkState check_link(uint32_t now);
#else
#define LAB_AUTHORITY "127.0.0.1:19862"
#endif
enum { LabPort = 19862, HeaderLimit = 4096, BodyLimit = 49152, ResponseLimit = 2048 };
#else
#define LAB_AUTHORITY "127.0.0.1:19861"
enum { LabPort = 19861, HeaderLimit = 4096, BodyLimit = 4096, ResponseLimit = 2048, TicketBytes = 64 };
#endif
#define LAB_VERSION "2025-11-25"
#define STATELESS_VERSION "2026-07-28"

/* Received bytes may be split at any boundary. Input includes yyjson padding. */
typedef struct {
    char input[HeaderLimit + BodyLimit + 4];
    char reply[ResponseLimit];
    size_t used, head, length, scan;
    const char *version, *method, *name;
    bool modern;
#ifdef KIT_HTTPS
    bool reuse;
#endif
} Exchange;

typedef struct {
    unsigned major, minor, patch;
    unsigned long ticks, ram_kib;
} About;

/* The only guest data source available to the request handler. */
About guest_about(void);
int handle_http(Exchange *x, const char *ticket);
int handle_rpc(Exchange *x);
int response_headers(const Exchange *x, int status, char *buf, size_t size);

int start_listener(void);
void serve_once(void);
void stop_listener(void);
void pump(int ticks);
extern bool quitting;
extern unsigned long accepted, rejected;
#endif
