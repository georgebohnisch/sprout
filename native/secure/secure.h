#ifndef SECURE_MAC_H
#define SECURE_MAC_H
#if !defined(KIT_HTTPS) || defined(KIT_OFFLINE)
#error "HTTPS and offline tests require separate executables"
#endif
#include "../lab.h"
#include "kit.h"
#include "yyjson.h"
int secure_setup(void);
void secure_teardown(void);
bool secure_session(void);
bool remote_consent(void);
int https_serve(void *peer);
#ifndef CLASSIC_MCP
extern int last_tls_error;
#endif
int secure_dispatch(yyjson_val *root, const char *id, bool modern);
bool kit_secure_parsed(yyjson_val *root, const char *id, bool modern, Output *sink);
#endif
