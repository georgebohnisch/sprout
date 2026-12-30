#include "classic.h"
#include "secure.h"
#include <jitterentropy.h>
#include <monocypher.h>

/* Never replace an existing identity on a read or verification failure. */
int load_settings(void) {
    int err = load_options();
    if (err)
        return err;
    bool fresh = !stored_keys();
    if (!fresh && !options.https)
        return 0;
    err = secure_setup();
    if (!err && fresh)
        err = save_options(&options);
    return err;
}

/* Keep the collector out of the steady-state working set. There is no
   alternate source if the PowerPC clock fails the collector's health checks. */
int fresh_seed(uint8_t seed[SeedBytes]) {
    const unsigned flags = JENT_FORCE_FIPS | JENT_DISABLE_INTERNAL_TIMER | JENT_MAX_MEMSIZE_64kB;
    if (!jent_entropy_init_ex(0, flags)) {
        struct rand_data *collector = jent_entropy_collector_alloc(0, flags);
        if (collector) {
            ssize_t n = jent_read_entropy(collector, (char *)seed, SeedBytes);
            jent_entropy_collector_free(collector);
            if (n == SeedBytes)
                return 0;
        }
    }
    crypto_wipe(seed, SeedBytes);
    return NoEntropy;
}
