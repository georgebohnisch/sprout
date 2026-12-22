#include "classic.h"
#include <monocypher.h>
#include <string.h>

static uint32_t last;
static unsigned failures;

void clear_failures(void) {
    last = 0;
    failures = 0;
}

bool valid_options(const Options *value) {
    if (!value || value->token[TokenChars])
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
    Options next = {0};
    if (version == 'PM02' && !transport && !auth) {
        next.https = next.bearer = true;
    } else if (version == 'PM03' && (transport == 'S' || transport == 'H') &&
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
