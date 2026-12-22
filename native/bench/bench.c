#include "bench.h"
#include <stdio.h>
#include <string.h>

/* No input source other than the foreground Run button / R keystroke.
   The fixture runner owns every request. No Apple event evaluates a tool. */
bool quitting;
static bool approved, started, finished;
static WindowPtr w;
static ControlHandle button;
static int results[ToolCount], checks, first_error;
static long start_heap, end_heap;
bool bench_consent(void) {
    return approved && !quitting && !finished;
}
static void label(int x, int y, const char *s) {
    MoveTo(x, y);
    DrawText((Ptr)s, 0, strlen(s));
}
Point test_crop(void) {
    SetPort(w);
    Point p = {392, 24};
    LocalToGlobal(&p);
    return p;
}
static void draw(void) {
    SetPort(w);
    EraseRect(&w->portRect);
    char line[160];
    int count = 0;
    for (int i = 0; i < ToolCount; i++)
        if (results[i] > 0)
            count++;
    if (!started) {
        label(20, 26, "Offline tests only. Use a disposable QEMU snapshot.");
        label(20, 50, "Run 30 tools with a test window and temporary guest files?");
        label(20, 74, "This changes the test clipboard, types, clicks and launches ToolTarget.");
        label(20, 98, "Press R or click Run Tests to consent. Command-Q cancels.");
    } else {
        snprintf(line, sizeof line, "%s    %d / %d tools passed    %d extra checks    %s",
                 finished ? "Finished" : "Running", count, ToolCount, checks,
                 first_error ? "Check failures below" : "");
        label(20, 26, line);
        for (int i = 0; i < ToolCount; i++) {
            int x = 24 + (i / 15) * 384, y = 60 + (i % 15) * 22;
            if (results[i] < 0)
                snprintf(line, sizeof line, "FAIL %d    %s", -results[i], tools[i].name);
            else
                snprintf(line, sizeof line, "%s    %s", results[i] ? "PASS" : "wait", tools[i].name);
            label(x, y, line);
            /* Read back only these fixed result marks through QMP. */
            Rect mark = {y - 9, x - 14, y - 1, x - 6};
            if (results[i] > 0)
                PaintRect(&mark);
            else
                FrameRect(&mark);
        }
        if (finished && !first_error && checks >= 16 && count == ToolCount) {
            Rect verified = {16, 6, 24, 14};
            PaintRect(&verified);
        }
        if (first_error)
            snprintf(line, sizeof line, "First failing check at cases.c line %d", first_error);
        else
            snprintf(line, sizeof line, "Free heap in KiB    before %ld    after %ld", start_heap,
                     end_heap);
        label(174, 415, line);
        label(24, 458, "Local test only    No TCP    Command-Q to quit");
    }
    Rect black = {392, 24, 424, 88};
    PaintRect(&black);
    Rect white = {392, 88, 424, 152};
    EraseRect(&white);
    DrawControls(w);
}
void record(enum ToolID id, bool success, int line) {
    if (!success) {
        if (!first_error)
            first_error = line;
        results[id] = -line;
    } else if (!results[id])
        results[id] = 1;
    draw();
}
void guard(bool success, int line) {
    if (success)
        checks++;
    else if (!first_error)
        first_error = line;
}
static void accept(void) {
    if (finished) {
        quitting = true;
        return;
    }
    if (started || quitting)
        return;
    ProcessSerialNumber me, front;
    if (GetCurrentProcess(&me) || GetFrontProcess(&front) || memcmp(&me, &front, sizeof me))
        return;
    approved = started = true;
    HideControl(button);
    draw();
}
static pascal OSErr quit_event(const AppleEvent *e, AppleEvent *reply, int32_t ref) {
    (void)e;
    (void)reply;
    (void)ref;
    quitting = true;
    return noErr;
}
void pump(int ticks) {
    EventRecord ev;
    if (!WaitNextEvent(everyEvent, &ev, ticks, NULL))
        return;
    WindowPtr window;
    ControlHandle c;
    switch (ev.what) {
    case updateEvt:
        window = (WindowPtr)ev.message;
        BeginUpdate(window);
        if (window == w)
            draw();
        EndUpdate(window);
        break;
    case kHighLevelEvent:
        AEProcessAppleEvent(&ev);
        break;
    case keyDown:
        if ((ev.modifiers & cmdKey) && (ev.message & 255) == 'q')
            quitting = true;
        else if (!(ev.modifiers & cmdKey) && (ev.message & 255) == 'r' && !started)
            accept();
        break;
    case mouseDown:
        if (FindWindow(ev.where, &window) == inContent && window == w) {
            if (window != FrontWindow()) {
                SelectWindow(window);
                break;
            }
            SetPort(w);
            GlobalToLocal(&ev.where);
            if (FindControl(ev.where, w, &c) && c == button && TrackControl(c, ev.where, NULL))
                accept();
        }
        break;
    }
}
void wait_ticks(unsigned ticks) {
    uint32_t t = TickCount();
    while (!quitting && (uint32_t)(TickCount() - t) < ticks)
        pump(1);
}
int main(void) {
    MaxApplZone();
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(NULL);
    InitCursor();
    AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, NewAEEventHandlerUPP(quit_event), 0,
                          false);
    MenuHandle file = NewMenu(129, (Byte *)"\004File");
    AppendMenu(file, (Byte *)"\006Quit/Q");
    InsertMenu(file, 0);
    DrawMenuBar();
    Rect r = {74, 88, 580, 886}, b = {456, 618, 482, 770};
    w = NewCWindow(NULL, &r, (Byte *)"\022Native Tools Bench", true, 4, (WindowPtr)-1, false, 0);
    if (!w)
        return 1;
    SetPort(w);
    button = NewControl(w, &b, (Byte *)"\011Run Tests", true, 0, 0, 0, 0, 0);
    if (!button)
        return 1;
    draw();
    while (!quitting && !started)
        pump(20);
    if (approved && !quitting) {
        start_heap = (long)FreeMem() / 1024;
        exercise();
        approved = false;
        discard_upload();
        png_reset();
        finished = true;
        ProcessSerialNumber me;
        if (!GetCurrentProcess(&me))
            SetFrontProcess(&me);
        end_heap = (long)FreeMem() / 1024;
        SetControlTitle(button, (Byte *)"\004Quit");
        ShowControl(button);
        draw();
    }
    while (!quitting)
        pump(30);
    DisposeWindow(w);
    return 0;
}
