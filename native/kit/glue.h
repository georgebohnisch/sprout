#ifndef NATIVE_GLUE_H
#define NATIVE_GLUE_H
#include "bridge.h"
#include "kit.h"
OSErr spec_for(const char *path, FSSpec *file);
OSErr read_exact(int16_t fd, void *dest, int32_t bytes);
void transfer(Call *, Output *);
void discard_upload(void);
void expire_upload(void);
bool save_stream(Call *, Output *, const ForkInfo *);
#endif
