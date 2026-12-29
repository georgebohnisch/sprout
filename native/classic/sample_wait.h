#ifndef CLASSIC_SAMPLE_WAIT_H
#define CLASSIC_SAMPLE_WAIT_H
#include "bridge.h"
#include "kit.h"

/* Yield on every early wakeup without resampling faster than the interval.
   Callers sample once more at the deadline, unless local control was revoked. */
static inline void wait_for_sample(uint32_t start, uint32_t elapsed, uint32_t limit, uint32_t interval) {
    uint32_t next = limit - elapsed > interval ? elapsed + interval : limit;
    while (elapsed < next && kit_live()) {
        pump(next - elapsed);
        elapsed = (uint32_t)(TickCount() - start);
    }
}
#endif
