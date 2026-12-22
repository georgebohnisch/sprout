#include "bridge.h"

/* Read only the requested main-display pixels. One scanline + one output
   block, independent of screen height. No extra GWorld or full-frame copy. */
static uint16_t line[4096], palette[256];
static uint8_t block[kChunk];
static int pos;

static void pixel(uint16_t color) {
    block[pos++] = color & 255;
    block[pos++] = color >> 8;
}

/* Each packet is either 1..128 literal pixels or 1..128 copies of one
   pixel. The upper bit marks a repeat. Pixel order is little-endian 555. */
static bool pack(int width) {
    int start = 0;
    while (start < width) {
        if (pos + 257 > kChunk) {
            if (!send_frame(kMore, block, pos))
                return false;
            pos = 0;
        }
        int i = start + 1, end = start + 128 < width ? start + 128 : width;
        while (i < end && line[i] == line[start])
            ++i;
        if (i - start >= 2) {
            block[pos++] = 128 + i - start - 1;
            pixel(line[start]);
        } else {
            while (i < end && (i + 1 == end || line[i] != line[i + 1]))
                ++i;
            block[pos++] = i - start - 1;
            for (int j = start; j < i; j++)
                pixel(line[j]);
        }
        start = i;
    }
    return true;
}

void screenshot(Request *r) {
    PixMapHandle pm = (*GetMainDevice())->gdPMap;
    Rect bounds = (*pm)->bounds;
    int depth = (*pm)->pixelSize;
    int x = num(r, 0), y = num(r, 1), w = num(r, 2), h = num(r, 3), step = num(r, 4);
    int xmax = bounds.right - bounds.left, ymax = bounds.bottom - bounds.top;
    if (!w)
        w = xmax - x;
    if (!h)
        h = ymax - y;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || w > xmax - x || h > ymax - y || w > 4096 || h > 4096 ||
        (step != 1 && step != 2 && step != 4)) {
        fail("Invalid capture bounds or scale", 0);
        return;
    }
    if (depth != 32 && depth != 16 && depth != 8) {
        fail("Set display to 256, Thousands or Millions of colors", 0);
        return;
    }
    int width = (w + step - 1) / step, height = (h + step - 1) / step;
    if (width * height > 4194304) {
        fail("Use a smaller region or a larger step", 0);
        return;
    }
    block[0] = width >> 8;
    block[1] = width;
    block[2] = height >> 8;
    block[3] = height;
    pos = 4;
    if (depth == 8) {
        CTabHandle ct = (*pm)->pmTable;
        if (!ct || (*ct)->ctSize < 255) {
            fail("Unavailable screen palette", 0);
            return;
        }
        for (int i = 0; i < 256; i++) {
            RGBColor rgb = (*ct)->ctTable[i].rgb;
            palette[i] = ((rgb.red >> 11) << 10) | ((rgb.green >> 11) << 5) | (rgb.blue >> 11);
        }
    }
    for (int row = y; row < y + h; row += step) {
        /* The endpoint can yield to other applications between strips. */
        pm = (*GetMainDevice())->gdPMap;
        if ((*pm)->pixelSize != depth || !EqualRect(&bounds, &(*pm)->bounds)) {
            fail("Display mode changed during capture", 0);
            return;
        }
        uint8_t *src = (uint8_t *)GetPixBaseAddr(pm) + row * ((*pm)->rowBytes & 0x3fff);
        for (int i = 0, col = x; i < width; i++, col += step) {
            if (depth == 32) {
                uint32_t rgb = ((uint32_t *)src)[col];
                line[i] = ((rgb >> 9) & 0x7c00) | ((rgb >> 6) & 0x3e0) | ((rgb >> 3) & 31);
            } else if (depth == 16)
                line[i] = ((uint16_t *)src)[col] & 0x7fff;
            else
                line[i] = palette[src[col]];
        }
        if (!pack(width))
            return;
    }
    send_frame(kOK, block, pos);
}
