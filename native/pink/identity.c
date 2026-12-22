#include "secure.h"
#include "identity.h"
#include "pink.h"
#include <monocypher.h>
#include <stdio.h>
#include <Multiverse.h>
#include <mbedtls/platform.h>
#include <mbedtls/platform_util.h>
#include <psa/crypto.h>
#include <psa/crypto_extra.h>
#include <string.h>

static mbedtls_pk_context key;
static mbedtls_x509_crt server, issuer;
static uint8_t seed[SeedBytes], pin[1024], envelope[MaxEnvelope];
uint8_t unlock_code[CodeBytes];
unsigned slots_left;
static bool cleared;
typedef struct {
    int32_t latitude, longitude;
    uint32_t gmt;
} Location;
extern pascal void ReadLocation(Location *);
static size_t remaining, pin_size;
static uint32_t epoch, base_ticks;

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

/* Local wall clock converted to UTC once, then monotonic for this run. */
static mbedtls_time_t utc_now(mbedtls_time_t *out) {
    mbedtls_time_t now = epoch + (uint32_t)(TickCount() - base_ticks) / 60u;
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

static size_t read_envelope(void) {
    ProcessSerialNumber psn;
    ProcessInfoRec info = {0};
    FSSpec app;
    Str255 name;
    info.processInfoLength = sizeof(info);
    info.processName = name;
    info.processAppSpec = &app;
    int err = GetCurrentProcess(&psn);
    if (!err)
        err = GetProcessInformation(&psn, &info);
    if (err)
        return 0;
    /* The startup disk is local. For other disks, check the file server
       address. Never import an identity directly from a share. */
    int16_t startup;
    int32_t systemDir;
    const int16_t systemDisk = -32768; /* kOnSystemDisk */
    if (FindFolder(systemDisk, kSystemFolderType, false, &startup, &systemDir) ||
        startup != app.vRefNum) {
        HParamBlockRec pb = {0};
        GetVolParmsInfoBuffer volume = {0};
        pb.ioParam.ioVRefNum = app.vRefNum;
        pb.ioParam.ioBuffer = (Ptr)&volume;
        pb.ioParam.ioReqCount = sizeof volume;
        err = PBHGetVolParmsSync(&pb);
        if (err)
            return 0;
        if (pb.ioParam.ioActCount < 14)
            return 0;
        if (volume.vMServerAdr)
            return 0;
    }

    FSSpec spec;
    int16_t fd;
    if (FSMakeFSSpec(app.vRefNum, app.parID, (Byte *)"\014MCP Identity", &spec) ||
        FSpOpenDF(&spec, fsRdPerm, &fd))
        return 0;
    int32_t len = 0, n = 0;
    if (!GetEOF(fd, &len) && len > 0 && (size_t)len <= sizeof envelope) {
        n = len;
        if (FSRead(fd, &n, envelope) || n != len)
            n = 0;
    }
    return FSClose(fd) ? 0 : (size_t)n;
}

/* The receipt is a bounded, append-only sequence. A partial/invalid record is
   fatal. Close, flush and re-open before handing any bytes to the DRBG. */
static bool read_tail(int16_t fd, const Enrollment *e, int32_t n) {
    uint8_t tag[ReceiptBytes], bytes[ReceiptBytes];
    receipt(e, n / ReceiptBytes, tag);
    int32_t count = ReceiptBytes;
    return n >= ReceiptBytes && !(n % ReceiptBytes) && n <= Slots * ReceiptBytes &&
           !SetFPos(fd, fsFromStart, n - ReceiptBytes) && !FSRead(fd, &count, bytes) &&
           count == ReceiptBytes && !crypto_verify16(tag, bytes);
}
static int reserve(const Enrollment *e) {
    int16_t v, fd;
    int32_t dir;
    if (FindFolder(-32768, kPreferencesFolderType, true, &v, &dir))
        return NoState;
    FSSpec spec;
    Str31 name;
    name[0] = 24;
    memcpy(name + 1, "MCP TLS ", 8);
    for (unsigned i = 0; i < 8; i++)
        snprintf((char *)name + 9 + 2 * i, 3, "%02x", e->id[i]);
    OSErr err = FSMakeFSSpec(v, dir, name, &spec);
    bool first = err == fnfErr;
    if (first)
        err = FSpCreate(&spec, 'McPk', 'pref', 0);
    if (err || FSpOpenDF(&spec, fsRdWrPerm, &fd))
        return NoState;
    int32_t n = 0, count = ReceiptBytes;
    int status = NoState;
    if (!GetEOF(fd, &n) && (first ? n == 0 : read_tail(fd, e, n))) {
        if (n == Slots * ReceiptBytes)
            status = Exhausted;
        else {
            uint8_t tag[ReceiptBytes];
            receipt(e, n / ReceiptBytes + 1, tag);
            if (!SetFPos(fd, fsFromStart, n) && !FSWrite(fd, &count, tag) && count == ReceiptBytes)
                status = 0;
        }
    }
    if (FSClose(fd))
        return NoState;
    if (status)
        return status;
    if (FlushVol(NULL, v) || FSpOpenDF(&spec, fsRdPerm, &fd))
        return NoState;
    int32_t actual = 0;
    bool committed = !GetEOF(fd, &actual) && actual == n + ReceiptBytes && read_tail(fd, e, actual);
    if (FSClose(fd) || !committed)
        return NoState;
    unsigned slot = n / ReceiptBytes;
    slots_left = Slots - slot - 1;
    launch_seed(e, slot, epoch, TickCount(), seed);
    remaining = sizeof seed;
    return 0;
}
bool pinned_client(const mbedtls_x509_crt *cert) {
    /* Public certificate bytes. The TLS stack already verified proof of
       possession, validity, usage and trust chain. Reject other CA leaves. */
    return cert && pin_size && cert->raw.len == pin_size && !memcmp(cert->raw.p, pin, pin_size);
}

bool keys_absent(void) {
    /* No plaintext provisioning medium exists in this profile. */
    return cleared;
}
static int activate(const Enrollment *e) {
    uint32_t local = 0;
    Location loc = {0};
    ReadLocation(&loc);
    /* The low signed 24 bits are seconds east of Greenwich, including DST. */
    int32_t offset = (int32_t)(loc.gmt << 8) >> 8;
    if (ReadDateTime(&local) || offset < -14 * 3600 || offset > 14 * 3600)
        return BadClock;
    int64_t unix_now = (int64_t)local - 2082844800LL - offset;
    if (unix_now < 1700000000LL || unix_now > 2147300000LL)
        return BadClock;
    epoch = (uint32_t)unix_now;
    base_ticks = TickCount();
    mbedtls_platform_set_time(utc_now);
    int err = reserve(e);
    if (err)
        return err;
    if ((err = psa_crypto_init()) ||
        (err = mbedtls_x509_crt_parse_der(&issuer, e->der[0], e->len[0])) ||
        (err = mbedtls_x509_crt_parse_der(&server, e->der[1], e->len[1])) ||
        (err = mbedtls_pk_parse_key(&key, e->der[3], e->len[3], NULL, 0)) ||
        (err = mbedtls_pk_check_pair(&server.pk, &key)))
        return err;
    uint32_t flags = 0;
    if (mbedtls_x509_crt_verify(&server, &issuer, NULL, PINK_NAME, &flags, NULL, NULL) || flags)
        return BadChain;
    pin_size = e->len[2];
    memcpy(pin, e->der[2], pin_size);
    return 0;
}
int load_identity(void) {
    cleared = false;
    mbedtls_pk_init(&key);
    mbedtls_x509_crt_init(&issuer);
    mbedtls_x509_crt_init(&server);
    Enrollment e;
    size_t n = read_envelope();
    bool valid = open_enrollment(&e, envelope, n, unlock_code);
    crypto_wipe(unlock_code, sizeof unlock_code);
    int err = valid ? activate(&e) : n ? BadCode : NoFile;
    crypto_wipe(envelope, sizeof envelope);
    crypto_wipe(&e, sizeof e);
    cleared = !err;
    return err;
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
    cleared = false;
    mbedtls_platform_zeroize(pin, sizeof pin);
    mbedtls_platform_zeroize(seed, sizeof seed);
    remaining = pin_size = 0;
    epoch = 0;
    base_ticks = 0;
}
