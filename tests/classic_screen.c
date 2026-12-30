/* Disposable QEMU test CD only. Draw a static, known grid with QuickDraw.
   The command keys select a display depth in the disposable guest. */
#include <Multiverse.h>
#include <stdio.h>

static int depth(void) {
    return (*(*GetMainDevice())->gdPMap)->pixelSize;
}

/* Independent oracle for the PNG palette: use QuickDraw's lookup API,
   not the screen PixMap that Sprout reads. */
static uint32_t palette_check(void) {
    uint32_t check = 0;
    for (int i = 0; i < 256; ++i) {
        RGBColor c;
        Index2Color(i, &c);
        check = check * 31 + (c.red >> 8);
        check = check * 31 + (c.green >> 8);
        check = check * 31 + (c.blue >> 8);
    }
    return check;
}

static void grid(WindowPtr w) {
    SetPort(w);
    int bits = depth();
    for (int i = 0; i < 256; ++i) {
        RGBColor color;
        if (bits == 8)
            Index2Color(i, &color);
        else {
            color.red = i * 257;
            color.green = ((i * 17 + 21) & 255) * 257;
            color.blue = (255 - i) * 257;
        }
        int x = (i & 15) * 32, y = (i >> 4) * 24;
        Rect tile = {y, x, y + 24, x + 32};
        RGBForeColor(&color);
        PaintRect(&tile);
    }
    ForeColor(blackColor);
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
    DrawMenuBar();
    int original = depth();
    Rect bounds = {64, 64, 448, 576};
    WindowPtr w = NewCWindow(NULL, &bounds, (Byte *)"\004Grid", true, 4, (WindowPtr)-1, false, 0);
    if (!w)
        return 1;
    for (;;) {
        EventRecord ev;
        if (!WaitNextEvent(everyEvent, &ev, 3, NULL))
            continue;
        if (ev.what == updateEvt) {
            BeginUpdate(w);
            grid(w);
            EndUpdate(w);
        }
        if (ev.what != keyDown || !(ev.modifiers & cmdKey))
            continue;
        int key = ev.message & 255;
        if (key == 'q')
            break;
        int requested = key == '8' ? 8 : key == '1' ? 16 : key == '3' ? 32 : 0;
        if (!requested)
            continue;
        OSErr err = requested == depth() ? 0 : SetDepth(GetMainDevice(), requested, 0, 0);
        Str255 title;
        title[0] = snprintf((char *)title + 1, 254, "Grid %d err %d table %08lx", depth(), err,
                            (unsigned long)(depth() == 8 ? palette_check() : 0));
        SetWTitle(w, title);
        grid(w);
    }
    DisposeWindow(w);
    if (original != depth())
        SetDepth(GetMainDevice(), original, 0, 0);
    return 0;
}
