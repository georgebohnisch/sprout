/* Inspect only the requested application. Never launch it to obtain
   terminology or search unrelated files on the Resource Manager chain. */
#include "bridge.h"
#include "terminology.h"

static OSErr application(Call *call, FSSpec *file) {
    Str255 name;
    const char *value = call->s[call->present[Path] ? Path : App];
    name[0] = strlen(value);
    memcpy(name + 1, value, name[0]);
    if (call->present[Path])
        return FSMakeFSSpec(0, 0, name, file);
    ProcessSerialNumber psn = {0, 0};
    Str255 actual;
    ProcessInfoRec info = {0};
    info.processInfoLength = sizeof info;
    info.processName = actual;
    info.processAppSpec = file;
    while (!GetNextProcess(&psn))
        if (!GetProcessInformation(&psn, &info) && EqualString(name, actual, false, true))
            return noErr;
    return procNotFound;
}

static void problem(Output *out, const char *reason, OSErr err) {
    char text[160];
    snprintf(text, sizeof text, "%s (Mac OS error %d)", reason, (int)err);
    error_result(out, text);
}

static bool read_dynamic_flag(int16_t ref) {
    UseResFile(ref);
    SetResLoad(false);
    Handle scsz = Get1Resource('scsz', 0);
    if (!scsz)
        scsz = Get1IndResource('scsz', 1);
    SetResLoad(true);
    bool dynamic = false;
    if (scsz && !(GetResAttrs(scsz) & resCompressed)) {
        Size size = GetResourceSizeOnDisk(scsz);
        if (!ResError() && size >= 2) {
            uint8_t buf[2];
            ReadPartialResource(scsz, 0, (Ptr)buf, 2);
            if (!ResError()) {
                uint16_t flags = ((uint16_t)buf[0] << 8) | buf[1];
                dynamic = (flags & 0x8000u) != 0;
            }
        }
    }
    return dynamic;
}

void script_dictionary(Call *call, Output *out) {
    FSSpec file;
    FInfo info;
    OSErr err = application(call, &file);
    if (!err)
        err = FSpGetFInfo(&file, &info);
    if (err) {
        problem(out, err == procNotFound ? "Application is not running" :
                     "Could not locate the application", err);
        return;
    }
    if (info.fdType != 'APPL' && info.fdType != 'FNDR' && info.fdType != 'osax') {
        error_result(out, "Select an application or scripting addition to read its AppleScript dictionary.");
        return;
    }
    int16_t saved = CurResFile();
    Handle top = LMGetTopMapHndl();
    SetResLoad(false);
    int16_t ref = FSpOpenResFile(&file, fsRdPerm);
    bool opened = ref != -1 && LMGetTopMapHndl() != top;
    Handle h = NULL;
    if (ref != -1) {
        UseResFile(ref);
        h = Get1Resource('aete', 0);
        if (!h)
            h = Get1IndResource('aete', 1);
    }
    err = ResError();
    SetResLoad(true);
    Size size = 0;
    SignedByte state = 0;
    bool locked = false;
    bool dynamic = false;
    if (h) {
        size = GetResourceSizeOnDisk(h);
        err = ResError();
        if (!err && size > 0 && size <= MaxTerminology) {
            LoadResource(h);
            err = ResError();
            if (!err && *h) {
                state = HGetState(h);
                HLock(h);
                locked = true;
                size = GetHandleSize(h);
            }
        }
    }
    if (ref != -1)
        dynamic = read_dynamic_flag(ref);
    UseResFile(saved);
    if (!h && (!err || err == resNotFound || err == resFNotFound || err == eofErr))
        error_result(out, dynamic
            ? "No static AppleScript dictionary (aete) in this application. Dynamic terminology (scsz 0x8000) may add terms at runtime."
            : "No static AppleScript dictionary (aete) in this application.");
    else if (err)
        problem(out, "Could not read the AppleScript dictionary", err);
    else if (!h || !*h || size <= 0 || size > MaxTerminology)
        error_result(out, "The AppleScript dictionary is empty, unavailable or exceeds 256 KiB.");
    else
        terminology((const uint8_t *)*h, size, call->n[Offset], call->n[Limit], dynamic, out);
    if (locked)
        HSetState(h, state);
    if (opened && ref != LMGetSysMap())
        CloseResFile(ref);
    UseResFile(saved);
}
