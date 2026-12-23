#ifndef NATIVE_GLUE_H
#define NATIVE_GLUE_H
#include "bridge.h"
#include "kit.h"
void transfer(Call *, Output *);
void discard_upload(void);
void expire_upload(void);
bool save_stream(Call *, Output *, const ForkInfo *);
#endif
