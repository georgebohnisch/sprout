#ifndef PINK_H
#define PINK_H
#include "bundle.h"
extern uint8_t unlock_code[CodeBytes];
extern unsigned slots_left;
enum {
    BadCode = -200,
    NoFile = -201,
    NoState = -202,
    Exhausted = -203,
    BadClock = -204,
    BadChain = -205
};
#endif
