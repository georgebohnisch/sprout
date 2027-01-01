/* Minimal fake bridge for the real native volume waiter in the host sanitizer suite.
   The guest tests exercise Mac Roman comparison and the real File Manager. */
#ifndef TEST_VOLUME_BRIDGE_H
#define TEST_VOLUME_BRIDGE_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef unsigned char Str255[256];
typedef struct {
    struct {
        int ioVolIndex, ioVDrvInfo, ioVDRefNum, ioVFSID;
        unsigned char *ioNamePtr;
    } volumeParam;
} HParamBlockRec;
enum { nsvErr = -35 };

uint32_t TickCount(void);
void pump(int ticks);
int PBHGetVInfoSync(HParamBlockRec *pb);
int EqualString(const unsigned char *a, const unsigned char *b, int casesig, int diacsig);
#endif
