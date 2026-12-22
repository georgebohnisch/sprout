/* Classic Window, Control and Menu Manager UI. The data areas redraw only
   when the log changes, with no backing bitmap or persistent line strings. */
#include "windows.h"
#include "secure.h"
#include "startup.h"
#include <stdio.h>
#include <string.h>

enum {
    geneva = 3,
    monaco = 4,
    MainWidth = 326,
    MainHeight = 96,
    LogWidth = 436,
    LogHeight = 198,
    Header = 20,
    Footer = 32,
    RowHeight = 14,
    Bar = 15,
    FileID = 129,
    WindowID = 130,
    EditID = 131
};
static WindowPtr statusWindow, logWindow;
static ControlHandle primary, secondary, clearButton, scrollBar;
static ControlActionUPP scrollProc;
static MenuHandle fileMenu, windowMenu;
static bool showing, following = true, sharedBefore;
static int first;
static uint32_t displayed, lastDraw, priorTotal, priorCount;
static RgnHandle savedClip;

static RGBColor black = {0, 0, 0}, white = {65535, 65535, 65535};
static RGBColor platinum = {0xdddd, 0xdddd, 0xdddd}, shade = {0x8888, 0x8888, 0x8888},
                darkGray = {0x5555, 0x5555, 0x5555}, green = {0, 0x6868, 0x2020},
                red = {0xa0a0, 0x1111, 0x1111}, blue = {0, 0x3333, 0x9999};

static void font(int id, int size, int style) {
    TextFont(id);
    TextSize(size);
    TextFace(style);
    TextMode(srcCopy);
}
static void text(int x, int y, const char *s) {
    MoveTo(x, y);
    DrawText((Ptr)s, 0, (int16_t)strlen(s));
}
static int width_of(const char *s) {
    return TextWidth((Ptr)s, 0, (int16_t)strlen(s));
}
static void right_text(int x, int y, const char *s) {
    text(x - width_of(s), y, s);
}
static void rule(int left, int right, int y) {
    RGBForeColor(&shade);
    MoveTo(left, y);
    LineTo(right, y);
    RGBForeColor(&white);
    MoveTo(left, y + 1);
    LineTo(right, y + 1);
    RGBForeColor(&black);
}
static void paint_rect(Rect r, RGBColor *bg) {
    RGBBackColor(bg);
    EraseRect(&r);
}
static StringPtr pascal_text(const char *s, Str255 buf) {
    size_t n = strlen(s);
    buf[0] = n;
    memcpy(buf + 1, s, n);
    return buf;
}
static void title(ControlHandle button, const char *s) {
    Str255 buf;
    SetControlTitle(button, pascal_text(s, buf));
}
static void item(MenuHandle menu, const char *s) {
    Str255 buf;
    AppendMenu(menu, pascal_text(s, buf));
}
static void led(void) {
    RGBColor on = {0, 0xbaba, 0x3232}, off = {0x9999, 0x9999, 0x9999}, amber = {0xffff, 0xaaaa, 0};
    Rect r = {9, 11, 22, 24};
    RGBForeColor(&white);
    OffsetRect(&r, 0, 1);
    FrameOval(&r);
    OffsetRect(&r, 0, -1);
    RGBForeColor(panel.phase == Serving        ? &on
                 : panel.phase == SetupFailure ? &red
                 : panel.phase == EnterCode    ? &off
                                               : &amber);
    PaintOval(&r);
    RGBForeColor(&darkGray);
    FrameOval(&r);
    RGBForeColor(&white);
    MoveTo(15, 12);
    LineTo(17, 12);
    MoveTo(14, 13);
    LineTo(14, 14);
    RGBForeColor(&black);
}
static void heading(const char *s) {
    led();
    font(0, 12, 0);
    text(30, 20, s);
    font(geneva, 10, 0);
}
static void entry(void) {
    heading("Unlock PinkMCP");
    char count[16];
    snprintf(count, sizeof count, "%u of 32", panel.digits);
    RGBForeColor(&darkGray);
    right_text(MainWidth - 12, 19, count);
    Rect field = {27, 11, 47, MainWidth - 11};
    paint_rect(field, &white);
    RGBForeColor(&shade);
    FrameRect(&field);
    font(monaco, 9, 0);
    for (unsigned group = 0; group < 8; group++) {
        int x = 17 + 37 * group;
        for (unsigned j = 0; j < 4; j++) {
            unsigned digit = group * 4 + j;
            RGBForeColor(digit < panel.digits ? &black : digit == panel.digits ? &blue : &shade);
            text(x + 7 * j, 40, digit < panel.digits ? "\245" : "_");
        }
    }
    RGBBackColor(&platinum);
    RGBForeColor(panel.problem ? &red : &black);
    font(geneva, 10, 0);
    text(12, 59,
         panel.problem        ? "Check the code and MCP Identity. Try again."
         : panel.digits == 32 ? "Press Return to unlock. Sharing is still off."
                              : "Type the 8 groups from Vega. Esc clears the code.");
    RGBForeColor(&black);
}
static void statistics(void) {
    char s[32];
    Rect band = {25, 6, 49, MainWidth - 6};
    paint_rect(band, &platinum);
    font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    text(12, 41, "Requests");
    text(133, 41, "Errors");
    text(242, 41, "Port");
    RGBForeColor(&black);
    snprintf(s, sizeof s, "%lu", (unsigned long)log_stats.requests);
    text(66, 41, s);
    snprintf(s, sizeof s, "%lu", (unsigned long)log_stats.errors);
    if (log_stats.errors)
        RGBForeColor(&red);
    text(172, 41, s);
    RGBForeColor(&black);
    text(271, 41, "19862");
}
static void draw_status(void) {
    SetPort(statusWindow);
    paint_rect(statusWindow->portRect, &platinum);
    RGBForeColor(&black);
    switch (panel.phase) {
    case EnterCode:
        entry();
        break;
    case AskControl: {
        heading("Allow remote control?");
        char s[44];
        snprintf(s, sizeof s, "%u unlocks left", slots_left);
        RGBForeColor(&darkGray);
        right_text(MainWidth - 12, 19, s);
        RGBForeColor(&black);
        text(12, 39, "Vega can use the screen, keyboard, clipboard,");
        text(12, 54, "files and applications until you stop sharing.");
        break;
    }
    case Serving:
        heading("Sharing On");
        RGBForeColor(&darkGray);
        text(143, 19, "IP address");
        RGBForeColor(&black);
        font(monaco, 9, 0);
        right_text(MainWidth - 13, 19, bound_ip());
        statistics();
        rule(11, MainWidth - 12, 52);
        break;
    case Paused:
        heading("Sharing Off");
        text(12, 39,
             panel.problem ? "Could not start sharing. Check TCP/IP."
                           : "The network address changed. Sharing stopped.");
        text(12, 54, "Check the private network, then allow control.");
        break;
    case SetupFailure: {
        heading("Sharing Off");
        char s[40];
        snprintf(s, sizeof s, "Error %d", panel.problem);
        RGBForeColor(&red);
        right_text(MainWidth - 12, 19, s);
        RGBForeColor(&black);
        if (panel.problem == NoFile) {
            text(12, 39, "Copy PinkMCP and MCP Identity to the same");
            text(12, 54, "folder on this Mac's hard disk.");
        } else if (panel.problem == NoState || panel.problem == Exhausted) {
            text(12, 39,
                 panel.problem == NoState ? "Check write access to Preferences."
                                          : "All unlocks used. Request a new identity.");
            text(12, 54, "Keep the MCP TLS files in Preferences.");
        } else {
            text(12, 39, "Check Date & Time and the time zone on this Mac.");
            text(12, 54, "Verify the certificate on Vega, then try again.");
        }
        break;
    }
    }
    font(0, 12, 0);
    RGBForeColor(&black);
    DrawControls(statusWindow);
}

static int rows(void) {
    return (logWindow->portRect.bottom - Header - Footer) / RowHeight;
}
static int limit(void) {
    int last = (int)log_stats.count - rows();
    return last > 0 ? last : 0;
}
static void position_log(void) {
    int last = limit();
    if (following || first > last)
        first = last;
    if (first < 0)
        first = 0;
    following = first == last;
    if (GetControlMaximum(scrollBar) != last)
        SetControlMaximum(scrollBar, last);
    if (GetControlValue(scrollBar) != first)
        SetControlValue(scrollBar, first);
    HiliteControl(scrollBar, last ? 0 : 255);
}
static void header_cell(int x, const char *name) {
    if (x > 8) {
        RGBForeColor(&shade);
        MoveTo(x - 5, 2);
        LineTo(x - 5, Header - 4);
        RGBForeColor(&white);
        MoveTo(x - 4, 2);
        LineTo(x - 4, Header - 4);
    }
    RGBForeColor(&black);
    text(x, 14, name);
}
static void draw_head(void) {
    int right = logWindow->portRect.right - Bar;
    paint_rect((Rect){0, 0, Header, right}, &platinum);
    font(geneva, 10, 0);
    header_cell(7, "Time");
    header_cell(66, "Client IP");
    header_cell(166, "Method or Tool");
    if (right >= 465)
        header_cell(right - 102, "Bytes");
    header_cell(right - 54, "Result");
    rule(0, right - 1, Header - 2);
}
static void draw_rows(void) {
    int right = logWindow->portRect.right - Bar;
    int bottom = logWindow->portRect.bottom - Footer;
    paint_rect((Rect){Header, 0, bottom, right}, &white);
    int shown = 0;
    font(monaco, 9, 0);
    for (int i = 0; i < rows(); i++) {
        const LogRow *row = activity_row(first + i);
        if (!row)
            break;
        int baseline = Header + 11 + RowHeight * i;
        char s[80];
        uint32_t t = row->seconds % 86400UL;
        snprintf(s, sizeof s, "%02u:%02u:%02u", (unsigned)(t / 3600), (unsigned)(t / 60 % 60),
                 (unsigned)(t % 60));
        RGBForeColor(&darkGray);
        text(7, baseline, s);
        uint32_t p = row->peer;
        snprintf(s, sizeof s, "%u.%u.%u.%u", (unsigned)(p >> 24), (unsigned)(p >> 16) & 255,
                 (unsigned)(p >> 8) & 255, (unsigned)p & 255);
        RGBForeColor(&black);
        text(66, baseline, p ? s : "-");
        snprintf(s, sizeof s, "%s%s", row->kind >= LogToolBase ? "classic_mac_" : "",
                 activity_name(row->kind));
        text(166, baseline, s);
        if (right >= 465) {
            snprintf(s, sizeof s, "%u", (unsigned)row->bytes);
            right_text(right - 67, baseline, row->bytes ? s : "-");
        }
        RGBForeColor(row->result == LogOK ? &green : row->result == LogRunning ? &blue : &red);
        text(right - 54, baseline, activity_result(row->result));
        shown++;
    }
    font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (!shown) {
        const char *empty = panel.phase == Serving ? "Waiting for requests..." : "Sharing is off.";
        text((right - width_of(empty)) / 2, (bottom + Header) / 2 + 4, empty);
    }
    paint_rect((Rect){bottom, 0, bottom + Footer, right - 96}, &platinum);
    rule(0, right - 96, bottom);
    char summary[72];
    if (shown)
        snprintf(summary, sizeof summary, "%d-%d of %u     %s", first + 1, first + shown,
                 log_stats.count, following ? "Following latest" : "Scroll to end for latest");
    else
        snprintf(summary, sizeof summary, "History holds the last %d requests.", HistoryCapacity);
    RGBForeColor(&darkGray);
    text(9, bottom + 20, summary);
    RGBForeColor(&black);
    font(0, 12, 0);
}
static void draw_log(void) {
    SetPort(logWindow);
    paint_rect(logWindow->portRect, &platinum);
    draw_head();
    int bottom = logWindow->portRect.bottom, right = logWindow->portRect.right;
    rule(0, right - Bar - 1, bottom - Footer);
    position_log();
    draw_rows();
    DrawControls(logWindow);
    Rect corner = {bottom - Bar, right - Bar, bottom, right};
    GetClip(savedClip);
    ClipRect(&corner);
    DrawGrowIcon(logWindow);
    SetClip(savedClip);
}
static void scroll_to(int row) {
    first = row;
    following = false;
    position_log();
    draw_rows();
}
static pascal void scroll_action(ControlHandle bar, int16_t part) {
    if (bar != scrollBar)
        return;
    switch (part) {
    case inUpButton:
        scroll_to(first - 1);
        break;
    case inDownButton:
        scroll_to(first + 1);
        break;
    case inPageUp:
        scroll_to(first - rows() + 1);
        break;
    case inPageDown:
        scroll_to(first + rows() - 1);
        break;
    }
}
static void grow_log(Point where) {
    Rect bounds = (*GetMainDevice())->gdRect;
    Rect limits = {Header + Footer + RowHeight * 4, LogWidth, bounds.bottom - 45, bounds.right - 8};
    int32_t size = GrowWindow(logWindow, where, &limits);
    if (!size)
        return;
    int width = size & 65535, height = (uint32_t)size >> 16;
    SetPort(logWindow);
    HideControl(scrollBar);
    HideControl(clearButton);
    SizeWindow(logWindow, width, height, true);
    MoveControl(scrollBar, width - Bar, -1);
    SizeControl(scrollBar, 16, height - Bar + 1);
    MoveControl(clearButton, width - Bar - 84, height - 26);
    ShowControl(scrollBar);
    ShowControl(clearButton);
    InvalRect(&logWindow->portRect);
}

/* Follow the newest entry unless the user scrolled back. Keep an older
   page still as entries roll off the head of the circular buffer. */
void refresh_windows(void) {
    if (displayed == log_stats.revision || (uint32_t)(TickCount() - lastDraw) < 12)
        return;
    lastDraw = TickCount();
    displayed = log_stats.revision;
    if (!following) {
        uint32_t lost = log_stats.requests - priorTotal + priorCount - log_stats.count;
        first = lost >= (unsigned)first ? 0 : first - (int)lost;
    }
    priorTotal = log_stats.requests;
    priorCount = log_stats.count;
    GrafPtr saved;
    GetPort(&saved);
    /* A covered window gets an update event when it becomes visible. */
    if (panel.phase == Serving && !EmptyRgn(statusWindow->visRgn)) {
        SetPort(statusWindow);
        statistics();
        font(0, 12, 0);
    }
    if (showing && !EmptyRgn(logWindow->visRgn)) {
        SetPort(logWindow);
        position_log();
        draw_rows();
    }
    SetPort(saved);
}
static void clear_log(void) {
    activity_clear();
    first = 0;
    following = true;
    priorCount = log_stats.count;
    priorTotal = log_stats.requests;
    lastDraw = TickCount() - 12;
    refresh_windows();
}

static WindowPtr preferences;
static ControlHandle launch, done;
static bool preferencesOpen;
static StartupSetting startup;

static void draw_preferences(void) {
    SetPort(preferences);
    paint_rect(preferences->portRect, &platinum);
    RGBForeColor(&black);
    font(geneva, 10, 0);
    text(16, 46, "Opens PinkMCP when this Mac starts up.");
    text(16, 62, "Unlock and Allow Control are still required.");
    rule(12, 324, 74);
    if (startup.problem) {
        RGBForeColor(&red);
        switch (startup.problem) {
        case StartupManual:
            text(14, 94, "Managed in the Finder.");
            text(14, 109, "Check Startup Items for extra copies.");
            break;
        case StartupConflict:
        case dupFNErr:
            text(14, 94, "Startup item already in use.");
            text(14, 109, "Check the alias in the Finder.");
            break;
        case StartupUnsafe:
            text(14, 94, "Check the location of PinkMCP.");
            text(14, 109, "Use a local application on this Mac.");
            break;
        default: {
            char message[48];
            snprintf(message, sizeof message, "Check Startup Items (error %d).", startup.problem);
            text(14, 94, message);
            text(14, 109, "Reopen Preferences to try again.");
            break;
        }
        }
    } else {
        RGBForeColor(&darkGray);
        text(14, 94, startup.enabled ? "Startup alias is on." : "Startup alias is off.");
        text(14, 109,
             startup.enabled ? "In this Mac's Startup Items folder."
                             : "Changes take effect immediately.");
    }
    font(0, 12, 0);
    RGBForeColor(&black);
    DrawControls(preferences);
}
static void read_setting(int operation) {
    SetPort(preferences);
    startup = startup_setting(operation);
    SetControlValue(launch, startup.enabled);
    HiliteControl(launch, startup.problem ? 255 : 0);
    draw_preferences();
}
static void show_preferences(bool open) {
    preferencesOpen = open;
    if (open) {
        ShowWindow(preferences);
        SelectWindow(preferences);
        read_setting(-1);
    } else
        HideWindow(preferences);
    if (open || showing)
        EnableItem(fileMenu, 1);
    else
        DisableItem(fileMenu, 1);
}

static void show_log(bool open, bool focus) {
    showing = open;
    if (open) {
        ShowWindow(logWindow);
        SelectWindow(focus ? logWindow : statusWindow);
        SetPort(logWindow);
        InvalRect(&logWindow->portRect);
    } else {
        HideWindow(logWindow);
        SelectWindow(statusWindow);
    }
    SetPort(statusWindow);
    if (panel.phase == Serving || panel.phase == Paused)
        title(secondary, open ? "Hide Log" : "Show Log");
    if (open || preferencesOpen)
        EnableItem(fileMenu, 1);
    else
        DisableItem(fileMenu, 1);
}
void panel_changed(void) {
    static int priorPhase = -1;
    SetPort(statusWindow);
    if (priorPhase != (int)panel.phase) {
        priorPhase = panel.phase;
        title(primary, panel.phase == EnterCode      ? "Unlock"
                       : panel.phase == Serving      ? "Stop & Quit"
                       : panel.phase == SetupFailure ? "Quit"
                                                     : "Allow Control");
        if (panel.phase == SetupFailure)
            HideControl(secondary);
        else if (panel.phase == Paused || panel.phase == Serving)
            title(secondary, showing ? "Hide Log" : "Show Log");
        if (panel.phase == Serving && !sharedBefore) {
            sharedBefore = true;
            EnableItem(windowMenu, 2);
            EnableItem(windowMenu, 4);
            show_log(true, false);
        }
        if (showing) {
            SetPort(logWindow);
            InvalRect(&logWindow->portRect);
            SetPort(statusWindow);
        }
    }
    HiliteControl(primary, panel.phase == EnterCode && panel.digits < 32 ? 255 : 0);
    draw_status();
}
static void menu_choice(int32_t choice) {
    int menu = (uint32_t)choice >> 16, number = choice & 65535;
    HiliteMenu(0);
    if (menu == FileID) {
        if (number == 1) {
            if (FrontWindow() == preferences)
                show_preferences(false);
            else if (showing)
                show_log(false, false);
        }
        if (number == 3)
            quitting = true;
    } else if (menu == EditID && number == 1)
        show_preferences(true);
    else if (menu == WindowID) {
        if (number == 1)
            SelectWindow(statusWindow);
        if (number == 2 && sharedBefore)
            show_log(true, true);
        if (number == 4 && sharedBefore)
            clear_log();
    }
}
static void key_event(EventRecord *event) {
    unsigned key = event->message & 255;
    if (event->modifiers & cmdKey) {
        if (event->what == autoKey)
            return;
        if (key == ',')
            show_preferences(true);
        else if (key == 'l' && (panel.phase == AskControl || panel.phase == Paused) &&
                 FrontWindow() == statusWindow)
            primary_action();
        else
            menu_choice(MenuKey(key));
        return;
    }
    if (FrontWindow() == preferences) {
        if (event->what == keyDown && (key == 27 || key == 13 || key == 3))
            show_preferences(false);
        else if (event->what == keyDown && key == 32 && !startup.problem)
            read_setting(!startup.enabled);
    } else if (FrontWindow() == logWindow) {
        SetPort(logWindow);
        switch (key) {
        case 30:
            scroll_to(first - 1);
            break;
        case 31:
            scroll_to(first + 1);
            break;
        case 11:
            scroll_to(first - rows() + 1);
            break;
        case 12:
            scroll_to(first + rows() - 1);
            break;
        case 1:
            scroll_to(0);
            break;
        case 4:
            scroll_to(limit());
            break;
        }
    } else if (panel.phase == EnterCode && event->what == keyDown) {
        if (key == 13 || key == 3)
            primary_action();
        else
            code_input(key);
    }
}
static void mouse_event(Point where) {
    WindowPtr w;
    ControlHandle c;
    int area = FindWindow(where, &w);
    if (area == inMenuBar) {
        menu_choice(MenuSelect(where));
        return;
    }
    if (w != statusWindow && w != logWindow && w != preferences)
        return;
    SetPort(w);
    switch (area) {
    case inGoAway:
        if (TrackGoAway(w, where)) {
            if (w == preferences)
                show_preferences(false);
            else if (w == logWindow)
                show_log(false, false);
            else
                quitting = true;
        }
        break;
    case inDrag: {
        Rect bounds = (*GetMainDevice())->gdRect;
        bounds.top += 20;
        DragWindow(w, where, &bounds);
        break;
    }
    case inGrow:
        if (w == logWindow)
            grow_log(where);
        break;
    case inContent: {
        if (w != FrontWindow()) {
            SelectWindow(w);
            break;
        }
        GlobalToLocal(&where);
        int part = FindControl(where, w, &c);
        if (!part)
            break;
        if (c == scrollBar) {
            if (part == inThumb) {
                if (TrackControl(c, where, NULL))
                    scroll_to(GetControlValue(c));
            } else
                TrackControl(c, where, scrollProc);
        } else if (TrackControl(c, where, NULL)) {
            if (c == done)
                show_preferences(false);
            else if (c == launch && !startup.problem)
                read_setting(!startup.enabled);
            else if (c == primary)
                primary_action();
            else if (c == secondary) {
                if (sharedBefore)
                    show_log(!showing, false);
                else
                    quitting = true;
            } else if (c == clearButton)
                clear_log();
        }
        break;
    }
    }
}
void window_event(EventRecord *event) {
    GrafPtr saved;
    GetPort(&saved);
    switch (event->what) {
    case updateEvt: {
        WindowPtr w = (WindowPtr)event->message;
        BeginUpdate(w);
        if (w == statusWindow)
            draw_status();
        if (w == logWindow && showing)
            draw_log();
        if (w == preferences && preferencesOpen)
            draw_preferences();
        EndUpdate(w);
        break;
    }
    case keyDown:
    case autoKey:
        key_event(event);
        break;
    case mouseDown:
        mouse_event(event->where);
        break;
    }
    SetPort(saved);
}
bool open_windows(void) {
    savedClip = NewRgn();
    scrollProc = NewControlActionUPP(scroll_action);
    fileMenu = NewMenu(FileID, (Byte *)"\004File");
    windowMenu = NewMenu(WindowID, (Byte *)"\006Window");
    MenuHandle edit = NewMenu(EditID, (Byte *)"\004Edit");
    if (!edit || !savedClip || !scrollProc || !fileMenu || !windowMenu)
        return false;
    item(edit, "Preferences\311/,");
    item(fileMenu, "Close Window/W");
    item(fileMenu, "(-");
    item(fileMenu, "Quit/Q");
    item(windowMenu, "Server Status/1");
    item(windowMenu, "Request Log/2");
    item(windowMenu, "(-");
    item(windowMenu, "Clear Log/K");
    DisableItem(fileMenu, 1);
    DisableItem(windowMenu, 2);
    DisableItem(windowMenu, 4);
    InsertMenu(fileMenu, 0);
    InsertMenu(edit, 0);
    InsertMenu(windowMenu, 0);
    DrawMenuBar();
    Rect bounds = {54, 16, 54 + MainHeight, 16 + MainWidth};
    statusWindow = NewCWindow(NULL, &bounds, (Byte *)"\021Classic MCP HTTPS", true, noGrowDocProc,
                              (WindowPtr)-1, true, 0);
    Rect logBounds = {182, 28, 182 + LogHeight, 28 + LogWidth};
    logWindow = NewCWindow(NULL, &logBounds, (Byte *)"\013Request Log", false, documentProc,
                           statusWindow, true, 0);
    Rect prefsBounds = {126, 112, 250, 448};
    preferences =
        NewCWindow(NULL, &prefsBounds, (Byte *)"\013Preferences", false, noGrowDocProc, NULL, true, 0);
    if (!preferences || !statusWindow || !logWindow)
        return false;
    SetPort(statusWindow);
    RGBBackColor(&platinum);
    primary = NewControl(statusWindow, &(Rect){65, 192, 86, 314}, (Byte *)"\006Unlock", true, 0, 0, 0,
                         pushButProc, 0);
    secondary = NewControl(statusWindow, &(Rect){65, 12, 86, 122}, (Byte *)"\006Cancel", true, 0, 0, 0,
                           pushButProc, 0);
    SetPort(logWindow);
    RGBBackColor(&platinum);
    clearButton = NewControl(
        logWindow, &(Rect){LogHeight - 26, LogWidth - Bar - 84, LogHeight - 6, LogWidth - Bar - 8},
        (Byte *)"\011Clear Log", true, 0, 0, 0, pushButProc, 0);
    scrollBar = NewControl(logWindow, &(Rect){-1, LogWidth - Bar, LogHeight - Bar, LogWidth + 1},
                           (Byte *)"\0", true, 0, 0, 0, scrollBarProc, 0);
    SetPort(preferences);
    RGBBackColor(&platinum);
    launch = NewControl(preferences, &(Rect){10, 15, 34, 317}, (Byte *)"\021Launch at startup", true, 0,
                        0, 1, checkBoxProc, 0);
    done = NewControl(preferences, &(Rect){88, 243, 110, 323}, (Byte *)"\004Done", true, 0, 0, 0,
                      pushButProc, 0);
    if (!launch || !done || !primary || !secondary || !clearButton || !scrollBar)
        return false;
    panel_changed();
    return true;
}
void close_windows(void) {
    DisposeWindow(preferences);
    DisposeWindow(logWindow);
    DisposeWindow(statusWindow);
    DisposeControlActionUPP(scrollProc);
    DisposeRgn(savedClip);
}
