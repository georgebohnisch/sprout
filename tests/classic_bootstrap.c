/* Failure injection only. The guest tests use the real collector and disk. */
#include "classic.h"
#include "secure.h"
#include <assert.h>
#include <jitterentropy.h>
#include <stdio.h>
#include <string.h>

Options options;
static bool present;
static int readError, writeError, setupError, setups, saves;

int load_options(void) { return readError; }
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

    options = (Options){.port=60443, .autoStart=true, .bearer=true};
    readError = NoState;
    assert(load_settings() == NoState && !setups && !saves);
    readError = 0;
    setupError = NoEntropy;
    assert(load_settings() == NoEntropy && !saves);
    setupError = 0;
    writeError = NoState;
    assert(load_settings() == NoState && saves == 1);
    present = false;
    writeError = 0;
    assert(!load_settings() && saves == 2);
    assert(!load_settings() && setups == 3 && saves == 2);
    options.https = true;
    assert(!load_settings() && setups == 4 && saves == 2);
    setupError = ExpiredCertificate;
    assert(load_settings() == ExpiredCertificate && options.https && setups == 5 && saves == 2);
    puts("PASS first launch, saved settings, no replacement on read, save or certificate errors");
}
