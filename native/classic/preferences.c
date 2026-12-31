/* Preferences draft, controls, and tab-specific input. */
#include "ui.h"
#include "appearance.h"
#include "updates.h"
#include "version.h"
#include "secure.h"
#include "startup.h"
#include <monocypher.h>
#include <stdio.h>
#include <string.h>

WindowPtr preferences;
static TEHandle portText, hostText, focusedField;
static Rect hostField = {120, 87, 140, 291};
static Rect hostBox = {124, 92, 138, 288};
static Rect portField = {97, 350, 117, 410};
static Rect portBox = {101, 355, 115, 407};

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
    ui_font(0, 12, 0);
    ui_text(16, 90, "Connection");
    ui_rule(106, 411, 85);
    ui_text(307, 111, "Port:");
    ui_paint_rect(portField, live ? &tabFill : &white);
    RGBForeColor(focusedField == portText ? &blue : &darkGray);
    FrameRect(&portField);
    RGBForeColor(live ? &darkGray : &black);
    RGBBackColor(live ? &tabFill : &white);
    TEUpdate(&portBox, portText);
    RGBBackColor(&tabFill);
    RGBForeColor(&black);
    char url[72];
    ui_make_url(url, sizeof url, &draft, localIP);
    if (!draft.port)
        strcpy(url, "Enter a port from 1 to 65535.");
    else if (!*url)
        strcpy(url, "No private IPv4 address. Check TCP/IP.");
    if (draft.https) {
        ui_font(geneva, 10, 0);
        ui_text(20, 134, "Host name:");
        bool locked = live || stagingKeys || !has_certificate();
        ui_paint_rect(hostField, locked ? &tabFill : &white);
        RGBForeColor(focusedField == hostText ? &blue : &darkGray);
        FrameRect(&hostField);
        RGBForeColor(locked ? &darkGray : &black);
        RGBBackColor(locked ? &tabFill : &white);
        TEUpdate(&hostBox, hostText);
        RGBBackColor(&tabFill);
        ui_font(monaco, 9, 0);
        ui_right_text(408, 134, localIP);
        if (!*draft.hostname)
            strcpy(url, "Enter a DNS name such as mac.home.arpa (31 characters max).");
        ui_text(20, 151, url);
        ui_font(geneva, 10, 0);
    } else {
        ui_font(monaco, 9, 0);
        ui_text(20, 134, url);
        ui_font(geneva, 10, 0);
        RGBForeColor(&darkGray);
        ui_text(20, 151, "HTTP is unencrypted. Traffic and tokens can be read and replayed.");
    }
    RGBForeColor(&darkGray);
    ui_text(20, 166,
         draft.bearer ? "Send the Authorization header with Bearer and your token."
                      : "No authentication. Anyone on this network can control this Mac.");
    RGBForeColor(&black);
    ui_font(0, 12, 0);
    ui_text(16, 192, "Bearer Token");
    ui_rule(115, 411, 187);
    Rect field = {202, 18, 222, 252};
    ui_paint_rect(field, &white);
    RGBForeColor(editing ? &blue : &darkGray);
    FrameRect(&field);
    ui_font(monaco, 9, 0);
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
    ui_text(25, 216, view);
    crypto_wipe(view, sizeof view);
    RGBBackColor(&tabFill);
    RGBForeColor(&black);
    ui_font(geneva, 10, 0);
    ui_text(20, 245,
         editing        ? "32 hex digits. Paste clears the Clipboard."
         : live         ? "Stop the server to edit General settings."
         : draft.bearer ? "Keep your token private."
                        : "Check Require bearer token to use one.");
    ui_font(0, 12, 0);
    ui_text(16, 277, "Certificate");
    ui_rule(106, 411, 272);
    ui_font(geneva, 10, 0);
    if (retry_clock()) {
        ui_text(20, 301, panel.problem == ExpiredCertificate ? "Certificate expired."
                      : panel.problem == FutureCertificate ? "Certificate not yet valid."
                                                          : "Invalid Mac clock.");
        ui_text(20, 317, "Check Date & Time and zone.");
    } else if (name_changed()) {
        ui_text(20, 301, "OK replaces the certificate.");
        ui_text(20, 317, "Export it again for your clients.");
    } else if (draft.https && has_certificate()) {
        ui_text(20, 292, "Public CA fingerprint (SHA-256)");
        ui_font(monaco, 9, 0);
        char top[33];
        memcpy(top, fingerprint, 32);
        top[32] = 0;
        ui_text(20, 307, top);
        ui_text(20, 321, fingerprint + 32);
    } else if (draft.https) {
        ui_text(20, 301, "Certificate unavailable.");
        ui_text(20, 317, "The server will stay stopped.");
    } else {
        ui_text(20, 301, "HTTP needs no certificate.");
        ui_text(20, 317, "Select HTTPS for encryption.");
    }
    if (draft.https && !name_changed() && *certificate_end) {
        char expires[40];
        snprintf(expires, sizeof expires, "Valid until %s UTC", certificate_end);
        ui_font(geneva, 9, 0);
        ui_text(20, 333, expires);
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
    ui_paint_rect(cell, &white);
    Rect face = {y, x - 16, y + 32, x + 16};
    PlotIconID(&face, atNone, kTransformNone, FirstIcon + n);
    Str255 label;
    GetIndString(label, FirstIcon, n + 1);
    ui_font(geneva, 10, 0);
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
    ui_font(0, 12, 0);
    ui_text(19, 49, "Application icon");
    Rect area = {59, 18, 300, 408};
    ui_paint_rect(area, &white);
    RGBForeColor(&darkGray);
    FrameRect(&area);
    RGBForeColor(&black);
    for (int n = 0; n < IconCount; n++)
        draw_cell(n);
    ui_font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (iconProblem) {
        RGBForeColor(&red);
        if (iconProblem == OutsideIcon)
            ui_text(18, 320, "This copy has a custom or missing icon. Try a fresh copy.");
        else {
            char message[72];
            snprintf(message, sizeof message, "Use an unlocked local copy of Sprout (error %d).", iconProblem);
            ui_text(18, 320, message);
        }
    } else
        ui_text(18, 320, "Reopen Sprout to refresh the Application menu.");
}
static void draw_updates(void) {
    ui_font(0, 12, 0);
    ui_text(20, 52, "Software Update");
    ui_rule(140, 406, 47);
    Rect face = {69, 24, 101, 56};
    PlotIconID(&face, atNone, kTransformNone, FirstIcon + current_icon());
    ui_text(70, 80, "Sprout " CLASSIC_VERSION);
    ui_font(geneva, 10, 0);
    const char *message = update_message();
    if (*message && !update_busy() && last_check_time() && stored_keys() && !stagingKeys) {
        DateTimeRec when;
        SecondsToDate(last_check_time(), &when);
        char checked[48];
        snprintf(checked, sizeof checked, "Last check  %04d-%02d-%02d  %02d:%02d",
                 when.year, when.month, when.day, when.hour, when.minute);
        RGBForeColor(&darkGray);
        ui_text(24, 127, checked);
        RGBForeColor(&black);
    }
    if (stagingKeys)
        message = "Click OK or Cancel before checking for updates.";
    ui_text(70, 99, *message ? message : "Check GitHub for a newer release.");
    RGBForeColor(&darkGray);
    ui_text(43, 194, "At launch, then once a day while Sprout is open.");
    ui_font(0, 12, 0);
    RGBForeColor(&black);
    ui_text(20, 230, "Releases");
    ui_rule(91, 406, 225);
    ui_font(geneva, 10, 0);
    ui_text(24, 254, RELEASE_LINK);
    const Release *asset = download_info();
    if (asset) {
        char detail[48];
        snprintf(detail, sizeof detail, "Sprout-%s.bin  (%lu KB)",
                 asset->version, (unsigned long)((asset->size + 1023) / 1024));
        ui_text(24, 273, detail);
    } else if (!update_busy())
        ui_text(24, 273, "Check for updates to enable the download.");
}
static void draw_preferences(void) {
    SetPort(preferences);
    ui_paint_rect(preferences->portRect, &platinum);
    RGBForeColor(&black);
    ui_font(0, 12, 0);
    RGBBackColor(&tabFill);
    DrawControls(preferences);
    if (appearance())
        draw_appearance();
    else if (updates_tab())
        draw_updates();
    else
        draw_general();
    RGBBackColor(&platinum);
    ui_font(geneva, 10, 0);
    RGBForeColor(&darkGray);
    if (general_tab() && startup.problem) {
        RGBForeColor(&red);
        ui_text(16, 364, "Check Startup Items in Finder.");
    } else if (general_tab())
        ui_text(16, 364, notice);
    RGBForeColor(&black);
    ui_font(0, 12, 0);
    if (can_save()) {
        Rect edge = {347, 345, 379, 415};
        PenSize(3, 3);
        FrameRoundRect(&edge, 16, 16);
        PenNormal();
    }
}
static void action_title(void) {
    ui_title(reveal, visibleToken ? "Hide" : "Show");
    ui_title(change, editing ? "Clear" : "Change");
    ui_title(export, retry_clock() ? "Retry Clock" : "Export Certificate");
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
    ui_title(downloadButton, downloading() ? "Cancel Download" : "Download\311");
    HiliteControl(downloadButton, downloading() || (can_download() && !stagingKeys) ? 0 : 255);
    ui_title(checkNow, update_busy() && !downloading() ? "Cancel Check" : "Check Now");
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
void prefs_update(void) {
    if (preferencesOpen && updates_tab())
        pref_controls();
}
bool preferences_open(void) {
    return preferencesOpen;
}
void prefs_draw(void) {
    if (preferencesOpen)
        draw_preferences();
}
void prefs_stopped(const char *ip) {
    if (preferencesOpen) {
        strcpy(localIP, ip);
        draft = options;
        reset_fields();
        pref_controls();
    }
}
void prefs_idle(void) {
    if (focusedField && FrontWindow() == preferences) {
        GrafPtr prior;
        GetPort(&prior);
        SetPort(preferences);
        TEIdle(focusedField);
        SetPort(prior);
    }
}
void prefs_deactivate(void) {
    if (preferencesOpen && (visibleToken || focusedField)) {
        visibleToken = false;
        focus_field(NULL);
        action_title();
        draw_preferences();
    }
}

void show_preferences(bool open) {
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
    refresh_menus();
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
            if (!ui_copy_text((Ptr)RELEASE_LINK, strlen(RELEASE_LINK)))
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
        if (current_icon() != previous)
            invalidate_about();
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
        ui_font(0, 12, 0);
        HiliteControl(restoreIcon, choice ? 0 : 255);
    }
}
void pref_key(unsigned key) {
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
    return NewControl(preferences, &(Rect){y, x, y + 20, x + width}, ui_pascal_text(s, buffer), true, 0, 0,
                      0, pushButProc, 0);
}

void show_updates(bool checkNow) {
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

bool prefs_can_paste(void) {
    return general_tab() && (editing || focusedField == hostText) &&
           panel.phase != Serving && panel.phase != SetupFailure;
}
bool prefs_can_select(void) {
    return focusedField != NULL;
}
static void paste_preference(void) {
    bool host = focusedField == hostText;
    if (!prefs_can_paste())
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

void prefs_edit(int item) {
    if (item == 2 && focusedField) {
        SetPort(preferences);
        TESetSelect(0, (*focusedField)->teLength, focusedField);
    } else if (item == 4)
        paste_preference();
}

bool prefs_shortcut(unsigned key) {
    bool general = general_tab();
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
    else if (key == '.')
        pref_click(cancel);
    else
        return false;
    return true;
}

void prefs_mouse(Point where) {
    if (appearance()) {
        for (int i = 0; i < IconCount; i++) {
            Rect cell = icon_cell(i);
            if (PtInRect(where, &cell)) {
                choose_icon(i);
                return;
            }
        }
    }
    if (general_tab() &&
        (PtInRect(where, &portField) || (draft.https && PtInRect(where, &hostField)))) {
        TEHandle field = PtInRect(where, &portField) ? portText : hostText;
        focus_field(field);
        if (focusedField == field) {
            TEClick(where, false, field);
            draw_preferences();
        }
        return;
    }
    if (general_tab() && panel.phase != Serving && draft.bearer &&
        PtInRect(where, &(Rect){202, 18, 222, 252})) {
        if (!editing)
            pref_click(change);
        return;
    }
    ControlHandle c;
    if (FindControl(where, preferences, &c) && TrackControl(c, where, NULL))
        pref_click(c);
}

bool open_preferences(void) {
    Rect prefsBounds = {58, 100, 446, 526};
    preferences =
        NewCWindow(NULL, &prefsBounds, (Byte *)"\013Preferences", false, noGrowDocProc, NULL, true, 0);
    if (!preferences)
        return false;
    SetPort(preferences);
    RGBBackColor(&platinum);
    ui_font(monaco, 9, 0);
    portText = TENew(&portBox, &portBox);
    hostText = TENew(&hostBox, &hostBox);
    if (!portText || !hostText)
        return false;
    ui_font(0, 12, 0);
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
        ui_pascal_text(i == General ? "General" : i == Appearance ? "Appearance" : "Updates", tab.name);
        if (SetControlData(tabs, i, 'tabi', sizeof tab, &tab))
            return false;
    }
    if (!tlsChoice || !authChoice || !launch || !autoStart || !done || !cancel || !reveal ||
        !change || !generate || !export || !renew || !stop ||
        !restoreIcon || !autoCheck || !checkNow || !copyRelease || !downloadButton)
        return false;
    return true;
}
void close_preferences(void) {
    TEDispose(portText);
    TEDispose(hostText);
    DisposeWindow(preferences);
}
