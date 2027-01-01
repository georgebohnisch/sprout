/* Classic Window, Control and Menu Manager UI. The data areas redraw only
   when the log changes, with no backing bitmap or persistent line strings. */
#include "ui.h"
#include "appearance.h"
#include "updates.h"
#include "version.h"
#include "secure.h"
#include <stdio.h>
#include <string.h>

enum {
    MainWidth = 320,
    MainHeight = 86,
    AppleID = 128,
    FileID = 129,
    WindowID = 130,
    EditID = 131
};
static WindowPtr statusWindow;
static ControlHandle primary, secondary;
static MenuHandle appleMenu, fileMenu, edit;
static uint32_t displayed, lastDraw;

RGBColor black = {0, 0, 0}, white = {65535, 65535, 65535};
RGBColor platinum = {0xdddd, 0xdddd, 0xdddd}, shade = {0x8888, 0x8888, 0x8888},
                darkGray = {0x5555, 0x5555, 0x5555}, green = {0, 0x6868, 0x2020},
                red = {0xa0a0, 0x1111, 0x1111}, blue = {0, 0x3333, 0x9999};

void ui_font(int id, int size, int style) {
    TextFont(id);
    TextSize(size);
    TextFace(style);
    TextMode(srcCopy);
}
void ui_text(int x, int y, const char *s) {
    MoveTo(x, y);
    DrawText((Ptr)s, 0, (int16_t)strlen(s));
}
int ui_width_of(const char *s) {
    return TextWidth((Ptr)s, 0, (int16_t)strlen(s));
}
void ui_right_text(int x, int y, const char *s) {
    ui_text(x - ui_width_of(s), y, s);
}
void ui_rule(int left, int right, int y) {
    RGBForeColor(&shade);
    MoveTo(left, y);
    LineTo(right, y);
    RGBForeColor(&white);
    MoveTo(left, y + 1);
    LineTo(right, y + 1);
    RGBForeColor(&black);
}
void ui_paint_rect(Rect r, RGBColor *bg) {
    RGBBackColor(bg);
    EraseRect(&r);
}
StringPtr ui_pascal_text(const char *s, Str255 buf) {
    size_t n = strlen(s);
    buf[0] = n;
    memcpy(buf + 1, s, n);
    return buf;
}
void ui_title(ControlHandle button, const char *s) {
    Str255 buf;
    SetControlTitle(button, ui_pascal_text(s, buf));
}
static void led(void) {
    RGBColor on = {0, 0xbaba, 0x3232}, off = {0xe2e2, 0x1d1d, 0x1111};
    Rect r = {9, 11, 22, 24};
    RGBForeColor(&white);
    OffsetRect(&r, 0, 1);
    FrameOval(&r);
    OffsetRect(&r, 0, -1);
    RGBForeColor(panel.phase == Serving && !panel.waitingForNetwork ? &on : &off);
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
    ui_font(0, 12, 0);
    ui_text(30, 20, s);
    ui_font(geneva, 10, 0);
}

static char statusURL[64];
static Rect updateLink;
void ui_make_url(char *dest, size_t size, const Options *config, const char *ip) {
    if (config->port && (config->https || (ip && *ip)))
        snprintf(dest, size, "%s://%s:%u/mcp", config->https ? "https" : "http",
                 config->https ? config->hostname : ip, (unsigned)config->port);
    else
        *dest = 0;
}
bool ui_copy_text(Ptr bytes, long size) {
    return !ZeroScrap() && !PutScrap(size, 'TEXT', bytes);
}
static void copy_url(void) {
    if (!*statusURL)
        return;
    if (!ui_copy_text(statusURL, strlen(statusURL)))
        SysBeep(1);
}
static void statistics(void) {
    char s[56];
    const char *version = update_available();
    updateLink = (Rect){0};
    ui_paint_rect((Rect){6, 150, 24, MainWidth - 6}, &platinum);
    ui_font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (panel.phase == SetupFailure || panel.problem)
        snprintf(s, sizeof s, "Error %d", panel.problem);
    else if (log_problem)
        snprintf(s, sizeof s, "Log error %d", log_problem);
    else if (panel.waitingForNetwork)
        strcpy(s, "Waiting for network");
    else if (panel.phase == Paused)
        strcpy(s, "Network changed");
    else if (version) {
        snprintf(s, sizeof s, "Sprout %s available", version);
        RGBForeColor(&blue);
        TextFace(underline);
        if (ui_width_of(s) > MainWidth - 164)
            strcpy(s, "Update available");
        updateLink = (Rect){7, MainWidth - 14 - ui_width_of(s), 24, MainWidth - 10};
    } else
        snprintf(s, sizeof s, "Requests  %lu     Errors  %lu", (unsigned long)log_stats.requests,
                 (unsigned long)log_stats.errors);
    if (ui_width_of(s) > MainWidth - 164) {
        ui_font(geneva, 9, 0);
        if (ui_width_of(s) > MainWidth - 164)
            snprintf(s, sizeof s, "%lu req.   %lu err.", (unsigned long)log_stats.requests,
                     (unsigned long)log_stats.errors);
    }
    ui_right_text(MainWidth - 12, 19, s);
    TextFace(0);
    RGBForeColor(&black);
}
static void draw_status(void) {
    SetPort(statusWindow);
    ui_paint_rect(statusWindow->portRect, &platinum);
    RGBForeColor(&black);
    heading(panel.waitingForNetwork ? "Server Paused" :
            panel.phase == Serving ? "Server Running" : "Server Stopped");
    statistics();
    if (panel.phase == SetupFailure) {
        ui_font(geneva, 10, 0);
        ui_text(12, 38,
             panel.problem == NoState    ? "Check MCP TLS Server in Preferences."
             : panel.problem == NoEntropy ? "Secure random source unavailable. Relaunch Sprout."
             : panel.problem == BadClock || panel.problem == FutureCertificate
                 ? "Check Date & Time, then retry in Preferences."
             : panel.problem == ExpiredCertificate ? "Certificate expired. Open Preferences."
                                         : "Check the saved HTTPS identity and local disk.");
    } else {
        ui_font(monaco, 9, 0);
        ui_text(12, 38, *statusURL ? statusURL : "Check TCP/IP settings.");
    }
    ui_rule(11, MainWidth - 12, 48);
    ui_font(0, 12, 0);
    RGBForeColor(&black);
    DrawControls(statusWindow);
}

void refresh_windows(void) {
    prefs_idle();
    if (displayed == log_stats.revision || (uint32_t)(TickCount() - lastDraw) < 12)
        return;
    lastDraw = TickCount();
    displayed = log_stats.revision;
    GrafPtr saved;
    GetPort(&saved);
    /* A covered window gets an update event when it becomes visible. */
    if (!EmptyRgn(statusWindow->visRgn)) {
        SetPort(statusWindow);
        statistics();
        ui_font(0, 12, 0);
    }
    log_refresh();
    SetPort(saved);
}
/* Modeless Dialog Manager windows. A modal alert would run a nested event
   loop, leaving the network unserviced until a local user dismissed it. */
static DialogPtr aboutDialog, clearDialog;
static UserItemUPP aboutHeader;
/* Draw from the same icon family Finder uses, at its native size. Leave
   the version, description, credit and default button to the Dialog Manager. */
static pascal void draw_about_header(DialogPtr dialog, short item) {
    GrafPtr saved;
    Rect bounds, icon;
    short type;
    Handle handle;
    PenState pen;
    RGBColor fore;
    GetPort(&saved);
    SetPort(dialog);
    GetDialogItem(dialog, item, &type, &handle, &bounds);
    GetPenState(&pen);
    GetForeColor(&fore);
    SetRect(&icon, bounds.left, bounds.top + 2, bounds.left + 32, bounds.top + 34);
    PlotIconID(&icon, atNone, kTransformNone, FirstIcon + current_icon());
    RGBForeColor(&black);
    ui_font(geneva, 18, bold);
    ui_text(icon.right + 14, bounds.top + 16, "Sprout");
    ui_rule(bounds.left, bounds.right - 1, bounds.bottom - 2);
    ui_font(geneva, 12, 0);
    RGBForeColor(&fore);
    SetPenState(&pen);
    SetPort(saved);
}
static bool is_notice(WindowPtr w) {
    return w && (w == aboutDialog || w == clearDialog);
}
void show_notice(bool clear) {
    if (clear && !log_stats.count && !log_problem)
        return;
    DialogPtr *slot = clear ? &clearDialog : &aboutDialog;
    if (!*slot) {
        *slot = GetNewDialog(clear ? 142 : 143, NULL, (WindowPtr)-1);
        if (!*slot) {
            SysBeep(1);
            return;
        }
        SetDialogDefaultItem(*slot, 1);
        if (clear) {
            SetDialogCancelItem(*slot, 2);
        } else {
            Rect bounds;
            short type;
            Handle handle;
            aboutHeader = NewUserItemUPP(draw_about_header);
            if (!aboutHeader) {
                DisposeDialog(*slot);
                *slot = NULL;
                SysBeep(1);
                return;
            }
            GetDialogItem(*slot, 2, &type, &handle, &bounds);
            SetDialogItem(*slot, 2, type, (Handle)aboutHeader, &bounds);
            GrafPtr saved;
            GetPort(&saved);
            SetPort(*slot);
            ui_font(geneva, 12, 0);
            SetPort(saved);
        }
    }
    ShowWindow(*slot);
    SelectWindow(*slot);
}
static void dismiss_notice(DialogPtr dialog, int item) {
    HideWindow(dialog);
    if (dialog != clearDialog || item != 1)
        return;
    log_clear();
    lastDraw = TickCount() - 12;
    refresh_windows();
}

void invalidate_about(void) {
    if (aboutDialog) {
        GrafPtr saved;
        GetPort(&saved);
        SetPort(aboutDialog);
        InvalRect(&aboutDialog->portRect);
        SetPort(saved);
    }
}
void updates_changed(void) {
    GrafPtr saved;
    GetPort(&saved);
    SetPort(statusWindow);
    statistics();
    prefs_update();
    SetPort(saved);
}

static void show_log(bool open, bool focus) {
    log_show(open);
    SelectWindow(open && focus ? logWindow : statusWindow);
    SetPort(statusWindow);
    ui_title(secondary, open ? "Hide Log" : "Show Log");
    refresh_menus();
}
void panel_changed(void) {
    static int priorPhase = -1;
    char localIP[32] = "";
    SetPort(statusWindow);
    if (panel.phase == SetupFailure) {
        *statusURL = 0;
    } else {
        if (panel.phase == Serving)
            strcpy(localIP, bound_ip());
        else
            lan_address(localIP);
        ui_make_url(statusURL, sizeof statusURL, &options, localIP);
    }
    if (priorPhase != (int)panel.phase) {
        priorPhase = panel.phase;
        ui_title(primary, panel.phase == Serving ? "Stop Server" : "Start Server");
        HiliteControl(primary, panel.phase == SetupFailure ? 255 : 0);
        Str255 label;
        SetMenuItemText(fileMenu, 3, ui_pascal_text(panel.phase == Serving ? "Stop Server" : "Start Server", label));
        if (panel.phase == AskControl || panel.phase == Paused) {
            prefs_stopped(localIP);
            SetPort(statusWindow);
        }
        if (log_open()) {
            SetPort(logWindow);
            InvalRect(&logWindow->portRect);
            SetPort(statusWindow);
        }
    }
    draw_status();
}

static void enable_item(MenuHandle menu, int item, bool enabled) {
    if (enabled)
        EnableItem(menu, item);
    else
        DisableItem(menu, item);
}
void refresh_menus(void) {
    WindowPtr front = FrontWindow();
    bool detail = front == inspector && detail_has_text();
    enable_item(fileMenu, 1, is_notice(front) || front == inspector || front == preferences || log_open());
    enable_item(fileMenu, 3, (front == statusWindow && !preferences_open() && panel.phase != SetupFailure) ||
                ((front == preferences || front == statusWindow) && panel.phase == Serving));
    enable_item(edit, 1, detail || (front == statusWindow && *statusURL));
    enable_item(edit, 2, detail || (front == preferences && prefs_can_select()));
    enable_item(edit, 4, front == preferences && prefs_can_paste());
}

static void close_window(WindowPtr w) {
    if (is_notice(w))
        dismiss_notice(w, 2);
    else if (w == preferences)
        show_preferences(false);
    else if (w == inspector)
        close_detail();
    else if (w == logWindow || (w == statusWindow && log_open()))
        show_log(false, false);
}

static void menu_choice(int32_t choice) {
    int menu = (uint32_t)choice >> 16, number = choice & 65535;
    HiliteMenu(0);
    if (menu == AppleID && number > 0) {
        if (number == 1)
            show_notice(false);
        else if (number > 2) {
            Str255 name;
            GetMenuItemText(appleMenu, number, name);
            OpenDeskAcc(name);
        }
    } else if (menu == FileID) {
        if (number == 1)
            close_window(FrontWindow());
        if (number == 3 && (panel.phase == Serving ||
                            (FrontWindow() == statusWindow && !preferences_open())))
            primary_action();
        if (number == 4)
            show_updates(true);
        if (number == 6)
            quitting = true;
    } else if (menu == EditID && FrontWindow() == statusWindow && number == 1)
        copy_url();
    else if (menu == EditID && FrontWindow() == inspector && (number == 1 || number == 2))
        detail_edit(number);
    else if (menu == EditID && FrontWindow() == preferences && (number == 2 || number == 4))
        prefs_edit(number);
    else if (menu == EditID && number == 6)
        show_preferences(true);
    else if (menu == WindowID) {
        if (number == 1)
            SelectWindow(statusWindow);
        if (number == 2)
            show_log(true, true);
        if (number == 4)
            show_notice(true);
    }
}

static void key_event(EventRecord *event) {
    unsigned key = event->message & 255;
    if (is_notice(FrontWindow()) && (key == 27 || key == 13 || key == 3 ||
                                    (key == '.' && (event->modifiers & cmdKey)))) {
        if (event->what == keyDown)
            dismiss_notice(FrontWindow(), (key == 13 || key == 3) ? 1 : 2);
        return;
    }
    if (event->modifiers & cmdKey) {
        if (event->what == autoKey)
            return;
        refresh_menus();
        if (FrontWindow() == preferences && prefs_shortcut(key))
            return;
        if (key == ',')
            show_preferences(true);
        else
            menu_choice(MenuKey(key));
        return;
    }
    if (FrontWindow() == preferences) {
        if (event->what == keyDown)
            pref_key(key);
    } else
        log_key(FrontWindow(), key);
}
static void mouse_event(EventRecord *event) {
    Point where = event->where;
    WindowPtr w;
    ControlHandle c;
    int area = FindWindow(where, &w);
    if (area == inSysWindow) {
        SystemClick(event, w);
        return;
    }
    if (area == inMenuBar) {
        refresh_menus();
        menu_choice(MenuSelect(where));
        return;
    }
    if (is_notice(w) && area == inContent) {
        if (w != FrontWindow())
            SelectWindow(w);
        else {
            DialogPtr dialog;
            short item;
            if (DialogSelect(event, &dialog, &item) && dialog == w)
                dismiss_notice(w, item);
        }
        return;
    }
    if (!w || (w != statusWindow && w != logWindow && w != preferences && w != inspector && !is_notice(w)))
        return;
    SetPort(w);
    switch (area) {
    case inGoAway:
        if (TrackGoAway(w, where))
            close_window(w);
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
        GlobalToLocal(&where);
        if (w == statusWindow && PtInRect(where, &updateLink)) {
            show_updates(false);
            return;
        }
        if (w != FrontWindow()) {
            SelectWindow(w);
            break;
        }
        if (w == preferences)
            prefs_mouse(where);
        else if (w == logWindow || w == inspector)
            log_mouse(w, where);
        else if (w == statusWindow && FindControl(where, w, &c) && TrackControl(c, where, NULL)) {
            if (c == primary) {
                if (preferences_open() && panel.phase != Serving)
                    SelectWindow(preferences);
                else
                    primary_action();
            } else if (c == secondary)
                show_log(!log_open(), false);
        }
        break;
    }
    }
}
void window_event(EventRecord *event) {
    GrafPtr saved;
    GetPort(&saved);
    EventRecord activation;
    if (event->what == osEvt && (event->message & 0xff000000UL) == SUSPENDRESUMEBITS) {
        /* SIZE declares doesActivateOnFGSwitch. Treat process suspension
           like window deactivation, including when another window floats
           above Preferences. Never reveal a token again on resume. */
        bool resume = (event->message & RESUME) != 0;
        if (!resume)
            prefs_deactivate();
        activation = *event;
        activation.what = activateEvt;
        activation.message = (uint32_t)FrontWindow();
        activation.modifiers = resume ? activeFlag : 0;
        event = &activation;
    }
    if ((event->what == activateEvt || event->what == updateEvt) &&
        is_notice((WindowPtr)event->message)) {
        DialogPtr dialog;
        short item;
        DialogSelect(event, &dialog, &item);
        SetPort(saved);
        return;
    }
    switch (event->what) {
    case activateEvt:
        if ((WindowPtr)event->message == inspector)
            detail_activate((event->modifiers & activeFlag) != 0);
        if ((WindowPtr)event->message == preferences && !(event->modifiers & activeFlag))
            prefs_deactivate();
        break;
    case updateEvt: {
        WindowPtr w = (WindowPtr)event->message;
        BeginUpdate(w);
        if (w == statusWindow)
            draw_status();
        else if (w == preferences)
            prefs_draw();
        else if (w == inspector || w == logWindow)
            log_draw(w);
        EndUpdate(w);
        break;
    }
    case keyDown:
    case autoKey:
        key_event(event);
        break;
    case mouseDown:
        mouse_event(event);
        break;
    }
    SetPort(saved);
}
bool open_windows(void) {
    Handle bar = GetNewMBar(128);
    if (!bar)
        return false;
    SetMenuBar(bar);
    DisposeHandle(bar);
    appleMenu = GetMenuHandle(AppleID);
    fileMenu = GetMenuHandle(FileID);
    edit = GetMenuHandle(EditID);
    if (!appleMenu || !edit || !fileMenu || !GetMenuHandle(WindowID))
        return false;
    AppendResMenu(appleMenu, 'DRVR');
    DisableItem(fileMenu, 1);
    DrawMenuBar();
    Rect bounds = {54, 16, 54 + MainHeight, 16 + MainWidth};
    statusWindow = NewCWindow(NULL, &bounds, (Byte *)"\006Sprout", true, noGrowDocProc,
                              (WindowPtr)-1, false, 0);
    if (!statusWindow || !open_log_windows(statusWindow) || !open_preferences())
        return false;
    SetPort(statusWindow);
    RGBBackColor(&platinum);
    Str255 buf;
    primary = NewControl(statusWindow,
                         &(Rect){MainHeight - 31, MainWidth - 122, MainHeight - 11, MainWidth - 12},
                         ui_pascal_text("Start Server", buf), true, 0, 0, 0, pushButProc, 0);
    secondary = NewControl(statusWindow, &(Rect){MainHeight - 31, 12, MainHeight - 11, 122},
                           ui_pascal_text("Show Log", buf), true, 0, 0, 0, pushButProc, 0);
    if (!primary || !secondary)
        return false;

    panel_changed();
    return true;
}
void close_windows(void) {
    if (clearDialog)
        DisposeDialog(clearDialog);
    if (aboutDialog)
        DisposeDialog(aboutDialog);
    if (aboutHeader)
        DisposeUserItemUPP(aboutHeader);
    close_log_windows();
    close_preferences();
    DisposeWindow(statusWindow);
}
