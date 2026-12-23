#include "secure.h"
#include "glue.h"
#include "identity.h"
#include <Multiverse.h>
#include <stdio.h>
#include <string.h>

static WindowPtr window;
static ControlHandle button;
static bool active, loaded;
static int problem;
bool quitting;

static uint32_t since;
bool remote_consent(void) {
    return active && !quitting && (uint32_t)(TickCount() - since) < 15 * 60 * 60u;
}

static void label(int y, const char *text) {
    MoveTo(14, y);
    DrawText((Ptr)text, 0, (int16_t)strlen(text));
}

static void draw(void) {
    char line[86];
    SetPort(window);
    EraseRect(&window->portRect);
    if (problem) {
        snprintf(line, sizeof line, "Server off. Setup error %d.", problem);
        label(26, line);
        label(51, "Restart with fresh QEMU test credentials.");
    } else if (!active) {
        label(26, "Allow this run's certified client to control the Mac?");
        label(51, "Includes screen, input, clipboard, files and apps.");
        label(76, "Press A to allow 15 minutes. Command-Q cancels.");
    } else {
        label(26, "HTTPS    127.0.0.1:19862/mcp    Client certificate required");
        snprintf(line, sizeof line, "%lu accepted    %lu rejected    TLS %d", accepted, rejected,
                 last_tls_error);
        label(51, line);
        snprintf(line, sizeof line, "%lu seconds left     Free heap %ld KiB",
                 remote_consent() ? 900UL - (TickCount() - since) / 60UL : 0UL, (long)FreeMem() / 1024);
        label(76, line);
    }
    /* Test-only screen crop at (60,164), 128 by 32. */
    Rect black = {96, 24, 128, 88}, white = {96, 88, 128, 152};
    PaintRect(&black);
    EraseRect(&white);
    DrawControls(window);
}

static void toggle(void) {
    if (active || problem) {
        quitting = true;
        return;
    }
    ProcessSerialNumber me, front;
    if (GetCurrentProcess(&me) || GetFrontProcess(&front) || memcmp(&me, &front, sizeof me) || quitting)
        return;
    since = TickCount();
    problem = loaded && keys_absent() ? start_listener() : -106;
    if (problem) {
        stop_listener();
        secure_teardown();
        loaded = false;
    }
    active = !problem;
    SetControlTitle(button, active ? (Byte *)"\013Stop & Quit" : (Byte *)"\004Quit");
    draw();
}

static pascal OSErr quit_event(const AppleEvent *event, AppleEvent *reply, int32_t ref) {
    (void)event;
    (void)reply;
    (void)ref;
    quitting = true;
    return noErr;
}

void pump(int ticks) {
    EventRecord ev;
    bool gotEvent = WaitNextEvent(everyEvent, &ev, ticks, NULL);
    /* The Toolbox also yields here during long input and file operations.
       Make expiry visible to those loops at the same point as Command-Q. */
    if (active && !remote_consent())
        quitting = true;
    if (!gotEvent || quitting)
        return;
    WindowPtr w;
    ControlHandle c;
    switch (ev.what) {
    case updateEvt:
        w = (WindowPtr)ev.message;
        BeginUpdate(w);
        if (w == window)
            draw();
        EndUpdate(w);
        break;
    case kHighLevelEvent:
        AEProcessAppleEvent(&ev);
        break;
    case keyDown:
        if ((ev.modifiers & cmdKey) && (ev.message & 255) == 'q')
            quitting = true;
        else if (!active && !problem && (ev.message & 255) == 'a')
            toggle();
        break;
    case mouseDown:
        switch (FindWindow(ev.where, &w)) {
        case inGoAway:
            if (TrackGoAway(w, ev.where))
                quitting = true;
            break;
        case inDrag: {
            Rect bounds = (*GetMainDevice())->gdRect;
            bounds.top += 20;
            DragWindow(w, ev.where, &bounds);
            break;
        }
        case inContent:
            if (w != FrontWindow()) {
                SelectWindow(w);
                break;
            }
            SetPort(w);
            GlobalToLocal(&ev.where);
            if (FindControl(ev.where, w, &c) && c == button && TrackControl(c, ev.where, NULL))
                toggle();
            break;
        case inMenuBar:
            if (MenuSelect(ev.where) == ((129L << 16) | 1))
                quitting = true;
            HiliteMenu(0);
            break;
        }
    }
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
    MenuHandle menu = NewMenu(129, (Byte *)"\004File");
    AppendMenu(menu, (Byte *)"\006Quit/Q");
    InsertMenu(menu, 0);
    DrawMenuBar();
    Rect r = {68, 36, 216, 504}, b = {98, 294, 124, 444};
    window = NewCWindow(NULL, &r, (Byte *)"\021Classic MCP HTTPS", true, 4, (WindowPtr)-1, true, 0);
    if (!window)
        return 1;
    SetPort(window);
    button = NewControl(window, &b, (Byte *)"\015Allow Control", true, 0, 0, 0, 0, 0);
    if (!button)
        return 1;
    /* Import and eject the disposable key disc first. The listener remains
       closed until a deliberate action in this foreground window. */
    problem = secure_setup();
    loaded = !problem;
    if (problem) {
        secure_teardown();
        SetControlTitle(button, (Byte *)"\004Quit");
    }
    draw();
    uint32_t last = 0, painted = 0;
    while (!quitting) {
        pump(!active ? 30 : ((uint32_t)(TickCount() - last) < 90 ? 1 : 10));
        if (active && !quitting) {
            unsigned long before = accepted + rejected;
            expire_upload();
            serve_once();
            if (before != accepted + rejected)
                last = TickCount();
            if ((before != accepted + rejected || (uint32_t)(TickCount() - painted) >= 60) &&
                !quitting) {
                painted = TickCount();
                draw();
            }
        }
    }
    stop_listener();
    if (loaded)
        secure_teardown();
    DisposeWindow(window);
    return 0;
}
