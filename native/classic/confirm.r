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
        "About Sprout\0xC9", noIcon, "I", noMark, plain;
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
        "Check for Updates\0xC9", noIcon, "U", noMark, plain;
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
    {50, 80, 192, 432}, noGrowDocProc, invisible, goAway, 0, 143,
    "About Sprout", alertPositionMainScreen
};
/* Extended dialog version 0, kDialogFlagsUseThemeBackground. The Dialog
   Manager supplies the current Appearance brush and a color graphics port. */
data 'dlgx' (143, purgeable) { $"0000 0000 0001" };
resource 'DITL' (143) {
    {
        {104, 264, 124, 334}, Button { enabled, "OK" };
        {16, 18, 66, 334}, UserItem { disabled };
        {36, 64, 56, 334}, StaticText { disabled, "Version " CLASSIC_VERSION };
        {76, 18, 96, 334}, StaticText { disabled, "Model Context Protocol server for PowerPC Macs" };
        {106, 18, 126, 252}, StaticText { disabled, "By George B\0x9Ahnisch" };
    }
};

/* Version shown in Finder Get Info. */
resource 'vers' (1, purgeable) {
    0x00, CLASSIC_VERSION_BCD, release, 0, verUS, CLASSIC_VERSION, "Sprout " CLASSIC_VERSION
};
