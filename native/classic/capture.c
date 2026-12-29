#include "bridge.h"
#include "kit.h"
#include <zlib.h>

/* No frame cache. A signature describes the sampled RGB555 source, independent
   of PNG color mode. It is a change hint, never an integrity check. */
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
        r->h > bottom - r->y || r->w > 4096 || r->h > 4096)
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

/* Reacquire QuickDraw's pointers after every yield. Copy one row into
   transfer scratch before compression or an operation that can suspend us. */
static const char *scan(CaptureRegion *r, uint16_t *line, Output *out, bool signature) {
    PixMapHandle pm = (*GetMainDevice())->gdPMap;
    int depth = (*pm)->pixelSize;
    uint16_t palette[256];
    if (depth == 8) {
        CTabHandle ct = (*pm)->pmTable;
        if (!ct || !*ct || (*ct)->ctSize < 255)
            return "Unavailable screen palette";
        for (int i = 0; i < 256; i++) {
            RGBColor rgb = (*ct)->ctTable[i].rgb;
            palette[i] = ((rgb.red >> 11) << 10) | ((rgb.green >> 11) << 5) | (rgb.blue >> 11);
        }
    } else if (depth != 32 && depth != 16)
        return "Set display to 256, Thousands or Millions of colors";
    uint16_t geometry[] = {r->x, r->y, r->w, r->h, r->step};
    uint32_t sum = crc32(0, (const Bytef *)geometry, sizeof geometry);
    for (int i = 0; i < r->rows; ++i) {
        if (i && !(i & 31))
            pump(0);
        if (!kit_live())
            return "Capture cancelled";
        pm = (*GetMainDevice())->gdPMap;
        int pitch = (*pm)->rowBytes & 0x3fff;
        if ((*pm)->pixelSize != depth || !EqualRect(&r->bounds, &(*pm)->bounds) ||
            pitch < (r->x + r->w) * (depth / 8))
            return "Display changed during capture";
        const uint8_t *base = (const uint8_t *)GetPixBaseAddr(pm);
        if (!base)
            return "Display memory unavailable";
        const uint8_t *src = base + (r->y + i * r->step) * pitch;
        for (int j = 0, col = r->x; j < r->columns; ++j, col += r->step) {
            if (depth == 32) {
                uint32_t rgb = ((const uint32_t *)src)[col];
                line[j] = ((rgb >> 9) & 0x7c00) | ((rgb >> 6) & 0x3e0) | ((rgb >> 3) & 31);
            } else if (depth == 16)
                line[j] = ((const uint16_t *)src)[col] & 0x7fff;
            else
                line[j] = palette[src[col]];
        }
        if (signature)
            sum = crc32(sum, (const Bytef *)line, 2 * r->columns);
        if (out && !png_line(out, line, r->columns, r->rows, i))
            return "PNG encoding failed";
    }
    if (signature)
        snprintf(r->signature, sizeof r->signature, "%08lx", (unsigned long)sum);
    return NULL;
}

void capture_screen(Call *c, Output *out, uint16_t *line) {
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
            err = scan(&r, line, NULL, true);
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
            uint32_t next = limit - elapsed > 15 ? elapsed + 15 : limit;
            while (elapsed < next && kit_live()) {
                pump(next - elapsed);
                elapsed = (uint32_t)(TickCount() - start);
            }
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
        err = scan(&r, line, out, info);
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
                       unchanged ? "true" : "false");
        puts_json(out, "}");
    }
}
