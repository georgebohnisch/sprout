#ifndef CLASSIC_MCP_BUNDLE_H
#define CLASSIC_MCP_BUNDLE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { CodeBytes = 16, Slots = 256, SeedBytes = 256, ReceiptBytes = 16, MaxEnvelope = 70 * 1024 };
typedef struct {
    const uint8_t *id, *receipt_key, *der[4], *seeds;
    size_t len[4];
} Enrollment;
bool open_enrollment(Enrollment *out, uint8_t *file, size_t n, const uint8_t code[CodeBytes]);
void receipt(const Enrollment *e, uint16_t used, uint8_t out[ReceiptBytes]);
void launch_seed(const Enrollment *e, unsigned slot, uint32_t mac_time, uint32_t tick,
                 uint8_t out[SeedBytes]);
#endif
