#include "glue.h"
#include "sample_wait.h"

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
    FSSpec file;
    OSErr err = spec_for(path, &file);
    CInfoPBRec pb;
    if (!err)
        err = file_catalog(&file, &pb);
    if (err == dirNFErr) {
        /* A file used as a parent also produces dirNFErr. Walk back only
           until a real missing component is confirmed on the named volume. */
        char parent[256];
        strcpy(parent, path); /* validated full HFS path, at most 255 bytes */
        char *colon;
        while (err == dirNFErr && (colon = strrchr(parent, ':'))) {
            *colon = 0;
            if (!strchr(parent, ':'))
                break;
            OSErr ancestor = spec_for(parent, &file);
            if (!ancestor)
                break;
            err = ancestor;
        }
    }
    if (err == fnfErr) {
        *present = false;
        return noErr;
    }
    if (err)
        return err;
    HFileInfo *f = &pb.hFileInfo;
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
        uint32_t deadline = tracking && since + dwell < limit ? since + dwell : limit;
        wait_for_sample(start, elapsed, deadline, 6);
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
               "\"state\":\"%s\",\"%s\":", json_bool(matched), json_bool(!matched),
               (unsigned long)elapsed * 1000 / 60,
               process ? (present ? "running" : "exited") : !present ? "absent" :
               (matched && state == 2 ? "stable" : "exists"), process ? "name" : "path");
    quote_mac(out, target, strlen(target));
    if (!process && present)
        print_json(out, ",\"dataBytes\":%ld,\"resourceBytes\":%ld",
                   (long)current.data, (long)current.resources);
    puts_json(out, "}");
}
