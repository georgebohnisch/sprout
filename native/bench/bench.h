#ifndef TOOL_BENCH_H
#define TOOL_BENCH_H
#include "glue.h"
void exercise(void);
void record(enum ToolID id, bool success, int line);
void guard(bool success, int line);
void wait_ticks(unsigned ticks);
Point test_crop(void);
#endif
