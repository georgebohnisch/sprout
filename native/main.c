#include "lab.h"
#include <Multiverse.h>
#include <stdio.h>
#include <string.h>

static WindowPtr window;
static ControlHandle button;
static bool active;
static int problem;
bool quitting;

About guest_about(void) {
    int32_t system = 0, ram = 0;
    Gestalt('sysv', &system);
    Gestalt('ram ', &ram);
    return (About){(system >> 8) & 255, (system >> 4) & 15, system & 15, TickCount(),
                   (uint32_t)ram / 1024};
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
        snprintf(line, sizeof line, "Listener off. Open Transport error %d.", problem);
        label(24, line);
        label(48, "Requires the isolated QEMU test network.");
    } else if (!active) {
        label(24, "Start the native MCP demo in this QEMU guest?");
        label(48, "Only ping, OS version, memory size and ticks.");
    } else {
        label(24, "Host URL    http://127.0.0.1:19861/mcp");
        snprintf(line, sizeof line, "HTTP   %lu accepted    %lu rejected", accepted, rejected);
        label(48, line);
    }
    label(78, "QEMU only    Read-only tools");
    DrawControls(window);
}

static void toggle(void) {
    if (active || problem) {
        quitting = true;
        return;
    }
    problem = start_listener();
    if (problem)
        stop_listener();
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
    if (!WaitNextEvent(everyEvent, &ev, ticks, NULL))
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
        else if (!active && !problem && (ev.message & 255) == 13)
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
    Rect r = {68, 36, 170, 438}, b = {62, 260, 86, 386};
    window = NewCWindow(NULL, &r, (Byte *)"\016Native MCP Lab", true, 4, (WindowPtr)-1, true, 0);
    if (!window)
        return 1;
    SetPort(window);
    button = NewControl(window, &b, (Byte *)"\012Start Demo", true, 0, 0, 0, 0, 0);
    if (!button)
        return 1;
    draw();
    uint32_t last = 0;
    while (!quitting) {
        pump(!active ? 30 : ((uint32_t)(TickCount() - last) < 90 ? 1 : 10));
        if (active && !quitting) {
            unsigned long before = accepted + rejected;
            serve_once();
            if (before != accepted + rejected && !quitting) {
                last = TickCount();
                draw();
            }
        }
    }
    stop_listener();
    DisposeWindow(window);
    return 0;
}
