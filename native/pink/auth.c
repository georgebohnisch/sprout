#include "pink.h"
#include <monocypher.h>
#include <string.h>

int check_authorization(const char *value, uint32_t now) {
    static uint32_t last;
    static unsigned failures;
    if (failures >= 5 && (uint32_t)(now - last) < 180)
        return 429;
    if ((uint32_t)(now - last) >= 180)
        failures = 0;
    if (value && strlen(value) == 7 + TokenChars && !memcmp(value, "Bearer ", 7) &&
        !crypto_verify32((const uint8_t *)value + 7, (const uint8_t *)options.token)) {
        failures = 0;
        return 0;
    }
    last = now;
    failures++;
    return 401;
}
