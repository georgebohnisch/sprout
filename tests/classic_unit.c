/* Read only the disposable lab enrollment supplied by tools/classic-unit.sh. */
#include "bundle.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <monocypher.h>

static uint8_t original[MaxEnvelope], file[MaxEnvelope];
static uint8_t code[CodeBytes], seeds[Slots][SeedBytes], tags[Slots][ReceiptBytes];
int main(void) {
    FILE *f = fopen("Unlock Code.txt", "rb");
    assert(f);
    for (unsigned i = 0; i < CodeBytes; i++)
        assert(fscanf(f, "%2hhx", &code[i]) == 1);
    assert(!fclose(f));
    f = fopen("MCP Identity", "rb");
    assert(f);
    size_t n = fread(original, 1, sizeof original, f);
    assert(n > Slots * SeedBytes && n < MaxEnvelope && feof(f));
    assert(!fclose(f));
    Enrollment e;
    memcpy(file, original, n);
    code[0] ^= 1;
    assert(!open_enrollment(&e, file, n, code) && !e.seeds);
    code[0] ^= 1;
    for (size_t i = 0; i < 40; i++)
        assert(!open_enrollment(&e, file, i, code));
    const size_t positions[] = {0, 7, 8, 19, 20, 35, 36, 500, n - 1};
    for (size_t i = 0; i < sizeof positions / sizeof positions[0]; i++) {
        size_t pos = positions[i];
        memcpy(file, original, n);
        file[pos] ^= 1;
        assert(!open_enrollment(&e, file, n, code) && !e.seeds);
    }
    memcpy(file, original, n);
    assert(!open_enrollment(&e, file, n - 1, code));
    assert(!open_enrollment(&e, file, n + 1, code));
    assert(!open_enrollment(&e, file, MaxEnvelope + 1, code));
    assert(open_enrollment(&e, file, n, code));
    for (unsigned i = 0; i < 4; i++)
        assert(e.len[i] > 64 && e.der[i][0] == 0x30);
    assert(e.seeds + Slots * SeedBytes == file + n);
    for (unsigned i = 0; i < Slots; i++) {
        receipt(&e, i + 1, tags[i]);
        launch_seed(&e, i, 1000, 2000, seeds[i]);
        for (unsigned j = 0; j < i; j++) {
            assert(memcmp(tags[i], tags[j], ReceiptBytes));
            assert(memcmp(seeds[i], seeds[j], SeedBytes));
        }
    }
    uint8_t again[SeedBytes];
    launch_seed(&e, 0, 1000, 2001, again);
    assert(memcmp(seeds[0], again, SeedBytes));
    crypto_wipe(code, sizeof code);
    crypto_wipe(file, sizeof file);
    crypto_wipe(seeds, sizeof seeds);
    puts(
        "PASS guest enrollment parser, wrong code, truncation, tampering, 256 seed slots and receipts");
    return 0;
}
