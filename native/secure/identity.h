#ifndef SECURE_IDENTITY_H
#define SECURE_IDENTITY_H
#include <stdbool.h>
#include <mbedtls/ssl.h>
int load_identity(void);
int configure_identity(mbedtls_ssl_config *config);
void free_identity(void);
#ifndef CLASSIC_MCP
bool keys_absent(void);
bool pinned_client(const mbedtls_x509_crt *cert);
#endif
#endif
