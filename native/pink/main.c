#include "secure.h"
#include "identity.h"
#include "glue.h"
#include "windows.h"
#include <monocypher.h>
#include <string.h>

Panel panel;
bool quitting;
static bool loaded, networkChanged, stopping;
void pause_sharing(void) {
    if (remote_consent())
        stopping = true;
}

bool remote_consent(void) {
    return panel.phase == Serving && !networkChanged && !stopping && !quitting;
}
uint32_t activity_clock(void) {
    uint32_t now;
    GetDateTime(&now);
    return now;
}
void code_input(unsigned c) {
    if (panel.phase != EnterCode)
        return;
    unsigned n = panel.digits;
    if (c == 27) {
        crypto_wipe(unlock_code, sizeof unlock_code);
        n = 0;
    } else if (c == 8 || c == 127) {
        if (!n)
            return;
        --n;
        unlock_code[n / 2] &= (n & 1) ? 0xf0 : 0;
    } else {
        if (n == 2 * CodeBytes)
            return;
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'A' && c <= 'F')
            c = c - 'A' + 10;
        else if (c >= 'a' && c <= 'f')
            c = c - 'a' + 10;
        else
            return;
        if (n & 1)
            unlock_code[n / 2] |= c;
        else
            unlock_code[n / 2] = c << 4;
        n++;
    }
    panel.digits = n;
    panel.problem = 0;
}
void primary_action(void) {
    if (panel.phase == Serving || panel.phase == SetupFailure) {
        quitting = true;
        return;
    }
    ProcessSerialNumber me, front;
    if (GetCurrentProcess(&me) || GetFrontProcess(&front) || memcmp(&me, &front, sizeof me) || quitting)
        return;
    if (panel.phase == EnterCode) {
        if (panel.digits != 2 * CodeBytes)
            return;
        panel.problem = secure_setup();
        panel.digits = 0;
        loaded = !panel.problem;
        if (loaded)
            panel.phase = AskControl;
        else {
            secure_teardown();
            if (panel.problem != BadCode)
                panel.phase = SetupFailure;
        }
    } else if (loaded && keys_absent()) {
        panel.problem = start_listener();
        if (panel.problem) {
            stop_listener();
            panel.phase = Paused;
        } else
            panel.phase = Serving;
    }
    panel_changed();
}

static pascal OSErr quit_event(const AppleEvent *event, AppleEvent *reply, int32_t ref) {
    (void)event;
    (void)reply;
    (void)ref;
    quitting = true;
    return noErr;
}

void pump(int ticks) {
    EventRecord event;
    bool got = WaitNextEvent(everyEvent, &event, ticks, NULL);
    /* Revoke immediately, even when called from a nested Toolbox operation.
       Close the transport only after its stack has unwound. */
    static uint32_t checked;
    if (remote_consent() && (uint32_t)(TickCount() - checked) >= 60) {
        checked = TickCount();
        if (!address_current())
            networkChanged = true;
    }
    if (got && !quitting) {
        if (event.what == kHighLevelEvent)
            AEProcessAppleEvent(&event);
        else
            window_event(&event);
    }
    if (!quitting)
        refresh_windows();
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
    AEInstallEventHandler(kCoreEventClass, kAEQuitApplication, NewAEEventHandlerUPP(quit_event), 0,
                          false);
    int profile = profile_exists();
    if (profile) {
        panel.problem = profile < 0 ? profile : secure_setup();
        loaded = panel.problem == 0;
        if (!loaded && profile > 0)
            secure_teardown();
        panel.phase = loaded ? AskControl : SetupFailure;
    }
    if (!open_windows())
        return 1;
    uint32_t last = 0;
    while (!quitting) {
        pump(!remote_consent() ? 30 : (uint32_t)(TickCount() - last) < 90 ? 1 : 10);
        if (remote_consent()) {
            unsigned long before = accepted + rejected;
            expire_upload();
            serve_once();
            if (before != accepted + rejected)
                last = TickCount();
        }
        if ((networkChanged || stopping) && !quitting) {
            stop_listener();
            discard_upload();
            panel.phase = networkChanged ? Paused : AskControl;
            networkChanged = stopping = false;
            panel.problem = 0;
            panel_changed();
        }
    }
    stop_listener();
    if (loaded)
        secure_teardown();
    crypto_wipe(unlock_code, sizeof unlock_code);
    activity_clear();
    close_windows();
    return 0;
}
