#include "profile.h"
#include <monocypher.h>
#include <string.h>

/* The listener accepts at most the local /24. One byte of peer address
   therefore identifies one source for this binding, with no allocation. */
static uint32_t last[256];
static uint8_t failures[256];

void clear_failures(void) {
    memset(last, 0, sizeof last);
    memset(failures, 0, sizeof failures);
}

/* Bounded ASCII DNS names only, never a URL, address literal, wildcard,
   port, search-domain abbreviation or embedded NUL. Keep the on-disk
   spelling canonical so a case-only edit never replaces a certificate. */
bool parse_hostname(char dest[HostChars + 1], const char *src, size_t length) {
    if (!src || !length || length > HostChars)
        return false;
    char name[HostChars + 1] = {0};
    size_t label = 0;
    for (size_t i = 0; i < length; ++i) {
        unsigned char ch = src[i];
        if (ch >= 'A' && ch <= 'Z')
            ch += 'a' - 'A';
        if (ch == '.') {
            if (i == label || name[i - 1] == '-')
                return false;
            label = i + 1;
        } else if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
                     (ch == '-' && i != label)))
            return false;
        name[i] = ch;
    }
    if (!label || label == length || name[length - 1] == '-' ||
        name[label] < 'a' || name[label] > 'z' || !strcmp(name + label, "localhost"))
        return false;
    memcpy(dest, name, sizeof name);
    return true;
}

uint16_t parse_port(const char *s, size_t length) {
    if (!s || !length || length > 5 || s[0] == '0')
        return 0;
    uint32_t port = 0;
    for (size_t i = 0; i < length; ++i) {
        if (s[i] < '0' || s[i] > '9')
            return 0;
        port = port * 10 + (s[i] - '0');
    }
    return port <= UINT16_MAX ? (uint16_t)port : 0;
}

/* Preserve the old checksummed format when automatic start is off.
   P5 records the opt-in and port without moving keys or other fields. */
#define PORT_FORMAT 0x50340000u
#define AUTO_FORMAT 0x50350000u
uint32_t profile_version(uint16_t port, bool autoStart) {
    if (autoStart)
        return AUTO_FORMAT | port;
    return port == DefaultPort ? 'PM03' : PORT_FORMAT | port;
}

bool valid_options(const Options *value) {
    if (!value || !value->port || value->token[TokenChars])
        return false;
    if (!value->token[0]) {
        static const char empty[TokenChars] = {0};
        return !value->bearer && !memcmp(empty, value->token, TokenChars);
    }
    return strspn(value->token, "0123456789abcdefABCDEF") == TokenChars;
}

/* PM02 is the previous HTTPS + bearer build. Zero bytes in a damaged
   or future record must never be interpreted as permission for open HTTP. */
bool decode_options(Options *dest, uint32_t version, uint8_t transport, uint8_t auth,
                    const char token[TokenChars], bool keys) {
    uint32_t format = version & 0xffff0000u;
    bool custom = format == PORT_FORMAT || format == AUTO_FORMAT;
    Options next = {.port = custom ? (uint16_t)version : DefaultPort,
                    .autoStart = format == AUTO_FORMAT};
    if (version == 'PM02' && !transport && !auth) {
        next.https = next.bearer = true;
    } else if ((version == 'PM03' || custom) && (transport == 'S' || transport == 'H') &&
               (auth == 'B' || auth == 'N')) {
        next.https = transport == 'S';
        next.bearer = auth == 'B';
    } else
        return false;
    memcpy(next.token, token, TokenChars);
    bool ok = (!next.https || keys) && valid_options(&next);
    if (ok && dest)
        *dest = next;
    crypto_wipe(&next, sizeof next);
    return ok;
}

/* Older applications know exactly one certificate name. Keep their
   original on-disk layout if and only if it represents the same identity.
   The checksum covers the entire payload in either format. */
static const char fixed_name[] = "pink-mac.home.arpa";
size_t encode_profile(Profile *disk, const Profile *settings) {
    bool fixed = settings->keyLen && !strcmp(settings->hostname, fixed_name);
    size_t length = fixed ? LegacyBytes : sizeof *disk;
    size_t payload = length - sizeof disk->checksum;
    uint8_t *bytes = (uint8_t *)disk;
    memcpy(bytes, settings, payload);
    crypto_blake2b(bytes + payload, sizeof disk->checksum, bytes, payload);
    return length;
}

bool check_profile(Profile *p, size_t bytes) {
    if (bytes != sizeof *p && bytes != LegacyBytes)
        return false;
    const uint8_t *raw = (const uint8_t *)p;
    size_t payload = bytes - sizeof p->checksum;
    uint8_t digest[32];
    crypto_blake2b(digest, sizeof digest, raw, payload);
    bool keys = p->keyLen != 0;
    if (crypto_verify32(digest, raw + payload) || p->keyLen > sizeof p->secret ||
        p->rootLen > sizeof p->root || p->certLen > sizeof p->cert ||
        (p->rootLen != 0) != keys || (p->certLen != 0) != keys ||
        !decode_options(NULL, p->version, p->transport, p->auth, p->token, keys))
        return false;
    if (bytes == LegacyBytes) {
        /* The original certificate was issued to this exact name. */
        memset(p->hostname, 0, sizeof p->hostname);
        if (keys)
            strcpy(p->hostname, fixed_name);
    }
    char name[HostChars + 1] = {0};
    if (p->hostname[HostChars] || ((keys || p->hostname[0]) &&
        !parse_hostname(name, p->hostname, strlen(p->hostname))))
        return false;
    return !memcmp(name, p->hostname, sizeof name);
}

int check_authorization(const char *value, uint32_t now, uint32_t peer) {
    /* Anonymous clients should send no Authorization header. Never silently
       accept an incorrectly configured or malformed credential. */
    if (!options.bearer)
        return value ? 400 : 0;
    if (!valid_options(&options))
        return 403;
    uint8_t host = (uint8_t)peer;
    if ((uint32_t)(now - last[host]) >= 180)
        failures[host] = 0;
    if (failures[host] >= 5)
        return 429;
    if (value && strlen(value) == 7 + TokenChars && !memcmp(value, "Bearer ", 7) &&
        !crypto_verify32((const uint8_t *)value + 7, (const uint8_t *)options.token)) {
        failures[host] = 0;
        return 0;
    }
    last[host] = now;
    failures[host]++;
    return 401;
}
