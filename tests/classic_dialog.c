/* Disposable PowerPC lab app. Show a blocking alert with an OS event
   loop that gives system tasks time but never calls WaitNextEvent. */
#include <Multiverse.h>
#include <stdio.h>

extern pascal OSErr SetMenuItemModifiers(MenuHandle, uint16_t, uint8_t);

static int blocked(bool small) {
    Rect bounds = {130, 140, 240, 484};
    WindowPtr alert = NewCWindow(NULL, &bounds, (Byte *)"\000", true, dBoxProc,
                                 (WindowPtr)-1, false, 0);
    if (!alert)
        return -1;
    SetPort(alert);
    EraseRect(&alert->portRect);
    MoveTo(24, 34);
    DrawString((Byte *)"\026Synthetic modal dialog");
    ControlHandle done = NewControl(alert, &(Rect){62, 110, 86, 234}, (Byte *)"\004Done",
                                    true, 0, 0, 0, pushButProc, 0);
    /* Simulate a foreground app with less free stack than the original
       32 KiB cutoff. Reserve real stack only inside this synthetic app. */
    unsigned long space = StackSpace();
    unsigned long take = small && space > 28672 && space < 128 * 1024 ? space - 28672 : 1;
    volatile unsigned char reserve[take];
    reserve[0] = 1;
    reserve[take - 1] = 1;
    space = StackSpace();
    if (small && (space < 26 * 1024 || space > 29 * 1024))
        return -2;
    uint32_t start = TickCount();
    int result = 0;
    while (done && (uint32_t)(TickCount() - start) < 60 * 60) {
        SystemTask();
        EventRecord e;
        if (!GetOSEvent(mDownMask | keyDownMask, &e))
            continue;
        if (e.what == mouseDown) {
            GlobalToLocal(&e.where);
            if (TestControl(done, e.where)) {
                result = 1;
                break;
            }
        } else if ((e.message & 255) == 13 || (e.message & 255) == 27) {
            result = 2;
            break;
        }
    }
    DisposeWindow(alert);
    return reserve[0] && reserve[take - 1] ? result : -3;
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
    InsertMenu(NewMenu(128, (Byte *)"\001\024"), 0);
    MenuHandle file = NewMenu(129, (Byte *)"\004File");
    AppendMenu(file, (Byte *)"\010Marked/M");
    AppendMenu(file, (Byte *)"\011Blocked/B");
    AppendMenu(file, (Byte *)"\007Plain/P");
    AppendMenu(file, (Byte *)"\010Normal/M");
    DisableItem(file, 2);
    InsertMenu(file, 0);
    if (SetMenuItemModifiers(file, 1, 1 | 2 | 4) || SetMenuItemModifiers(file, 3, 8))
        return 1;
    DrawMenuBar();
    Rect r = {96, 70, 300, 540};
    WindowPtr w = NewCWindow(NULL, &r, (Byte *)"\007Fixture", true, 4, (WindowPtr)-1, false, 0);
    if (!w)
        return 1;
    SetPort(w);
    int mods = 0, answer = 0;
    for (;;) {
        EventRecord ev;
        if (!WaitNextEvent(everyEvent, &ev, 1, NULL))
            continue;
        if (ev.what == updateEvt) {
            BeginUpdate(w);
            EraseRect(&w->portRect);
            EndUpdate(w);
        }
        if (ev.what != keyDown)
            continue;
        int letter = ev.message & 255;
        if (ev.modifiers & cmdKey) {
            if (letter == 'q')
                break;
            if (letter == 'd' || letter == '8' || letter == 'l') {
                /* Exercise the palette path while only system tasks are running. */
                GDHandle gd = GetMainDevice();
                int saved = (*(*gd)->gdPMap)->pixelSize;
                if (letter == '8' && SetDepth(gd, 8, 0, 0))
                    return 1;
                answer = blocked(letter != 'd');
                if (letter == '8' && SetDepth(gd, saved, 0, 0))
                    return 1;
                SetPort(w);
            } else
                mods = ev.modifiers & (cmdKey | shiftKey | optionKey | 0x1000 /* Control */);
        } else if (letter == '~')
            break; /* switch focus during the synthetic typing test */
        Str255 title;
        title[0] = snprintf((char *)title + 1, 254, "Fixture modifiers %d answer %d", mods, answer);
        SetWTitle(w, title);
    }
    DisposeWindow(w);
    return 0;
}
