#include "secure.h"
#include "glue.h"
#include "pink.h"
#include <monocypher.h>
#include "identity.h"
#include <Multiverse.h>
#include <stdio.h>
#include <string.h>

static WindowPtr window;
static ControlHandle button;
static bool active, loaded;
static int problem;
static unsigned digits;
static uint32_t last_input;
static uint32_t unlocked;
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

    if (problem && problem != BadCode) {
        snprintf(line, sizeof line, "Server off. Setup error %d.", problem);
        label(26, line);
        if (problem == NoFile)
            label(51, "Copy PinkMCP and MCP Identity to a local folder.");
        else if (problem == NoState)
            label(51, "Check Preferences. Do not delete any MCP TLS files.");
        else if (problem == Exhausted)
            label(51, "Get a fresh identity from Vega. All slots used.");
        else if (problem == BadClock || problem == BadChain) {
            label(51, "Check Date & Time and time zone on this Mac.");
            label(76, "Check certificate dates on Vega.");
        } else if (problem == -2)
            label(51, "Check TCP/IP. A private IPv4 address is required.");
        else
            label(51, "Check TCP/IP and the identity. Then relaunch.");
    } else if (!loaded) {
        label(26, "Enter the 32 characters from Unlock Code on Vega.");
        label(51, "Use 0-9 and A-F. Delete backs up. Escape clears.");
        char *p = line;
        for (unsigned i = 0; i < 32; i++) {
            if (i && i % 4 == 0)
                *p++ = ' ';
            *p++ = i < digits ? '*' : '_';
        }
        *p = 0;
        label(81, line);
        if (problem)
            label(110, "Wrong code or damaged identity. Try again.");
        else if (digits == 32)
            label(110, "Press Return to unlock. Sharing is still off.");
        else
            label(110, "Sharing is off. Command-Q cancels.");
    } else if (!active) {
        label(26, "Allow Vega to control this Mac for 15 minutes?");
        label(51, "Includes screen, input, clipboard, files and apps.");
        label(76, "Click Allow Control or press Command-L to start.");
        snprintf(line, sizeof line, "%u unlocks remaining. Command-Q cancels.", slots_left);
        label(106, line);
    } else {
        snprintf(line, sizeof line, "Control on     %s     TCP 19862", bound_ip());
        label(26, line);
        label(51, "https://" LAB_AUTHORITY "/mcp");
        snprintf(line, sizeof line, "%lu accepted     %lu rejected     TLS %d", accepted, rejected,
                 last_tls_error);
        label(76, line);
        snprintf(line, sizeof line, "%lu seconds left. Command-Q stops sharing.",
                 remote_consent() ? 900UL - (TickCount() - since) / 60UL : 0UL);
        label(106, line);
    }
    DrawControls(window);
}

static void input(unsigned c) {
    if (loaded || (problem && problem != BadCode))
        return;
    if (c == 27) {
        crypto_wipe(unlock_code, sizeof unlock_code);
        digits = 0;
    } else if (c == 8 || c == 127) {
        if (digits) {
            digits--;
            unlock_code[digits / 2] &= (digits & 1) ? 0xf0 : 0;
        }
    } else {
        if (digits >= 32)
            return;
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'a' && c <= 'f')
            c = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            c = c - 'A' + 10;
        else
            return;
        if (digits & 1)
            unlock_code[digits / 2] |= c;
        else
            unlock_code[digits / 2] = c << 4;
        digits++;
    }
    last_input = TickCount();
    problem = 0;
    HiliteControl(button, digits == 32 ? 0 : 255);
    draw();
}
static void toggle(void) {
    if (active || (problem && problem != BadCode)) {
        quitting = true;
        return;
    }
    ProcessSerialNumber me, front;
    if (GetCurrentProcess(&me) || GetFrontProcess(&front) || memcmp(&me, &front, sizeof me) || quitting)
        return;
    if (!loaded) {
        if (digits != 32)
            return;
        problem = secure_setup();
        digits = 0;
        loaded = !problem;
        if (loaded) {
            unlocked = TickCount();
            SetControlTitle(button, (Byte *)"\015Allow Control");
        } else {
            secure_teardown();
            if (problem == BadCode)
                HiliteControl(button, 255);
            else
                SetControlTitle(button, (Byte *)"\004Quit");
        }
        draw();
        return;
    }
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
    static uint32_t last_check;
    if (active && (uint32_t)(TickCount() - last_check) >= 60) {
        last_check = TickCount();
        if (!address_current())
            quitting = true;
    }
    if (digits && (uint32_t)(TickCount() - last_input) >= 120 * 60u)
        input(27);
    if (loaded && !active && (uint32_t)(TickCount() - unlocked) >= 120 * 60u)
        quitting = true;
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
        else if (!active && loaded && (ev.modifiers & cmdKey) && (ev.message & 255) == 'l')
            toggle();
        else if (!loaded && !(ev.modifiers & cmdKey)) {
            if ((ev.message & 255) == 13 && digits == 32)
                toggle();
            else
                input(ev.message & 255);
        }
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
    Rect r = {68, 36, 240, 532}, b = {127, 326, 154, 476};
    window = NewCWindow(NULL, &r, (Byte *)"\021Classic MCP HTTPS", true, 4, (WindowPtr)-1, true, 0);
    if (!window)
        return 1;
    SetPort(window);
    button = NewControl(window, &b, (Byte *)"\006Unlock", true, 0, 0, 0, 0, 0);
    if (!button)
        return 1;
    HiliteControl(button, 255);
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
    crypto_wipe(unlock_code, sizeof unlock_code);
    DisposeWindow(window);
    return 0;
}
