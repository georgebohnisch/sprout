/* Classic Window, Control and Menu Manager UI. The data areas redraw only
   when the log changes, with no backing bitmap or persistent line strings. */
#include "windows.h"
#include "secure.h"
#include "startup.h"
#include <monocypher.h>
#include <stdio.h>
#include <string.h>

enum {
    geneva = 3,
    monaco = 4,
    MainWidth = 356,
    MainHeight = 112,
    LogWidth = 436,
    LogHeight = 216,
    Header = 20,
    Footer = 50,
    RowHeight = 14,
    Bar = 15,
    FileID = 129,
    WindowID = 130,
    EditID = 131
};
static WindowPtr statusWindow, logWindow;
static ControlHandle primary, secondary, clearButton, scrollBar;
static ControlActionUPP scrollProc;
static MenuHandle fileMenu, windowMenu, edit;
static bool showing, following = true, servedBefore;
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
    RGBForeColor(panel.phase == Serving        ? (!options.https || !options.bearer ? &amber : &on)
                 : panel.phase == SetupFailure ? &red
                                               : &off);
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

static void statistics(void) {
    char s[48];
    paint_rect((Rect){53, 6, 71, MainWidth - 6}, &platinum);
    font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    snprintf(s, sizeof s, "Requests  %lu", (unsigned long)log_stats.requests);
    text(12, 66, s);
    snprintf(s, sizeof s, "Errors  %lu", (unsigned long)log_stats.errors);
    if (log_stats.errors)
        RGBForeColor(&red);
    text(133, 66, s);
    RGBForeColor(&darkGray);
    right_text(MainWidth - 12, 66, "Private LAN only");
    RGBForeColor(&black);
}
static void mode_label(void) {
    char mode[54];
    snprintf(mode, sizeof mode, "%s  \245  %s", options.https ? "HTTPS" : "HTTP",
             options.bearer ? "Bearer token" : "No authentication");
    RGBForeColor(!options.bearer ? &red : &darkGray);
    right_text(MainWidth - 12, 19, mode);
    RGBForeColor(&black);
}
static void warning(void) {
    if (!options.bearer) {
        RGBForeColor(&red);
        text(12, 35, "Anyone on this network can control this Mac.");
    } else {
        RGBForeColor(&black);
        text(12, 35, "Clients with the token can control this Mac.");
    }
    RGBForeColor(&black);
}
static void draw_status(void) {
    SetPort(statusWindow);
    paint_rect(statusWindow->portRect, &platinum);
    RGBForeColor(&black);
    heading(panel.phase == Serving ? "Server Running" : "Server Stopped");
    if (panel.phase != SetupFailure) {
        mode_label();
        warning();
    }
    switch (panel.phase) {
    case AskControl:
    case Paused:
        text(12, 50,
             options.https ? "Clients can use the screen, input, files and clipboard."
                           : "Unencrypted. Traffic can be read and replayed.");
        RGBForeColor(&darkGray);
        if (panel.phase == Paused) {
            RGBForeColor(&red);
            text(12, 66,
                 panel.problem ? "Check TCP/IP and the private LAN address."
                               : "Network changed. Check the LAN before restarting.");
        } else
            text(12, 66,
                 options.https ? "Private LAN only. Check the certificate before use."
                               : "Private LAN only. Use HTTPS for sensitive data.");
        break;
    case Serving: {
        char line[64];
        if (options.https)
            snprintf(line, sizeof line, "%s    TCP %d", bound_ip(), LabPort);
        else
            snprintf(line, sizeof line, "http://%s:%d/mcp", bound_ip(), LabPort);
        font(monaco, 9, 0);
        text(12, 49, line);
        if (!options.https) {
            RGBForeColor(&red);
            right_text(MainWidth - 12, 49, "Unencrypted");
        }
        statistics();
        break;
    }
    case SetupFailure: {
        char s[44];
        snprintf(s, sizeof s, "Error %d", panel.problem);
        RGBForeColor(&red);
        right_text(MainWidth - 12, 19, s);
        RGBForeColor(&black);
        text(12, 40,
             panel.problem == NoState    ? "Check MCP TLS Server in Preferences."
             : panel.problem == BadClock ? "Check Date & Time and the time zone."
                                         : "Unable to set up HTTPS. Server stopped.");
        text(12, 57, "Check local disk access and the saved identity.");
        break;
    }
    }
    rule(11, MainWidth - 12, 73);
    font(0, 12, 0);
    RGBForeColor(&black);
    DrawControls(statusWindow);
}

/* A row's serial, never a pointer into the rotating history, identifies the
   selected request. TextEdit owns at most one preview, while it is visible. */
static WindowPtr inspector;
static ControlHandle viewButton, captureButton, bodyScroll, copyButton, closeButton;
static TEHandle bodyText;
static Rect bodyBox = {46, 16, 202, 371};
static bool selected, inspectOpen, hadBody;
static int detailResult;
static uint32_t selection, inspecting, lastClick;
static const LogRow *row_for(uint32_t serial) {
    uint32_t age = log_stats.requests - serial;
    return age < log_stats.count ? activity_row(log_stats.count - 1 - age) : NULL;
}
static void body_font(void) {
    SetPort(inspector);
    RGBBackColor(&white);
    RGBForeColor(&black);
    font(monaco, 9, 0);
}
static void release_body(void) {
    if (!bodyText)
        return;
    body_font();
    TEDeactivate(bodyText);
    Handle h = (*bodyText)->hText;
    if (h && *h)
        crypto_wipe(*h, GetHandleSize(h));
    TEDispose(bodyText);
    bodyText = NULL;
}
static void close_detail(void) {
    if (!inspectOpen)
        return;
    release_body();
    HideWindow(inspector);
    inspectOpen = false;
    SetPort(logWindow);
}
static void draw_detail(void) {
    SetPort(inspector);
    paint_rect(inspector->portRect, &platinum);
    RGBForeColor(&black);
    font(geneva, 10, bold);
    const LogRow *row = row_for(inspecting);
    bool expired = false;
    const LogDetail *d = activity_detail(row, &expired);
    char line[92];
    if (row) {
        uint32_t p = row->peer;
        snprintf(line, sizeof line, "%s%s    %u.%u.%u.%u",
                 row->kind >= LogToolBase ? "classic_mac_" : "", activity_name(row->kind),
                 (unsigned)(p >> 24), (unsigned)(p >> 16) & 255, (unsigned)(p >> 8) & 255,
                 (unsigned)p & 255);
        text(12, 16, line);
        font(geneva, 10, 0);
        snprintf(line, sizeof line, "%s     %u bytes%s%s", activity_result(row->result),
                 (unsigned)row->bytes, d && d->redacted ? "     Redacted" : "",
                 d && d->truncated ? "     Truncated (1 KB limit)" : "");
        RGBForeColor(d && d->truncated ? &red : &darkGray);
        text(12, 32, line);
    } else
        text(12, 16, "Request no longer in the log.");
    Rect border = {41, 11, 207, 390};
    paint_rect(border, &white);
    RGBForeColor(&darkGray);
    FrameRect(&border);
    if (bodyText && d) {
        body_font();
        TEUpdate(&bodyBox, bodyText);
    } else {
        font(geneva, 10, 0);
        text(18, 62,
             !row                       ? "This row was replaced by a newer request."
             : row->result == LogDenied ? "Access denied. Request body unavailable."
             : expired                  ? "This body was replaced by a newer request."
             : d                        ? "Insufficient memory to show this request."
                                        : "No body was captured for this request.");
        if (!d && row && row->result != LogDenied)
            text(18, 80,
                 activity_capturing() ? "Only the last eight eligible requests are kept."
                                      : "Turn on Capture Bodies to inspect future requests.");
    }
    RGBForeColor(&black);
    RGBBackColor(&platinum);
    font(0, 12, 0);
    DrawControls(inspector);
}
static void body_to(int line) {
    if (!bodyText)
        return;
    body_font();
    int last = GetControlMaximum(bodyScroll);
    if (line < 0)
        line = 0;
    if (line > last)
        line = last;
    int offset = (*bodyText)->destRect.top - bodyBox.top;
    TEScroll(0, -line * (*bodyText)->lineHeight - offset, bodyText);
    SetControlValue(bodyScroll, line);
}
static void copy_body(void) {
    bool expired;
    if (!bodyText || !activity_detail(row_for(inspecting), &expired))
        return;
    int start = (*bodyText)->selStart, end = (*bodyText)->selEnd;
    if (start == end) {
        start = 0;
        end = (*bodyText)->teLength;
    }
    Handle h = (*bodyText)->hText;
    HLock(h);
    if (ZeroScrap() || PutScrap(end - start, 'TEXT', *h + start))
        SysBeep(1);
    HUnlock(h);
}
static void show_detail(void) {
    const LogRow *row = row_for(selection);
    if (!selected || !row)
        return;
    inspecting = selection;
    release_body();
    bool expired;
    const LogDetail *d = activity_detail(row, &expired);
    hadBody = d != NULL;
    detailResult = row->result;
    body_font();
    int last = 0;
    if (d) {
        bodyText = TENew(&bodyBox, &bodyBox);
        if (bodyText) {
            TESetText((Ptr)d->text, strlen(d->text), bodyText);
            if ((*bodyText)->teLength != (int)strlen(d->text))
                release_body();
            else {
                int visible = (bodyBox.bottom - bodyBox.top) / (*bodyText)->lineHeight;
                last = (*bodyText)->nLines - visible;
                if (last < 0)
                    last = 0;
            }
        }
    }
    SetControlMaximum(bodyScroll, last);
    SetControlValue(bodyScroll, 0);
    HiliteControl(bodyScroll, last ? 0 : 255);
    HiliteControl(copyButton, bodyText ? 0 : 255);
    inspectOpen = true;
    ShowWindow(inspector);
    SelectWindow(inspector);
    InvalRect(&inspector->portRect);
}
static void inspect_key(unsigned key) {
    if (key == 27 || key == 13) {
        close_detail();
        return;
    }
    int v = GetControlValue(bodyScroll);
    switch (key) {
    case 30:
        body_to(v - 1);
        break;
    case 31:
        body_to(v + 1);
        break;
    case 11:
        body_to(v - 10);
        break;
    case 12:
        body_to(v + 10);
        break;
    case 1:
        body_to(0);
        break;
    case 4:
        body_to(GetControlMaximum(bodyScroll));
        break;
    }
}
static void toggle_capture(void) {
    if (!activity_capture(!activity_capturing())) {
        SysBeep(1);
        return;
    }
    close_detail();
    SetPort(logWindow);
    SetControlValue(captureButton, activity_capturing());
    InvalRect(&logWindow->portRect);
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
        bool highlight = selected && row == row_for(selection);
        if (highlight) {
            RGBColor hilite = {0xbaba, 0xdada, 0xffff};
            paint_rect((Rect){Header + i * RowHeight, 0, Header + (i + 1) * RowHeight, right}, &hilite);
        }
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
        if (highlight)
            RGBBackColor(&white);
        shown++;
    }
    font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (!shown) {
        const char *empty = panel.phase == Serving ? "Waiting for requests..." : "Server stopped.";
        text((right - width_of(empty)) / 2, (bottom + Header) / 2 + 4, empty);
    }
    paint_rect((Rect){bottom, 0, bottom + 22, right}, &platinum);
    rule(0, right - 1, bottom);
    int hilite = selected && row_for(selection) ? 0 : 255;
    if ((*viewButton)->contrlHilite != hilite)
        HiliteControl(viewButton, hilite);
    char summary[72];
    if (shown)
        snprintf(summary, sizeof summary, "%d-%d of %u     %s", first + 1, first + shown,
                 log_stats.count, following ? "Following latest" : "Scroll to end for latest");
    else
        snprintf(summary, sizeof summary, "History holds the last %d requests.", HistoryCapacity);
    RGBForeColor(&darkGray);
    text(9, bottom + 15, summary);
    right_text(right - 8, bottom + 15,
               activity_capturing() ? "Last 8 bodies, up to 1 KB each" : "Body capture off");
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
static void click_row(Point where) {
    if (where.v < Header || where.v >= Header + rows() * RowHeight ||
        where.h >= logWindow->portRect.right - Bar)
        return;
    unsigned i = first + (where.v - Header) / RowHeight;
    if (i >= priorCount)
        return;
    uint32_t serial = priorTotal - priorCount + 1 + i;
    uint32_t now = TickCount();
    bool twice = selected && serial == selection && now - lastClick <= (uint32_t)GetDblTime();
    selected = row_for(serial) != NULL;
    selection = serial;
    lastClick = now;
    draw_rows();
    if (twice)
        show_detail();
}
static void scroll_to(int row) {
    first = row;
    following = false;
    position_log();
    draw_rows();
}
static pascal void scroll_action(ControlHandle bar, int16_t part) {
    if (bar == bodyScroll) {
        int v = GetControlValue(bar);
        body_to(v + (part == inUpButton ? -1 : part == inDownButton ? 1 : part == inPageUp ? -10 : 10));
        return;
    }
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
    HideControl(viewButton);
    HideControl(captureButton);
    SizeWindow(logWindow, width, height, true);
    MoveControl(scrollBar, width - Bar, -1);
    SizeControl(scrollBar, 16, height - Bar + 1);
    MoveControl(clearButton, width - Bar - 84, height - 26);
    ShowControl(scrollBar);
    MoveControl(viewButton, width - Bar - 210, height - 26);
    MoveControl(captureButton, 9, height - 26);
    ShowControl(clearButton);
    ShowControl(viewButton);
    ShowControl(captureButton);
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
    if (selected && !row_for(selection))
        selected = false;
    if (inspectOpen) {
        bool gone;
        const LogRow *row = row_for(inspecting);
        bool evicted = hadBody && !activity_detail(row, &gone);
        if (evicted) {
            release_body();
            hadBody = false;
            SetPort(inspector);
            HiliteControl(bodyScroll, 255);
            HiliteControl(copyButton, 255);
        }
        int result = row ? row->result : -1;
        if (evicted || result != detailResult) {
            detailResult = result;
            SetPort(inspector);
            InvalRect(&inspector->portRect);
        }
    }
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
    close_detail();
    selected = false;
    activity_clear();
    first = 0;
    following = true;
    priorCount = log_stats.count;
    priorTotal = log_stats.requests;
    lastDraw = TickCount() - 12;
    refresh_windows();
}

static WindowPtr preferences;
static ControlHandle launch, done, cancel, reveal, change, generate, export, stop, tlsChoice,
    authChoice;
static bool preferencesOpen, visibleToken, editing, seeding, stagingKeys, wantToken;
static StartupSetting startup;
static Options draft;
static unsigned entered;
static char notice[72], localIP[32];
static void show_preferences(bool open);
static bool can_save(void) {
    return panel.phase != Serving && panel.phase != SetupFailure && !seeding &&
           (!editing || entered == TokenChars) && valid_options(&draft) &&
           (!draft.https || has_certificate());
}
static void draw_preferences(void) {
    SetPort(preferences);
    paint_rect(preferences->portRect, &platinum);
    RGBForeColor(&black);
    bool live = panel.phase == Serving;
    font(0, 12, 0);
    text(16, 22, "General");
    rule(88, 411, 17);
    font(geneva, 10, 0);
    text(37, 64, "Opens PinkMCP with the server stopped.");
    font(0, 12, 0);
    text(16, 90, "Connection");
    rule(106, 411, 85);
    char url[72];
    if (draft.https)
        strcpy(url, "https://" LAB_AUTHORITY "/mcp");
    else if (*localIP)
        snprintf(url, sizeof url, "http://%s:%d/mcp", localIP, LabPort);
    else
        strcpy(url, "No private IPv4 address. Check TCP/IP.");
    font(monaco, 9, 0);
    text(20, 134, url);
    font(geneva, 10, 0);
    RGBForeColor(draft.https ? &black : &red);
    text(20, 151,
         draft.https ? "Verify the exported CA. Point the host name to this Mac."
                     : "HTTP is unencrypted. Traffic and tokens can be read and replayed.");
    RGBForeColor(draft.bearer ? &black : &red);
    text(20, 166,
         draft.bearer ? "Send the Authorization header with Bearer and your token."
                      : "No authentication. Anyone on this network can control this Mac.");
    RGBForeColor(&black);
    font(0, 12, 0);
    text(16, 192, "Bearer Token");
    rule(115, 411, 187);
    Rect field = {202, 18, 222, 252};
    paint_rect(field, &white);
    RGBForeColor(editing ? &blue : &darkGray);
    FrameRect(&field);
    font(monaco, 9, 0);
    char view[40];
    if (!draft.bearer)
        strcpy(view, "Not required");
    else if (!editing && !draft.token[0])
        strcpy(view, "Choose Change or New Token");
    else if (visibleToken && !live)
        strcpy(view, draft.token);
    else {
        unsigned n = editing ? entered : TokenChars;
        memset(view, '\245', n);
        view[n] = 0;
    }
    text(25, 216, view);
    crypto_wipe(view, sizeof view);
    RGBBackColor(&platinum);
    RGBForeColor(&black);
    font(geneva, 10, 0);
    text(20, 245,
         editing        ? "32 hex digits. Paste clears the Clipboard."
         : live         ? "Stop the server to change settings."
         : draft.bearer ? "Keep your token private."
                        : "Check Require bearer token to use one.");
    font(0, 12, 0);
    text(16, 277, "Certificate");
    rule(106, 411, 272);
    font(geneva, 10, 0);
    if (seeding) {
        text(20, 297, "Paste 512 secure random hex digits. This clears the Clipboard.");
        char s[32];
        snprintf(s, sizeof s, "%u of 512 digits", panel.digits);
        text(20, 317, s);
    } else if (draft.https && has_certificate()) {
        text(20, 292, "Public CA fingerprint (SHA-256)");
        font(monaco, 9, 0);
        char top[33];
        memcpy(top, fingerprint, 32);
        top[32] = 0;
        text(20, 307, top);
        text(20, 321, fingerprint + 32);
    } else if (draft.https) {
        text(20, 301, "Set up keys for HTTPS.");
        text(20, 317, "The server will stay stopped.");
    } else {
        text(20, 301, "HTTP needs no certificate.");
        text(20, 317, "Select HTTPS for encryption.");
    }
    rule(14, 412, 338);
    font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (startup.problem) {
        RGBForeColor(&red);
        text(16, 364, "Check Startup Items in Finder.");
    } else
        text(16, 364, notice);
    RGBForeColor(&black);
    font(0, 12, 0);
    DrawControls(preferences);
    if (can_save()) {
        Rect edge = {347, 345, 379, 415};
        PenSize(3, 3);
        FrameRoundRect(&edge, 16, 16);
        PenNormal();
    }
}
static void action_title(void) {
    title(reveal, visibleToken ? "Hide" : "Show");
    title(change, editing ? "Clear" : "Change");
    title(export, seeding             ? "Create Keys"
                  : has_certificate() ? "Export Certificate"
                                      : "Set Up Keys\311");
}
static void pref_controls(void) {
    SetPort(preferences);
    bool live = panel.phase == Serving;
    bool can = !live && panel.phase != SetupFailure;
    bool token = can && draft.bearer && !seeding;
    SetControlValue(tlsChoice, draft.https);
    SetControlValue(authChoice, draft.bearer);
    HiliteControl(tlsChoice, can ? 0 : 255);
    HiliteControl(authChoice, can ? 0 : 255);
    HiliteControl(launch, can && !startup.problem ? 0 : 255);
    HiliteControl(change, token ? 0 : 255);
    HiliteControl(generate, token ? 0 : 255);
    HiliteControl(reveal, token && draft.token[0] ? 0 : 255);
    HiliteControl(export, can && (seeding ? panel.digits == 2 * CodeBytes : draft.https && !stagingKeys)
                              ? 0
                              : 255);
    if (live)
        ShowControl(stop);
    else
        HideControl(stop);
    if (draft.https || seeding)
        ShowControl(export);
    else
        HideControl(export);
    HiliteControl(done, can_save() ? 0 : 255);
    action_title();
    draw_preferences();
}
static void show_preferences(bool open) {
    if (open && panel.phase == SetupFailure)
        return;
    if (open && preferencesOpen) {
        SelectWindow(preferences);
        return;
    }
    if (open == preferencesOpen)
        return;
    preferencesOpen = open;
    visibleToken = editing = seeding = wantToken = false;
    code_input(27);
    notice[0] = 0;
    if (open) {
        ShowWindow(preferences);
        SelectWindow(preferences);
        SetPort(preferences);
        startup = startup_setting(-1);
        SetControlValue(launch, startup.enabled);
        draft = options;
        if (panel.phase == Serving) {
            crypto_wipe(draft.token, sizeof draft.token);
            if (draft.bearer)
                memset(draft.token, '*', TokenChars);
            strcpy(localIP, bound_ip());
        } else
            lan_address(localIP);
        pref_controls();
    } else {
        HideWindow(preferences);
        crypto_wipe(&draft, sizeof draft);
        if (stagingKeys) {
            stagingKeys = false;
            reset_keys();
            if (panel.phase == SetupFailure)
                panel_changed();
        }
    }
    if (open || showing)
        EnableItem(fileMenu, 1);
    else
        DisableItem(fileMenu, 1);
}
static void new_token(void) {
    int err = generate_token(draft.token);
    if (err)
        strcpy(notice, "No random bytes available.");
    else {
        editing = visibleToken = false;
        strcpy(notice, "Click OK to save the new token.");
    }
}
static void setup_keys(bool forToken) {
    wantToken = forToken;
    visibleToken = false;
    if (!stored_keys() && !seeding) {
        seeding = true;
        code_input(27);
        strcpy(notice, "Use a fresh private random value.");
        return;
    }
    if (seeding && panel.digits != 2 * CodeBytes)
        return;
    bool creating = !stored_keys();
    int err = prepare_keys();
    code_input(27);
    if (err) {
        snprintf(notice, sizeof notice, "Key setup failed (%d). Check setup.", err);
        if (panel.phase == SetupFailure)
            panel_changed();
        return;
    }
    stagingKeys = stagingKeys || creating;
    seeding = false;
    if (wantToken || (draft.bearer && !draft.token[0]))
        new_token();
    if (stagingKeys)
        strcpy(notice, "Click OK to save keys before export.");
    wantToken = false;
}
static void pref_click(ControlHandle button) {
    if (button == cancel) {
        show_preferences(false);
        return;
    }
    if (panel.phase == Serving) {
        if (button == stop)
            stop_server();
        return;
    }
    if (panel.phase == SetupFailure)
        return;
    if (button == done) {
        if (!can_save())
            return;
        if (!startup.problem && GetControlValue(launch) != startup.enabled) {
            startup = startup_setting(GetControlValue(launch));
            SetControlValue(launch, startup.enabled);
            if (startup.problem) {
                pref_controls();
                return;
            }
        }
        if (stagingKeys || memcmp(&options, &draft, sizeof options)) {
            int err = save_options(&draft);
            stagingKeys = false;
            if (err) {
                panel.phase = SetupFailure;
                panel.problem = err;
            }
        }
        show_preferences(false);
        panel_changed();
        return;
    }
    if (button == launch && !startup.problem)
        SetControlValue(launch, !GetControlValue(launch));
    else if (button == tlsChoice || button == authChoice) {
        seeding = wantToken = visibleToken = false;
        code_input(27);
        notice[0] = 0;
        if (button == tlsChoice) {
            draft.https = !draft.https;
            if (draft.https && stored_keys() && !has_certificate())
                setup_keys(false);
        } else {
            draft.bearer = !draft.bearer;
            if (!draft.bearer) {
                editing = false;
                memcpy(draft.token, options.token, sizeof draft.token);
            }
        }
    } else if (button == export) {
        if (seeding)
            setup_keys(wantToken);
        else if (!draft.https || stagingKeys)
            return;
        else if (!has_certificate())
            setup_keys(false);
        else {
            int err = export_ca();
            if (err == dupFNErr)
                strcpy(notice, "PinkMCP.pem already exists.");
            else if (err)
                snprintf(notice, sizeof notice, "Export failed (%d).", err);
            else
                strcpy(notice, "PinkMCP.pem saved to Desktop.");
        }
    } else if (draft.bearer && !seeding) {
        if (button == change) {
            editing = true;
            visibleToken = false;
            entered = 0;
            crypto_wipe(draft.token, sizeof draft.token);
            notice[0] = 0;
        } else if (button == reveal && draft.token[0])
            visibleToken = !visibleToken;
        else if (button == generate) {
            if (has_certificate())
                new_token();
            else
                setup_keys(true);
        }
    }
    if (preferencesOpen)
        pref_controls();
}
static void pref_key(unsigned key) {
    if (key == 27)
        pref_click(cancel);
    else if (key == 13 || key == 3)
        pref_click(seeding ? export : done);
    else if (seeding) {
        code_input(key);
        pref_controls();
    } else if (key == 9 && !editing && draft.bearer)
        pref_click(change);
    else if (editing) {
        if (key == 8 || key == 127) {
            if (entered)
                draft.token[--entered] = 0;
        } else if (entered < TokenChars && key > 0 && strchr("0123456789ABCDEFabcdef", key))
            draft.token[entered++] = key;
        else
            return;
        pref_controls();
    } else if (key == 32)
        pref_click(launch);
}
static ControlHandle button_at(int x, int y, int width, const char *s) {
    Str255 buffer;
    return NewControl(preferences, &(Rect){y, x, y + 20, x + width}, pascal_text(s, buffer), true, 0, 0,
                      0, pushButProc, 0);
}

static void show_log(bool open, bool focus) {
    showing = open;
    if (open) {
        ShowWindow(logWindow);
        SelectWindow(focus ? logWindow : statusWindow);
        SetPort(logWindow);
        InvalRect(&logWindow->portRect);
    } else {
        close_detail();
        HideWindow(logWindow);
        SelectWindow(statusWindow);
    }
    SetPort(statusWindow);
    if (panel.phase == Serving)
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
        title(primary, panel.phase == Serving ? "Stop Server" : "Start Server");
        HiliteControl(primary, panel.phase == SetupFailure ? 255 : 0);
        if (panel.phase == SetupFailure)
            HideControl(secondary);
        else if (panel.phase == AskControl || panel.phase == Paused)
            title(secondary, "Preferences\311");
        else if (panel.phase == Serving)
            title(secondary, showing ? "Hide Log" : "Show Log");
        if (preferencesOpen && (panel.phase == AskControl || panel.phase == Paused)) {
            draft = options;
            lan_address(localIP);
            pref_controls();
            SetPort(statusWindow);
        }
        if (panel.phase == Serving && !servedBefore) {
            servedBefore = true;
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
    draw_status();
}
static void paste_random(void);
static void update_paste(void) {
    if (FrontWindow() == preferences && (editing || seeding) && panel.phase != Serving)
        EnableItem(edit, 4);
    else
        DisableItem(edit, 4);
    if (FrontWindow() == inspector && bodyText) {
        EnableItem(edit, 1);
        EnableItem(edit, 2);
    } else {
        DisableItem(edit, 1);
        DisableItem(edit, 2);
    }
}
static void menu_choice(int32_t choice) {
    int menu = (uint32_t)choice >> 16, number = choice & 65535;
    HiliteMenu(0);
    if (menu == FileID) {
        if (number == 1) {
            if (FrontWindow() == preferences)
                show_preferences(false);
            else if (FrontWindow() == inspector)
                close_detail();
            else if (showing)
                show_log(false, false);
        }
        if (number == 3)
            quitting = true;
    } else if (menu == EditID && FrontWindow() == inspector && bodyText &&
               (number == 1 || number == 2)) {
        body_font();
        if (number == 1)
            copy_body();
        else
            TESetSelect(0, (*bodyText)->teLength, bodyText);
    } else if (menu == EditID && number == 4)
        paste_random();
    else if (menu == EditID && number == 6)
        show_preferences(true);
    else if (menu == WindowID) {
        if (number == 1)
            SelectWindow(statusWindow);
        if (number == 2 && servedBefore)
            show_log(true, true);
        if (number == 4 && servedBefore)
            clear_log();
    }
}

static void paste_random(void) {
    bool setup = FrontWindow() == preferences && seeding;
    if (panel.phase == Serving || (!setup && !(FrontWindow() == preferences && editing)))
        return;
    int32_t offset = 0;
    int32_t n = GetScrap(NULL, 'TEXT', &offset);
    if (n <= 0 || n > 2 * CodeBytes + 64)
        return;
    Handle bytes = NewHandle(n);
    if (!bytes)
        return;
    char input[2 * CodeBytes];
    int len = 0;
    if (GetScrap(bytes, 'TEXT', &offset) == n) {
        for (int i = 0; i < n; i++) {
            char ch = ((char *)*bytes)[i];
            if (ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t')
                continue;
            if (!ch || !strchr("0123456789ABCDEFabcdef", ch) || len >= 2 * CodeBytes) {
                len = -1;
                break;
            }
            input[len++] = ch;
        }
    }
    crypto_wipe(*bytes, GetHandleSize(bytes));
    DisposeHandle(bytes);
    if (len != (setup ? 2 * CodeBytes : TokenChars) || ZeroScrap()) {
        crypto_wipe(input, sizeof input);
        SysBeep(2);
        return;
    }
    if (setup) {
        code_input(27);
        for (int i = 0; i < len; i++)
            code_input(input[i]);
        pref_controls();
    } else {
        visibleToken = false;
        memcpy(draft.token, input, 32);
        draft.token[32] = 0;
        entered = 32;
        pref_controls();
    }
    crypto_wipe(input, sizeof input);
}

static void key_event(EventRecord *event) {
    unsigned key = event->message & 255;
    if (event->modifiers & cmdKey) {
        if (event->what == autoKey)
            return;
        update_paste();
        if (key == 'v')
            paste_random();
        else if (FrontWindow() == preferences && key == 'e')
            pref_click(export);
        else if (FrontWindow() == preferences && key == 't')
            pref_click(tlsChoice);
        else if (FrontWindow() == preferences && key == 'b')
            pref_click(authChoice);
        else if (FrontWindow() == preferences && key == 's')
            pref_click(stop);
        else if (FrontWindow() == preferences && key == 'g')
            pref_click(generate);
        else if (key == '.' && FrontWindow() == preferences)
            pref_click(cancel);
        else if (key == ',')
            show_preferences(true);
        else if (key == 'l' && FrontWindow() == statusWindow &&
                 (!preferencesOpen || panel.phase == Serving))
            primary_action();
        else
            menu_choice(MenuKey(key));
        return;
    }
    if (FrontWindow() == preferences) {
        if (event->what == keyDown)
            pref_key(key);
    } else if (FrontWindow() == inspector) {
        inspect_key(key);
    } else if (FrontWindow() == logWindow) {
        SetPort(logWindow);
        switch (key) {
        case 13:
            show_detail();
            break;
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
    }
}
static void mouse_event(Point where) {
    WindowPtr w;
    ControlHandle c;
    int area = FindWindow(where, &w);
    if (area == inMenuBar) {
        update_paste();
        menu_choice(MenuSelect(where));
        return;
    }
    if (!w || (w != statusWindow && w != logWindow && w != preferences && w != inspector))
        return;
    SetPort(w);
    switch (area) {
    case inGoAway:
        if (TrackGoAway(w, where)) {
            if (w == preferences)
                show_preferences(false);
            else if (w == logWindow)
                show_log(false, false);
            else if (w == inspector)
                close_detail();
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
        if (w == preferences && panel.phase != Serving && draft.bearer && !seeding &&
            PtInRect(where, &(Rect){202, 18, 222, 252})) {
            if (!editing)
                pref_click(change);
            return;
        }
        int part = FindControl(where, w, &c);
        if (!part) {
            if (w == logWindow)
                click_row(where);
            if (w == inspector && bodyText && PtInRect(where, &bodyBox)) {
                body_font();
                TEClick(where, false, bodyText);
            }
            break;
        }
        if (c == scrollBar || c == bodyScroll) {
            if (part == inThumb) {
                if (TrackControl(c, where, NULL)) {
                    if (c == bodyScroll)
                        body_to(GetControlValue(c));
                    else
                        scroll_to(GetControlValue(c));
                }
            } else
                TrackControl(c, where, scrollProc);
        } else if (TrackControl(c, where, NULL)) {
            if (w == preferences)
                pref_click(c);
            else if (c == primary) {
                if (preferencesOpen && panel.phase != Serving)
                    SelectWindow(preferences);
                else
                    primary_action();
            } else if (c == secondary) {
                if (panel.phase == AskControl || panel.phase == Paused)
                    show_preferences(true);
                else if (servedBefore)
                    show_log(!showing, false);
            } else if (c == viewButton)
                show_detail();
            else if (c == captureButton)
                toggle_capture();
            else if (c == closeButton)
                close_detail();
            else if (c == copyButton)
                copy_body();
            else if (c == clearButton)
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
    case activateEvt:
        if ((WindowPtr)event->message == inspector && bodyText) {
            body_font();
            if (event->modifiers & activeFlag)
                TEActivate(bodyText);
            else
                TEDeactivate(bodyText);
        }
        if ((WindowPtr)event->message == preferences && !(event->modifiers & activeFlag) &&
            visibleToken) {
            visibleToken = false;
            action_title();
            draw_preferences();
        }
        break;
    case updateEvt: {
        WindowPtr w = (WindowPtr)event->message;
        BeginUpdate(w);
        if (w == statusWindow)
            draw_status();
        if (w == inspector && inspectOpen)
            draw_detail();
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
    edit = NewMenu(EditID, (Byte *)"\004Edit");
    if (!edit || !savedClip || !scrollProc || !fileMenu || !windowMenu)
        return false;
    item(edit, "Copy/C");
    item(edit, "Select All/A");
    item(edit, "(-");
    item(edit, "Paste/V");
    item(edit, "(-");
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
    statusWindow = NewCWindow(NULL, &bounds, (Byte *)"\013Classic MCP", true, noGrowDocProc,
                              (WindowPtr)-1, false, 0);
    Rect logBounds = {198, 28, 198 + LogHeight, 28 + LogWidth};
    logWindow = NewCWindow(NULL, &logBounds, (Byte *)"\013Request Log", false, documentProc,
                           statusWindow, true, 0);
    Rect prefsBounds = {58, 100, 446, 526};
    preferences =
        NewCWindow(NULL, &prefsBounds, (Byte *)"\013Preferences", false, noGrowDocProc, NULL, true, 0);
    Rect requestBounds = {98, 114, 342, 516};
    inspector = NewCWindow(NULL, &requestBounds, (Byte *)"\016Request Detail", false, noGrowDocProc,
                           NULL, true, 0);
    if (!inspector || !preferences || !statusWindow || !logWindow)
        return false;
    SetPort(statusWindow);
    RGBBackColor(&platinum);
    primary = NewControl(statusWindow, &(Rect){81, 222, 101, 344}, (Byte *)"\006Unlock", true, 0, 0, 0,
                         pushButProc, 0);
    secondary = NewControl(statusWindow, &(Rect){81, 12, 101, 122}, (Byte *)"\006Cancel", true, 0, 0, 0,
                           pushButProc, 0);
    SetPort(logWindow);
    RGBBackColor(&platinum);
    clearButton = NewControl(
        logWindow, &(Rect){LogHeight - 26, LogWidth - Bar - 84, LogHeight - 6, LogWidth - Bar - 8},
        (Byte *)"\011Clear Log", true, 0, 0, 0, pushButProc, 0);
    captureButton = NewControl(logWindow, &(Rect){LogHeight - 26, 9, LogHeight - 6, 198},
                               (Byte *)"\016Capture Bodies", true, 0, 0, 1, checkBoxProc, 0);
    viewButton = NewControl(
        logWindow, &(Rect){LogHeight - 26, LogWidth - Bar - 210, LogHeight - 6, LogWidth - Bar - 96},
        (Byte *)"\014View Request", true, 0, 0, 0, pushButProc, 0);
    if (viewButton)
        HiliteControl(viewButton, 255);
    scrollBar = NewControl(logWindow, &(Rect){-1, LogWidth - Bar, LogHeight - Bar, LogWidth + 1},
                           (Byte *)"\0", true, 0, 0, 0, scrollBarProc, 0);

    SetPort(inspector);
    RGBBackColor(&platinum);
    bodyScroll = NewControl(inspector, &(Rect){41, 374, 207, 390}, (Byte *)"\0", true, 0, 0, 0,
                            scrollBarProc, 0);
    copyButton = NewControl(inspector, &(Rect){215, 12, 235, 92}, (Byte *)"\004Copy", true, 0, 0, 0,
                            pushButProc, 0);
    closeButton = NewControl(inspector, &(Rect){215, 310, 235, 390}, (Byte *)"\005Close", true, 0, 0, 0,
                             pushButProc, 0);
    if (!bodyScroll || !copyButton || !closeButton || !captureButton || !viewButton)
        return false;
    SetPort(preferences);
    RGBBackColor(&platinum);
    launch = NewControl(preferences, &(Rect){31, 18, 49, 210}, (Byte *)"\021Launch at startup", true, 0,
                        0, 1, checkBoxProc, 0);
    tlsChoice = NewControl(preferences, &(Rect){98, 18, 116, 171}, (Byte *)"\011Use HTTPS", true, 0, 0,
                           1, checkBoxProc, 0);
    authChoice = NewControl(preferences, &(Rect){98, 202, 116, 409}, (Byte *)"\024Require bearer token",
                            true, 0, 0, 1, checkBoxProc, 0);
    reveal = button_at(264, 202, 58, "Show");
    change = button_at(334, 202, 76, "Change");
    generate = button_at(299, 232, 111, "New Token");
    export = button_at(243, 299, 167, "Export Certificate");
    stop = button_at(277, 29, 133, "Stop Server");
    cancel = button_at(281, 353, 58, "Cancel");
    done = button_at(351, 353, 58, "OK");
    if (!tlsChoice || !authChoice || !launch || !done || !cancel || !reveal || !change || !generate ||
        !export || !stop || !primary || !secondary || !clearButton || !scrollBar)
        return false;

    panel_changed();
    return true;
}
void close_windows(void) {
    release_body();
    DisposeWindow(inspector);
    DisposeWindow(preferences);
    DisposeWindow(logWindow);
    DisposeWindow(statusWindow);
    DisposeControlActionUPP(scrollProc);
    DisposeRgn(savedClip);
}
