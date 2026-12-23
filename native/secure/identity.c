/* Single-use QEMU provisioning. The app CD contains no credentials. The
   second, disposable CD is ejected before networking or any tool can run. */
#include "secure.h"
#include "identity.h"
#include <Multiverse.h>
#include <mbedtls/platform.h>
#include <mbedtls/platform_util.h>
#include <psa/crypto.h>
#include <psa/crypto_extra.h>
#include <string.h>

static mbedtls_pk_context key;
static mbedtls_x509_crt server, issuer;
static uint8_t seed[16384], pin[1024], der[1024];
static size_t remaining, pin_size;
static uint32_t epoch;
static int16_t volume;

/* Supply independent bytes from the host CSPRNG to PSA's DRBG. There is
   deliberately no fallback to a clock, pseudo-random Toolbox call or file. */
int mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags, size_t *bits, unsigned char *out,
                                 size_t n) {
    *bits = 0;
    if (flags)
        return PSA_ERROR_NOT_SUPPORTED;
    if (n > remaining)
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
    remaining -= n;
    memcpy(out, seed + remaining, n);
    mbedtls_platform_zeroize(seed + remaining, n);
    *bits = 8 * n;
    return PSA_SUCCESS;
}

/* Host supplies UTC at boot. The disposable VM always cold boots, and
   TickCount is monotonic within the short lifetime of this test. */
static mbedtls_time_t utc_now(mbedtls_time_t *out) {
    mbedtls_time_t now = epoch + TickCount() / 60u;
    if (out)
        *out = now;
    return now;
}
mbedtls_ms_time_t mbedtls_ms_time(void) {
    return (mbedtls_ms_time_t)TickCount() * 1000 / 60;
}
struct tm *mbedtls_platform_gmtime_r(const mbedtls_time_t *t, struct tm *out) {
    if (!t || !out || *t < 0 || *t > 2147483647L)
        return NULL;
    DateTimeRec d;
    SecondsToDate((uint32_t)*t + 2082844800u, &d);
    memset(out, 0, sizeof *out);
    out->tm_year = d.year - 1900;
    out->tm_mon = d.month - 1;
    out->tm_mday = d.day;
    out->tm_hour = d.hour;
    out->tm_min = d.minute;
    out->tm_sec = d.second;
    return out;
}
static OSErr locate(const char *name, FSSpec *spec) {
    Str255 path;
    path[0] = strlen(name);
    memcpy(path + 1, name, path[0]);
    return FSMakeFSSpec(0, 0, path, spec);
}
static size_t read_file(const char *name, uint8_t *data, size_t cap) {
    FSSpec spec;
    int16_t fd;
    if (locate(name, &spec) || (volume && volume != spec.vRefNum) || FSpOpenDF(&spec, fsRdPerm, &fd))
        return 0;
    volume = spec.vRefNum;
    int32_t len = 0, actual = 0;
    if (!GetEOF(fd, &len) && len > 0 && (size_t)len <= cap) {
        actual = len;
        if (FSRead(fd, &actual, data) || actual != len)
            actual = 0;
    }
    if (FSClose(fd))
        return 0;
    return actual;
}
static int cert_file(const char *name, mbedtls_x509_crt *cert) {
    size_t n = read_file(name, der, sizeof der);
    return n ? mbedtls_x509_crt_parse_der(cert, der, n) : -102;
}
bool pinned_client(const mbedtls_x509_crt *cert) {
    /* Public certificate bytes. The TLS stack already verified proof of
       possession, validity, usage and trust chain. Reject other CA leaves. */
    return cert && pin_size && cert->raw.len == pin_size && !memcmp(cert->raw.p, pin, pin_size);
}
bool keys_absent(void) {
    FSSpec check;
    return locate("Run Keys:Private", &check) == nsvErr;
}
int load_identity(void) {
    mbedtls_pk_init(&key);
    mbedtls_x509_crt_init(&issuer);
    mbedtls_x509_crt_init(&server);
    if (read_file("Run Keys:Epoch", der, 10) != 10)
        return -100;
    for (unsigned i = 0; i < 10; i++) {
        if (der[i] < '0' || der[i] > '9' || epoch > 214748363u)
            return -100;
        epoch = 10 * epoch + der[i] - '0';
    }
    if (epoch < 1700000000u || epoch > 2147300000u || TickCount() / 60u >= 86400u)
        return -100;
    mbedtls_platform_set_time(utc_now);
    remaining = read_file("Run Keys:Random", seed, sizeof seed);
    if (remaining != sizeof seed)
        return -101;
    int err = psa_crypto_init();
    if (err)
        return err;
    if ((err = cert_file("Run Keys:Issuer", &issuer)) || (err = cert_file("Run Keys:Server", &server)))
        return err;
    pin_size = read_file("Run Keys:Client", pin, sizeof pin);
    if (!pin_size)
        return -103;
    size_t n = read_file("Run Keys:Private", der, sizeof der);
    err = n ? mbedtls_pk_parse_key(&key, der, n, NULL, 0) : -104;
    mbedtls_platform_zeroize(der, sizeof der);
    if (err || (err = mbedtls_pk_check_pair(&server.pk, &key)))
        return err;
    /* Require actual removal. Never serve with the secret volume present. */
    if (!volume || Eject(NULL, volume))
        return -105;
    UnmountVol(NULL, volume);
    return keys_absent() ? 0 : -106;
}
int configure_identity(mbedtls_ssl_config *config) {
    mbedtls_ssl_conf_ca_chain(config, &issuer, NULL);
    return mbedtls_ssl_conf_own_cert(config, &server, &key);
}
void free_identity(void) {
    mbedtls_pk_free(&key);
    mbedtls_x509_crt_free(&server);
    mbedtls_x509_crt_free(&issuer);
    mbedtls_psa_crypto_free();
    mbedtls_platform_zeroize(der, sizeof der);
    mbedtls_platform_zeroize(pin, sizeof pin);
    mbedtls_platform_zeroize(seed, sizeof seed);
    remaining = pin_size = 0;
    epoch = 0;
    volume = 0;
}
