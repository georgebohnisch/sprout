#include "bridge.h"
#include "monocypher.h"

bool quitting = false;
static WindowPtr window;
static ControlHandle button;
static bool active, attempted;
static int problem;
static bool pairing, typo;
static unsigned char digits[36];
static int entered;

void str255(Str255 out, const char *s) {
    size_t n = strlen(s);
    out[0] = n > 255 ? 255 : n;
    memcpy(out + 1, s, out[0]);
}

static void label(int y, const char *s) {
    Str255 p;
    str255(p, s);
    MoveTo(16, y);
    DrawString(p);
}

static void draw(void) {
    char line[96];
    SetPort(window);
    EraseRect(&window->portRect);
    if (pairing) {
        label(22, typo ? "Code did not match. Check all six groups."
                       : "Type the 6 groups from Pairing Code.txt");
        int pos = 0;
        for (int i = 0; i < 36; i++) {
            if (i && i % 6 == 0)
                line[pos++] = ' ';
            line[pos++] = i < entered ? "0123456789ABCDEF"[digits[i]] : '_';
        }
        line[pos] = 0;
        TextFont(4); /* Monaco */
        TextSize(9);
        label(45, line);
        TextFont(0);
        TextSize(0);
        label(81, "Delete edits. Esc clears.");
        crypto_wipe(line, sizeof line);
    } else if (problem == kNetworkVolume || problem == kUnknownVolume) {
        label(25, problem == kNetworkVolume ? "ClassicMCP is on a network disk."
                                            : "Cannot confirm this is a local disk.");
        label(47, "Copy it to your startup disk and open that copy.");
    } else if (problem) {
        snprintf(line, sizeof line, "%s failed (error %d).", startup_step, problem);
        label(25, line);
        label(47, "Check TCP/IP and use a writable local folder.");
    } else if (active) {
        snprintf(line, sizeof line, "Remote control on    %s  TCP %d", local_ip(), kPort);
        label(25, line);
        label(47, "Quit ClassicMCP to disconnect your computer.");
    } else {
        label(25, "Allow the paired computer to control this Mac?");
        label(47, "It can see the screen, use apps and change files.");
    }
    DrawControls(window);
}

/* Import a random, host-generated code at the local keyboard. The last
   two bytes check for transcription errors. Never replace an existing key. */
static int save_key(void) {
    uint8_t raw[18], file[36] = {0};
    for (int i = 0; i < 18; i++)
        raw[i] = 16 * digits[2 * i] + digits[2 * i + 1];
    crypto_blake2b(file, 32, raw, 16);
    typo = memcmp(raw + 16, file, 2) != 0;
    crypto_wipe(raw, sizeof raw);
    FSSpec spec;
    int err = 0;
    if (!typo) {
        err = key_file(&spec);
        if (err == fnfErr) {
            startup_step = "Create Classic Key";
            err = FSpCreate(&spec, 'CMCP', 'DATA', 0);
        } else if (!err)
            err = dupFNErr;
        if (!err) {
            int16_t fd;
            err = FSpOpenDF(&spec, fsWrPerm, &fd);
            if (!err) {
                int32_t n = sizeof file;
                err = FSWrite(fd, &n, file);
                int closeErr = FSClose(fd);
                if (!err)
                    err = n == sizeof file ? closeErr : dskFulErr;
            }
            if (err)
                FSpDelete(&spec);
        }
        crypto_wipe(digits, sizeof digits);
    }
    crypto_wipe(file, sizeof file);
    return err;
}

static void edit_code(int c) {
    typo = false;
    if (c == 27)
        entered = 0;
    else if (c == 8 && entered)
        entered--;
    else if (entered < 36) {
        if (c >= 'a' && c <= 'f')
            c -= 32;
        if (c >= '0' && c <= '9')
            digits[entered++] = c - '0';
        else if (c >= 'A' && c <= 'F')
            digits[entered++] = c - 'A' + 10;
    }
    draw();
}

static void toggle(void) {
    if (attempted) {
        quitting = true;
        return;
    }
    if (pairing) {
        if (entered != 36) {
            SysBeep(1);
            return;
        }
        problem = save_key();
        if (!typo) {
            pairing = false;
            attempted = problem != 0;
            SetControlTitle(button, problem ? (Byte *)"\004Quit" : (Byte *)"\015Allow Control");
        }
        draw();
        return;
    }
    attempted = true;
    problem = start_network();
    active = problem == 0;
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
        else if (!attempted && ((ev.message & 255) == 13 || (ev.message & 255) == 3))
            toggle();
        else if (pairing && !(ev.modifiers & cmdKey))
            edit_code(ev.message & 255);
        break;
    case mouseDown:
        switch (FindWindow(ev.where, &w)) {
        case inMenuBar:
            if (MenuSelect(ev.where) == ((129L << 16) | 1))
                quitting = true;
            HiliteMenu(0);
            break;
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
        }
        break;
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
    MenuHandle apple = NewMenu(128, (Byte *)"\001\024");
    InsertMenu(apple, 0);
    MenuHandle file = NewMenu(129, (Byte *)"\004File");
    AppendMenu(file, (Byte *)"\006Quit/Q");
    InsertMenu(file, 0);
    DrawMenuBar();
    Rect r = {68, 36, 171, 392}, b = {65, 218, 87, 338};
    window = NewCWindow(NULL, &r, (Byte *)"\013Classic MCP", true, 4, (WindowPtr)-1, true, 0);
    if (!window)
        return 1;
    SetPort(window);
    FSSpec spec;
    problem = key_file(&spec);
    pairing = problem == fnfErr;
    if (pairing)
        problem = 0;
    attempted = problem != 0;
    button = NewControl(window, &b,
                        pairing   ? (Byte *)"\004Pair"
                        : problem ? (Byte *)"\004Quit"
                                  : (Byte *)"\015Allow Control",
                        true, 0, 0, 0, 0, 0);
    if (!button)
        return 1;
    while (!quitting) {
        pump(active ? sleep_ticks() : 30);
        if (active && !quitting)
            network_step();
    }
    stop_network();
    crypto_wipe(digits, sizeof digits);
    DisposeWindow(window);
    return 0;
}
