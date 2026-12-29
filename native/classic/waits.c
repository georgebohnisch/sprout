#include "bridge.h"
#include "kit.h"

/* All callers pass strings already bounded by the validated tool schema. */
void str255(Str255 dst, const char *s) {
    dst[0] = strlen(s);
    memcpy(dst + 1, s, dst[0]);
}

static OSErr process_present(const char *name, bool *present) {
    Str255 target, actual;
    str255(target, name);
    ProcessSerialNumber psn = {0, 0};
    for (unsigned i = 0; i < 512; ++i) {
        OSErr err = GetNextProcess(&psn);
        if (err == procNotFound) {
            *present = false;
            return noErr;
        }
        if (err)
            return err;
        ProcessInfoRec info = {0};
        info.processInfoLength = sizeof info;
        info.processName = actual;
        err = GetProcessInformation(&psn, &info);
        if (err)
            return err;
        if (EqualString(actual, target, false, true)) {
            *present = true;
            return noErr;
        }
    }
    return paramErr;
}

typedef struct {
    int16_t volume;
    int32_t id, data, resources;
    uint32_t modified;
} Stamp;

static OSErr file_present(const char *path, bool *present, Stamp *stamp) {
    Str255 name;
    str255(name, path);
    FSSpec file;
    OSErr err = FSMakeFSSpec(0, 0, name, &file);
    /* A missing file in a resolved parent is distinct from an offline disk. */
    if (err == fnfErr) {
        *present = false;
        return noErr;
    }
    if (err)
        return err;
    CInfoPBRec pb = {0};
    HFileInfo *f = &pb.hFileInfo;
    f->ioNamePtr = file.name;
    f->ioDirID = file.parID;
    f->ioVRefNum = file.vRefNum;
    err = PBGetCatInfoSync(&pb);
    if (err)
        return err;
    if (f->ioFlAttrib & 16)
        return paramErr; /* A directory is never a successful absent-file result. */
    *present = true;
    *stamp = (Stamp){file.vRefNum, f->ioDirID, f->ioFlLgLen, f->ioFlRLgLen, f->ioFlMdDat};
    return noErr;
}

void wait_for_item(Call *c, Output *out) {
    bool process = c->id == T_WaitProcess;
    unsigned state = c->n[process ? ProcessState : FileState];
    const char *target = c->s[process ? Name : Path];
    const char *want = process ? (state ? "exited" : "running")
                               : (state == 2 ? "stable" : state ? "absent" : "exists");
    uint32_t start = TickCount(), limit = (c->n[TimeoutMs] * 60 + 999) / 1000, elapsed = 0;
    uint32_t since = 0, dwell = (c->n[StableMs] * 60 + 999) / 1000;
    bool present = false, tracking = false, matched = false;
    Stamp current = {0}, last = {0};
    while (kit_live()) {
        OSErr err = process ? process_present(target, &present)
                            : file_present(target, &present, &current);
        if (err) {
            char message[100];
            snprintf(message, sizeof message, "Cannot inspect %s (Mac OS error %d)",
                     process ? "process list" : "file", err);
            error_result(out, message);
            return;
        }
        elapsed = (uint32_t)(TickCount() - start);
        if (state == 2) {
            if (!tracking || !present || last.volume != current.volume || last.id != current.id ||
                last.data != current.data || last.resources != current.resources ||
                last.modified != current.modified) {
                since = elapsed;
                last = current;
                tracking = present;
            }
            matched = tracking && elapsed - since >= dwell;
        } else
            matched = present != (state == 1);
        if (matched || elapsed >= limit)
            break;
        uint32_t next = limit - elapsed > 6 ? elapsed + 6 : limit;
        if (tracking && next > since + dwell)
            next = since + dwell;
        while (elapsed < next && kit_live()) {
            pump(next - elapsed);
            elapsed = (uint32_t)(TickCount() - start);
        }
    }
    if (!kit_live()) {
        out->failed = true;
        return;
    }
    char text[100];
    snprintf(text, sizeof text, "%s %s%s", process ? "Process" : "File",
             matched ? "" : "wait timed out waiting for ", want);
    text_result(out, text, strlen(text), !matched);
    print_json(out, ",\"structuredContent\":{\"matched\":%s,\"timedOut\":%s,\"elapsedMs\":%lu,"
               "\"state\":\"%s\",\"%s\":", matched ? "true" : "false", matched ? "false" : "true",
               (unsigned long)elapsed * 1000 / 60,
               process ? (present ? "running" : "exited") : !present ? "absent" :
               (matched && state == 2 ? "stable" : "exists"), process ? "name" : "path");
    quote_mac(out, target, strlen(target));
    if (!process && present)
        print_json(out, ",\"dataBytes\":%ld,\"resourceBytes\":%ld",
                   (long)current.data, (long)current.resources);
    puts_json(out, "}");
}
