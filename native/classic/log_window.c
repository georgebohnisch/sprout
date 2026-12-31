/* Request Log and Request Detail. Keep only one TextEdit page live. */
#include "ui.h"
#include "json_view.h"
#include "secure.h"
#include <monocypher.h>
#include <stdio.h>
#include <string.h>

enum {
    LogWidth = 436,
    LogHeight = 216,
    Header = 20,
    Footer = 32,
    RowHeight = 14,
    Bar = 15,
};
WindowPtr logWindow, inspector;
static ControlHandle clearButton, scrollBar;
static ControlActionUPP scrollProc;
static bool showing, following = true;
static int first;
static RgnHandle savedClip;

/* Indices remain stable until Clear Log. TextEdit owns a single page. */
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
    ui_font(monaco, 9, 0);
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
void close_detail(void) {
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
    ui_paint_rect(inspector->portRect, &platinum);
    RGBForeColor(&black);
    ui_font(geneva, 10, bold);
    const LogRow *row = activity_row(inspecting);
    char line[92];
    if (row) {
        char peer[16];
        peer_text(peer, row->peer);
        snprintf(line, sizeof line, "%s    %s", activity_name(row->kind), peer);
        ui_text(12, 16, line);
        ui_font(geneva, 10, 0);
        snprintf(line, sizeof line, "%s     %u bytes", activity_result(row->result),
                 (unsigned)row->bytes);
        if (showingError)
            snprintf(line, sizeof line, "%s",
                     row->result == LogError     ? "Tool error"
                     : row->result == LogInvalid ? "Invalid request"
                     : row->result == LogDenied  ? "Access denied"
                                                 : "Exchange failed");
        RGBForeColor(&darkGray);
        ui_text(12, 32, line);
        if (copyFailed)
            ui_right_text(390, 32, "Could not copy text.");
        else if (!showingError && row->stored > DetailBytes) {
            snprintf(line, sizeof line, "Page %u of %u", detailPage + (row->diagnostic ? 0 : 1),
                     (row->stored + DetailBytes - 1) / DetailBytes);
            ui_right_text(390, 32, line);
        }
    } else
        ui_text(12, 16, "Log entry unavailable.");
    Rect border = {41, 11, 207, 390};
    ui_paint_rect(border, &white);
    RGBForeColor(&darkGray);
    FrameRect(&border);
    if (bodyText && row) {
        body_font();
        TEUpdate(&bodyBox, bodyText);
    } else {
        ui_font(geneva, 10, 0);
        ui_text(18, 62,
             !row                        ? "Could not read the log entry."
             : showingError              ? "Could not read the error description."
             : row->result == LogDenied  ? "Access denied. No body was saved."
             : row->result == LogRunning ? "Waiting for the request to finish..."
             : row->stored               ? "Could not display this page."
                                         : "No body was captured for this request.");
    }
    RGBForeColor(&black);
    RGBBackColor(&platinum);
    ui_font(0, 12, 0);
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
        copyFailed = !activity_diagnostic(inspecting, reason) || !ui_copy_text(reason, strlen(reason));
        crypto_wipe(reason, sizeof reason);
    } else {
        if (!row || !row->stored)
            return;
        unsigned n = row->stored;
        Handle h = NewHandle(n);
        copyFailed = true;
        if (h) {
            HLock(h);
            copyFailed = !activity_read(inspecting, 0, *h, n) || !ui_copy_text(*h, n);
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
    if (!ui_copy_text(*h + start, end - start))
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
    ui_title(copyButton, showingError ? "Copy Error" : "Copy All");
    ui_title(previousButton, prefix && number == 1 ? "Error" : "Previous");
    ui_title(nextButton, showingError && length ? "Request" : "Next");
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
    ui_text(x, 14, name);
}
static void draw_head(void) {
    int right = logWindow->portRect.right - Bar;
    ui_paint_rect((Rect){0, 0, Header, right}, &platinum);
    ui_font(geneva, 10, 0);
    header_cell(7, "Time");
    header_cell(66, "Client IP");
    header_cell(166, "Method or Tool");
    if (right >= 465)
        header_cell(right - 102, "Bytes");
    header_cell(right - 54, "Result");
    ui_rule(0, right - 1, Header - 2);
}
static void draw_rows(void) {
    int right = logWindow->portRect.right - Bar;
    int bottom = logWindow->portRect.bottom - Footer;
    ui_paint_rect((Rect){Header, 0, bottom, right}, &white);
    int shown = 0;
    ui_font(monaco, 9, 0);
    for (int i = 0; i < rows(); i++) {
        const LogRow *row = activity_row(first + i);
        if (!row)
            break;
        bool highlight = selected && (unsigned)(first + i) == selection;
        if (highlight) {
            RGBColor hilite = {0xbaba, 0xdada, 0xffff};
            ui_paint_rect((Rect){Header + i * RowHeight, 0, Header + (i + 1) * RowHeight, right}, &hilite);
        }
        int baseline = Header + 11 + RowHeight * i;
        char s[80];
        uint32_t t = row->seconds % 86400UL;
        snprintf(s, sizeof s, "%02u:%02u:%02u", (unsigned)(t / 3600), (unsigned)(t / 60 % 60),
                 (unsigned)(t % 60));
        RGBForeColor(&darkGray);
        ui_text(7, baseline, s);
        peer_text(s, row->peer);
        RGBForeColor(&black);
        ui_text(66, baseline, s);
        ui_text(166, baseline, activity_name(row->kind));
        if (right >= 465) {
            snprintf(s, sizeof s, "%u", (unsigned)row->bytes);
            ui_right_text(right - 67, baseline, row->bytes ? s : "-");
        }
        RGBForeColor(row->result == LogOK ? &green : row->result == LogRunning ? &blue : &red);
        ui_text(right - 54, baseline, activity_result(row->result));
        if (highlight)
            RGBBackColor(&white);
        shown++;
    }
    ui_font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (!shown) {
        const char *empty = panel.phase == Serving ? "Waiting for requests..." : "Server stopped.";
        ui_text((right - ui_width_of(empty)) / 2, (bottom + Header) / 2 + 4, empty);
    }
    RGBBackColor(&platinum);
    ui_rule(0, right - 1, bottom);
    int hilite = selected && activity_row(selection) ? 0 : 255;
    if ((*viewButton)->contrlHilite != hilite)
        HiliteControl(viewButton, hilite);
    RGBForeColor(&black);
    ui_font(0, 12, 0);
}
static void draw_log(void) {
    SetPort(logWindow);
    ui_paint_rect(logWindow->portRect, &platinum);
    draw_head();
    int bottom = logWindow->portRect.bottom, right = logWindow->portRect.right;
    ui_rule(0, right - Bar - 1, bottom - Footer);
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
void grow_log(Point where) {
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

bool log_open(void) {
    return showing;
}
void log_show(bool open) {
    showing = open;
    if (open) {
        ShowWindow(logWindow);
        SetPort(logWindow);
        InvalRect(&logWindow->portRect);
    } else {
        close_detail();
        HideWindow(logWindow);
    }
}
void log_clear(void) {
    close_detail();
    selected = false;
    if (!activity_clear())
        SysBeep(1);
    first = 0;
    following = true;
}

/* A user scrolling back stays at the same row as requests arrive. */
void log_refresh(void) {
    if (selected && !activity_row(selection))
        selected = false;
    if (inspectOpen) {
        const LogRow *row = activity_row(inspecting);
        if ((row ? (int)row->result : -1) != detailResult)
            load_page(0);
    }
    if (showing && !EmptyRgn(logWindow->visRgn)) {
        SetPort(logWindow);
        position_log();
        draw_rows();
    }
}
void log_draw(WindowPtr w) {
    if (w == inspector && inspectOpen)
        draw_detail();
    if (w == logWindow && showing)
        draw_log();
}

bool detail_has_text(void) {
    return bodyText != NULL;
}
void detail_edit(int number) {
    if (!bodyText)
        return;
    body_font();
    if (number == 1)
        copy_body();
    else
        TESetSelect(0, (*bodyText)->teLength, bodyText);
}
void detail_activate(bool active) {
    if (!bodyText)
        return;
    body_font();
    if (active)
        TEActivate(bodyText);
    else
        TEDeactivate(bodyText);
}

void log_key(WindowPtr w, unsigned key) {
    if (w == inspector)
        inspect_key(key);
    else if (w == logWindow) {
        SetPort(logWindow);
        switch (key) {
        case 13:
            show_detail();
            break;
        case 30:
            scroll_action(scrollBar, inUpButton);
            break;
        case 31:
            scroll_action(scrollBar, inDownButton);
            break;
        case 11:
            scroll_action(scrollBar, inPageUp);
            break;
        case 12:
            scroll_action(scrollBar, inPageDown);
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

void log_mouse(WindowPtr w, Point where) {
    ControlHandle c;
    int part = FindControl(where, w, &c);
    if (!part) {
        if (w == logWindow)
            click_row(where);
        if (w == inspector && bodyText && PtInRect(where, &bodyBox)) {
            body_font();
            TEClick(where, false, bodyText);
        }
        return;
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
        if (c == viewButton)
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
}

bool open_log_windows(WindowPtr statusWindow) {
    savedClip = NewRgn();
    scrollProc = NewControlActionUPP(scroll_action);
    Rect logBounds = {198, 28, 198 + LogHeight, 28 + LogWidth};
    logWindow = NewCWindow(NULL, &logBounds, (Byte *)"\013Request Log", false, documentProc,
                           statusWindow, true, 0);
    Rect requestBounds = {98, 114, 342, 516};
    inspector = NewCWindow(NULL, &requestBounds, (Byte *)"\016Request Detail", false, noGrowDocProc,
                           NULL, true, 0);
    if (!savedClip || !scrollProc || !logWindow || !inspector)
        return false;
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
    return previousButton && nextButton && bodyScroll && copyButton && closeButton &&
           viewButton && scrollBar && clearButton;
}
void close_log_windows(void) {
    release_body();
    DisposeWindow(inspector);
    DisposeWindow(logWindow);
    DisposeControlActionUPP(scrollProc);
    DisposeRgn(savedClip);
}
