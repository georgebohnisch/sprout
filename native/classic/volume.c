/* A volume may stay in the File Manager's queue after ejection. Only online
   entries count. Never interpret a failed or incomplete scan as an unmount. */
#include "bridge.h"
#include "kit.h"
#include "yyjson.h"

static bool matches(const char *name, const Str255 volume) {
    unsigned char label[32];
    label[0] = strlen(name);
    memcpy(label + 1, name, label[0]);
    return EqualString(label, volume, false, true);
}

static bool candidate(char *match, const char *name, Output *out) {
    if (*match && strcmp(match, name)) {
        error_result(out, "Multiple volumes changed. Check get_volumes and specify a name.");
        return false;
    }
    strcpy(match, name);
    return true;
}

/* previous_names is the caller's snapshot from BEFORE the action. Its
   strings live in the request. No server-side session or volume cache. */
static bool sample(Call *c, char *match, Output *out) {
    bool gone = c->n[VolumeState];
    const char *wanted = c->s[Name];
    bool seen[MaxVolumes] = {false};
    size_t j, count;
    yyjson_val *previous;
    for (int index = 1; ; ++index) {
        HParamBlockRec pb = {0};
        Str255 volume;
        pb.volumeParam.ioVolIndex = index;
        pb.volumeParam.ioNamePtr = volume;
        int err = PBHGetVInfoSync(&pb);
        if (err == nsvErr)
            break;
        if (err) {
            char message[80];
            snprintf(message, sizeof message, "Enumerate volumes (Mac OS error %d)", err);
            error_result(out, message);
            return false;
        }
        if (index > MaxVolumes) {
            error_result(out, "Volume scan exceeded 128 entries");
            return false;
        }
        if (!pb.volumeParam.ioVDrvInfo)
            continue;
        if (!volume[0] || volume[0] > 31 || memchr(volume + 1, 0, volume[0])) {
            error_result(out, "Cannot read mounted volume name");
            return false;
        }
        volume[volume[0] + 1] = 0;
        const char *name = (const char *)volume + 1;
        if (wanted) {
            if (matches(wanted, volume)) {
                if (!gone)
                    strcpy(match, name);
                return true;
            }
            continue;
        }
        bool known = false;
        yyjson_arr_foreach(c->previous, j, count, previous) {
            if (matches(yyjson_get_str(previous), volume)) {
                if (!gone) {
                    known = true;
                    break;
                }
                seen[j] = true;
            }
        }
        if (!gone && !known && !candidate(match, name, out))
            return false;
    }
    if (gone) {
        if (wanted) {
            strcpy(match, wanted);
            return true;
        }
        yyjson_arr_foreach(c->previous, j, count, previous)
            if (!seen[j] && !candidate(match, yyjson_get_str(previous), out))
                return false;
    }
    return true;
}

void wait_for_volume(Call *c, Output *out) {
    uint32_t start = TickCount(), limit = (c->n[TimeoutMs] * 60 + 999) / 1000;
    char name[32] = {0};
    uint32_t elapsed = 0;
    while (kit_live()) {
        if (!sample(c, name, out))
            return;
        elapsed = (uint32_t)(TickCount() - start);
        if (*name || elapsed >= limit)
            break;
        /* Early wakeups (mouse movement, window updates) pump events but
           don't increase the polling frequency. Sample once at the deadline. */
        uint32_t next = limit - elapsed > 15 ? elapsed + 15 : limit;
        while (elapsed < next && kit_live()) {
            pump(next - elapsed);
            elapsed = (uint32_t)(TickCount() - start);
        }
    }
    if (!kit_live()) {
        out->failed = true;
        return;
    }
    unsigned long ms = elapsed * 1000 / 60;
    bool gone = c->n[VolumeState];
    if (!*name) {
        error_result(out, gone ? "Volume unmount timed out" : "Volume mount timed out");
        print_json(out, ",\"structuredContent\":{\"matched\":false,\"timedOut\":true,"
                        "\"elapsedMs\":%lu}", ms);
        return;
    }
    char text[64], path[33];
    snprintf(text, sizeof text, "%s %s", gone ? "Unmounted" : "Mounted", name);
    text_result(out, text, strlen(text), false);
    print_json(out, ",\"structuredContent\":{\"matched\":true,\"timedOut\":false,"
                    "\"elapsedMs\":%lu,\"state\":\"%s\",\"name\":", ms, gone ? "unmounted" : "mounted");
    quote_mac(out, name, strlen(name));
    puts_json(out, ",\"path\":");
    if (gone)
        puts_json(out, "null");
    else {
        snprintf(path, sizeof path, "%s:", name);
        quote_mac(out, path, strlen(path));
    }
    puts_json(out, "}");
}
