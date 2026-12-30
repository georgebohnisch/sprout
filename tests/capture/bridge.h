/* Minimal host substitute for QuickDraw. The QEMU test checks real display tables. */
#ifndef TEST_CAPTURE_BRIDGE_H
#define TEST_CAPTURE_BRIDGE_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef int32_t Size;
typedef void *Handle;
typedef struct { uint16_t red, green, blue; } RGBColor;
typedef struct { short value; RGBColor rgb; } ColorSpec;
typedef struct { short ctSize; ColorSpec ctTable[256]; } ColorTable, **CTabHandle;
typedef struct { short top, left, bottom, right; } Rect;
typedef struct {
    Rect bounds;
    int pixelSize, rowBytes;
    CTabHandle pmTable;
    const void *base;
} PixMap, **PixMapHandle;
typedef struct { PixMapHandle gdPMap; } GDevice;
GDevice **GetMainDevice(void);
#define EqualRect(a, b) (!memcmp(a, b, sizeof(Rect)))
#define GetPixBaseAddr(p) ((*(p))->base)
Size GetHandleSize(Handle h);
void BlockMoveData(const void *src, void *dst, Size n);
uint32_t TickCount(void);
void pump(int ticks);
#endif
