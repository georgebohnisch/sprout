#include "sample_wait.h"
#include <string.h>
#include <zlib.h>

/* A signature describes sampled source colors, independent of PNG output
   mode. It is a change hint, never an integrity check. */
typedef struct {
    int x, y, w, h, step, columns, rows;
    Rect bounds;
    char signature[9];
} CaptureRegion;

static const char *region(Call *c, CaptureRegion *r) {
    r->bounds = (*(*GetMainDevice())->gdPMap)->bounds;
    int right = r->bounds.right - r->bounds.left, bottom = r->bounds.bottom - r->bounds.top;
    r->x = c->n[X];
    r->y = c->n[Y];
    r->w = c->n[Width];
    r->h = c->n[Height];
    r->step = c->n[Step];
    if (c->n[ScreenWindow] && !screen_window(c, &r->x, &r->y, &r->w, &r->h))
        return "No matching front window on the main display";
    if (!r->w)
        r->w = right - r->x;
    if (!r->h)
        r->h = bottom - r->y;
    if (r->x < 0 || r->y < 0 || r->w <= 0 || r->h <= 0 || r->w > right - r->x ||
        r->h > bottom - r->y || r->w > CaptureWidth || r->h > 4096)
        return "Invalid capture bounds";
    if (c->n[MaxWidth]) {
        int cap = c->n[MaxWidth];
        int stride = (r->w + cap - 1) / cap;
        if (stride > r->step)
            r->step = stride;
    }
    r->columns = (r->w + r->step - 1) / r->step;
    r->rows = (r->h + r->step - 1) / r->step;
    if (r->columns * r->rows > 4194304)
        return "Use a smaller region or a larger step";
    return NULL;
}

/* A screen device's palette is indexed by table position. Snapshot it
   once, before any yield. Do not retain a relocatable QuickDraw pointer. */
static bool screen_palette(PixMapHandle pm, CaptureBuffer *b) {
    CTabHandle ct = (*pm)->pmTable;
    const Size bytes = offsetof(ColorTable, ctTable) + 256 * sizeof(ColorSpec);
    if (!ct || !*ct || GetHandleSize((Handle)ct) < bytes || (*ct)->ctSize != 255)
        return false;
    for (int i = 0; i < 256; ++i) {
        RGBColor rgb = (*ct)->ctTable[i].rgb;
        b->palette[i][0] = rgb.red >> 8;
        b->palette[i][1] = rgb.green >> 8;
        b->palette[i][2] = rgb.blue >> 8;
    }
    return true;
}

/* Copy only the span from the first through the last sampled pixel.
   Convert and subsample in ordinary RAM, before the encoder can yield. */
static const char *scan(CaptureRegion *r, CaptureBuffer *b, Output *out, bool signature) {
    PixMapHandle pm = (*GetMainDevice())->gdPMap;
    int depth = (*pm)->pixelSize;
    b->indexed = depth == 8;
    if (b->indexed) {
        if (!screen_palette(pm, b))
            return "Unavailable screen palette";
        if (signature)
            memset(b->used, 0, sizeof b->used);
    } else if (depth != 32 && depth != 16)
        return "Set display to 256, Thousands or Millions of colors";
    int pixelBytes = depth / 8;
    const int columns = r->columns, step = r->step;
    int span = (1 + (columns - 1) * step) * pixelBytes;
    /* The 8- and 16-bit paths compact samples in place. */
    void *row = depth == 16 ? (void *)b->rgb555 : (void *)&b->source;
    uint16_t geometry[] = {r->x, r->y, r->w, r->h, step};
    uint32_t sum = crc32(0, (const Bytef *)geometry, sizeof geometry);
    for (int i = 0; i < r->rows; ++i) {
        if (i && !(i & 31))
            pump(0);
        if (!kit_live())
            return "Capture cancelled";
        pm = (*GetMainDevice())->gdPMap;
        int pitch = (*pm)->rowBytes & 0x3fff;
        if ((*pm)->pixelSize != depth || !EqualRect(&r->bounds, &(*pm)->bounds) ||
            pitch < (r->x + r->w) * pixelBytes)
            return "Display changed during capture";
        const uint8_t *base = (const uint8_t *)GetPixBaseAddr(pm);
        if (!base)
            return "Display memory unavailable";
        const uint8_t *src = base + (r->y + i * step) * pitch + r->x * pixelBytes;
        BlockMoveData(src, row, span);
        if (b->indexed) {
            uint8_t *indices = b->source.index;
            if (step > 1)
                for (int j = 1, k = step; j < columns; ++j, k += step)
                    indices[j] = indices[k];
            if (signature) {
                for (int j = 0; j < columns; ++j)
                    b->used[indices[j]] = 1;
                sum = crc32(sum, indices, columns);
            }
        } else {
            if (depth == 32) {
                for (int j = 0, k = 0; j < columns; ++j, k += step) {
                    uint32_t rgb = b->source.pixel[k];
                    b->rgb555[j] = ((rgb >> 9) & 0x7c00) | ((rgb >> 6) & 0x3e0) | ((rgb >> 3) & 31);
                }
            } else {
                for (int j = 0, k = 0; j < columns; ++j, k += step)
                    b->rgb555[j] = b->rgb555[k] & 0x7fff;
            }
            if (signature)
                sum = crc32(sum, (const Bytef *)b->rgb555, 2 * columns);
        }
        if (out && !png_line(out, b, columns, r->rows, i))
            return "PNG encoding failed";
    }
    if (signature && b->indexed) {
        /* Changes to colors used outside this crop must not wake a wait.
           The PNG has already consumed the complete, original palette. */
        for (int i = 0; i < 256; ++i)
            if (!b->used[i])
                memset(b->palette[i], 0, 3);
        sum = crc32(sum, (const Bytef *)b->palette, sizeof b->palette);
    }
    if (signature)
        snprintf(r->signature, sizeof r->signature, "%08lx", (unsigned long)sum);
    return NULL;
}

void capture_screen(Call *c, Output *out, CaptureBuffer *buffer) {
    bool wait = c->id == T_WaitScreen, unchanged = false;
    char baseline[9];
    const char *since = c->s[ScreenToken];
    bool info = wait || since || c->n[MaxWidth] || c->n[Detailed] || c->n[ScreenWindow] || c->present[ScreenMode];
    uint32_t start = TickCount(), limit = (c->n[TimeoutMs] * 60 + 999) / 1000, bytes = 0;
    CaptureRegion r = {0};
    const char *err = region(c, &r);
    if (err) {
        error_result(out, err);
        return;
    }
    if (wait || since) {
        for (;;) {
            err = scan(&r, buffer, NULL, true);
            if (err) {
                error_result(out, err);
                return;
            }
            if (!since) {
                memcpy(baseline, r.signature, sizeof baseline);
                since = baseline;
            }
            unchanged = !strcmp(r.signature, since);
            uint32_t elapsed = (uint32_t)(TickCount() - start);
            if (!wait || !unchanged || elapsed >= limit)
                break;
            wait_for_sample(start, elapsed, limit, 15);
            if (!kit_live()) {
                out->failed = true;
                return;
            }
        }
    }
    if (wait && unchanged)
        error_result(out, "Screen change timed out");
    else if (wait || unchanged) {
        const char *message = unchanged ? "Screen unchanged" : "Screen changed";
        text_result(out, message, strlen(message), false);
    } else {
        png_options(c->n[ScreenMode]);
        err = scan(&r, buffer, out, info);
        bytes = png_bytes();
        png_reset();
        if (err) {
            if (bytes || out->failed || !kit_live())
                out->failed = true; /* Never append a second result to a partial PNG. */
            else
                error_result(out, err);
            return;
        }
        if (since)
            unchanged = !strcmp(since, r.signature);
    }
    if (info) {
        unsigned long elapsed = (uint32_t)(TickCount() - start) * 1000UL / 60;
        print_json(out, ",\"structuredContent\":{\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,"
                   "\"step\":%d,\"signature\":\"%s\",\"elapsedMs\":%lu,\"pngBytes\":%lu",
                   r.x, r.y, r.w, r.h, r.step, r.signature, elapsed, (unsigned long)bytes);
        if (since)
            print_json(out, ",\"changed\":%s", unchanged ? "false" : "true");
        if (wait)
            print_json(out, ",\"matched\":%s,\"timedOut\":%s", unchanged ? "false" : "true",
                       json_bool(unchanged));
        puts_json(out, "}");
    }
}
