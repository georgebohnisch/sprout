#include "extra.h"
#include <string.h>

/* Copy only the standard, visible Window Manager state while the sampled
   process is suspended. Never retain a foreign pointer across a yield or a
   TLS write. Do not invoke foreign control definitions or read edit fields. */
enum { MaxControls = 32, MaxWindows = 128, MaxItems = 128 };
typedef struct {
    Rect bounds;
    Str255 label;
    const char *kind;
    bool enabled, visible;
} ItemView;
static struct {
    Str255 owner, title;
    Rect bounds;
    bool dialog, truncated;
    int count, omitted;
    ItemView items[MaxControls];
} view;

static bool matches(const char *want, ConstStringPtr actual) {
    if (!want)
        return true;
    Str255 s;
    s[0] = strlen(want);
    memcpy(s + 1, want, s[0]);
    return EqualString(s, actual, false, true);
}
static const char *kind(int n) {
    switch (n) {
    case btnCtrl:
        return "button";
    case chkCtrl:
        return "checkbox";
    case radCtrl:
        return "radio";
    default:
        return NULL;
    }
}
static void capture(ControlHandle h, WindowPtr w, Point origin, const char *type, bool enabled) {
    if (!h || !*h || GetHandleSize((Handle)h) < (int32_t)offsetof(ControlRecord, contrlTitle) + 1 ||
        (*h)->contrlOwner != w) {
        view.omitted++;
        return;
    }
    if (view.count >= MaxControls) {
        view.truncated = true;
        return;
    }
    ItemView *v = view.items + view.count++;
    v->bounds = (*h)->contrlRect;
    OffsetRect(&v->bounds, origin.h, origin.v);
    v->enabled = enabled && (*h)->contrlHilite != 255;
    v->visible = (*h)->contrlVis != 0;
    v->kind = type;
    if (type) {
        size_t n = (*h)->contrlTitle[0] + 1;
        if ((size_t)GetHandleSize((Handle)h) >= offsetof(ControlRecord, contrlTitle) + n)
            memcpy(v->label, (*h)->contrlTitle, n);
    }
}
static void controls(WindowPeek window) {
    WindowPtr w = (WindowPtr)window;
    if (!window->contRgn || !*window->contRgn) {
        view.omitted++;
        return;
    }
    Rect rect = (**window->contRgn).rgnBBox;
    Point origin = {rect.top - window->port.portRect.top, rect.left - window->port.portRect.left};
    if (view.dialog) {
        int count = CountDITL((DialogPtr)w);
        if (count > MaxItems) {
            count = MaxItems;
            view.truncated = true;
        }
        for (int i = 1; i <= count; i++) {
            int16_t tag = 0;
            Handle control = NULL;
            GetDialogItem((DialogPtr)w, i, &tag, &control, &rect);
            const char *type = kind((tag & 127) - ctrlItem);
            if (type)
                capture((ControlHandle)control, w, origin, type, !(tag & itemDisable));
            else
                view.omitted++;
        }
    } else {
        ControlHandle h = window->controlList;
        for (int i = 0; h && i < MaxControls; i++) {
            if (!*h || GetHandleSize((Handle)h) < (int32_t)offsetof(ControlRecord, contrlTitle) + 1 ||
                (*h)->contrlOwner != w) {
                view.omitted++;
                return;
            }
            ControlHandle next = (*h)->nextControl;
            /* Only the standard button CDEF has these variant numbers.
               Unknown CDEFs contribute public geometry and flags only. */
            const char *type = NULL;
            Handle def = (*h)->contrlDefProc;
            if (def) {
                Str255 name;
                int16_t id = -1;
                ResType what = 0;
                GetResInfo(def, &id, &what, name);
                if (!ResError() && id == 0 && what == 'CDEF')
                    type = kind(GetControlVariant(h));
            }
            capture(h, w, origin, type, true);
            h = next;
        }
        if (h)
            view.truncated = true;
    }
}
static bool snapshot(Call *c) {
    WindowPeek w;
    memset(&view, 0, sizeof view);
    if (!foreground_windows(&w, view.owner) || !matches(c->s[Owner], view.owner))
        return false;
    for (int i = 0; w && i < MaxWindows; i++, w = w->nextWindow) {
        if (!w->visible || !w->strucRgn || !*w->strucRgn)
            continue;
        Rect r = (**w->strucRgn).rgnBBox;
        if (r.right <= r.left || r.bottom <= r.top)
            continue;
        view.dialog = w->windowKind == dialogKind;
        if (c->id == T_WaitDialog && !view.dialog)
            continue;
        GetWTitle((WindowPtr)w, view.title);
        if (!matches(c->s[Title], view.title)) {
            if (c->id == T_Controls)
                return false;
            continue;
        }
        view.bounds = r;
        if (c->id == T_Controls)
            controls(w);
        return true;
    }
    return false;
}
static void bounds(Output *out, Rect r) {
    print_json(out, "{\"left\":%d,\"top\":%d,\"right\":%d,\"bottom\":%d}", r.left, r.top, r.right,
               r.bottom);
}
static const char *flag(bool value) {
    return value ? "true" : "false";
}
void inspect_window(Call *c, Output *out) {
    bool inspect = c->id == T_Controls;
    uint32_t start = TickCount(), limit = inspect ? 45 : (c->n[TimeoutMs] * 60 + 999) / 1000;
    bool found = false;
    for (;;) {
        if (!kit_live()) {
            out->failed = true;
            return;
        }
        found = snapshot(c);
        uint32_t elapsed = (uint32_t)(TickCount() - start);
        if (found || elapsed >= limit)
            break;
        uint32_t pause = limit - elapsed;
        pump(pause > 6 ? 6 : pause);
        if ((uint32_t)(TickCount() - start) >= limit)
            break;
    }
    if (!kit_live()) {
        out->failed = true;
        return;
    }
    uint32_t ms = (uint32_t)(TickCount() - start) * 1000 / 60;
    if (!found) {
        const char *message = inspect ? "No matching front window" : "Window wait timed out";
#ifdef CLASSIC_MCP
        activity_tool_error(message, strlen(message));
#endif
        print_json(out,
                   "\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],"
                   "\"structuredContent\":{\"matched\":false,\"timedOut\":%s,\"elapsedMs\":%lu}",
                   message, flag(!inspect), (unsigned long)ms);
        return;
    }
    print_json(
        out,
        "\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],\"structuredContent\":{\"matched\":true,"
        "\"timedOut\":false,\"elapsedMs\":%lu,\"owner\":",
        inspect ? "Standard foreground controls" : "Window matched", (unsigned long)ms);
    quote_mac(out, view.owner + 1, view.owner[0]);
    puts_json(out, ",\"title\":");
    quote_mac(out, view.title + 1, view.title[0]);
    print_json(out, ",\"dialog\":%s,\"bounds\":", flag(view.dialog));
    bounds(out, view.bounds);
    if (inspect) {
        puts_json(out, ",\"controls\":[");
        for (int i = 0; i < view.count && !out->failed; i++) {
            ItemView *v = view.items + i;
            if (i)
                puts_json(out, ",");
            puts_json(out, "{\"type\":");
            if (v->kind) {
                print_json(out, "\"%s\",\"label\":", v->kind);
                quote_mac(out, v->label + 1, v->label[0]);
            } else
                puts_json(out, "null,\"label\":null");
            print_json(out, ",\"visible\":%s,\"enabled\":%s,\"bounds\":", flag(v->visible),
                       flag(v->enabled));
            bounds(out, v->bounds);
            puts_json(out, "}");
        }
        print_json(
            out,
            "],\"truncated\":%s,\"omitted\":%d,\"limitations\":\"Standard buttons only. Custom drawing "
            "and edit text are not inspected. Unknown definitions have null type and label.\"",
            flag(view.truncated), view.omitted);
    }
    puts_json(out, "}");
}
