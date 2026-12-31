/* Exercise the production capture/PNG code under the host sanitizers. */
#include "bridge.h"
#include "kit.h"
#include <assert.h>

static ColorTable colors = {.ctSize = 255}, *table = &colors;
static Size tableSize = sizeof colors;
static uint8_t screen[40][CaptureWidth];
static PixMap pm = {{0, 0, 40, CaptureWidth}, 8, 0x8000 | CaptureWidth, &table, screen}, *map = &pm;
static GDevice device = {&map}, *display = &device;
static CaptureBuffer work;
static unsigned copies, written;
static Size copied;
static const void *last;
static bool live = true, cancel, switchDepth;
static char output[65536];
static uint32_t ticks;

GDevice **GetMainDevice(void) { return &display; }
Size GetHandleSize(Handle h) {
    assert(h == &table);
    return tableSize;
}
void BlockMoveData(const void *src, void *dst, Size n) {
    last = src;
    copied = n;
    ++copies;
    memcpy(dst, src, n);
}
uint32_t TickCount(void) { return ticks; }
void pump(int delta) {
    ticks += delta;
    if (cancel)
        live = false;
    if (switchDepth)
        pm.pixelSize = 16;
}
bool kit_live(void) { return live; }
bool screen_window(Call *c, int *x, int *y, int *w, int *h) {
    (void)c; (void)x; (void)y; (void)w; (void)h;
    return false;
}
void activity_tool_error(const void *text, size_t n) { (void)text; (void)n; }
static bool sink(void *context, const void *data, size_t n) {
    (void)context;
    assert(written + n < sizeof output);
    memcpy(output + written, data, n);
    written += n;
    output[written] = 0;
    return true;
}
static bool capture(Call *c) {
    copies = written = 0;
    output[0] = 0;
    Output o = {.write = sink};
    capture_screen(c, &o, &work);
    return !o.failed;
}

int main(void) {
    Call c = {.id = T_Screen};
    c.n[X] = 5;
    c.n[Y] = 1;
    c.n[Width] = 10;
    c.n[Height] = 5;
    c.n[Step] = 4;
    c.n[ScreenMode] = ScreenIndexed;
    c.n[Detailed] = 1;
    screen[1][5] = 241;
    screen[5][13] = 23;
    screen[5][12] = 42; /* Skipped by sampling. */
    assert(capture(&c) && strstr(output, "image/png"));
    assert(copies == 2 && last == &screen[5][5] && copied == 9);
    assert(work.source.index[2] == 23);
    char since[9];
    const char *sig = strstr(output, "\"signature\":\"");
    assert(sig && sscanf(sig, "\"signature\":\"%8[0-9a-f]", since) == 1);
    c.s[ScreenToken] = since;
    colors.ctTable[42].rgb.red = 0xffff;
    assert(capture(&c) && strstr(output, "Screen unchanged") && !strstr(output, "image/png"));
    c.id = T_WaitScreen;
    c.n[TimeoutMs] = 250;
    assert(capture(&c) && strstr(output, "Screen change timed out") && ticks == 15);
    /* A single visible change below the old RGB555 precision must wake a wait. */
    colors.ctTable[241].rgb.green = 0x0100;
    assert(capture(&c) && strstr(output, "Screen changed") && copies == 2);
    c.id = T_Screen;
    assert(capture(&c) && strstr(output, "\"changed\":true") && copies == 4);
    c.s[ScreenToken] = NULL;
    --tableSize;
    assert(capture(&c) && !copies && strstr(output, "Unavailable screen palette"));
    ++tableSize;
    colors.ctSize = 254;
    assert(capture(&c) && !copies && strstr(output, "Unavailable screen palette"));
    colors.ctSize = 255;
    table = NULL;
    assert(capture(&c) && !copies && strstr(output, "Unavailable screen palette"));
    table = &colors;
    c.n[X] = c.n[Y] = c.n[Width] = c.n[Height] = 0;
    c.n[Step] = 1;
    assert(capture(&c) && copies == 40 && copied == CaptureWidth);
    switchDepth = true;
    assert(!capture(&c) && copies == 32);
    switchDepth = false;
    pm.pixelSize = 8;
    cancel = true;
    assert(!capture(&c) && copies == 32);
    cancel = false;
    live = true;
    pm.rowBytes = CaptureWidth - 1;
    assert(capture(&c) && !copies && strstr(output, "Display changed"));
    /* Once input has succeeded, failure before a PNG must remain a text
       observation, with no isError signal that could replay the input. */
    written = 0;
    Output after = {.write = sink, .after_action = true};
    capture_screen(&c, &after, &work);
    assert(!after.failed && !strncmp(output, ",{\"type\":\"text\",", 16));
    assert(strstr(output, "Action sent. State unavailable: Display changed"));
    assert(strstr(output, "Do not repeat the action.") && !strstr(output, "isError"));
    puts("PASS unavailable follow-up screenshot preserves the original success");
    pm.rowBytes = CaptureWidth;
    for (int depth = 16; depth <= 32; depth *= 2) {
        pm.pixelSize = depth;
        pm.bounds.right = CaptureWidth / (depth / 8);
        assert(capture(&c) && copies == 40 && copied == CaptureWidth && strstr(output, "image/png"));
    }
    puts("PASS capture spans, palette changes, damaged tables, partial PNG cancellation and recovery");
    return 0;
}
