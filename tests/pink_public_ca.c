/* QEMU-only trust check. Request no HTTP data. Deliberately FAIL the
   first untrusted handshake. Save a public root only when its DER SHA-256
   matches a fingerprint independently read from the guest's local UI. */
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <openssl/pem.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#if OPENSSL_VERSION_MAJOR >= 4
#define set_hostname SSL_set1_dnsname
#else
#define set_hostname SSL_set1_host
#endif
static const char *expected;
static int matched;
static int verify(int valid, X509_STORE_CTX *store) {
    X509 *cert = X509_STORE_CTX_get_current_cert(store);
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned length = 0;
    if (!valid && cert && X509_STORE_CTX_get_error_depth(store) == 1 && X509_check_ca(cert) > 0 &&
        X509_digest(cert, EVP_sha256(), digest, &length) && length == 32) {
        char hex[65];
        for (unsigned i = 0; i < length; i++)
            snprintf(hex + 2 * i, 3, "%02x", digest[i]);
        if (!strcmp(expected, hex))
            matched = PEM_write_X509(stdout, cert) == 1;
    }
    return 0;
}
int main(int argc, char **argv) {
    if (argc != 2 || strlen(argv[1]) != 64)
        return 2;
    expected = argv[1];
    alarm(12);
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
    if (!ctx)
        return 3;
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, verify);
    BIO *io = BIO_new_ssl_connect(ctx);
    SSL *ssl = NULL;
    if (!io || !BIO_get_ssl(io, &ssl) || !SSL_set_tlsext_host_name(ssl, "pink-mac.home.arpa") ||
        !set_hostname(ssl, "pink-mac.home.arpa") || !BIO_set_conn_hostname(io, "127.0.0.1:19862"))
        return 4;
    int failed = BIO_do_connect(io) <= 0;
    BIO_free_all(io);
    SSL_CTX_free(ctx);
    return failed && matched ? 0 : 1;
}
