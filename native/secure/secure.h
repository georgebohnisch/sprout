#ifndef SECURE_MAC_H
#define SECURE_MAC_H
#if !defined(KIT_HTTPS) || defined(KIT_OFFLINE)
#error "HTTPS and offline tests require separate executables"
#endif
#include "../lab.h"
#include "kit.h"
#include "yyjson.h"
int secure_setup(void);
int send_transport(void *peer, const unsigned char *p, size_t len);
int recv_transport(void *peer, unsigned char *p, size_t len);
void secure_teardown(void);
bool secure_session(void);
bool remote_consent(void);
int https_serve(void *peer);
#ifdef CLASSIC_MCP
bool https_idle(void);
bool https_pending(void);
bool kit_observe(Output *out, bool blocked);
bool https_buffered(void);
bool https_expired(void);
void https_drop(void);
#endif
#ifndef CLASSIC_MCP
extern int last_tls_error;
#endif
int secure_dispatch(yyjson_val *root, const char *id, bool modern);
bool kit_secure_parsed(yyjson_val *root, const char *id, bool modern, Output *sink);
#endif
