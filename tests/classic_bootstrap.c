/* Failure injection only. The guest tests use the real collector and disk. */
#include "classic.h"
#include "secure.h"
#include <assert.h>
#include <jitterentropy.h>
#include <stdio.h>
#include <string.h>

Options options;
static Options saved;
static bool present, changed;
static int readError, writeError, setupError, setups, saves, releases;
void secure_teardown(void) {
    ++releases;
    memset(&options, 0, sizeof options);
    if (changed)
        readError = NoState;
}

int load_options(void) {
    if (!readError)
        options = saved;
    return readError;
}
bool stored_keys(void) { return present; }
int secure_setup(void) {
    setups++;
    if (!setupError)
        present = true;
    return setupError;
}
int save_options(const Options *value) {
    assert(present && value == &options && value->bearer && value->autoStart && value->port == 60443);
    saves++;
    return writeError;
}

struct rand_data { int active; };
static struct rand_data testCollector;
static int initError, noMemory, bytes;
int jent_entropy_init_ex(unsigned osr, unsigned flags) {
    assert(flags & JENT_FORCE_FIPS);
    assert(flags & JENT_DISABLE_INTERNAL_TIMER);
    assert(osr == 0);
    return initError;
}
struct rand_data *jent_entropy_collector_alloc(unsigned osr, unsigned flags) {
    assert(!initError && !testCollector.active && osr == 0 && (flags & JENT_FORCE_FIPS));
    testCollector.active = !noMemory;
    return noMemory ? NULL : &testCollector;
}
ssize_t jent_read_entropy(struct rand_data *c, char *out, size_t n) {
    assert(c->active && n == SeedBytes);
    memset(out, 1, n);
    return bytes;
}
void jent_entropy_collector_free(struct rand_data *c) {
    assert(c->active);
    c->active = 0;
}
static void rejects_seed(void) {
    uint8_t out[SeedBytes], blank[SeedBytes] = {0};
    memset(out, 2, sizeof out);
    assert(fresh_seed(out) == NoEntropy && !testCollector.active);
    assert(!memcmp(out, blank, sizeof out));
}
int main(void) {
    uint8_t out[SeedBytes];
    initError = 1;
    rejects_seed();
    initError = 0;
    noMemory = 1;
    rejects_seed();
    noMemory = 0;
    bytes = -2;
    rejects_seed();
    bytes = SeedBytes - 1;
    rejects_seed();
    bytes = SeedBytes;
    assert(!fresh_seed(out) && !testCollector.active && out[SeedBytes - 1] == 1);
    puts("PASS collector health, allocation, failed and partial reads, wipe and release");

    saved = (Options){.port = 60443, .autoStart = true, .bearer = true,
                      .token = "0123456789abcdef0123456789abcdef"};
    readError = NoState;
    assert(load_settings() == NoState && !setups && !saves);
    readError = 0;
    setupError = NoEntropy;
    assert(!load_settings() && !saves && releases == 1 && options.bearer && options.autoStart);
    assert(options.port == saved.port && !strcmp(options.token, saved.token));
    setupError = BadClock;
    assert(!load_settings() && !saves && releases == 2 && !options.https && !present);
    changed = true;
    assert(load_settings() == NoState && releases == 3);
    changed = false;
    readError = 0;
    present = saved.https = true;
    assert(load_settings() == BadClock && options.https);
    setupError = NoEntropy;
    assert(load_settings() == NoEntropy && options.https);
    present = saved.https = false;
    setups = 0;
    puts("PASS clock and entropy failures isolate HTTP, retain bearer, reject damaged and protected profiles");
    setupError = 0;
    writeError = NoState;
    assert(load_settings() == NoState && saves == 1);
    present = false;
    writeError = 0;
    assert(!load_settings() && saves == 2);
    assert(!load_settings() && setups == 2 && saves == 2);
    saved.https = true;
    assert(!load_settings() && setups == 3 && saves == 2);
    setupError = ExpiredCertificate;
    assert(load_settings() == ExpiredCertificate && options.https && setups == 4 && saves == 2);
    puts("PASS first launch, saved settings, no replacement on read, save or certificate errors");
}
