#include "classic.h"
#include <monocypher.h>
#include <string.h>

static uint32_t last;
static unsigned failures;

void clear_failures(void) {
    last = 0;
    failures = 0;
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

/* The existing 4-byte, checksummed format word is 'PM03' at the default
   port or 'P4' followed by a big-endian TCP port. Same offsets for every
   other field. Older versions reject custom ports instead of misbinding. */
#define PORT_FORMAT 0x50340000u
uint32_t profile_version(uint16_t port) {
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
    bool custom = (version & 0xffff0000u) == PORT_FORMAT;
    Options next = {.port = custom ? (uint16_t)version : DefaultPort};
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

int check_authorization(const char *value, uint32_t now) {
    /* Anonymous clients should send no Authorization header. Never silently
       accept an incorrectly configured or malformed credential. */
    if (!options.bearer)
        return value ? 400 : 0;
    if (!valid_options(&options))
        return 403;
    if (failures >= 5 && (uint32_t)(now - last) < 180)
        return 429;
    if ((uint32_t)(now - last) >= 180)
        failures = 0;
    if (value && strlen(value) == 7 + TokenChars && !memcmp(value, "Bearer ", 7) &&
        !crypto_verify32((const uint8_t *)value + 7, (const uint8_t *)options.token)) {
        clear_failures();
        return 0;
    }
    last = now;
    failures++;
    return 401;
}
