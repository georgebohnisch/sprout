#include "version.h"
#include "Menus.r"
#include "Dialogs.r"

resource 'DLOG' (142) {
    {50, 80, 221, 508}, noGrowDocProc, invisible, goAway, 0, 142,
    "Clear Log", alertPositionMainScreen
};
resource 'DITL' (142) {
    {
        {134, 298, 154, 410}, Button { enabled, "Clear Log" };
        {134, 206, 154, 286}, Button { enabled, "Cancel" };
        {14, 18, 34, 410}, StaticText { disabled, "Clear the entire request log?" };
        {40, 18, 78, 410}, StaticText { disabled, "All saved entries and request bodies will be removed from this Mac." };
        {80, 18, 128, 410}, StaticText { disabled, "You cannot undo this action." };
    }
};

/* Use the classic Menu Manager's Apple menu. The OS adds the system
   menus and expands Apple Menu Items at runtime. */
resource 'MENU' (128) {
    128, textMenuProc;
    allEnabled, enabled;
    apple;
    {
        "About Classic MCP\0xC9", noIcon, "I", noMark, plain;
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
        "Start Server", noIcon, "L", noMark, plain;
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
resource 'DLOG' (143) {
    {50, 80, 165, 416}, noGrowDocProc, invisible, goAway, 0, 143,
    "About Classic MCP", alertPositionMainScreen
};
resource 'DITL' (143) {
    {
        {78, 238, 98, 318}, Button { enabled, "OK" };
        {16, 18, 36, 318}, StaticText { disabled, "Classic MCP " CLASSIC_VERSION };
        {42, 18, 64, 318}, StaticText { disabled, "MCP server for PowerPC Macintosh" };
    }
};

/* Version shown in Finder Get Info. */
resource 'vers' (1, purgeable) {
    0x00, CLASSIC_VERSION_BCD, release, 0, verUS, CLASSIC_VERSION, "Classic MCP " CLASSIC_VERSION
};
