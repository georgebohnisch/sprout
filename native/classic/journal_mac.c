#include "journal.h"
#include <Multiverse.h>
#include <stdio.h>
#include <string.h>

static int16_t disk;
static int32_t folder;
int log_flush(void) {
    return disk ? FlushVol(NULL, disk) : 0;
}
static int local_folder(void) {
    int err = FindFolder(-32768, kPreferencesFolderType, true, &disk, &folder);
    if (err)
        return err;
    HParamBlockRec pb = {0};
    GetVolParmsInfoBuffer v = {0};
    pb.ioParam.ioVRefNum = disk;
    pb.ioParam.ioBuffer = (Ptr)&v;
    pb.ioParam.ioReqCount = sizeof v;
    err = PBHGetVolParmsSync(&pb);
    if (err)
        return err;
    if (pb.ioParam.ioActCount <
            (int32_t)(offsetof(GetVolParmsInfoBuffer, vMServerAdr) + sizeof(v.vMServerAdr)) ||
        v.vMServerAdr)
        return -54;
    return 0;
}
int log_read_at(LogFile fd, uint32_t offset, void *data, uint32_t n) {
    int32_t count = n;
    int e = SetFPos(fd, fsFromStart, offset);
    if (!e)
        e = FSRead(fd, &count, data);
    return e ? e : count == (int32_t)n ? 0 : -39;
}
int log_write_at(LogFile fd, uint32_t offset, const void *data, uint32_t n) {
    int32_t count = n;
    int e = SetFPos(fd, fsFromStart, offset);
    if (!e)
        e = FSWrite(fd, &count, (void *)data);
    return e ? e : count == (int32_t)n ? 0 : -34;
}
int log_trim(LogFile fd, uint32_t length) {
    return SetEOF(fd, length);
}
int log_close_file(LogFile fd) {
    return FSClose(fd);
}

int log_open_file(LogFile *fd, uint32_t file, bool create, uint32_t *size) {
    *fd = -1;
    int err = 0;
    if (!file && (err = local_folder()))
        return err;
    char title[32];
    if (file)
        snprintf(title, sizeof title, "MCP TLS Bodies %lu", (unsigned long)file);
    else
        strcpy(title, "MCP TLS Log Index");
    Str31 name;
    name[0] = strlen(title);
    memcpy(name + 1, title, name[0]);
    FSSpec spec;
    err = FSMakeFSSpec(disk, folder, name, &spec);
    bool fresh = err == fnfErr && create;
    OSType type = file ? 'PMLD' : 'PMLI';
    if (fresh)
        err = FSpCreate(&spec, 'McPk', type, 0);
    if (err)
        return err;
    FInfo info;
    if ((err = FSpGetFInfo(&spec, &info)))
        return err;
    if (info.fdType != type || info.fdCreator != 'McPk' || (info.fdFlags & 0x8000))
        return -54;
    if (fresh) {
        info.fdFlags |= 0x4000; /* Invisible in Finder and inside local Preferences. */
        if ((err = FSpSetFInfo(&spec, &info)))
            return err;
    }
    int16_t ref;
    if ((err = FSpOpenDF(&spec, fsRdWrPerm, &ref)))
        return err;
    uint32_t header[2] = {'PML1', file}, check[2];
    if (fresh)
        err = log_write_at(ref, 0, header, sizeof header);
    int32_t bytes = 0;
    if (!err)
        err = GetEOF(ref, &bytes);
    if (!err)
        err = log_read_at(ref, 0, check, sizeof check);
    if (!err && (bytes < 8 || memcmp(header, check, sizeof header)))
        err = -39;
    if (err) {
        FSClose(ref);
        if (fresh)
            FSpDelete(&spec);
        return err;
    }
    *fd = ref;
    *size = bytes;
    return 0;
}
