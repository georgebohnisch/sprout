#include "Menus.r"
#include "Dialogs.r"

/* Native caution alert shown before the first local server start. */
resource 'ALRT' (140) {
    {50, 80, 221, 508}, 140,
    { OK, visible, silent; OK, visible, silent;
      OK, visible, silent; OK, visible, silent; },
    alertPositionMainScreen
};
resource 'DITL' (140) {
    {
        {134, 298, 154, 410}, Button { enabled, "Start Server" };
        {134, 206, 154, 286}, Button { enabled, "Cancel" };
        {14, 68, 34, 410}, StaticText { disabled, "Start the Classic MCP server?" };
        {40, 68, 75, 410}, StaticText { disabled, "^0" };
        {78, 68, 128, 410}, StaticText { disabled, "^1" };
    }
};

resource 'ALRT' (141) {
    {50, 80, 221, 508}, 141,
    { OK, visible, silent; OK, visible, silent;
      OK, visible, silent; OK, visible, silent; },
    alertPositionMainScreen
};
resource 'DITL' (141) {
    {
        {134, 298, 154, 410}, Button { enabled, "Capture" };
        {134, 206, 154, 286}, Button { enabled, "Cancel" };
        {14, 68, 34, 410}, StaticText { disabled, "Save complete requests on this Mac?" };
        {40, 68, 78, 410}, StaticText { disabled, "Requests may include private text, clipboard data and files. They are saved without encryption." };
        {80, 68, 128, 410}, StaticText { disabled, "Capture uses disk space. Saved requests stay on this Mac until you clear the log." };
    }
};

resource 'ALRT' (142) {
    {50, 80, 221, 508}, 142,
    { OK, visible, silent; OK, visible, silent;
      OK, visible, silent; OK, visible, silent; },
    alertPositionMainScreen
};
resource 'DITL' (142) {
    {
        {134, 298, 154, 410}, Button { enabled, "Clear Log" };
        {134, 206, 154, 286}, Button { enabled, "Cancel" };
        {14, 68, 34, 410}, StaticText { disabled, "Clear the entire request log?" };
        {40, 68, 78, 410}, StaticText { disabled, "All saved entries and request bodies will be removed from this Mac." };
        {80, 68, 128, 410}, StaticText { disabled, "You cannot undo this action." };
    }
};

/* Use the classic Menu Manager's Apple menu. The OS adds the system
   menus and expands Apple Menu Items at runtime. */
resource 'MENU' (128) {
    128, textMenuProc;
    allEnabled, enabled;
    apple;
    {
        "About PinkMCP\0xC9", noIcon, noKey, noMark, plain;
        "-", noIcon, noKey, noMark, plain;
    }
};
resource 'MENU' (129) {
    129, textMenuProc;
    allEnabled, enabled;
    "File";
    {
        "Close Window", noIcon, "W", noMark, plain;
        "-", noIcon, noKey, noMark, plain;
        "Quit", noIcon, "Q", noMark, plain;
    }
};
resource 'MENU' (131) {
    131, textMenuProc;
    allEnabled, enabled;
    "Edit";
    {
        "Copy", noIcon, "C", noMark, plain;
        "Select All", noIcon, "A", noMark, plain;
        "-", noIcon, noKey, noMark, plain;
        "Paste", noIcon, "V", noMark, plain;
        "-", noIcon, noKey, noMark, plain;
        "Preferences\0xC9", noIcon, ",", noMark, plain;
    }
};
resource 'MENU' (130) {
    130, textMenuProc;
    allEnabled, enabled;
    "Window";
    {
        "Server Status", noIcon, "1", noMark, plain;
        "Request Log", noIcon, "2", noMark, plain;
        "-", noIcon, noKey, noMark, plain;
        "Clear Log", noIcon, "K", noMark, plain;
    }
};
resource 'MBAR' (128) {
    { 128, 129, 131, 130 };
};
resource 'ALRT' (143) {
    {50, 80, 165, 416}, 143,
    { OK, visible, silent; OK, visible, silent;
      OK, visible, silent; OK, visible, silent; },
    alertPositionMainScreen
};
resource 'DITL' (143) {
    {
        {78, 238, 98, 318}, Button { enabled, "OK" };
        {16, 18, 36, 318}, StaticText { disabled, "PinkMCP 0.4.0" };
        {42, 18, 64, 318}, StaticText { disabled, "Classic MCP Server for PowerPC Macintosh" };
    }
};
