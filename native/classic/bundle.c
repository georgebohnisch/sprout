/* A 128-bit uniform unlock secret, never a user-selected password. Both the
   host and guest authenticate the format identifier along with the contents. */
#include "bundle.h"
#include <monocypher.h>
#include <string.h>
bool open_enrollment(Enrollment *out, uint8_t *file, size_t n, const uint8_t code[CodeBytes]) {
    const size_t header = 8 + 12 + 16;
    memset(out, 0, sizeof *out);
    if (n > MaxEnvelope || n < header + 8 + 32 + Slots * SeedBytes || memcmp(file, "PINKMCP1", 8))
        return false;
    uint8_t hash[64];
    crypto_blake2b(hash, sizeof hash, code, CodeBytes);
    crypto_aead_ctx ctx;
    crypto_aead_init_ietf(&ctx, hash, file + 8);
    crypto_wipe(hash, sizeof hash);
    uint8_t *p = file + header;
    int err = crypto_aead_read(&ctx, p, file + 20, file, 8, p, n - header);
    crypto_wipe(&ctx, sizeof ctx);
    if (err)
        return false;
    Enrollment e = {0};
    e.id = p;
    p += 8;
    e.receipt_key = p;
    p += 32;
    const uint8_t *end = file + n - Slots * SeedBytes;
    for (unsigned i = 0; i < 4; i++) {
        if (end - p < 2)
            return false;
        size_t len = p[0] * 256u + p[1];
        p += 2;
        if (!len || len > 1024 || len > (size_t)(end - p))
            return false;
        e.der[i] = p;
        e.len[i] = len;
        p += len;
    }
    if (p != end)
        return false;
    e.seeds = p;
    *out = e;
    return true;
}
void receipt(const Enrollment *e, uint16_t used, uint8_t out[ReceiptBytes]) {
    uint8_t context[10];
    memcpy(context, e->id, 8);
    context[8] = used >> 8;
    context[9] = used;
    crypto_blake2b_keyed(out, ReceiptBytes, e->receipt_key, 32, context, sizeof context);
}
/* Each slot already contains fresh, independent host CSPRNG bytes. Mix in
   runtime context as defense in depth, never count the clock as entropy. */
void launch_seed(const Enrollment *e, unsigned slot, uint32_t mac_time, uint32_t tick,
                 uint8_t out[SeedBytes]) {
    uint32_t context[3] = {mac_time, tick, slot};
    for (unsigned i = 0; i < SeedBytes; i += 64)
        crypto_blake2b_keyed(out + i, 64, e->seeds + slot * SeedBytes + i, 64, (const uint8_t *)context,
                             sizeof context);
}
