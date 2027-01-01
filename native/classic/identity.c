#include "secure.h"
#include "identity.h"
#include "profile.h"
#include <zlib.h>
#include "updates.h"
#include <monocypher.h>
#include <stdio.h>
#include <mbedtls/pem.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/oid.h>
#include <Multiverse.h>
#include <mbedtls/platform.h>
#include <mbedtls/platform_util.h>
#include <psa/crypto.h>
#include <psa/crypto_extra.h>
#include <string.h>

static mbedtls_pk_context key;
static mbedtls_x509_crt server, issuer;
static uint8_t seed[SeedBytes];
Options options;
char fingerprint[65], certificate_end[16];
static bool cleared;
typedef struct {
    int32_t latitude, longitude;
    uint32_t gmt;
} Location;
extern pascal void ReadLocation(Location *);
static size_t remaining;
static uint32_t epoch, base_ticks;

/* Supply only the checked collector output or its persisted successor. */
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

static Profile profile, scratchProfile;
static int16_t volume;
static int32_t folder;
static FSSpec file;
static bool existing;
static const uint8_t filename[] = "\016MCP TLS Server";
static const char hex[] = "0123456789abcdef";

static void encode(const uint8_t *p, int n, char *s) {
    while (n--) {
        *s++ = hex[*p >> 4];
        *s++ = hex[*p++ & 15];
    }
    *s = 0;
}
static int load_bytes(FSSpec *path, Profile *out) {
    FInfo info;
    if (FSpGetFInfo(path, &info) || info.fdType != 'PMcf' || info.fdCreator != 'McPk' ||
        (info.fdFlags & 0x8000))
        return NoState;
    int16_t fd;
    if (FSpOpenDF(path, fsRdPerm, &fd))
        return NoState;
    int32_t n = 0;
    bool ok = !GetEOF(fd, &n) && (n == sizeof *out || n == LegacyBytes);
    int32_t length = n;
    ok = ok && !FSRead(fd, &n, out) && n == length;
    return FSClose(fd) || !ok || !check_profile(out, length) ? NoState : 0;
}

bool stored_keys(void) {
    return profile.keyLen != 0;
}

int load_options(void) {
    if (FindFolder(-32768, kPreferencesFolderType, true, &volume, &folder))
        return NoState;
    int e = FSMakeFSSpec(volume, folder, filename, &file);
    /* Losing an existing profile while reloading a cancelled draft must
       never be interpreted as a fresh HTTP installation. */
    if (existing && e)
        return NoState;
    existing = !e;
    crypto_wipe(&profile, sizeof profile);
    crypto_wipe(&options, sizeof options);
    if (e == fnfErr) {
        uint8_t hardware[6];
        if (local_hardware(hardware))
            snprintf(options.hostname, sizeof options.hostname, "sprout-%08lx.home.arpa",
                     (unsigned long)crc32(0, hardware, sizeof hardware));
        options.port = DefaultPort;
        return 0; /* only a new installation gets the factory defaults */
    }
    if (e || load_bytes(&file, &profile))
        return NoState;
    if (!decode_options(&options, profile.version, profile.transport, profile.auth, profile.token,
                        stored_keys()))
        return NoState;
    memcpy(options.hostname, profile.hostname, sizeof options.hostname);
    return 0;
}
static int write_bytes(FSSpec *dest, void *bytes, int32_t length) {
    int16_t fd;
    if (FSpOpenDF(dest, fsWrPerm, &fd))
        return NoState;
    int32_t n = length;
    bool ok = !FSWrite(fd, &n, bytes) && n == length && !SetEOF(fd, n);
    return FSClose(fd) || !ok || FlushVol(NULL, dest->vRefNum) ? NoState : 0;
}
/* load_bytes verifies the stored checksum, then normalizes the host name.
   Compare every decoded field, excluding the format-specific checksum. */
static bool matches_profile(FSSpec *path) {
    return !load_bytes(path, &scratchProfile) &&
           !memcmp(&profile, &scratchProfile, offsetof(Profile, checksum));
}
static int persist(void) {
    FSSpec temp = file;
    int err = dupFNErr;
    for (int i = 0; err == dupFNErr && i < 8; i++) {
        char name[32];
        temp.name[0] =
            snprintf(name, sizeof name, "MCP TLS New %08lx-%d", (unsigned long)TickCount(), i);
        memcpy(temp.name + 1, name, temp.name[0]);
        err = FSpCreate(&temp, 'McPk', 'PMcf', 0);
    }
    if (err)
        return NoState;
    size_t bytes = encode_profile(&scratchProfile, &profile);
    err = write_bytes(&temp, &scratchProfile, bytes);
    if (!err && !matches_profile(&temp))
        err = NoState;
    if (!err && existing) {
        if (load_bytes(&file, &scratchProfile))
            err = NoState;
        else
            err = FSpExchangeFiles(&file, &temp);
    } else if (!err)
        err = FSpRename(&temp, filename);
    if (existing || err)
        FSpDelete(&temp);
    if (!err && (FlushVol(NULL, volume) || !matches_profile(&file)))
        err = NoState;
    crypto_wipe(&scratchProfile, sizeof scratchProfile);
    existing = true;
    return err;
}
int save_options(const Options *next) {
    if (!valid_options(next) || (next->https && !has_certificate()) || remote_consent())
        return NoState;
    if (stored_keys() && memcmp(next->hostname, profile.hostname, sizeof profile.hostname))
        return NoState; /* Never save a name that differs from the certificate. */
    memcpy(profile.hostname, next->hostname, sizeof profile.hostname);
    profile.version = profile_version(next->port, next->autoStart);
    profile.transport = next->https ? 'S' : 'H';
    profile.auth = next->bearer ? 'B' : 'N';
    memcpy(profile.token, next->token, TokenChars);
    int e = persist();
    if (e) {
        cleared = false;
        return e;
    }
    clear_failures();
    options = *next;
    return 0;
}
int generate_token(char *token) {
    if (!has_certificate())
        return NoState;
    uint8_t raw[16];
    int err = psa_generate_random(raw, sizeof raw);
    if (!err)
        encode(raw, sizeof raw, token);
    crypto_wipe(raw, sizeof raw);
    return err;
}
int export_ca(void) {
    int16_t disk;
    int32_t desktop;
    FSSpec dest;
    if (!cleared || FindFolder(-32768, kDesktopFolderType, true, &disk, &desktop))
        return NoState;
    int e = FSMakeFSSpec(disk, desktop, (Byte *)"\012Sprout.pem", &dest);
    if (e != fnfErr)
        return e ? e : dupFNErr;
    unsigned char pem[1300];
    size_t n = 0;
    e = mbedtls_pem_write_buffer("-----BEGIN CERTIFICATE-----\n", "-----END CERTIFICATE-----\n",
                                 profile.root, profile.rootLen, pem, sizeof pem, &n);
    if (e || !n)
        return NoState;
    e = FSpCreate(&dest, 'McPk', 'TEXT', 0);
    if (!e)
        e = write_bytes(&dest, pem, n - 1);
    return e;
}

static int new_key(mbedtls_pk_context *ctx) {
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    mbedtls_svc_key_id_t id = 0;
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attr, 256);
    psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_EXPORT);
    int err = psa_generate_key(&attr, &id);
    psa_reset_key_attributes(&attr);
    if (!err) {
        err = mbedtls_pk_copy_from_psa(id, ctx);
        psa_destroy_key(id);
    }
    return err;
}
static void date_string(uint32_t t, char *s) {
    DateTimeRec d;
    SecondsToDate(t + 2082844800u, &d);
    snprintf(s, 16, "%04u%02u%02u000000", (unsigned)d.year, (unsigned)d.month, (unsigned)d.day);
}
static int certificate(mbedtls_pk_context *root, bool ca, uint8_t *out, uint16_t *len) {
    mbedtls_x509write_cert w;
    mbedtls_x509write_crt_init(&w);
    mbedtls_x509write_crt_set_md_alg(&w, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_issuer_key(&w, root);
    mbedtls_x509write_crt_set_subject_key(&w, ca ? root : &key);
    uint8_t serial[16];
    int e = psa_generate_random(serial, sizeof serial);
    if (!e) {
        serial[0] = (serial[0] & 0x3f) | 0x40;
        e = mbedtls_x509write_crt_set_serial_raw(&w, serial, sizeof serial);
    }
    const char *issuerName = "CN=Sprout Local CA";
    char from[16], until[16];
    date_string(epoch - 86400, from);
    date_string(epoch + 365u * 86400, until);
    if (!e)
        e = mbedtls_x509write_crt_set_issuer_name(&w, issuerName);
    char subject[HostChars + 4];
    snprintf(subject, sizeof subject, "CN=%s", profile.hostname);
    if (!e)
        e = mbedtls_x509write_crt_set_subject_name(&w, ca ? issuerName : subject);
    if (!e)
        e = mbedtls_x509write_crt_set_validity(&w, from, until);
    if (!e)
        e = mbedtls_x509write_crt_set_basic_constraints(&w, ca, ca ? 0 : -1);
    if (!e)
        e = mbedtls_x509write_crt_set_key_usage(&w, ca ? MBEDTLS_X509_KU_KEY_CERT_SIGN
                                                       : MBEDTLS_X509_KU_DIGITAL_SIGNATURE);
    if (!e && !ca) {
        /* DER GeneralNames containing one dNSName. The address can change. */
        size_t n = strlen(profile.hostname);
        uint8_t dns[4 + HostChars] = {0x30, (uint8_t)(n + 2), 0x82, (uint8_t)n};
        memcpy(dns + 4, profile.hostname, n);
        e = mbedtls_x509write_crt_set_extension(&w, MBEDTLS_OID_SUBJECT_ALT_NAME,
                                                MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME), 0, dns,
                                                n + 4);
    }
    if (!e) {
        int n = mbedtls_x509write_crt_der(&w, out, 768);
        if (n <= 0)
            e = n ? n : BadChain;
        else {
            memmove(out, out + 768 - n, n);
            *len = n;
        }
    }
    mbedtls_x509write_crt_free(&w);
    return e;
}
static int issue(void) {
    /* A Mac first launched without an Ethernet address still gets its own
       persistent name. Never regenerate it on DHCP changes or key renewal. */
    if (!options.hostname[0]) {
        uint8_t id[4];
        int err = psa_generate_random(id, sizeof id);
        if (err)
            return err;
        char suffix[9];
        encode(id, sizeof id, suffix);
        snprintf(options.hostname, sizeof options.hostname, "sprout-%s.home.arpa", suffix);
    }
    if (!parse_hostname(profile.hostname, options.hostname, strlen(options.hostname)))
        return NoState;
    mbedtls_pk_context ca;
    mbedtls_pk_init(&ca);
    int e = new_key(&ca);
    if (!e)
        e = new_key(&key);
    if (!e)
        e = certificate(&ca, true, profile.root, &profile.rootLen);
    if (!e)
        e = certificate(&ca, false, profile.cert, &profile.certLen);
    mbedtls_pk_free(&ca);
    if (!e) {
        int n = mbedtls_pk_write_key_der(&key, profile.secret, sizeof profile.secret);
        if (n <= 0)
            return n ? n : BadChain;
        profile.keyLen = n;
        memmove(profile.secret, profile.secret + sizeof profile.secret - n, n);
        crypto_wipe(profile.secret + n, sizeof profile.secret - n);
    }
    return e;
}

static int seed_crypto(bool reuse) {
    uint32_t local = 0;
    Location loc = {0};
    ReadLocation(&loc);
    int32_t offset = (int32_t)(loc.gmt << 8) >> 8;
    if (ReadDateTime(&local) || offset < -14 * 3600 || offset > 14 * 3600)
        return BadClock;
    int64_t now = (int64_t)local - 2082844800LL - offset;
    if (now < 1700000000LL || now > 2115000000LL)
        return BadClock;
    epoch = now;
    base_ticks = TickCount();
    mbedtls_platform_set_time(utc_now);
    if (reuse)
        memcpy(seed, profile.next, sizeof seed);
    else if (fresh_seed(seed))
        return NoEntropy;
    remaining = sizeof seed;
    int e = psa_crypto_init();
    if (!e)
        e = psa_generate_random(profile.next, sizeof profile.next);
    return e;
}

/* HTTPS serving already initialized PSA. For an HTTP installation with
   saved keys, advance the seed without loading a client certificate. */
static bool update_owns_crypto;
int update_crypto(void) {
    if (has_certificate())
        return 0;
    if (options.https)
        return NoState;
    update_owns_crypto = true;
    bool saved = stored_keys();
    int err = seed_crypto(saved);
    if (!saved) {
        /* A manual retry on a keyless HTTP installation uses fresh entropy.
           Do not change the server profile or keep the temporary seed. */
        crypto_wipe(profile.next, sizeof profile.next);
        return err;
    }
    return err ? err : persist();
}
void update_crypto_done(void) {
    if (update_owns_crypto) {
        mbedtls_psa_crypto_free();
        crypto_wipe(seed, sizeof seed);
        remaining = 0;
        update_owns_crypto = false;
    }
}

int load_identity(void) {
    cleared = false;
    mbedtls_pk_init(&key);
    mbedtls_x509_crt_init(&issuer);
    mbedtls_x509_crt_init(&server);
    bool reuse = stored_keys();
    int e = seed_crypto(reuse);
    if (!e)
        e = reuse ? mbedtls_pk_parse_key(&key, profile.secret, profile.keyLen, NULL, 0) : issue();
    if (!e)
        e = mbedtls_x509_crt_parse_der(&issuer, profile.root, profile.rootLen);
    if (!e)
        e = mbedtls_x509_crt_parse_der(&server, profile.cert, profile.certLen);
    if (!e)
        e = mbedtls_pk_check_pair(&server.pk, &key);
    if (e)
        return e;
    uint32_t flags = 0;
    snprintf(certificate_end, sizeof certificate_end, "%04d-%02d-%02d", server.valid_to.year,
             server.valid_to.mon, server.valid_to.day);
    if (mbedtls_x509_crt_verify(&server, &issuer, NULL, options.hostname, &flags, NULL, NULL) || flags) {
        if (flags == MBEDTLS_X509_BADCERT_EXPIRED)
            return ExpiredCertificate;
        if (flags == MBEDTLS_X509_BADCERT_FUTURE)
            return FutureCertificate;
        return BadChain;
    }
    uint8_t digest[32];
    size_t bytes;
    if (psa_hash_compute(PSA_ALG_SHA_256, profile.root, profile.rootLen, digest, sizeof digest,
                         &bytes) ||
        bytes != 32)
        return BadChain;
    encode(digest, 32, fingerprint);
    if (mbedtls_x509_crt_parse_der(&server, profile.root, profile.rootLen))
        return BadChain;
    /* Advance a saved seed before use. The caller commits a new identity
       on first launch or when the user accepts a replacement. */
    if (reuse && persist())
        return NoState;
    cleared = true;
    return 0;
}
bool has_certificate(void) {
    return cleared && profile.keyLen > 0;
}
int configure_identity(mbedtls_ssl_config *cfg) {
    return mbedtls_ssl_conf_own_cert(cfg, &server, &key);
}
void free_identity(void) {
    mbedtls_pk_free(&key);
    mbedtls_x509_crt_free(&server);
    mbedtls_x509_crt_free(&issuer);
    mbedtls_psa_crypto_free();
    cleared = false;
    remaining = 0;
    certificate_end[0] = 0;
    crypto_wipe(fingerprint, sizeof fingerprint);
    crypto_wipe(&profile, sizeof profile);
    crypto_wipe(&options, sizeof options);
    crypto_wipe(seed, sizeof seed);
}
