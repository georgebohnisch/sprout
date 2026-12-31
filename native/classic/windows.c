/* Classic Window, Control and Menu Manager UI. The data areas redraw only
   when the log changes, with no backing bitmap or persistent line strings. */
#include "windows.h"
#include "appearance.h"
#include "json_view.h"
#include "updates.h"
#include "version.h"
#include "secure.h"
#include "startup.h"
#include <monocypher.h>
#include <stdio.h>
#include <string.h>

enum {
    geneva = 3,
    monaco = 4,
    MainWidth = 320,
    MainHeight = 86,
    LogWidth = 436,
    LogHeight = 216,
    Header = 20,
    Footer = 32,
    RowHeight = 14,
    Bar = 15,
    AppleID = 128,
    FileID = 129,
    WindowID = 130,
    EditID = 131
};
static WindowPtr statusWindow, logWindow;
static ControlHandle primary, secondary, clearButton, scrollBar;
static ControlActionUPP scrollProc;
static MenuHandle appleMenu, fileMenu, edit;
static bool showing, following = true;
static int first;
static uint32_t displayed, lastDraw;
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
static void led(void) {
    RGBColor on = {0, 0xbaba, 0x3232}, off = {0xe2e2, 0x1d1d, 0x1111};
    Rect r = {9, 11, 22, 24};
    RGBForeColor(&white);
    OffsetRect(&r, 0, 1);
    FrameOval(&r);
    OffsetRect(&r, 0, -1);
    RGBForeColor(panel.phase == Serving ? &on : &off);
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

static char statusURL[64];
static Rect updateLink;
static void make_url(char *dest, size_t size, const Options *config, const char *ip) {
    if (config->port && (config->https || (ip && *ip)))
        snprintf(dest, size, "%s://%s:%u/mcp", config->https ? "https" : "http",
                 config->https ? config->hostname : ip, (unsigned)config->port);
    else
        *dest = 0;
}
static bool copy_text(Ptr bytes, long size) {
    return !ZeroScrap() && !PutScrap(size, 'TEXT', bytes);
}
static void copy_url(void) {
    if (!*statusURL)
        return;
    if (!copy_text(statusURL, strlen(statusURL)))
        SysBeep(1);
}
static void statistics(void) {
    char s[56];
    const char *version = update_available();
    updateLink = (Rect){0};
    paint_rect((Rect){6, 150, 24, MainWidth - 6}, &platinum);
    font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (panel.phase == SetupFailure || panel.problem)
        snprintf(s, sizeof s, "Error %d", panel.problem);
    else if (log_problem)
        snprintf(s, sizeof s, "Log error %d", log_problem);
    else if (panel.phase == Paused)
        strcpy(s, "Network changed");
    else if (version) {
        snprintf(s, sizeof s, "Sprout %s available", version);
        RGBForeColor(&blue);
        TextFace(underline);
        if (width_of(s) > MainWidth - 164)
            strcpy(s, "Update available");
        updateLink = (Rect){7, MainWidth - 14 - width_of(s), 24, MainWidth - 10};
    } else
        snprintf(s, sizeof s, "Requests  %lu     Errors  %lu", (unsigned long)log_stats.requests,
                 (unsigned long)log_stats.errors);
    if (width_of(s) > MainWidth - 164) {
        font(geneva, 9, 0);
        if (width_of(s) > MainWidth - 164)
            snprintf(s, sizeof s, "%lu req.   %lu err.", (unsigned long)log_stats.requests,
                     (unsigned long)log_stats.errors);
    }
    right_text(MainWidth - 12, 19, s);
    TextFace(0);
    RGBForeColor(&black);
}
static void draw_status(void) {
    SetPort(statusWindow);
    paint_rect(statusWindow->portRect, &platinum);
    RGBForeColor(&black);
    heading(panel.phase == Serving ? "Server Running" : "Server Stopped");
    statistics();
    if (panel.phase == SetupFailure) {
        font(geneva, 10, 0);
        text(12, 38,
             panel.problem == NoState    ? "Check MCP TLS Server in Preferences."
             : panel.problem == NoEntropy ? "Secure random source unavailable. Relaunch Sprout."
             : panel.problem == BadClock || panel.problem == FutureCertificate
                 ? "Check Date & Time, then retry in Preferences."
             : panel.problem == ExpiredCertificate ? "Certificate expired. Open Preferences."
                                         : "Check the saved HTTPS identity and local disk.");
    } else {
        font(monaco, 9, 0);
        text(12, 38, *statusURL ? statusURL : "Check TCP/IP settings.");
    }
    rule(11, MainWidth - 12, 48);
    font(0, 12, 0);
    RGBForeColor(&black);
    DrawControls(statusWindow);
}

/* Indices remain stable until Clear Log. TextEdit owns a single page. */
static WindowPtr inspector;
static ControlHandle viewButton, bodyScroll, copyButton, closeButton, previousButton, nextButton;
static TEHandle bodyText;
static JsonCursor pageStarts[(KitLimit + DetailBytes - 1) / DetailBytes + 1];
static Rect bodyBox = {46, 16, 202, 371};
static bool selected, inspectOpen, copyFailed, showingError;
static unsigned detailPage;
static int detailResult;
static uint32_t selection, inspecting, lastClick;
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
static void peer_text(char *dest, uint32_t p) {
    if (p)
        snprintf(dest, 16, "%u.%u.%u.%u", (unsigned)(p >> 24), (unsigned)(p >> 16) & 255,
                 (unsigned)(p >> 8) & 255, (unsigned)p & 255);
    else
        strcpy(dest, "-");
}
static void draw_detail(void) {
    SetPort(inspector);
    paint_rect(inspector->portRect, &platinum);
    RGBForeColor(&black);
    font(geneva, 10, bold);
    const LogRow *row = activity_row(inspecting);
    char line[92];
    if (row) {
        char peer[16];
        peer_text(peer, row->peer);
        snprintf(line, sizeof line, "%s    %s", activity_name(row->kind), peer);
        text(12, 16, line);
        font(geneva, 10, 0);
        snprintf(line, sizeof line, "%s     %u bytes", activity_result(row->result),
                 (unsigned)row->bytes);
        if (showingError)
            snprintf(line, sizeof line, "%s",
                     row->result == LogError     ? "Tool error"
                     : row->result == LogInvalid ? "Invalid request"
                     : row->result == LogDenied  ? "Access denied"
                                                 : "Exchange failed");
        RGBForeColor(&darkGray);
        text(12, 32, line);
        if (copyFailed)
            right_text(390, 32, "Could not copy text.");
        else if (!showingError && row->stored > DetailBytes) {
            snprintf(line, sizeof line, "Page %u of %u", detailPage + (row->diagnostic ? 0 : 1),
                     (row->stored + DetailBytes - 1) / DetailBytes);
            right_text(390, 32, line);
        }
    } else
        text(12, 16, "Log entry unavailable.");
    Rect border = {41, 11, 207, 390};
    paint_rect(border, &white);
    RGBForeColor(&darkGray);
    FrameRect(&border);
    if (bodyText && row) {
        body_font();
        TEUpdate(&bodyBox, bodyText);
    } else {
        font(geneva, 10, 0);
        text(18, 62,
             !row                        ? "Could not read the log entry."
             : showingError              ? "Could not read the error description."
             : row->result == LogDenied  ? "Access denied. No body was saved."
             : row->result == LogRunning ? "Waiting for the request to finish..."
             : row->stored               ? "Could not display this page."
                                         : "No body was captured for this request.");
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
static void copy_all(void) {
    const LogRow *row = activity_row(inspecting);
    if (showingError) {
        char reason[ErrorBytes];
        copyFailed = !activity_diagnostic(inspecting, reason) || !copy_text(reason, strlen(reason));
        crypto_wipe(reason, sizeof reason);
    } else {
        if (!row || !row->stored)
            return;
        unsigned n = row->stored;
        Handle h = NewHandle(n);
        copyFailed = true;
        if (h) {
            HLock(h);
            copyFailed = !activity_read(inspecting, 0, *h, n) || !copy_text(*h, n);
            crypto_wipe(*h, n);
            HUnlock(h);
            DisposeHandle(h);
        }
    }
    if (copyFailed)
        SysBeep(1);
    SetPort(inspector);
    InvalRect(&inspector->portRect);
}
static void copy_body(void) {
    if (!bodyText)
        return;
    int start = (*bodyText)->selStart, end = (*bodyText)->selEnd;
    if (start == end) {
        copy_all();
        return;
    }
    Handle h = (*bodyText)->hText;
    HLock(h);
    if (!copy_text(*h + start, end - start))
        SysBeep(1);
    HUnlock(h);
}
/* Pages are byte-addressed, but never split a UTF-8 character on display.
   Copy All always uses the raw bytes on disk, not TextEdit's Mac Roman. */
static unsigned display_page(unsigned offset, unsigned length, char *page) {
    unsigned n = length - offset;
    if (n > DetailBytes + 3)
        n = DetailBytes + 3;
    if (!activity_read(inspecting, offset, page, n))
        return 0;
    unsigned out = 0;
    for (unsigned i = 0; i < n && i < DetailBytes;) {
        unsigned c = (uint8_t)page[i++];
        if (c < 128) {
            page[out++] = c == '\n' ? '\r' : c;
        } else if (c >= 192) {
            char ch[5] = {(char)c};
            unsigned k = 1;
            while (i < n && (page[i] & 192) == 128 && k < 4)
                ch[k++] = page[i++];
            page[out++] = to_mac(ch, k) ? ch[0] : '?';
        }
    }
    return out;
}
static void set_body_text(char *textBytes, unsigned n, const JsonView *view) {
    bool styled = view && view->count;
    bodyText = styled ? TEStyleNew(&bodyBox, &bodyBox) : TENew(&bodyBox, &bodyBox);
    if (!bodyText)
        return;
    TESetText((Ptr)textBytes, n, bodyText);
    if ((*bodyText)->teLength != (int)n) {
        release_body();
        return;
    }
    if (styled) {
        RGBColor purple = {0x7777, 0, 0x8888};
        TextStyle style = {0};
        for (unsigned i = 0; i < view->count; i++) {
            JsonSpan s = view->spans[i];
            style.tsColor = s.color == JsonKey ? blue : s.color == JsonString ? green : purple;
            TESetSelect(s.start, s.end, bodyText);
            TESetStyle(doColor, &style, false, bodyText);
        }
        TESetSelect(0, 0, bodyText);
        /* All runs use Monaco 9. Set both metrics for TextEdit's fixed
           spacing so selection and scrolling follow the same baselines. */
        int16_t height, ascent;
        TEGetStyle(0, &style, &height, &ascent, bodyText);
        (*bodyText)->lineHeight = height;
        (*bodyText)->fontAscent = ascent;
    }
    if ((*bodyText)->lineHeight <= 0)
        release_body();
    else if (view)
        (*bodyText)->lineHeight += 2;
}
static void load_page(unsigned number) {
    const LogRow *row = activity_row(inspecting);
    unsigned length = row ? row->stored : 0;
    /* Errors open on a separate, selectable page. The next page starts at
       byte zero of the unchanged request, even at the maximum body size. */
    unsigned prefix = row && row->diagnostic ? 1 : 0;
    unsigned pages = prefix + (length + DetailBytes - 1) / DetailBytes;
    if (number && number >= pages)
        return;
    release_body();
    showingError = prefix && !number;
    detailPage = number;
    detailResult = row ? (int)row->result : -1;
    copyFailed = false;
    body_font();
    int last = 0;
    if (length || showingError) {
        char page[DetailBytes + 3];
        unsigned n = showingError ? (activity_diagnostic(inspecting, page) ? strlen(page) : 0)
                                  : display_page((number - prefix) * DetailBytes, length, page);
        if (n && !showingError) {
            /* Navigation is sequential. Save only the lexical state needed to
               return to this page, never text from earlier requests. */
            unsigned index = number - prefix;
            JsonView *view = (JsonView *)NewPtr(sizeof(JsonView));
            pageStarts[index + 1] = pageStarts[index];
            if (json_view(&pageStarts[index + 1], page, n, view))
                set_body_text(view->text, view->length, view);
            if (view) {
                crypto_wipe(view, sizeof *view);
                DisposePtr((Ptr)view);
            }
        }
        if (n && !bodyText)
            set_body_text(page, n, NULL);
        if (bodyText) {
            int visible = (bodyBox.bottom - bodyBox.top) / (*bodyText)->lineHeight;
            last = (*bodyText)->nLines - visible;
            if (last < 0)
                last = 0;
            if (FrontWindow() == inspector)
                TEActivate(bodyText);
        }
        crypto_wipe(page, sizeof page);
    }
    SetControlMaximum(bodyScroll, last);
    SetControlValue(bodyScroll, 0);
    HiliteControl(bodyScroll, last ? 0 : 255);
    title(copyButton, showingError ? "Copy Error" : "Copy All");
    title(previousButton, prefix && number == 1 ? "Error" : "Previous");
    title(nextButton, showingError && length ? "Request" : "Next");
    HiliteControl(copyButton, showingError || length ? 0 : 255);
    HiliteControl(previousButton, number ? 0 : 255);
    HiliteControl(nextButton, number + 1 < pages ? 0 : 255);
    InvalRect(&inspector->portRect);
}
static void show_detail(void) {
    if (!selected || !activity_row(selection))
        return;
    inspecting = selection;
    memset(pageStarts, 0, sizeof pageStarts);
    load_page(0);
    inspectOpen = true;
    ShowWindow(inspector);
    SelectWindow(inspector);
}
static void inspect_key(unsigned key) {
    if (key == 27 || key == 13) {
        close_detail();
        return;
    }
    int v = GetControlValue(bodyScroll);
    switch (key) {
    case 28:
        if (detailPage)
            load_page(detailPage - 1);
        break;
    case 29:
        load_page(detailPage + 1);
        break;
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
    /* The classic Control Manager's range is signed 16-bit. */
    int maximum = last > 32767 ? 32767 : last;
    int thumb = last > 32767 ? (int)((uint64_t)first * 32767 / last) : first;
    if (GetControlMaximum(scrollBar) != maximum)
        SetControlMaximum(scrollBar, maximum);
    if (GetControlValue(scrollBar) != thumb)
        SetControlValue(scrollBar, thumb);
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
        bool highlight = selected && (unsigned)(first + i) == selection;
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
        peer_text(s, row->peer);
        RGBForeColor(&black);
        text(66, baseline, s);
        text(166, baseline, activity_name(row->kind));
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
    RGBBackColor(&platinum);
    rule(0, right - 1, bottom);
    int hilite = selected && activity_row(selection) ? 0 : 255;
    if ((*viewButton)->contrlHilite != hilite)
        HiliteControl(viewButton, hilite);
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
    if (i >= log_stats.count)
        return;
    uint32_t serial = i;
    uint32_t now = TickCount();
    bool twice = selected && serial == selection && now - lastClick <= (uint32_t)GetDblTime();
    selected = activity_row(serial) != NULL;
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
    SizeWindow(logWindow, width, height, true);
    MoveControl(scrollBar, width - Bar, -1);
    SizeControl(scrollBar, 16, height - Bar + 1);
    MoveControl(clearButton, width - Bar - 84, height - 26);
    ShowControl(scrollBar);
    MoveControl(viewButton, 9, height - 26);
    ShowControl(clearButton);
    ShowControl(viewButton);
    InvalRect(&logWindow->portRect);
}

static WindowPtr preferences;
static TEHandle portText, hostText, focusedField;
static Rect hostField = {120, 87, 140, 291};
static Rect hostBox = {124, 92, 138, 288};
static Rect portField = {97, 350, 117, 410};
static Rect portBox = {101, 355, 115, 407};

/* A user scrolling back stays at the same row as requests arrive. */
void refresh_windows(void) {
    if (focusedField && FrontWindow() == preferences) {
        GrafPtr prior;
        GetPort(&prior);
        SetPort(preferences);
        TEIdle(focusedField);
        SetPort(prior);
    }
    if (displayed == log_stats.revision || (uint32_t)(TickCount() - lastDraw) < 12)
        return;
    lastDraw = TickCount();
    displayed = log_stats.revision;
    GrafPtr saved;
    GetPort(&saved);
    if (selected && !activity_row(selection))
        selected = false;
    if (inspectOpen) {
        const LogRow *row = activity_row(inspecting);
        if ((row ? (int)row->result : -1) != detailResult)
            load_page(0);
    }
    /* A covered window gets an update event when it becomes visible. */
    if (!EmptyRgn(statusWindow->visRgn)) {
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
    font(geneva, 18, bold);
    text(icon.right + 14, bounds.top + 16, "Sprout");
    rule(bounds.left, bounds.right - 1, bounds.bottom - 2);
    font(geneva, 12, 0);
    RGBForeColor(&fore);
    SetPenState(&pen);
    SetPort(saved);
}
static bool is_notice(WindowPtr w) {
    return w && (w == aboutDialog || w == clearDialog);
}
static void show_notice(bool clear) {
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
            font(geneva, 12, 0);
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
    close_detail();
    selected = false;
    if (!activity_clear())
        SysBeep(1);
    first = 0;
    following = true;
    lastDraw = TickCount() - 12;
    refresh_windows();
}

static ControlHandle launch, autoStart, done, cancel, reveal, change, generate, export, renew, stop,
    tlsChoice, authChoice, tabs, restoreIcon;
static ControlHandle autoCheck, checkNow, copyRelease, downloadButton;
enum { General = 1, Appearance = 2, Updates = 3, TabLargeProc = 128 };
/* Appearance Manager 1.0.1. Multiversal ships the import library only. */
extern pascal OSErr SetControlData(ControlHandle, int16_t, OSType, Size, const void *);
static bool appearance(void) {
    return GetControlValue(tabs) == Appearance;
}
static bool general_tab(void) { return GetControlValue(tabs) == General; }
static bool updates_tab(void) { return GetControlValue(tabs) == Updates; }
static int iconChoice;
static OSErr iconProblem;
static bool preferencesOpen, visibleToken, editing, stagingKeys;
/* A window left open overnight should not suppress the next check.
   Do not use an uncommitted certificate for a check. */
bool update_allowed(void) {
    return !preferencesOpen || (!stagingKeys && GetControlValue(autoCheck));
}
static StartupSetting startup;
static Options draft;
static unsigned entered;
static char notice[72], localIP[32];
static void show_preferences(bool open);
static void focus_field(TEHandle field) {
    SetPort(preferences);
    if (field && (panel.phase == Serving || panel.phase == SetupFailure || editing ||
                  (field == hostText && (!draft.https || stagingKeys || !has_certificate()))))
        return;
    if (focusedField != field) {
        if (focusedField)
            TEDeactivate(focusedField);
        focusedField = field;
        if (field)
            TEActivate(field);
    }
}
static void reset_host(void) {
    memcpy(draft.hostname, options.hostname, sizeof draft.hostname);
    TESetText((Ptr)draft.hostname, strlen(draft.hostname), hostText);
}
static void reset_fields(void) {
    char port[6];
    focus_field(NULL);
    reset_host();
    snprintf(port, sizeof port, "%u", (unsigned)draft.port);
    TESetText((Ptr)port, strlen(port), portText);
}
static bool name_changed(void) {
    return draft.https && strcmp(draft.hostname, options.hostname) != 0;
}
static bool can_save(void) {
    if (panel.phase == Serving)
        return !general_tab() || iconChoice != current_icon() || GetControlValue(autoCheck) != automatic_updates();
    return panel.phase != SetupFailure &&
           (!editing || entered == TokenChars) && valid_options(&draft) &&
           (!draft.https || (draft.hostname[0] && has_certificate()));
}
static bool retry_clock(void) {
    return panel.phase == SetupFailure &&
           (panel.problem == BadClock || panel.problem == FutureCertificate ||
            panel.problem == ExpiredCertificate);
}
static bool can_replace(void) {
    return draft.https && stored_keys() && !editing && !stagingKeys && !name_changed() &&
           (panel.phase == AskControl || panel.phase == Paused ||
            (retry_clock() && panel.problem == ExpiredCertificate));
}
static RGBColor tabFill = {0xeeee, 0xeeee, 0xeeee};
static void draw_general(void) {
    bool live = panel.phase == Serving;
    font(0, 12, 0);
    text(16, 90, "Connection");
    rule(106, 411, 85);
    text(307, 111, "Port:");
    paint_rect(portField, live ? &tabFill : &white);
    RGBForeColor(focusedField == portText ? &blue : &darkGray);
    FrameRect(&portField);
    RGBForeColor(live ? &darkGray : &black);
    RGBBackColor(live ? &tabFill : &white);
    TEUpdate(&portBox, portText);
    RGBBackColor(&tabFill);
    RGBForeColor(&black);
    char url[72];
    make_url(url, sizeof url, &draft, localIP);
    if (!draft.port)
        strcpy(url, "Enter a port from 1 to 65535.");
    else if (!*url)
        strcpy(url, "No private IPv4 address. Check TCP/IP.");
    if (draft.https) {
        font(geneva, 10, 0);
        text(20, 134, "Host name:");
        bool locked = live || stagingKeys || !has_certificate();
        paint_rect(hostField, locked ? &tabFill : &white);
        RGBForeColor(focusedField == hostText ? &blue : &darkGray);
        FrameRect(&hostField);
        RGBForeColor(locked ? &darkGray : &black);
        RGBBackColor(locked ? &tabFill : &white);
        TEUpdate(&hostBox, hostText);
        RGBBackColor(&tabFill);
        font(monaco, 9, 0);
        right_text(408, 134, localIP);
        if (!*draft.hostname)
            strcpy(url, "Enter a DNS name such as mac.home.arpa (31 characters max).");
        text(20, 151, url);
        font(geneva, 10, 0);
    } else {
        font(monaco, 9, 0);
        text(20, 134, url);
        font(geneva, 10, 0);
        RGBForeColor(&darkGray);
        text(20, 151, "HTTP is unencrypted. Traffic and tokens can be read and replayed.");
    }
    RGBForeColor(&darkGray);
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
    RGBBackColor(&tabFill);
    RGBForeColor(&black);
    font(geneva, 10, 0);
    text(20, 245,
         editing        ? "32 hex digits. Paste clears the Clipboard."
         : live         ? "Stop the server to edit General settings."
         : draft.bearer ? "Keep your token private."
                        : "Check Require bearer token to use one.");
    font(0, 12, 0);
    text(16, 277, "Certificate");
    rule(106, 411, 272);
    font(geneva, 10, 0);
    if (retry_clock()) {
        text(20, 301, panel.problem == ExpiredCertificate ? "Certificate expired."
                      : panel.problem == FutureCertificate ? "Certificate not yet valid."
                                                          : "Invalid Mac clock.");
        text(20, 317, "Check Date & Time and zone.");
    } else if (name_changed()) {
        text(20, 301, "OK replaces the certificate.");
        text(20, 317, "Export it again for your clients.");
    } else if (draft.https && has_certificate()) {
        text(20, 292, "Public CA fingerprint (SHA-256)");
        font(monaco, 9, 0);
        char top[33];
        memcpy(top, fingerprint, 32);
        top[32] = 0;
        text(20, 307, top);
        text(20, 321, fingerprint + 32);
    } else if (draft.https) {
        text(20, 301, "Certificate unavailable.");
        text(20, 317, "The server will stay stopped.");
    } else {
        text(20, 301, "HTTP needs no certificate.");
        text(20, 317, "Select HTTPS for encryption.");
    }
    if (draft.https && !name_changed() && *certificate_end) {
        char expires[40];
        snprintf(expires, sizeof expires, "Valid until %s UTC", certificate_end);
        font(geneva, 9, 0);
        text(20, 333, expires);
    }
}

/* The two patterned cases share the last row. Keep drawing and hit
   testing on the same integer grid, including those centered entries. */
static Rect icon_cell(int n) {
    int x = 21 + (n % IconColumns) * 96 + (n >= 12 ? 96 : 0);
    int y = 62 + (n / IconColumns) * 59;
    return (Rect){y, x, y + 58, x + 96};
}
static void draw_cell(int n) {
    Rect cell = icon_cell(n);
    int x = cell.left + 48, y = cell.top + 3;
    paint_rect(cell, &white);
    Rect face = {y, x - 16, y + 32, x + 16};
    PlotIconID(&face, atNone, kTransformNone, FirstIcon + n);
    Str255 label;
    GetIndString(label, FirstIcon, n + 1);
    font(geneva, 10, 0);
    int width = StringWidth(label);
    if (iconChoice == n) {
        Rect selection = {y + 35, x - width / 2 - 4, y + 50, x - width / 2 + width + 4};
        RGBForeColor(&blue);
        PaintRoundRect(&selection, 6, 6);
        RGBBackColor(&blue);
        RGBForeColor(&white);
    }
    MoveTo(x - width / 2, y + 46);
    DrawString(label);
    RGBForeColor(&black);
    RGBBackColor(&tabFill);
}
static void draw_appearance(void) {
    font(0, 12, 0);
    text(19, 49, "Application icon");
    Rect area = {59, 18, 300, 408};
    paint_rect(area, &white);
    RGBForeColor(&darkGray);
    FrameRect(&area);
    RGBForeColor(&black);
    for (int n = 0; n < IconCount; n++)
        draw_cell(n);
    font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (iconProblem) {
        RGBForeColor(&red);
        if (iconProblem == OutsideIcon)
            text(18, 320, "This copy has a custom or missing icon. Try a fresh copy.");
        else {
            char message[72];
            snprintf(message, sizeof message, "Use an unlocked local copy of Sprout (error %d).", iconProblem);
            text(18, 320, message);
        }
    } else
        text(18, 320, "Reopen Sprout to refresh the Application menu.");
}
static void draw_updates(void) {
    font(0, 12, 0);
    text(20, 52, "Software Update");
    rule(140, 406, 47);
    Rect face = {69, 24, 101, 56};
    PlotIconID(&face, atNone, kTransformNone, FirstIcon + current_icon());
    text(70, 80, "Sprout " CLASSIC_VERSION);
    font(geneva, 10, 0);
    const char *message = update_message();
    if (*message && !update_busy() && last_check_time() && stored_keys() && !stagingKeys) {
        DateTimeRec when;
        SecondsToDate(last_check_time(), &when);
        char checked[48];
        snprintf(checked, sizeof checked, "Last check  %04d-%02d-%02d  %02d:%02d",
                 when.year, when.month, when.day, when.hour, when.minute);
        RGBForeColor(&darkGray);
        text(24, 127, checked);
        RGBForeColor(&black);
    }
    if (stagingKeys)
        message = "Click OK or Cancel before checking for updates.";
    text(70, 99, *message ? message : "Check GitHub for a newer release.");
    RGBForeColor(&darkGray);
    text(43, 194, "At launch, then once a day while Sprout is open.");
    font(0, 12, 0);
    RGBForeColor(&black);
    text(20, 230, "Releases");
    rule(91, 406, 225);
    font(geneva, 10, 0);
    text(24, 254, RELEASE_LINK);
    const Release *asset = download_info();
    if (asset) {
        char detail[48];
        snprintf(detail, sizeof detail, "Sprout-%s.bin  (%lu KB)",
                 asset->version, (unsigned long)((asset->size + 1023) / 1024));
        text(24, 273, detail);
    } else if (!update_busy())
        text(24, 273, "Check for updates to enable the download.");
}
static void draw_preferences(void) {
    SetPort(preferences);
    paint_rect(preferences->portRect, &platinum);
    RGBForeColor(&black);
    font(0, 12, 0);
    RGBBackColor(&tabFill);
    DrawControls(preferences);
    if (appearance())
        draw_appearance();
    else if (updates_tab())
        draw_updates();
    else
        draw_general();
    RGBBackColor(&platinum);
    font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (general_tab() && startup.problem) {
        RGBForeColor(&red);
        text(16, 364, "Check Startup Items in Finder.");
    } else if (general_tab())
        text(16, 364, notice);
    RGBForeColor(&black);
    font(0, 12, 0);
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
    title(export, retry_clock() ? "Retry Clock" : "Export Certificate");
}
static void visible_control(ControlHandle c, bool show) {
    if (show)
        ShowControl(c);
    else
        HideControl(c);
}
static void pref_controls(void) {
    SetPort(preferences);
    bool live = panel.phase == Serving;
    bool can = !live && panel.phase != SetupFailure;
    bool token = can && draft.bearer;
    bool general = general_tab();
    ControlHandle controls[] = {launch, autoStart, tlsChoice, authChoice, change, generate, reveal};
    for (unsigned i = 0; i < sizeof controls / sizeof *controls; i++)
        visible_control(controls[i], general);
    visible_control(restoreIcon, appearance());
    visible_control(autoCheck, updates_tab());
    visible_control(checkNow, updates_tab());
    visible_control(copyRelease, updates_tab());
    visible_control(downloadButton, updates_tab());
    title(downloadButton, downloading() ? "Cancel Download" : "Download\311");
    HiliteControl(downloadButton, downloading() || (can_download() && !stagingKeys) ? 0 : 255);
    title(checkNow, update_busy() && !downloading() ? "Cancel Check" : "Check Now");
    HiliteControl(checkNow, !stagingKeys && !downloading() && panel.phase != SetupFailure ? 0 : 255);
    HiliteControl(autoCheck, panel.phase == SetupFailure ? 255 : 0);
    HiliteControl(restoreIcon, iconChoice && panel.phase != SetupFailure ? 0 : 255);
    SetControlValue(autoStart, draft.autoStart);
    HiliteControl(autoStart, can ? 0 : 255);
    SetControlValue(tlsChoice, draft.https);
    SetControlValue(authChoice, draft.bearer);
    HiliteControl(tlsChoice, can ? 0 : 255);
    HiliteControl(authChoice, can ? 0 : 255);
    HiliteControl(launch, can && !startup.problem ? 0 : 255);
    HiliteControl(change, token ? 0 : 255);
    HiliteControl(generate, token ? 0 : 255);
    HiliteControl(reveal, token && draft.token[0] ? 0 : 255);
    bool keyAction = can && draft.https && has_certificate() && !stagingKeys && !name_changed();
    HiliteControl(export, keyAction || retry_clock() ? 0 : 255);
    visible_control(renew, general && can_replace());
    visible_control(stop, general && live);
    visible_control(export, general && (draft.https || retry_clock()));
    HiliteControl(tabs, !general || live || can_save() ? 0 : 255);
    HiliteControl(done, can_save() ? 0 : 255);
    action_title();
    draw_preferences();
}
void updates_changed(void) {
    GrafPtr saved;
    GetPort(&saved);
    SetPort(statusWindow);
    statistics();
    if (preferencesOpen && updates_tab())
        pref_controls();
    SetPort(saved);
}
static void show_preferences(bool open) {
    if (open && panel.phase == SetupFailure && !retry_clock())
        return;
    if (open && preferencesOpen) {
        SelectWindow(preferences);
        return;
    }
    if (open == preferencesOpen)
        return;
    preferencesOpen = open;
    visibleToken = editing = false;
    notice[0] = 0;
    if (open) {
        SetControlValue(tabs, General);
        SetControlValue(autoCheck, automatic_updates());
        iconChoice = current_icon();
        iconProblem = noErr;
        ShowWindow(preferences);
        SelectWindow(preferences);
        SetPort(preferences);
        startup = startup_setting(-1);
        SetControlValue(launch, startup.enabled);
        draft = options;
        reset_fields();
        if (panel.phase == Serving) {
            crypto_wipe(draft.token, sizeof draft.token);
            if (draft.bearer)
                memset(draft.token, '*', TokenChars);
            strcpy(localIP, bound_ip());
        } else
            lan_address(localIP);
        pref_controls();
    } else {
        focus_field(NULL);
        HideWindow(preferences);
        crypto_wipe(&draft, sizeof draft);
        if (stagingKeys) {
            stagingKeys = false;
            reset_keys();
            panel_changed();
        }
    }
    if (open || showing)
        EnableItem(fileMenu, 1);
    else
        DisableItem(fileMenu, 1);
}
static void new_token(void) {
    if (prepare_keys(NULL) || generate_token(draft.token))
        strcpy(notice, "No random bytes available.");
    else {
        if (!draft.https)
            reset_host();
        editing = visibleToken = false;
        strcpy(notice, "Click OK to save the new token.");
    }
}
static void load_certificate(bool replace) {
    visibleToken = false;
    int err = prepare_keys(replace ? draft.hostname : NULL);
    if (err) {
        snprintf(notice, sizeof notice, "Check clock or certificate (%d).", err);
        if (panel.phase == SetupFailure)
            panel_changed();
    } else if (!replace) {
        reset_host();
    } else {
        stagingKeys = true;
        strcpy(notice, "OK replaces the certificate. Update client trust.");
    }
}
static void pref_click(ControlHandle button) {
    focus_field(NULL);
    if (button == cancel) {
        show_preferences(false);
        return;
    }
    if (button == tabs) {
        visibleToken = false;
        pref_controls();
        return;
    }
    if (button == checkNow || button == autoCheck || button == copyRelease || button == downloadButton) {
        if (button == autoCheck)
            SetControlValue(autoCheck, !GetControlValue(autoCheck));
        else if (button == downloadButton) {
            if (downloading())
                cancel_update();
            else if (can_download() && !stagingKeys)
                request_download();
        } else if (button == copyRelease) {
            if (!copy_text((Ptr)RELEASE_LINK, strlen(RELEASE_LINK)))
                SysBeep(1);
        } else if (update_busy())
            cancel_update();
        else if (!stagingKeys)
            request_update();
        pref_controls();
        return;
    }
    bool live = panel.phase == Serving;
    if (live && button != done && button != restoreIcon) {
        if (button == stop)
            stop_server();
        return;
    }
    if (button == renew) {
        if (can_replace()) {
            load_certificate(true);
            pref_controls();
        }
        return;
    }
    if (panel.phase == SetupFailure) {
        if (button == export && retry_clock()) {
            reset_keys();
            panel_changed();
            strcpy(notice, has_certificate() ? "Certificate verified." : "Check Date & Time.");
            pref_controls();
        }
        return;
    }
    if (button == done) {
        if (!can_save())
            return;
        if (!live && name_changed()) {
            load_certificate(true);
            if (!stagingKeys) {
                SetControlValue(tabs, General);
                pref_controls();
                return;
            }
        }
        int previous = current_icon();
        if (iconChoice != previous) {
            iconProblem = apply_icon(iconChoice);
            if (iconProblem) {
                SetControlValue(tabs, Appearance);
                pref_controls();
                return;
            }
        }
        /* A live draft has a masked token. Never write it to the profile. */
        if (!live && !startup.problem && GetControlValue(launch) != startup.enabled) {
            startup = startup_setting(GetControlValue(launch));
            SetControlValue(launch, startup.enabled);
            if (startup.problem) {
                iconProblem = apply_icon(previous);
                SetControlValue(tabs, iconProblem ? Appearance : General);
                pref_controls();
                return;
            }
        }
        if (!live && (stagingKeys || memcmp(&options, &draft, sizeof options))) {
            int err = save_options(&draft);
            if (err && stagingKeys)
                reset_keys();
            stagingKeys = false;
            if (err) {
                apply_icon(previous);
                panel.phase = SetupFailure;
                panel.problem = err;
            }
        }
        if (panel.phase != SetupFailure && !save_updates(GetControlValue(autoCheck))) {
            SetControlValue(tabs, Updates);
            pref_controls();
            return;
        }
        if (aboutDialog && current_icon() != previous) {
            SetPort(aboutDialog);
            InvalRect(&aboutDialog->portRect);
            SetPort(preferences);
        }
        show_preferences(false);
        panel_changed();
        return;
    }
    if (button == restoreIcon) {
        iconChoice = 0;
        iconProblem = noErr;
    } else if (button == launch && !startup.problem)
        SetControlValue(launch, !GetControlValue(launch));
    else if (button == autoStart)
        draft.autoStart = !draft.autoStart;
    else if (button == tlsChoice || button == authChoice) {
        visibleToken = false;
        notice[0] = 0;
        if (button == tlsChoice) {
            draft.https = !draft.https;
            if (draft.https && !has_certificate())
                load_certificate(false);
            else if (!draft.https)
                reset_host();
        } else {
            draft.bearer = !draft.bearer;
            if (!draft.bearer) {
                editing = false;
                memcpy(draft.token, options.token, sizeof draft.token);
            } else if (!draft.token[0])
                new_token();
        }
    } else if (button == export) {
        if (draft.https && has_certificate() && !stagingKeys && !name_changed()) {
            int err = export_ca();
            if (err == dupFNErr)
                strcpy(notice, "Sprout.pem already exists.");
            else if (err)
                snprintf(notice, sizeof notice, "Export failed (%d).", err);
            else
                strcpy(notice, "Sprout.pem saved to Desktop.");
        }
    } else if (draft.bearer) {
        if (button == change) {
            editing = true;
            visibleToken = false;
            entered = 0;
            crypto_wipe(draft.token, sizeof draft.token);
            notice[0] = 0;
        } else if (button == reveal && draft.token[0])
            visibleToken = !visibleToken;
        else if (button == generate)
            new_token();
    }
    if (preferencesOpen)
        pref_controls();
}
static void choose_icon(int choice) {
    if (panel.phase == SetupFailure || choice < 0 || choice >= IconCount)
        return;
    int old = iconChoice;
    iconChoice = choice;
    SetPort(preferences);
    if (iconProblem) {
        iconProblem = noErr;
        pref_controls();
    } else if (old != choice) {
        draw_cell(old);
        draw_cell(choice);
        font(0, 12, 0);
        HiliteControl(restoreIcon, choice ? 0 : 255);
    }
}
static void pref_key(unsigned key) {
    if (key == 27)
        pref_click(cancel);
    else if (key == 13 || key == 3)
        pref_click(done);
    else if (appearance()) {
        if (key == 28 || key == 29)
            choose_icon(iconChoice + (key == 28 ? -1 : 1));
        if (key == 30 || (key == 31 && iconChoice < 12)) {
            int next = iconChoice + (key == 30 ? -IconColumns : IconColumns);
            if (iconChoice >= 12 && key == 30)
                next++;
            if (next >= 12 && key == 31)
                next = iconChoice < 10 ? 12 : 13;
            choose_icon(next);
        }
    } else if (updates_tab()) {
        if (key == 32 && panel.phase != SetupFailure)
            pref_click(autoCheck);
    } else if (key == 9 && !editing) {
        if (focusedField == portText && draft.https)
            focus_field(hostText);
        else if (draft.bearer)
            pref_click(change);
        else
            focus_field(portText);
        if (focusedField)
            TESetSelect(0, (*focusedField)->teLength, focusedField);
        pref_controls();
    } else if (focusedField) {
        SetPort(preferences);
        TEHandle field = focusedField;
        int limit = field == portText ? 7 : HostChars + 1;
        if (key == 8 || key == 127 || key == 28 || key == 29 ||
            (key >= 32 && key < 127 && ((*field)->teLength < limit ||
                                        (*field)->selEnd > (*field)->selStart))) {
            TEKey(key, field);
            const char *s = (const char *)*(*field)->hText;
            if (field == portText)
                draft.port = parse_port(s, (*field)->teLength);
            else if (!parse_hostname(draft.hostname, s, (*field)->teLength))
                draft.hostname[0] = 0;
            pref_controls();
        } else
            SysBeep(1);
    } else if (editing) {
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
    title(secondary, open ? "Hide Log" : "Show Log");
    if (open || preferencesOpen)
        EnableItem(fileMenu, 1);
    else
        DisableItem(fileMenu, 1);
}
void panel_changed(void) {
    static int priorPhase = -1;
    SetPort(statusWindow);
    if (panel.phase == SetupFailure) {
        *statusURL = 0;
    } else {
        if (panel.phase == Serving)
            strcpy(localIP, bound_ip());
        else
            lan_address(localIP);
        make_url(statusURL, sizeof statusURL, &options, localIP);
    }
    if (priorPhase != (int)panel.phase) {
        priorPhase = panel.phase;
        title(primary, panel.phase == Serving ? "Stop Server" : "Start Server");
        HiliteControl(primary, panel.phase == SetupFailure ? 255 : 0);
        Str255 label;
        SetMenuItemText(fileMenu, 3, pascal_text(panel.phase == Serving ? "Stop Server" : "Start Server", label));
        if (preferencesOpen && (panel.phase == AskControl || panel.phase == Paused)) {
            draft = options;
            reset_fields();
            pref_controls();
            SetPort(statusWindow);
        }
        if (showing) {
            SetPort(logWindow);
            InvalRect(&logWindow->portRect);
            SetPort(statusWindow);
        }
    }
    draw_status();
}
static void paste_preference(void);
static void update_paste(void) {
    WindowPtr front = FrontWindow();
    if (is_notice(front) || front == inspector || front == preferences || showing)
        EnableItem(fileMenu, 1);
    else
        DisableItem(fileMenu, 1);
    if ((front == statusWindow && !preferencesOpen && panel.phase != SetupFailure) ||
        ((front == preferences || front == statusWindow) && panel.phase == Serving))
        EnableItem(fileMenu, 3);
    else
        DisableItem(fileMenu, 3);
    if (FrontWindow() == preferences && general_tab() && (editing || focusedField == hostText) && panel.phase != Serving)
        EnableItem(edit, 4);
    else
        DisableItem(edit, 4);
    bool detail = FrontWindow() == inspector && bodyText;
    if (detail || (FrontWindow() == statusWindow && *statusURL))
        EnableItem(edit, 1);
    else
        DisableItem(edit, 1);
    if (detail || (FrontWindow() == preferences && focusedField))
        EnableItem(edit, 2);
    else
        DisableItem(edit, 2);
}
static void show_updates(bool checkNow) {
    if (panel.phase == SetupFailure)
        return;
    show_preferences(true);
    if (general_tab() && panel.phase != Serving && !can_save())
        return;
    focus_field(NULL);
    visibleToken = false;
    SetControlValue(tabs, Updates);
    if (checkNow && stored_keys() && !stagingKeys)
        request_update();
    pref_controls();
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
        if (number == 1) {
            if (is_notice(FrontWindow()))
                dismiss_notice(FrontWindow(), 2);
            else if (FrontWindow() == preferences)
                show_preferences(false);
            else if (FrontWindow() == inspector)
                close_detail();
            else if (showing)
                show_log(false, false);
        }
        if (number == 3 && (panel.phase == Serving ||
                            (FrontWindow() == statusWindow && !preferencesOpen)))
            primary_action();
        if (number == 4)
            show_updates(true);
        if (number == 6)
            quitting = true;
    } else if (menu == EditID && FrontWindow() == statusWindow && number == 1)
        copy_url();
    else if (menu == EditID && FrontWindow() == inspector && bodyText && (number == 1 || number == 2)) {
        body_font();
        if (number == 1)
            copy_body();
        else
            TESetSelect(0, (*bodyText)->teLength, bodyText);
    } else if (menu == EditID && number == 2 && FrontWindow() == preferences && focusedField) {
        SetPort(preferences);
        TESetSelect(0, (*focusedField)->teLength, focusedField);
    } else if (menu == EditID && number == 4)
        paste_preference();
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

static void paste_preference(void) {
    bool host = focusedField == hostText;
    if (FrontWindow() != preferences || !general_tab() || (!editing && !host) ||
        panel.phase == Serving || panel.phase == SetupFailure)
        return;
    int32_t offset = 0;
    int32_t n = GetScrap(NULL, 'TEXT', &offset);
    if (n <= 0 || n > TokenChars + 64)
        return;
    Handle bytes = NewHandle(n);
    if (!bytes)
        return;
    if (host) {
        if (GetScrap(bytes, 'TEXT', &offset) == n && parse_hostname(draft.hostname, *bytes, n)) {
            TESetText((Ptr)draft.hostname, n, hostText);
            pref_controls();
        } else
            SysBeep(1);
        DisposeHandle(bytes);
        return;
    }
    char input[TokenChars];
    int len = 0;
    if (GetScrap(bytes, 'TEXT', &offset) == n) {
        for (int i = 0; i < n; i++) {
            char ch = ((char *)*bytes)[i];
            if (ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t')
                continue;
            if (!ch || !strchr("0123456789ABCDEFabcdef", ch) || len >= TokenChars) {
                len = -1;
                break;
            }
            input[len++] = ch;
        }
    }
    crypto_wipe(*bytes, GetHandleSize(bytes));
    DisposeHandle(bytes);
    if (len != TokenChars || ZeroScrap()) {
        crypto_wipe(input, sizeof input);
        SysBeep(2);
        return;
    }
    visibleToken = false;
    memcpy(draft.token, input, TokenChars);
    draft.token[TokenChars] = 0;
    entered = TokenChars;
    pref_controls();
    crypto_wipe(input, sizeof input);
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
        update_paste();
        bool general = FrontWindow() == preferences && general_tab();
        if (key == 'v')
            paste_preference();
        else if (general && key == 'p') {
            focus_field(portText);
            if (focusedField) {
                TESetSelect(0, (*focusedField)->teLength, focusedField);
                pref_controls();
            }
        } else if (general && key == 'r')
            pref_click(renew);
        else if (general && key == 'e')
            pref_click(export);
        else if (general && key == 't')
            pref_click(tlsChoice);
        else if (general && key == 'b')
            pref_click(authChoice);
        else if (general && key == 'g')
            pref_click(generate);
        else if (key == '.' && FrontWindow() == preferences)
            pref_click(cancel);
        else if (key == ',')
            show_preferences(true);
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
        update_paste();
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
        if (TrackGoAway(w, where)) {
            if (is_notice(w))
                dismiss_notice(w, 2);
            else if (w == preferences)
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
        GlobalToLocal(&where);
        if (w == statusWindow && PtInRect(where, &updateLink)) {
            show_updates(false);
            return;
        }
        if (w != FrontWindow()) {
            SelectWindow(w);
            break;
        }
        if (w == preferences && appearance()) {
            for (int i = 0; i < IconCount; i++) {
                Rect cell = icon_cell(i);
                if (PtInRect(where, &cell)) {
                    choose_icon(i);
                    return;
                }
            }
        }
        if (w == preferences && general_tab() &&
            (PtInRect(where, &portField) || (draft.https && PtInRect(where, &hostField)))) {
            TEHandle field = PtInRect(where, &portField) ? portText : hostText;
            focus_field(field);
            if (focusedField == field) {
                TEClick(where, false, field);
                draw_preferences();
            }
            return;
        }
        if (w == preferences && general_tab() && panel.phase != Serving && draft.bearer &&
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
                        scroll_to(limit() > 32767
                                      ? (int)((uint64_t)GetControlValue(c) * limit() / 32767)
                                      : GetControlValue(c));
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
            } else if (c == secondary)
                show_log(!showing, false);
            else if (c == viewButton)
                show_detail();
            else if (c == closeButton)
                close_detail();
            else if (c == copyButton)
                copy_all();
            else if (c == previousButton && detailPage)
                load_page(detailPage - 1);
            else if (c == nextButton)
                load_page(detailPage + 1);
            else if (c == clearButton)
                show_notice(true);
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
        if (!resume && preferencesOpen && (visibleToken || focusedField)) {
            visibleToken = false;
            focus_field(NULL);
            action_title();
            draw_preferences();
        }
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
        if ((WindowPtr)event->message == inspector && bodyText) {
            body_font();
            if (event->modifiers & activeFlag)
                TEActivate(bodyText);
            else
                TEDeactivate(bodyText);
        }
        if ((WindowPtr)event->message == preferences && !(event->modifiers & activeFlag) &&
            (visibleToken || focusedField)) {
            focus_field(NULL);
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
        mouse_event(event);
        break;
    }
    SetPort(saved);
}
bool open_windows(void) {
    savedClip = NewRgn();
    scrollProc = NewControlActionUPP(scroll_action);
    Handle bar = GetNewMBar(128);
    if (!bar)
        return false;
    SetMenuBar(bar);
    DisposeHandle(bar);
    appleMenu = GetMenuHandle(AppleID);
    fileMenu = GetMenuHandle(FileID);
    edit = GetMenuHandle(EditID);
    if (!appleMenu || !edit || !savedClip || !scrollProc || !fileMenu || !GetMenuHandle(WindowID))
        return false;
    AppendResMenu(appleMenu, 'DRVR');
    DisableItem(fileMenu, 1);
    DrawMenuBar();
    Rect bounds = {54, 16, 54 + MainHeight, 16 + MainWidth};
    statusWindow = NewCWindow(NULL, &bounds, (Byte *)"\006Sprout", true, noGrowDocProc,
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
    Str255 buf;
    primary = NewControl(statusWindow,
                         &(Rect){MainHeight - 31, MainWidth - 122, MainHeight - 11, MainWidth - 12},
                         pascal_text("Start Server", buf), true, 0, 0, 0, pushButProc, 0);
    secondary = NewControl(statusWindow, &(Rect){MainHeight - 31, 12, MainHeight - 11, 122},
                           pascal_text("Show Log", buf), true, 0, 0, 0, pushButProc, 0);
    SetPort(logWindow);
    RGBBackColor(&platinum);
    clearButton = NewControl(
        logWindow, &(Rect){LogHeight - 26, LogWidth - Bar - 84, LogHeight - 6, LogWidth - Bar - 8},
        (Byte *)"\011Clear Log", true, 0, 0, 0, pushButProc, 0);
    viewButton = NewControl(logWindow, &(Rect){LogHeight - 26, 9, LogHeight - 6, 123},
                            (Byte *)"\014View Request", true, 0, 0, 0, pushButProc, 0);
    if (viewButton)
        HiliteControl(viewButton, 255);
    scrollBar = NewControl(logWindow, &(Rect){-1, LogWidth - Bar, LogHeight - Bar, LogWidth + 1},
                           (Byte *)"\0", true, 0, 0, 0, scrollBarProc, 0);

    SetPort(inspector);
    RGBBackColor(&platinum);
    bodyScroll = NewControl(inspector, &(Rect){41, 374, 207, 390}, (Byte *)"\0", true, 0, 0, 0,
                            scrollBarProc, 0);
    copyButton = NewControl(inspector, &(Rect){215, 12, 235, 92}, (Byte *)"\010Copy All", true, 0, 0, 0,
                            pushButProc, 0);
    closeButton = NewControl(inspector, &(Rect){215, 310, 235, 390}, (Byte *)"\005Close", true, 0, 0, 0,
                             pushButProc, 0);
    previousButton = NewControl(inspector, &(Rect){215, 110, 235, 195}, (Byte *)"\010Previous", true, 0,
                                0, 0, pushButProc, 0);
    nextButton = NewControl(inspector, &(Rect){215, 205, 235, 290}, (Byte *)"\004Next", true, 0, 0, 0,
                            pushButProc, 0);
    if (!previousButton || !nextButton || !bodyScroll || !copyButton || !closeButton || !viewButton)
        return false;
    SetPort(preferences);
    RGBBackColor(&platinum);
    font(monaco, 9, 0);
    portText = TENew(&portBox, &portBox);
    hostText = TENew(&hostBox, &hostBox);
    if (!portText || !hostText)
        return false;
    font(0, 12, 0);
    launch = NewControl(preferences, &(Rect){35, 18, 53, 210}, (Byte *)"\021Launch at startup", true, 0,
                        0, 1, checkBoxProc, 0);
    autoStart = NewControl(preferences, &(Rect){55, 18, 73, 263}, (Byte *)"\026Start server on launch",
                           true, 0, 0, 1, checkBoxProc, 0);
    tlsChoice = NewControl(preferences, &(Rect){98, 18, 116, 121}, (Byte *)"\011Use HTTPS", true, 0, 0,
                           1, checkBoxProc, 0);
    authChoice = NewControl(preferences, &(Rect){98, 129, 116, 293}, (Byte *)"\024Require bearer token",
                            true, 0, 0, 1, checkBoxProc, 0);
    reveal = button_at(264, 202, 58, "Show");
    change = button_at(334, 202, 76, "Change");
    generate = button_at(299, 232, 111, "New Token");
    export = button_at(243, 282, 167, "Export Certificate");
    renew = button_at(243, 308, 167, "Replace Keys\311");
    stop = button_at(277, 36, 133, "Stop Server");
    restoreIcon = button_at(16, 353, 134, "Restore Default");
    checkNow = button_at(264, 113, 136, "Check Now");
    copyRelease = button_at(138, 292, 114, "Copy Link");
    downloadButton = button_at(264, 292, 136, "Download\311");
    autoCheck = NewControl(preferences, &(Rect){156, 20, 176, 399},
                        (Byte *)"\037Automatically check for updates", true,
                        0, 0, 1, checkBoxProc, 0);
    cancel = button_at(281, 353, 58, "Cancel");
    done = button_at(351, 353, 58, "OK");
    /* DrawControls walks newest first. Paint the native tab pane behind
       its controls, leaving the footer outside its bounds. */
    tabs = NewControl(preferences, &(Rect){6, 8, 340, 418}, (Byte *)"", true, 0, General, Updates,
                      TabLargeProc, 0);
    if (!tabs)
        return false;
    struct {
        int16_t version, icon;
        Str255 name;
    } tab = {0};
    for (int i = General; i <= Updates; ++i) {
        pascal_text(i == General ? "General" : i == Appearance ? "Appearance" : "Updates", tab.name);
        if (SetControlData(tabs, i, 'tabi', sizeof tab, &tab))
            return false;
    }
    if (!tlsChoice || !authChoice || !launch || !autoStart || !done || !cancel || !reveal ||
        !change || !generate || !export || !renew || !stop || !primary || !secondary || !clearButton ||
        !scrollBar || !restoreIcon || !autoCheck || !checkNow || !copyRelease || !downloadButton)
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
    release_body();
    DisposeWindow(inspector);
    TEDispose(portText);
    TEDispose(hostText);
    DisposeWindow(preferences);
    DisposeWindow(logWindow);
    DisposeWindow(statusWindow);
    DisposeControlActionUPP(scrollProc);
    DisposeRgn(savedClip);
}
