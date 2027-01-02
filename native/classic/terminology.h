#ifndef CLASSIC_TERMINOLOGY_H
#define CLASSIC_TERMINOLOGY_H
#include "kit.h"
enum { MaxTerminology = 256 * 1024 };
void terminology(const uint8_t *, size_t, uint32_t offset, uint32_t limit, bool dynamic, Output *);
#endif
