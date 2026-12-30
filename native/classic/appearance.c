/* Finder stores an override on one file. Keep Sprout's BNDL and default
   resources untouched. Only write the six fixed-size slots made by Rez. */
#include "appearance.h"
#include <stddef.h>
#include <string.h>

enum { CustomID = -16455, CustomFlag = 0x0400 };
static const ResType members[] = {'icl8', 'ics8', 'icl4', 'ics4', 'ICN#', 'ics#'};
enum { MemberCount = sizeof members / sizeof *members };
static int16_t application;
static int selected;

/* Use the open application resource fork, even if the user moved the file.
   Never open a second resource map or identify the app by filename. */
static OSErr locate(FSSpec *file, FInfo *info) {
    FCBPBRec pb = {0};
    Str255 name;
    pb.ioRefNum = application;
    pb.ioNamePtr = name;
    OSErr err = PBGetFCBInfoSync(&pb);
    if (err)
        return err;
    if (name[0] > 63)
        return bdNamErr;
    file->vRefNum = pb.ioFCBVRefNum;
    file->parID = pb.ioFCBParID;
    memcpy(file->name, name, name[0] + 1);
    err = FSpGetFInfo(file, info);
    if (err)
        return err;
    return info->fdType == 'APPL' && info->fdCreator == 'McPk' && !(info->fdFlags & 0x8000)
               ? noErr : permErr;
}

static Handle slot(ResType kind) {
    SetResLoad(false);
    Handle h = Get1Resource(kind, CustomID);
    SetResLoad(true);
    return h;
}

static OSErr read_slot(Handle h, Ptr data, Size n) {
    if (!h || *h || GetResourceSizeOnDisk(h) != n ||
        (GetResAttrs(h) & (resProtected | resCompressed | resChanged)))
        return OutsideIcon;
    ReadPartialResource(h, 0, data, n);
    return ResError();
}

/* The small indexed drawing uniquely identifies each flavor. Check all
   sizes and depths again before writing, including for manually pasted icons. */
void init_appearance(void) {
    application = CurResFile();
    FSSpec file;
    FInfo info;
    if (locate(&file, &info) || !(info.fdFlags & CustomFlag))
        return;
    char pixels[256];
    if (read_slot(slot('ics8'), (Ptr)pixels, sizeof pixels))
        return;
    for (int i = 1; i < IconCount; ++i) {
        Handle h = Get1Resource('ics8', FirstIcon + i);
        if (h && *h && GetHandleSize(h) == sizeof pixels && !memcmp(pixels, *h, sizeof pixels)) {
            selected = i;
            return;
        }
    }
}

int current_icon(void) {
    return selected;
}

static OSErr transfer(int member, int index, Boolean write) {
    ResType kind = members[member];
    Handle dest = slot(kind);
    Handle src = Get1Resource(kind, FirstIcon + index);
    if (!src || !*src)
        return resNotFound;
    Size n = GetHandleSize(src);
    char check[1024];
    if (n <= 0 || n > (Size)sizeof check)
        return mapReadErr;
    SignedByte saved = HGetState(src);
    HLock(src);
    OSErr err = noErr;
    if (write) {
        if (!dest || *dest || GetResourceSizeOnDisk(dest) != n)
            err = OutsideIcon;
        else {
            WritePartialResource(dest, 0, *src, n);
            err = ResError();
        }
    }
    if (!err)
        err = read_slot(dest, (Ptr)check, n);
    if (!err && memcmp(check, *src, n))
        err = write ? writErr : OutsideIcon;
    HSetState(src, saved);
    return err;
}

static OSErr change_icon(int choice) {
    FSSpec file;
    FInfo info;
    OSErr err = locate(&file, &info);
    if (err)
        return err;
    HParamBlockRec pb = {0};
    GetVolParmsInfoBuffer volume = {0};
    pb.ioParam.ioVRefNum = file.vRefNum;
    pb.ioParam.ioBuffer = (Ptr)&volume;
    pb.ioParam.ioReqCount = sizeof volume;
    if (PBHGetVolParmsSync(&pb) ||
        pb.ioParam.ioActCount < (int32_t)offsetof(GetVolParmsInfoBuffer, vMVolumeGrade) ||
        volume.vMServerAdr || (GetResFileAttrs(application) & mapReadOnly))
        return permErr;
    memset(&pb, 0, sizeof pb);
    pb.volumeParam.ioVRefNum = file.vRefNum;
    if ((err = PBHGetVInfoSync(&pb)))
        return err;
    if (pb.volumeParam.ioVAtrb & 0x8080) /* Hardware or software volume lock */
        return vLckdErr;
    if (((info.fdFlags & CustomFlag) != 0) != (selected != 0) || slot('icns'))
        return OutsideIcon;
    for (int i = 0; i < MemberCount; ++i) {
        if ((err = transfer(i, selected, false)))
            return err;
    }
    int changed = 0;
    while (changed < MemberCount && !err)
        err = transfer(changed++, choice, true);
    if (!err) {
        if (choice)
            info.fdFlags |= CustomFlag;
        else
            info.fdFlags &= ~CustomFlag;
        err = FSpSetFInfo(&file, &info);
    }
    if (err) {
        /* Recover the prior suite if a write, readback or flag change fails. */
        while (changed) {
            if (transfer(--changed, selected, true))
                err = writErr;
        }
        return err;
    }
    selected = choice;
    return noErr;
}

OSErr apply_icon(int choice) {
    if (choice < 0 || choice >= IconCount)
        return paramErr;
    if (choice == selected)
        return noErr;
    int16_t saved = CurResFile();
    UseResFile(application);
    OSErr err = ResError();
    if (!err)
        err = change_icon(choice);
    UseResFile(saved);
    return err;
}
