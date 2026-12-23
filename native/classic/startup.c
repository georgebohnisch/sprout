/* Finder launches this application normally. No command line, credentials or
   consent state are stored in Startup Items. Never follow a name to delete. */
#include "startup.h"
#include <stdio.h>
#include <string.h>

enum {
    SystemDisk = -32768,
    Folder = 0x10,
    AliasFlag = 0x8000,
    NoUI = 2,
    QuickSearch = 0x100,
    MaxEntries = 512,
    MaxAliasFork = 32768,
    OwnerID = 128
};
static const unsigned char standardName[] = "\023Classic MCP Startup";

typedef struct {
    uint32_t format;
    int32_t aliasID, applicationID;
    uint32_t created;
} Owner;

typedef struct {
    int16_t volume;
    int32_t folder, appID, aliasID;
    FSSpec app, item;
    bool on;
} State;
static OSErr catalog(FSSpec *file, CInfoPBRec *pb) {
    memset(pb, 0, sizeof *pb);
    pb->hFileInfo.ioVRefNum = file->vRefNum;
    pb->hFileInfo.ioDirID = file->parID;
    pb->hFileInfo.ioNamePtr = file->name;
    return PBGetCatInfoSync(pb);
}
static OSErr application(State *s) {
    ProcessSerialNumber psn;
    ProcessInfoRec app = {0};
    Str255 name;
    app.processInfoLength = sizeof app;
    app.processName = name;
    app.processAppSpec = &s->app;
    OSErr err = GetCurrentProcess(&psn);
    if (!err)
        err = GetProcessInformation(&psn, &app);
    if (err)
        return err;
    CInfoPBRec pb;
    if ((err = catalog(&s->app, &pb)))
        return err;
    HFileInfo *file = &pb.hFileInfo;
    FInfo *finder = &file->ioFlFndrInfo;
    if ((file->ioFlAttrib & Folder) || finder->fdType != 'APPL' || finder->fdCreator != 'McPk' ||
        (finder->fdFlags & AliasFlag))
        return StartupUnsafe;
    s->appID = file->ioDirID;
    return noErr;
}
static bool our_app(State *s, FSSpec *target) {
    CInfoPBRec pb;
    return target->vRefNum == s->app.vRefNum && !catalog(target, &pb) &&
           !(pb.hFileInfo.ioFlAttrib & Folder) && pb.hFileInfo.ioDirID == s->appID &&
           pb.hFileInfo.ioFlFndrInfo.fdType == 'APPL' && pb.hFileInfo.ioFlFndrInfo.fdCreator == 'McPk';
}
static OSErr close_resources(int16_t ref, int16_t saved, OSErr err) {
    CloseResFile(ref);
    OSErr closeErr = ResError();
    UseResFile(saved);
    if (!err)
        err = closeErr;
    return err ? err : ResError();
}

/* Check both the actual target and ownership. The catalog ID pins the
   alias itself, so a Finder copy is never treated as ours to remove.
   No volume mounting, UI, deep searches or writes to inspected resources. */
static OSErr verify(State *s, FSSpec *item, HFileInfo *f) {
    if ((f->ioFlAttrib & Folder) || f->ioFlLgLen || f->ioFlRLgLen <= 0 ||
        f->ioFlRLgLen > MaxAliasFork || f->ioFlFndrInfo.fdType != 'adrp' ||
        f->ioFlFndrInfo.fdCreator != 'McPk' || !(f->ioFlFndrInfo.fdFlags & AliasFlag))
        return StartupConflict;
    int16_t saved = CurResFile(), ref = FSpOpenResFile(item, fsRdPerm);
    if (ref < 0)
        return StartupConflict;
    Handle tag = Get1Resource('McPk', OwnerID);
    Owner stamp = {0};
    if (tag && *tag && GetHandleSize(tag) == sizeof stamp)
        memcpy(&stamp, *tag, sizeof stamp);
    bool marked = stamp.format == 'PM01' && stamp.aliasID == f->ioDirID &&
                  stamp.applicationID == s->appID && stamp.created == f->ioFlCrDat;
    Handle record = Get1Resource('alis', 0);
    OSErr err = StartupConflict;
    if (record && *record && GetHandleSize(record) >= 150 && GetHandleSize(record) <= MaxAliasFork) {
        int16_t count = 2;
        Boolean changed = false;
        FSSpec hits[2];
        if (!MatchAlias(NULL, NoUI | QuickSearch, record, &count, hits, &changed, NULL, NULL) &&
            count == 1 && our_app(s, &hits[0]))
            err = marked ? noErr : StartupManual;
    }
    return close_resources(ref, saved, err);
}

static OSErr inspect(State *s, bool create) {
    memset(s, 0, sizeof *s);
    OSErr err = application(s);
    if (err)
        return err;
    err = FindFolder(SystemDisk, kStartupFolderType, create, &s->volume, &s->folder);
    if (err == fnfErr && !create)
        return noErr;
    if (err)
        return err;
    /* Don't offer to arrange mounting a server during boot. */
    if (s->app.vRefNum != s->volume) {
        HParamBlockRec pb = {0};
        GetVolParmsInfoBuffer volume = {0};
        pb.ioParam.ioVRefNum = s->app.vRefNum;
        pb.ioParam.ioBuffer = (Ptr)&volume;
        pb.ioParam.ioReqCount = sizeof volume;
        if (PBHGetVolParmsSync(&pb) || pb.ioParam.ioActCount < 14 || volume.vMServerAdr)
            return StartupUnsafe;
    }
    if (s->app.vRefNum == s->volume && s->app.parID == s->folder) {
        s->on = true;
        return StartupManual;
    }
    for (int i = 1; i <= MaxEntries + 1; i++) {
        CInfoPBRec pb = {0};
        HFileInfo *f = &pb.hFileInfo;
        Str255 name;
        f->ioVRefNum = s->volume;
        f->ioDirID = s->folder;
        f->ioNamePtr = name;
        f->ioFDirIndex = i;
        err = PBGetCatInfoSync(&pb);
        if (err == fnfErr)
            return noErr;
        if (err)
            return err;
        if (i > MaxEntries)
            return StartupTooMany;
        bool reserved = EqualString(name, standardName, false, true);
        if (!reserved && ((f->ioFlAttrib & Folder) || f->ioFlFndrInfo.fdCreator != 'McPk' ||
                          f->ioFlFndrInfo.fdType != 'adrp' || !(f->ioFlFndrInfo.fdFlags & AliasFlag)))
            continue;
        FSSpec file = {s->volume, s->folder, {0}};
        if (name[0] > 63)
            return StartupConflict;
        memcpy(file.name, name, name[0] + 1);
        err = verify(s, &file, f);
        if (err == StartupManual || s->on) {
            s->on = true;
            return StartupManual;
        }
        if (err)
            return err;
        s->on = true;
        s->aliasID = f->ioDirID;
        s->item = file;
    }
    return StartupTooMany;
}

static OSErr write_resource(Handle handle, ResType type, int16_t id) {
    AddResource(handle, type, id, (Byte *)"\0");
    OSErr err = ResError();
    if (err) {
        DisposeHandle(handle);
        return err;
    }
    WriteResource(handle);
    return ResError();
}
static OSErr write_alias(State *s, FSSpec *item, Owner owner) {
    int16_t saved = CurResFile();
    FSpCreateResFile(item, 'McPk', 'adrp', 0);
    OSErr err = ResError();
    if (err)
        return err;
    int16_t ref = FSpOpenResFile(item, fsRdWrPerm);
    if (ref < 0)
        return ResError() ? ResError() : ioErr;
    AliasHandle record = NULL;
    err = NewAlias(NULL, &s->app, &record);
    if (!err)
        err = write_resource(record, 'alis', 0);
    Handle tag = NULL;
    if (!err)
        err = PtrToHand(&owner, &tag, sizeof owner);
    if (!err)
        err = write_resource(tag, 'McPk', OwnerID);
    if (!err) {
        UpdateResFile(ref);
        err = ResError();
    }
    err = close_resources(ref, saved, err);
    FInfo finder;
    if (!err)
        err = FSpGetFInfo(item, &finder);
    if (!err) {
        finder.fdFlags |= AliasFlag;
        err = FSpSetFInfo(item, &finder);
    }
    return err;
}
static OSErr install(State *s) {
    /* Reserve a new, uniquely named file outside Startup Items. Publish
       only a fully written, independently resolved Finder alias. */
    FSSpec temp = {0};
    OSErr err = FindFolder(s->volume, kTemporaryFolderType, true, &temp.vRefNum, &temp.parID);
    if (err)
        return err;
    if (temp.vRefNum != s->volume)
        return StartupUnsafe;
    err = dupFNErr;
    for (int i = 0; i < 8 && err == dupFNErr; i++) {
        char leaf[32];
        temp.name[0] = snprintf(leaf, sizeof leaf, "ClassicMCP-%08lx-%d", (unsigned long)TickCount(), i);
        memcpy(temp.name + 1, leaf, temp.name[0]);
        err = FSpCreate(&temp, 'McPk', 'adrp', 0);
    }
    if (err)
        return err;
    CInfoPBRec pb;
    if ((err = catalog(&temp, &pb)))
        return err;
    HFileInfo *f = &pb.hFileInfo;
    Owner stamp = {'PM01', f->ioDirID, s->appID, f->ioFlCrDat};
    err = write_alias(s, &temp, stamp);
    if (!err)
        err = catalog(&temp, &pb);
    if (!err && f->ioDirID != stamp.aliasID)
        err = StartupChanged;
    if (!err)
        err = verify(s, &temp, f);
    if (!err)
        err = FSpRename(&temp, standardName);
    if (!err) {
        memcpy(temp.name, standardName, sizeof standardName);
        CMovePBRec move = {0};
        move.ioVRefNum = s->volume;
        move.ioNamePtr = temp.name;
        move.ioDirID = temp.parID;
        move.ioNewDirID = s->folder;
        if (catalog(&temp, &pb) || f->ioDirID != stamp.aliasID)
            err = StartupChanged;
        else
            err = PBCatMoveSync(&move);
    }
    if (err && !catalog(&temp, &pb) && f->ioDirID == stamp.aliasID && !(f->ioFlAttrib & Folder))
        FSpDelete(&temp);
    return err;
}
static OSErr remove_managed(State *s) {
    CInfoPBRec pb;
    HFileInfo *f = &pb.hFileInfo;
    if (s->item.parID != s->folder || s->item.vRefNum != s->volume || catalog(&s->item, &pb) ||
        f->ioDirID != s->aliasID || verify(s, &s->item, f) || catalog(&s->item, &pb) ||
        f->ioDirID != s->aliasID || (f->ioFlAttrib & Folder) || f->ioFlFndrInfo.fdType != 'adrp' ||
        !(f->ioFlFndrInfo.fdFlags & AliasFlag))
        return StartupChanged;
    return FSpDelete(&s->item);
}
StartupSetting startup_setting(int operation) {
    State s;
    OSErr err = inspect(&s, operation == 1);
    if (!err && operation >= 0 && operation != (int)s.on) {
        err = operation ? install(&s) : remove_managed(&s);
        if (!err)
            err = FlushVol(NULL, s.volume);
        OSErr check = inspect(&s, false);
        if (!err)
            err = check;
        if (!err && (int)s.on != operation)
            err = StartupChanged;
    }
    return (StartupSetting){s.on, err};
}
