#include "bridge.h"
#ifdef CLASSIC_MCP
#include "kit.h"
static bool switch_to(ProcessSerialNumber *p);
#endif

extern OSErr CrsrDevNextDevice(void **device);
extern OSErr CrsrDevMoveTo(void *device, int32_t x, int32_t y);
extern OSErr CrsrDevButtonDown(void *device);
extern OSErr CrsrDevButtonUp(void *device);

static int process_info(ProcessSerialNumber *p, Str255 name, ProcessInfoRec *info) {
    memset(info, 0, sizeof *info);
    info->processInfoLength = sizeof *info;
    info->processName = name;
    return GetProcessInformation(p, info);
}

static void about(void) {
    ProcessSerialNumber p;
    ProcessInfoRec info;
    Str255 name = {0};
    if (!GetFrontProcess(&p))
        process_info(&p, name, &info);
    int32_t system = 0, memory = 0, logical = 0, machine = 0;
    Gestalt('sysv', &system);
    Gestalt('ram ', &memory);
    Gestalt('lram', &logical);
    Gestalt('mach', &machine);
    PixMapHandle pm = (*GetMainDevice())->gdPMap;
    Rect b = (*pm)->bounds;
    Point pt;
    GetMouse(&pt);
    LocalToGlobal(&pt);
    append("Mac OS %x.%x.%x, machine %ld, physical RAM %lu KiB, logical memory %lu KiB, "
           "available temporary memory %ld KiB\r",
           (int)(system >> 8), (int)((system >> 4) & 15), (int)(system & 15), (long)machine,
           (unsigned long)(uint32_t)memory / 1024, (unsigned long)(uint32_t)logical / 1024,
           (long)TempFreeMem() / 1024);
#ifdef CLASSIC_MCP
    append("Front: %.*s, uptime %lu s, Sprout free heap %ld KiB\r", name[0], name + 1,
#else
    append("Front: %.*s, uptime %lu s, ClassicMCP free heap %ld KiB\r", name[0], name + 1,
#endif
           (unsigned long)TickCount() / 60, (long)FreeMem() / 1024);
    append("Screen %dx%d at %d bits, pointer %d,%d", b.right - b.left, b.bottom - b.top,
           (*pm)->pixelSize, pt.h, pt.v);
    finish_text();
}

static int find_process(Str255 target, ProcessSerialNumber *p) {
    *p = (ProcessSerialNumber){0, 0};
    ProcessInfoRec info;
    Str255 name;
    while (!GetNextProcess(p)) {
        if (process_info(p, name, &info))
            continue;
        if (!target) {
            append("%.*s\t%.4s\t%lu:%lu\t%lu KiB\r", name[0], name + 1, (char *)&info.processSignature,
                   (unsigned long)p->highLongOfPSN, (unsigned long)p->lowLongOfPSN,
                   (unsigned long)info.processSize / 1024);
        } else if (EqualString(name, target, false, true) ||
                   (target[0] == 4 && !memcmp(target + 1, &info.processSignature, 4)))
            return noErr;
    }
    return procNotFound;
}

static int send_event(ProcessSerialNumber *psn, OSType event, FSSpec *doc) {
    AEDesc address = {0}, list = {0};
    AppleEvent ae = {0}, reply = {0};
    AliasHandle alias = NULL;
    int err = AECreateDesc(typeProcessSerialNumber, psn, sizeof *psn, &address);
    if (!err)
        err = AECreateAppleEvent(kCoreEventClass, event, &address, kAutoGenerateReturnID, 0, &ae);
    if (!err && doc) {
        err = NewAlias(NULL, doc, &alias);
        if (!err)
            err = AECreateList(NULL, 0, false, &list);
        if (!err) {
            HLock((Handle)alias);
            err = AEPutPtr(&list, 0, typeAlias, *alias, GetHandleSize((Handle)alias));
        }
        if (!err)
            err = AEPutParamDesc(&ae, keyDirectObject, &list);
    }
    if (!err)
        err = AESend(&ae, &reply, kAENoReply | kAECanInteract, kAENormalPriority, kAEDefaultTimeout,
                     NULL, NULL);
    if (alias)
        DisposeHandle((Handle)alias);
    AEDisposeDesc(&list);
    AEDisposeDesc(&ae);
    AEDisposeDesc(&address);
    return err;
}

static int app_by_creator(Str255 creator, FSSpec *spec) {
    if (creator[0] != 4)
        return paramErr;
    for (int i = 1; i <= 64; i++) {
        HParamBlockRec vol = {0};
        vol.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&vol))
            break;
        DTPBRec dt = {0};
        dt.ioVRefNum = vol.volumeParam.ioVRefNum;
        if (PBDTGetPath(&dt))
            continue;
        dt.ioIndex = 0;
        dt.ioNamePtr = spec->name;
        memcpy(&dt.ioFileCreator, creator + 1, 4);
        if (!PBDTGetAPPLSync(&dt)) {
            spec->parID = dt.ioAPPLParID;
            spec->vRefNum = vol.volumeParam.ioVRefNum;
            return noErr;
        }
    }
    return fnfErr;
}

static void application(Request *r) {
    Str255 a, b;
    ProcessSerialNumber psn;
    FSSpec spec;
    bool launch = !strcmp(r->op, "launch");
    if (!string_arg(r, 0, a)) {
        fail("Missing app", 0);
        return;
    }
    int err;
    if (launch) {
        if (num(r, 1)) {
            if (!find_process(a, &psn)) {
                err = SetFrontProcess(&psn);
                if (err)
                    fail("Activate", err);
                else
                    done();
                return;
            }
            err = app_by_creator(a, &spec);
        } else
            err = FSMakeFSSpec(0, 0, a, &spec);
        FInfo info;
        if (!err)
            err = FSpGetFInfo(&spec, &info);
        if (!err && info.fdType != 'APPL')
            err = paramErr;
        if (!err) {
            LaunchParamBlockRec params = {0};
            params.launchBlockID = extendedBlock;
            params.launchEPBLength = extendedBlockLen;
            params.launchAppSpec = &spec;
            params.launchControlFlags = launchContinue | 0x0800; /* launchNoFileFlags */
            err = LaunchApplication(&params);
        }
    } else {
        err = find_process(a, &psn);
#ifdef CLASSIC_MCP
        /* SetFrontProcess queues a switch. Wait for the same foreground
           observation already used by clipboard operations before replying. */
        if (!strcmp(r->op, "activate")) {
            if (err)
                fail("Application is not running", err);
            else if (!switch_to(&psn))
                fail("Could not bring the application to the front", 0);
            else
                done();
            return;
        }
#else
        if (!err && !strcmp(r->op, "activate"))
            err = SetFrontProcess(&psn);
        else
#endif
        if (!err && !strcmp(r->op, "open")) {
            err = string_arg(r, 1, b) ? FSMakeFSSpec(0, 0, b, &spec) : paramErr;
            if (!err)
                err = send_event(&psn, kAEOpenDocuments, &spec);
        } else if (!err) {
            OSType id = num(r, 1);
            if (id == 'quit' || id == 'oapp')
                err = send_event(&psn, id, NULL);
            else
                err = paramErr;
        }
    }
    if (err)
        fail(launch ? "Launch failed. Try a full path to the application" : "App or Apple event", err);
    else
        done();
}

static int key_event(int message, int modifiers, int *posted) {
    EvQElPtr entry = NULL;
    int err = PPostEvent(keyDown, message, &entry);
    if (!err && entry)
        entry->evtQModifiers = modifiers | btnState;
    if (!err) {
        if (posted)
            ++*posted;
        err = PPostEvent(keyUp, message, &entry);
        if (err == 1)
            return 0; /* keyUp is masked by default */
        if (!err && entry)
            entry->evtQModifiers = modifiers | btnState;
    }
    return err;
}

static void type_text(Request *r) {
    if (r->count != 1 || r->len[0] > 2048) {
        fail("Type up to 2048 bytes at a time", 0);
        return;
    }
    ProcessSerialNumber first, now;
    if (GetFrontProcess(&first)) {
        fail("No front application", 0);
        return;
    }
    int posted = 0;
    char summary[96];
    for (int i = 0; i < r->len[0]; ++i) {
        if (i && !(i % 4)) {
            pump(1);
#ifdef CLASSIC_MCP
            if (!kit_live())
                return; /* Stop closes the connection. Never enqueue another character. */
#endif
            if (quitting || GetFrontProcess(&now) || memcmp(&first, &now, sizeof now)) {
                snprintf(summary, sizeof summary, "Focus changed. Posted %d of %d characters", posted,
                         (int)r->len[0]);
                fail(summary, 0);
                return;
            }
        }
        int c = r->arg[0][i];
        int err = key_event(c | (c == 13 ? 0x2400 : c == 9 ? 0x3000 : 0), 0, &posted);
        if (err) {
            snprintf(summary, sizeof summary, "Stopped typing. Posted %d of %d characters", posted,
                     (int)r->len[0]);
            fail(summary, err);
            return;
        }
    }
#ifdef CLASSIC_MCP
    snprintf(summary, sizeof summary, "Posted %d of %d characters", posted, (int)r->len[0]);
    reply_text(summary);
#else
    done();
#endif
}

static bool inside(int x, int y) {
    Rect b = (*GetMainDevice())->gdRect;
    return x >= 0 && x < b.right && y >= 0 && y < b.bottom;
}

/* A foreground TrackControl, DragWindow or TextEdit selection can hold
   the CPU until mouse-up. Schedule the remainder of a gesture before
   yielding. While sampling the front process, copy just the two low-memory
   list heads and any requested ParamText handles. Walk them only at task time, with the same foreground PSN. */
extern OSErr HoldMemory(void *, unsigned long);
extern OSErr UnholdMemory(void *, unsigned long);
typedef struct {
    TMTask task;
    volatile int remaining;
    volatile int error;
    void *device;
    int x, y, dx, dy;
    Str255 app;
    WindowPeek volatile windows;
    Handle volatile menus;
#ifdef CLASSIC_MCP
    bool dialog;
    Handle volatile substitutions[4];
#endif
    volatile bool captured;
    ProcessSerialNumber target;
} Job;
static Job job;

#ifdef CLASSIC_MCP
/* Like the window list, DAStrings belongs to the current application.
   Copy only the handles at interrupt time. No allocation or dereference. */
static void sample_substitutions(Job *j) {
    Handle *p = LMGetDAStrings();
    __asm__ volatile("" : "+r"(p));
    for (unsigned i = 0; i < 4; ++i)
        j->substitutions[i] = p[i];
}
#endif

static pascal void timer(TMTask *task) {
    Job *j = (Job *)task;
    if (j->device) {
        if (j->remaining > 1) {
            int i = 14 - j->remaining;
            j->error = CrsrDevMoveTo(j->device, j->x + j->dx * i / 12, j->y + j->dy * i / 12);
            if (!j->error) {
                j->remaining--;
                PrimeTime((QElemPtr)task, 22);
                return;
            }
        }
        int up = CrsrDevButtonUp(j->device);
        if (!j->error)
            j->error = up;
    } else {
        volatile Byte *current = LMGetCurApName();
        __asm__ volatile("" : "+r"(current)); /* Classic low-memory address, not a C array */
        int i = 0;
        while (i <= j->app[0] && current[i] == j->app[i])
            i++;
        if (i > j->app[0]) {
            j->windows = LMGetWindowList();
            j->menus = LMGetMenuList();
#ifdef CLASSIC_MCP
            if (j->dialog)
                sample_substitutions(j);
#endif
            j->captured = true;
        } else if (--j->remaining) {
            PrimeTime((QElemPtr)task, 1);
            return;
        }
    }
    j->remaining = 0;
}

static void dispose_timer(void) {
    DisposeRoutineDescriptor(job.task.tmAddr);
    UnholdMemory(&job, sizeof job);
}

#ifdef CLASSIC_MCP
/* The final button-down can start a non-yielding modal loop. Finish the
   MCP reply before the next WaitNextEvent. The Time Manager still releases
   the button at the usual time, even if the application never yields. */
static bool releasing;
bool click_released(bool stopping) {
    if (releasing) {
        if (job.remaining && !stopping)
            return false;
        RmvTime((QElemPtr)&job);
        if (job.remaining)
            CrsrDevButtonUp(job.device);
        dispose_timer();
        releasing = false;
    }
    return true;
}
#endif

static int run_timer(bool single) {
#ifndef CLASSIC_MCP
    (void)single;
#endif
    int err = HoldMemory(&job, sizeof job);
    if (err)
        return err;
    job.task.tmAddr = NewRoutineDescriptor((ProcPtr)timer, 0x0000b802, kPowerPCISA);
    if (!job.task.tmAddr) {
        UnholdMemory(&job, sizeof job);
        return memFullErr;
    }
    InsTime((QElemPtr)&job);
    if (job.device)
        err = CrsrDevButtonDown(job.device);
    if (!err) {
        PrimeTime((QElemPtr)&job, job.device ? 65 : 4);
#ifdef CLASSIC_MCP
        if (single && !modal_service) {
            releasing = true;
            return noErr;
        }
#endif
        while (job.remaining) {
            if (!job.device)
                WakeUpProcess(&job.target);
            pump(1);
        }
        err = job.error;
    }
    RmvTime((QElemPtr)&job);
    dispose_timer();
    return err;
}

static bool sample_front(bool dialog) {
    ProcessSerialNumber before, after, me;
    ProcessInfoRec info;
    memset(&job, 0, sizeof job);
#ifdef CLASSIC_MCP
    job.dialog = dialog;
#else
    (void)dialog;
#endif
    if (GetFrontProcess(&before) || process_info(&before, job.app, &info) || GetCurrentProcess(&me))
        return false;
    if (!memcmp(&me, &before, sizeof before)) {
        job.windows = LMGetWindowList();
        job.menus = LMGetMenuList();
#ifdef CLASSIC_MCP
        if (dialog)
            sample_substitutions(&job);
#endif
        return true;
    }
    job.target = before;
    job.remaining = 200;
    if (run_timer(false) || !job.captured || GetFrontProcess(&after))
        return false;
    return !memcmp(&before, &after, sizeof before);
}

#ifdef KIT_HTTPS
/* Reuse the foreground-only Time Manager sample. The caller must take
   a bounded snapshot synchronously, before yielding to any other task. */
bool foreground_windows(WindowPeek *windows, Str255 owner, Handle *params) {
    if (!sample_front(params != NULL))
        return false;
#ifdef CLASSIC_MCP
    if (params)
        for (unsigned i = 0; i < 4; ++i) {
            params[i] = job.substitutions[i];
            job.substitutions[i] = NULL;
        }
#endif
    *windows = job.windows;
    memcpy(owner, job.app, 1 + job.app[0]);
    return true;
}
#endif

static void mouse(Request *r) {
    int x = num(r, 0), y = num(r, 1), clicks = num(r, 2);
    bool drag = r->count == 5;
    int x2 = num(r, 3), y2 = num(r, 4);
    if (!inside(x, y) || clicks < 0 || clicks > 3 || (drag && !inside(x2, y2))) {
        fail("Invalid mouse request", 0);
        return;
    }
    void *device = NULL;
    int err = CrsrDevNextDevice(&device);
    if (err || !device) {
        fail("No cursor device", err);
        return;
    }
    bool positioned = false;
#ifdef CLASSIC_MCP
    positioned = !strcmp(r->op, "control");
#endif
    if (!positioned)
        err = CrsrDevMoveTo(device, x, y);
    for (int c = 0; !err && c < clicks; c++) {
        uint32_t started = TickCount();
        while (!positioned && (uint32_t)(TickCount() - started) < 2)
            pump(1);
        memset(&job, 0, sizeof job);
        job.device = device;
        job.x = x;
        job.y = y;
        job.dx = x2 - x;
        job.dy = y2 - y;
        job.remaining = drag ? 13 : 1;
        err = run_timer(!drag && clicks == 1);
    }
    if (err)
        fail("Cursor device", err);
    else
        done();
}

static bool switch_to(ProcessSerialNumber *p) {
#ifdef CLASSIC_MCP
    ProcessSerialNumber front;
    if (!GetFrontProcess(&front) && !memcmp(&front, p, sizeof front))
        return true;
#endif
    if (SetFrontProcess(p))
        return false;
    for (int i = 0; i < 60; i++) {
        ProcessSerialNumber now;
        pump(1);
#ifdef CLASSIC_MCP
        if (!kit_live())
            return false;
#endif
        if (!GetFrontProcess(&now) && !memcmp(&now, p, sizeof now)) {
            pump(1);
#ifdef CLASSIC_MCP
            return kit_live() && !GetFrontProcess(&now) && !memcmp(&now, p, sizeof now);
#else
            return true;
#endif
        }
    }
    return false;
}

static void access_clipboard(Request *r) {
    if (r->count) {
        int32_t err = ZeroScrap();
        if (!err)
            err = PutScrap(r->len[0], 'TEXT', (Ptr)r->arg[0]);
        if (err)
            fail("Set clipboard", err);
        else
            done();
    } else {
        Handle h = NewHandle(0);
        if (!h) {
            fail("No memory", 0);
            return;
        }
        int32_t offset = 0, n = GetScrap(NULL, 'TEXT', &offset);
        if (n > kChunk) {
            fail("Clipboard exceeds 32 KiB", 0);
        } else {
            if (n > 0)
                n = GetScrap(h, 'TEXT', &offset);
            if (n < 0 && n != -102)
                fail("Read clipboard", n);
            else if (n > 0) {
                HLock(h);
                send_frame(kOK, *h, n);
            } else
                done();
        }
        DisposeHandle(h);
    }
}

static void clipboard(Request *r) {
    ProcessSerialNumber previous, me;
    if (GetFrontProcess(&previous) || GetCurrentProcess(&me)) {
        fail("No front app", 0);
        return;
    }
    bool switchBack = memcmp(&me, &previous, sizeof me) != 0;
    if (switchBack && !switch_to(&me)) {
        fail("Could not synchronize clipboard", 0);
        return;
    }
    access_clipboard(r);
    if (switchBack)
        switch_to(&previous);
}

static void windows(bool first) {
    if (!sample_front(false)) {
        fail("Could not sample front app windows", 0);
        return;
    }
    WindowPeek w = job.windows;
    append("Front application: %.*s\r", job.app[0], job.app + 1);
    for (int i = 0; w && i < 256; w = w->nextWindow, i++) {
        if (!w->visible || !w->strucRgn || !*w->strucRgn)
            continue;
        Str255 title;
        GetWTitle((WindowPtr)w, title);
        Rect b = (**w->strucRgn).rgnBBox;
        if (b.right <= b.left || b.bottom <= b.top)
            continue;
        append("%.*s\t%d,%d,%d,%d\r", title[0], title + 1, b.left, b.top, b.right, b.bottom);
        if (first)
            break;
    }
    finish_text();
}

#ifdef CLASSIC_MCP
/* Uses the same sample as foreground_windows(). Pack Pascal strings before
   yielding, retaining no application pointers in the result. */
size_t sampled_menus(uint8_t *dest, size_t capacity, bool *truncated) {
    Handle bar = job.menus;
    if (!bar || !*bar || GetHandleSize(bar) < 6) {
        *truncated = true;
        return 0;
    }
    int8_t state = HGetState(bar);
    HLock(bar);
    size_t used = 0;
    int bytes = *(uint16_t *)*bar;
    for (int off = 6; off <= bytes; off += 6) {
        if (off + 6 > GetHandleSize(bar) || off > 6 * 32) {
            *truncated = true;
            break;
        }
        MenuHandle menu;
        memcpy(&menu, *bar + off, sizeof menu);
        if (!menu || !*menu)
            continue;
        const Byte *title = (*menu)->menuData;
        if (title[0] && title[1] == 0x14)
            title = (const Byte *)"\005Apple";
        else if (!title[0] || title[1] < 32)
            continue;
        size_t n = 1 + title[0];
        if (n > capacity - used) {
            *truncated = true;
            break;
        }
        memcpy(dest + used, title, n);
        used += n;
    }
    HSetState(bar, state);
    return used;
}

/* The PowerPC exports are missing from the Multiversal headers. */
extern pascal OSErr GetMenuItemModifiers(MenuHandle menu, uint16_t index, uint8_t *flags);
extern pascal Boolean IsMenuItemEnabled(MenuHandle menu, uint16_t index);
enum { MenuShift = 1, MenuOption = 2, MenuControl = 4, MenuNoCommand = 8 };
static bool shortcut_modifiers(MenuHandle menu, unsigned item, char mods[24]) {
    uint8_t bits = 0;
    if (GetMenuItemModifiers(menu, item, &bits) || (bits & ~15))
        return false;
    strcpy(mods, bits & MenuNoCommand ? "" : "cmd");
    if (bits & MenuShift)
        strcat(mods, *mods ? ",shift" : "shift");
    if (bits & MenuOption)
        strcat(mods, *mods ? ",opt" : "opt");
    if (bits & MenuControl)
        strcat(mods, *mods ? ",ctrl" : "ctrl");
    return true;
}

/* The extended modifier table belongs to the current application. In a
   background process GetMenuItemModifiers can return noErr and zero for
   another app's Shift/Option/Control item. Read it at system task time
   in the owner, never in the interrupt callback. No foreign menu handles
   survive a yield. Only the original request posts events or sends data. */
typedef struct {
    ProcessSerialNumber front;
    Str255 menu, item;
    int matches, index;
    int16_t mark;
    CharParameter key;
    char mods[24];
    bool enabled, known, sampled;
} MenuRead;
static MenuRead *volatile pendingMenu;

bool menu_pending(void) {
    return pendingMenu != NULL;
}

void menu_poll(void) {
    MenuRead *q = pendingMenu;
    ProcessSerialNumber current, front;
    if (!q || GetCurrentProcess(&current) || memcmp(&q->front, &current, sizeof current) ||
        GetFrontProcess(&front) || memcmp(&front, &current, sizeof front))
        return;
    Handle bar = LMGetMenuList();
    if (!bar || !*bar || GetHandleSize(bar) < 6)
        return;
    pendingMenu = NULL;
    int8_t state = HGetState(bar);
    HLock(bar);
    int bytes = *(uint16_t *)*bar;
    for (int off = 6; off <= bytes && off + 6 <= GetHandleSize(bar); off += 6) {
        MenuHandle menu;
        memcpy(&menu, *bar + off, sizeof menu);
        if (!menu || !*menu)
            continue;
        Byte *title = (*menu)->menuData;
        if (title[0] && title[1] == 0x14)
            title = (Byte *)"\005Apple";
        else if (!title[0] || title[1] < 32)
            continue;
        if (!q->menu[0]) {
            if (!append("%.*s\r", title[0], title + 1))
                break;
            continue;
        }
        if (!EqualString(title, q->menu, false, true))
            continue;
        if (!q->item[0])
            ++q->matches;
        int count = CountMItems(menu);
        for (int j = 1; j <= count; ++j) {
            Str255 label;
            GetMenuItemText(menu, j, label);
            if (q->item[0] && !EqualString(label, q->item, false, true))
                continue;
            q->key = 0;
            GetItemCmd(menu, j, &q->key);
            q->known = q->key >= 32 && q->key < 127 && shortcut_modifiers(menu, j, q->mods);
            if (!q->item[0]) {
                bool extra = q->known && strcmp(q->mods, "cmd");
                if (!append("%.*s\t%c%s%s\r", label[0], label + 1, q->known ? q->key : ' ',
                            extra ? " " : "", extra ? (*q->mods ? q->mods : "no modifiers") : ""))
                    break;
                continue;
            }
            ++q->matches;
            q->index = j;
            q->enabled = ((*menu)->enableFlags & 1u) && IsMenuItemEnabled(menu, j);
            GetItemMark(menu, j, &q->mark);
        }
    }
    HSetState(bar, state);
    q->sampled = true;
}

static bool sample_menu(MenuRead *q) {
    uint32_t start = TickCount();
    ProcessSerialNumber now;
    pendingMenu = q;
    menu_poll(); /* Sprout itself may own the menu bar. */
    while (pendingMenu && kit_live() && (uint32_t)(TickCount() - start) < 60) {
        if (GetFrontProcess(&now) || memcmp(&now, &q->front, sizeof now))
            break;
        WakeUpProcess(&q->front);
        pump(2);
    }
    pendingMenu = NULL;
    return q->sampled && kit_live() && !GetFrontProcess(&now) &&
           !memcmp(&now, &q->front, sizeof now);
}

void menu_state(Call *c, Output *out) {
    MenuRead q = {0};
    if (GetFrontProcess(&q.front)) {
        error_result(out, "No foreground application");
        return;
    }
    str255(q.menu, c->s[Menu]);
    str255(q.item, c->s[Item]);
    if (c->s[Owner]) {
        ProcessInfoRec info;
        Str255 owner, name;
        str255(owner, c->s[Owner]);
        if (process_info(&q.front, name, &info) || !EqualString(name, owner, false, true)) {
            error_result(out, "Foreground application does not match owner");
            return;
        }
    }
    if (!sample_menu(&q)) {
        error_result(out, "Cannot sample the foreground menu bar");
        return;
    }
    if (q.matches != 1) {
        error_result(out, q.matches ? "Ambiguous menu item" : "Menu or item not found");
        return;
    }
    if (c->id == T_MenuSelect) {
        int message, mask;
        char shortcut[2] = {(char)q.key, 0};
        /* Do not turn a non-Command or unrecognized shortcut into text. */
        if (!q.enabled)
            error_result(out, "Menu item is disabled");
        else if (!q.known || strncmp(q.mods, "cmd", 3) ||
                 !key_codes(shortcut, q.mods, &message, &mask))
            error_result(out, "No supported Command shortcut for this menu item");
        else if (key_event(message, mask, NULL))
            error_result(out, "Could not post the menu shortcut");
        else
            text_result(out, "OK", 2, false);
        return;
    }
    bool submenu = q.key == 0x1b, checked = !submenu && q.mark == checkMark;
    print_json(out, "\"content\":[{\"type\":\"text\",\"text\":\"%s, %s\"}],"
               "\"structuredContent\":{\"index\":%d,\"enabled\":%s,\"checked\":%s,"
               "\"mark\":%d,\"submenu\":%s,\"shortcut\":",
               q.enabled ? "Enabled" : "Disabled", checked ? "checked" : "unchecked", q.index,
               json_bool(q.enabled), json_bool(checked), submenu ? 0 : (q.mark & 255),
               json_bool(submenu));
    if (q.known) {
        uint8_t ch = q.key;
        quote_mac(out, &ch, 1);
        print_json(out, ",\"modifiers\":\"%s\"", q.mods);
    } else
        puts_json(out, "null");
    puts_json(out, "}");
}

static void menus(Request *r) {
    MenuRead q = {0};
    if (r->count && !string_arg(r, 0, q.menu))
        fail("Invalid menu", 0);
    else if (GetFrontProcess(&q.front) || !sample_menu(&q))
        fail("Could not sample front app menus", 0);
    else if (r->count && !q.matches)
        fail("Menu not found in the accessible menu bar", 0);
    else
        finish_text();
}
#else
static void menus(Request *r) {
    Str255 name;
    if (r->count && !string_arg(r, 0, name)) {
        fail("Invalid menu", 0);
        return;
    }
    if (!sample_front(false)) {
        fail("Could not sample front app menus", 0);
        return;
    }
    Handle bar = job.menus;
    if (!bar || GetHandleSize(bar) < 6) {
        fail("No menu bar", 0);
        return;
    }
    int8_t state = HGetState(bar);
    HLock(bar);
    int bytes = *(uint16_t *)*bar;
    bool found = false;
    for (int off = 6; off <= bytes && off + 6 <= GetHandleSize(bar); off += 6) {
        MenuHandle menu;
        memcpy(&menu, *bar + off, 4);
        if (!menu || !*menu)
            continue;
        Byte *title = (*menu)->menuData;
        if (title[0] && title[1] == 0x14)
            title = (Byte *)"\005Apple";
        else if (!title[0] || title[1] < 32)
            continue;
        if (!r->count) {
            append("%.*s\r", title[0], title + 1);
            continue;
        }
        if (!EqualString(title, name, false, false))
            continue;
        found = true;
        int n = CountMItems(menu);
        for (int j = 1; j <= n; j++) {
            Str255 item;
            CharParameter key = 0;
            GetMenuItemText(menu, j, item);
            GetItemCmd(menu, j, &key);
            if (!append("%.*s\t%c\r", item[0], item + 1, key >= 32 && key < 127 ? key : ' '))
                break;
        }
        break;
    }
    HSetState(bar, state);
    if (r->count && !found)
        fail("Menu not found in the accessible menu bar", 0);
    else
        finish_text();
}
#endif

void dispatch(Request *r) {
    const char *op = r->op;
    if (!strcmp(op, "ping"))
        reply_text("pong");
    else if (!strcmp(op, "about"))
        about();
    else if (!strcmp(op, "processes")) {
        ProcessSerialNumber p;
        find_process(NULL, &p);
        finish_text();
    } else if (!strcmp(op, "launch") || !strcmp(op, "activate") || !strcmp(op, "event") ||
               !strcmp(op, "open"))
        application(r);
#ifdef CLASSIC_MCP
    else if (!strcmp(op, "control"))
        mouse(r);
#endif
    else if (!strcmp(op, "mouse"))
        mouse(r);
    else if (!strcmp(op, "key")) {
        int message = num(r, 0), mask = num(r, 1);
        if (message < 0 || message > 32767 || (mask & ~0x1f00))
            fail("Invalid key", 0);
        else {
            int err = key_event(message, mask, NULL);
            if (err)
                fail("Key press", err);
            else
                done();
        }
    } else if (!strcmp(op, "type"))
        type_text(r);
    else if (!strcmp(op, "clipboard"))
        clipboard(r);
#ifndef CLASSIC_MCP
    else if (!strcmp(op, "screen"))
        screenshot(r);
#endif
    else if (!strcmp(op, "windows"))
        windows(num(r, 0) == 1);
    else if (!strcmp(op, "menus"))
        menus(r);
    else
        file_command(r);
}
