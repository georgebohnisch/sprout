#include "bridge.h"
#ifdef CLASSIC_MCP
#include "workspace.h"
#include "extra.h"
#endif

enum { kMaxFile = 128 * 1024 * 1024 };
#ifdef CLASSIC_MCP
static uint8_t *const filebuf = tool_work.data;
#else
static uint8_t filebuf[kChunk];
#endif

#pragma pack(push, 2)
typedef struct {
    HVolumeParam volume;
    uint64_t total, free;
} ExtendedVolume;
#pragma pack(pop)
extern OSErr PBXGetVolInfoSync(ExtendedVolume *);

static void volumes(void) {
    for (int i = 1; i <= 128; i++) {
        ExtendedVolume pb = {0};
        HVolumeParam *v = &pb.volume;
        Str255 name;
        v->ioNamePtr = name;
        v->ioVolIndex = i;
        int err = PBXGetVolInfoSync(&pb);
        if (err == nsvErr)
            break;
        if (err) {
            fail("Enumerate disks", err);
            return;
        }
#ifdef CLASSIC_MCP
        /* Skip ejected local discs while keeping mounted AFP/foreign volumes
           (which also have ioVDrvInfo == 0, with ioVDRefNum < 0 and ioVFSID != 0). */
        if (!v->ioVDrvInfo && (v->ioVDRefNum > 0 || !v->ioVFSID))
            continue;
#endif
        append("%.*s:\t%lu KiB free of %lu KiB\r", name[0], name + 1, (unsigned long)(pb.free >> 10),
               (unsigned long)(pb.total >> 10));
    }
    finish_text();
}

OSErr file_catalog(FSSpec *spec, CInfoPBRec *pb) {
    memset(pb, 0, sizeof *pb);
    pb->hFileInfo.ioNamePtr = spec->name;
    pb->hFileInfo.ioVRefNum = spec->vRefNum;
    pb->hFileInfo.ioDirID = spec->parID;
    return PBGetCatInfoSync(pb);
}

static void folder(FSSpec *spec, int offset) {
    CInfoPBRec pb;
    int err = file_catalog(spec, &pb);
    if (err || !(pb.dirInfo.ioFlAttrib & 16)) {
        fail("Not a folder", err);
        return;
    }
    if (offset < 0 || offset >= 32767) {
        fail("Invalid folder offset", 0);
        return;
    }
    int32_t id = pb.dirInfo.ioDrDirID;
    for (int i = offset + 1; i <= 32767; i++) {
        HFileInfo *f = &pb.hFileInfo;
        Str255 name;
        memset(&pb, 0, sizeof pb);
        f->ioNamePtr = name;
        f->ioVRefNum = spec->vRefNum;
        f->ioDirID = id;
        f->ioFDirIndex = i;
        err = PBGetCatInfoSync(&pb);
        if (err == fnfErr)
            break;
        if (err) {
            fail("List folder", err);
            return;
        }
        if (i > offset + 128) {
            append("Next offset: %d", i - 1);
            break;
        }
        if (f->ioFlAttrib & 16)
            append("%.*s:\tfolder\r", name[0], name + 1);
        else
            append("%.*s\t%.4s/%.4s\t%ld + %ld bytes\r", name[0], name + 1,
                   (char *)&f->ioFlFndrInfo.fdType, (char *)&f->ioFlFndrInfo.fdCreator,
                   (long)f->ioFlLgLen, (long)f->ioFlRLgLen);
    }
    finish_text();
}

OSErr open_fork(FSSpec *spec, bool resource, int mode, int16_t *fd) {
    return resource ? FSpOpenRF(spec, mode, fd) : FSpOpenDF(spec, mode, fd);
}

static void read_text(FSSpec *spec, int32_t offset, int32_t length) {
    if (length < 1 || length > kChunk || offset < 0) {
        fail("Invalid text range", 0);
        return;
    }
    int16_t fd;
    int err = FSpOpenDF(spec, fsRdPerm, &fd);
    if (err) {
        fail("Open text", err);
        return;
    }
    err = SetFPos(fd, fsFromStart, offset);
    if (!err) {
        err = FSRead(fd, &length, filebuf);
        if (err == eofErr)
            err = noErr;
    }
    FSClose(fd);
    if (err)
        fail("Read text", err);
    else
        send_frame(kOK, filebuf, length);
}

#ifndef CLASSIC_MCP
static void download(FSSpec *spec) {
    CInfoPBRec pb;
    int err = file_catalog(spec, &pb);
    if (err || (pb.hFileInfo.ioFlAttrib & 16)) {
        fail("File required", err);
        return;
    }
    HFileInfo *f = &pb.hFileInfo;
    uint32_t header[5] = {f->ioFlFndrInfo.fdType, f->ioFlFndrInfo.fdCreator, f->ioFlLgLen,
                          f->ioFlRLgLen, f->ioFlFndrInfo.fdFlags};
    if (header[2] > kMaxFile || header[3] > kMaxFile - header[2]) {
        fail("File exceeds 128 MiB", 0);
        return;
    }
    if (!send_frame(kMore, header, sizeof header))
        return;
    for (int fork = 0; fork <= 1 && !err; fork++) {
        int32_t remaining = header[2 + fork];
        if (!remaining)
            continue;
        int16_t fd;
        err = open_fork(spec, fork, fsRdPerm, &fd);
        if (err)
            break;
        while (remaining && !err) {
            int32_t n = remaining < kChunk ? remaining : kChunk;
            err = FSRead(fd, &n, filebuf);
            if (!err && (!n || !send_frame(kMore, filebuf, n)))
                err = ioErr;
            remaining -= n;
        }
        FSClose(fd);
    }
    if (err)
        fail("Download file", err);
    else
        done();
}
#endif

/* Stage in the destination folder. On a failed transfer only our temporary
   file is removed. Never open the old file for writing. */
OSErr stage_file(FSSpec *dst, FSSpec *tmp, OSType type, OSType creator) {
    char buf[32];
    *tmp = *dst;
    for (int attempt = 0; attempt < 16; attempt++) {
        snprintf(buf, sizeof buf, "CMCP-%08lx-%d", (unsigned long)TickCount(), attempt);
        tmp->name[0] = strlen(buf);
        memcpy(tmp->name + 1, buf, tmp->name[0]);
        if (EqualString(dst->name, tmp->name, false, true))
            continue;
        int err = FSpCreate(tmp, creator, type, 0);
        if (err != dupFNErr)
            return err;
    }
    return dupFNErr;
}

#ifndef CLASSIC_MCP
static int copy_resources(FSSpec *src, FSSpec *dst, int32_t size) {
    if (size < 0 || size > kMaxFile)
        return paramErr;
    if (!size)
        return noErr;
    int16_t in, out;
    int err = FSpOpenRF(src, fsRdPerm, &in);
    if (err)
        return err;
    err = FSpOpenRF(dst, fsWrPerm, &out);
    if (!err) {
        while (!err && size) {
            int32_t n = size < kChunk ? size : kChunk;
            int32_t wanted = n;
            err = FSRead(in, &n, filebuf);
            if (!err && n != wanted)
                err = ioErr;
            if (!err)
                err = FSWrite(out, &n, filebuf);
            if (!err && n != wanted)
                err = dskFulErr;
            size -= n;
        }
        int e = FSClose(out);
        if (!err)
            err = e;
    }
    FSClose(in);
    return err;
}
#endif

static int receive_fork(FSSpec *spec, bool resource, int32_t left) {
    if (!left)
        return 0;
    int16_t fd;
    int err = open_fork(spec, resource, fsWrPerm, &fd);
    if (err)
        return err;
    while (left > 0 && !err) {
        void *data;
        int32_t n = receive_chunk(&data);
        if (n <= 0 || n > left) {
            err = ioErr;
            break;
        }
        int32_t actual = n;
        err = FSWrite(fd, &actual, data);
        if (actual != n && !err)
            err = dskFulErr;
        left -= actual;
    }
    int e = FSClose(fd);
    return err ? err : e;
}

static void upload(Request *r, FSSpec *dst, bool exists) {
    bool plain = !strcmp(r->op, "write");
    int32_t data = num(r, 3), resources = num(r, 4), flags = num(r, 5);
    OSType type = num(r, 1), creator = num(r, 2);
    int expected = 7;
#ifdef CLASSIC_MCP
    FInfo prior = {0};
    const HFileInfo *original = NULL;
    if (plain && r->count == 8 && r->len[7] == sizeof(HFileInfo)) {
        expected = 8;
        original = (const HFileInfo *)r->arg[7];
        if (!exists) {
            fail("File disappeared before edit", fnfErr);
            return;
        }
    }
#endif
    if (r->count != expected || data < 0 || resources < 0 || data > kMaxFile || resources > kMaxFile - data ||
        (plain && resources)) {
        fail("Invalid fork sizes", 0);
        return;
    }
    int32_t oldResources = 0;
    if (exists) {
        if (num(r, 6) != 1) {
            fail("Destination exists. Set overwrite explicitly to replace it", dupFNErr);
            return;
        }
        CInfoPBRec pb;
        int e = file_catalog(dst, &pb);
        if (e || (pb.hFileInfo.ioFlAttrib & 16)) {
            fail("File required", e);
            return;
        }
#ifdef CLASSIC_MCP
        prior = pb.hFileInfo.ioFlFndrInfo;
        if (!plain && (prior.fdFlags & 0x8000)) {
            fail("Cannot overwrite an alias", paramErr);
            return;
        }
#endif
        if (plain) {
            type = pb.hFileInfo.ioFlFndrInfo.fdType;
            creator = pb.hFileInfo.ioFlFndrInfo.fdCreator;
            oldResources = pb.hFileInfo.ioFlRLgLen;
        }
    }
    FSSpec tmp;
    int err = stage_file(dst, &tmp, type, creator);
    if (err) {
        fail("Create staging file", err);
        return;
    }
    if (!send_frame(kReady, NULL, 0))
        err = ioErr;
    if (!err)
        err = receive_fork(&tmp, false, data);
    if (!err)
        err = receive_fork(&tmp, true, resources);
    if (!err && oldResources) {
#ifdef CLASSIC_MCP
        /* All edit text has reached the staged data fork. The same bytes
           may now be used to copy the existing resource fork. */
        err = oldResources > kMaxFile ? paramErr : copy_fork(dst, &tmp, true, oldResources);
#else
        err = copy_resources(dst, &tmp, oldResources);
#endif
    }
    if (!err && !plain) {
        FInfo info;
        err = FSpGetFInfo(&tmp, &info);
        if (!err) {
            info.fdFlags = flags & 0x2C00; /* bundle, custom icon, stationery */
            err = FSpSetFInfo(&tmp, &info);
        }
    }
#ifdef CLASSIC_MCP
    if (!err && original) {
        CInfoPBRec now;
        err = file_catalog(dst, &now);
        HFileInfo *f = &now.hFileInfo;
        if (!err && (!kit_live() || (f->ioFlAttrib & 17) ||
                     f->ioVRefNum != original->ioVRefNum || f->ioDirID != original->ioDirID ||
                     f->ioFlLgLen != original->ioFlLgLen || f->ioFlRLgLen != original->ioFlRLgLen ||
                     f->ioFlMdDat != original->ioFlMdDat ||
                     memcmp(&f->ioFlFndrInfo, &original->ioFlFndrInfo, sizeof(FInfo))))
            err = userCanceledErr;
    }
    if (!err && !kit_live())
        err = userCanceledErr;
#endif
    if (!err)
        err = exists ? FSpExchangeFiles(dst, &tmp) : FSpRename(&tmp, dst->name);
#ifdef CLASSIC_MCP
    /* Exchange replaces both forks but preserves the destination's catalog
       identity. Apply only the upload's supported Finder fields. Keep the
       original forks until the catalog change has been read back. */
    if (!err && exists && !plain) {
        FInfo info = prior;
        info.fdType = type;
        info.fdCreator = creator;
        info.fdFlags = (prior.fdFlags & ~0x2C00) | (flags & 0x2C00);
        err = FSpSetFInfo(dst, &info);
        if (!err)
            err = FSpGetFInfo(dst, &info);
        if (!err && (info.fdType != type || info.fdCreator != creator ||
                     ((info.fdFlags ^ flags) & 0x2C00)))
            err = ioErr;
        if (err) {
            int rollback = FSpExchangeFiles(dst, &tmp);
            if (rollback) {
                char message[96];
                snprintf(message, sizeof message, "Finder info failed. Original forks remain in %.*s",
                         (int)tmp.name[0], (char *)tmp.name + 1);
                fail(message, rollback);
                return;
            }
            rollback = FSpSetFInfo(dst, &prior);
            if (rollback) {
                fail("Original forks restored. Check Finder info and staging file", rollback);
                return;
            }
        }
    }
#endif
    if (err || exists) {
        int cleanup = FSpDelete(&tmp);
        if (!err && cleanup) {
            fail("Saved, but staging file remains", cleanup);
            return;
        }
    }
    if (err)
        fail("Save file", err);
#ifdef CLASSIC_MCP
    else if ((err = FlushVol(NULL, dst->vRefNum)))
        fail("File saved but disk flush failed. Check before retrying", err);
#endif
    else
        done();
}

void file_command(Request *r) {
    if (!strcmp(r->op, "volumes")) {
        volumes();
        return;
    }
    Str255 path;
    if (!string_arg(r, 0, path) || !path[0] || path[1] == ':' || !memchr(path + 1, ':', path[0])) {
        fail("Full HFS path required", 0);
        return;
    }
    FSSpec spec;
    int err = FSMakeFSSpec(0, 0, path, &spec);
    if (err && err != fnfErr) {
        fail("Resolve path", err);
        return;
    }
    if (!strcmp(r->op, "mkdir")) {
        int32_t id;
        err = err ? FSpDirCreate(&spec, 0, &id) : dupFNErr;
        if (err)
            fail("Create folder", err);
#ifdef CLASSIC_MCP
        else if ((err = FlushVol(NULL, spec.vRefNum)))
            fail("Folder created but disk flush failed", err);
#endif
        else
            done();
    } else if (!strcmp(r->op, "write") || !strcmp(r->op, "upload"))
        upload(r, &spec, !err);
    else if (err)
        fail("File not found", err);
    else if (!strcmp(r->op, "folder"))
        folder(&spec, num(r, 1));
    else if (!strcmp(r->op, "read"))
        read_text(&spec, num(r, 1), num(r, 2));
#ifndef CLASSIC_MCP
    else if (!strcmp(r->op, "download"))
        download(&spec);
#endif
    else
        fail("Unknown command", 0);
}
