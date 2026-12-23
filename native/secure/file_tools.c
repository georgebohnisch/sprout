#include "extra.h"

enum { Entries = 512, Results = 64, FolderFlag = 16, PathBytes = 256, BlockSize = 16384 };
typedef struct {
    char path[PathBytes];
    FInfo finder;
    int32_t data, resources;
} Hit;
static union {
    Hit hits[Results];
    struct {
        uint8_t block[BlockSize], check[BlockSize];
    } copy;
} work;
static struct {
    int scanned, found;
    bool truncated;
    uint32_t start;
} scan;
static void os_error(Output *o, const char *reason, int err) {
    char text[128];
    snprintf(text, sizeof text, "%s (Mac OS error %d)", reason, err);
    error_result(o, text);
}
static OSErr spec_for(const char *path, FSSpec *file) {
    Str255 name;
    name[0] = strlen(path);
    memcpy(name + 1, path, name[0]);
    return FSMakeFSSpec(0, 0, name, file);
}
static OSErr info(FSSpec *file, CInfoPBRec *pb) {
    memset(pb, 0, sizeof *pb);
    pb->hFileInfo.ioNamePtr = file->name;
    pb->hFileInfo.ioVRefNum = file->vRefNum;
    pb->hFileInfo.ioDirID = file->parID;
    return PBGetCatInfoSync(pb);
}
static bool same_file(FSSpec *file, int32_t id) {
    CInfoPBRec pb;
    return !info(file, &pb) && !(pb.hFileInfo.ioFlAttrib & FolderFlag) && pb.hFileInfo.ioDirID == id;
}
static char fold(char c) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}
static bool equal(const char *s, const char *t) {
    while (*s && *t && fold(*s) == fold(*t)) {
        s++;
        t++;
    }
    return !*s && !*t;
}
/* Single remembered star, no recursion or regular expression engine.
   Original spelling and every non-ASCII Mac Roman byte are preserved. */
static bool glob(const char *p, const char *s) {
    const char *star = NULL, *restart = NULL;
    while (*s) {
        if (*p == '*') {
            star = ++p;
            restart = s;
        } else if (*p == '?' || fold(*p) == fold(*s)) {
            p++;
            s++;
        } else if (star) {
            p = star;
            s = ++restart;
        } else
            return false;
    }
    while (*p == '*')
        ++p;
    return !*p;
}
static bool match(Call *c, const char *name, const FInfo *finder) {
    char **s = c->s;
    const char *dot = strrchr(name, '.');
    if (s[Name] && !equal(s[Name], name))
        return false;
    if (s[NamePattern] && !glob(s[NamePattern], name))
        return false;
    if (s[Extension] && (!dot || !equal(s[Extension], dot + 1)))
        return false;
    if (c->present[FileType] && memcmp(&finder->fdType, s[FileType], 4))
        return false;
    if (c->present[Creator] && memcmp(&finder->fdCreator, s[Creator], 4))
        return false;
    return true;
}
static OSErr search(Call *c, int16_t volume, int32_t directory, char *path, size_t pos, int depth) {
    for (int index = 1; !scan.truncated; index++) {
        if (scan.scanned >= Entries || (uint32_t)(TickCount() - scan.start) >= 180) {
            scan.truncated = true;
            break;
        }
        if (!(scan.scanned & 7))
            pump(0);
        if (!kit_live())
            return userCanceledErr;
        CInfoPBRec pb = {0};
        HFileInfo *f = &pb.hFileInfo;
        Str255 name;
        f->ioNamePtr = name;
        f->ioVRefNum = volume;
        f->ioDirID = directory;
        f->ioFDirIndex = index;
        OSErr err = PBGetCatInfoSync(&pb);
        if (err == fnfErr)
            break;
        if (err)
            return err;
        scan.scanned++;
        if (!name[0] || name[0] > 31 || pos + name[0] + 2 > PathBytes || memchr(name + 1, 0, name[0])) {
            scan.truncated = true;
            break;
        }
        char *leaf = path + pos;
        memcpy(leaf, name + 1, name[0]);
        leaf[name[0]] = 0;
        if (equal(leaf, "Classic Key") || equal(leaf, "host.key") || equal(leaf, "Pairing Code.txt") ||
            equal(leaf, "Run Keys") || equal(leaf, "MCP Identity") || glob("MCP TLS *", leaf))
            continue;
        if (f->ioFlAttrib & FolderFlag) {
            if (depth > 0) {
                size_t end = pos + name[0];
                path[end++] = ':';
                path[end] = 0;
                err = search(c, volume, pb.dirInfo.ioDrDirID, path, end, depth - 1);
                if (err)
                    return err;
            }
        } else if (match(c, leaf, &f->ioFlFndrInfo)) {
            if (scan.found >= (int)c->n[Limit]) {
                scan.truncated = true;
                break;
            }
            Hit *h = work.hits + scan.found++;
            strcpy(h->path, path);
            h->finder = f->ioFlFndrInfo;
            h->data = f->ioFlLgLen;
            h->resources = f->ioFlRLgLen;
        }
    }
    return noErr;
}
static void find_files(Call *c, Output *o) {
    FSSpec root;
    CInfoPBRec pb;
    char path[PathBytes];
    strcpy(path, c->s[Path]);
    size_t n = strlen(path);
    if (n >= PathBytes - 1) {
        error_result(o, "Scope path too long");
        return;
    }
    OSErr err = spec_for(path, &root);
    if (!err)
        err = info(&root, &pb);
    if (err) {
        os_error(o, "Cannot open search scope", err);
        return;
    }
    if (!(pb.dirInfo.ioFlAttrib & FolderFlag)) {
        error_result(o, "A search folder is required");
        return;
    }
    if (path[n - 1] != ':')
        path[n++] = ':';
    path[n] = 0;
    memset(&scan, 0, sizeof scan);
    scan.start = TickCount();
    err = search(c, root.vRefNum, pb.dirInfo.ioDrDirID, path, n, c->n[Depth]);
    if (err) {
        os_error(o, "Cannot enumerate search scope", err);
        return;
    }
    print_json(o,
               "\"content\":[{\"type\":\"text\",\"text\":\"%d matching files%s\"}],"
               "\"structuredContent\":{\"scanned\":%d,\"truncated\":%s,\"files\":[",
               scan.found, scan.truncated ? " (partial)" : "", scan.scanned,
               scan.truncated ? "true" : "false");
    for (int i = 0; i < scan.found && !o->failed; i++) {
        Hit *h = work.hits + i;
        if (i)
            puts_json(o, ",");
        puts_json(o, "{\"path\":");
        quote_mac(o, h->path, strlen(h->path));
        puts_json(o, ",\"file_type\":");
        quote_mac(o, &h->finder.fdType, 4);
        puts_json(o, ",\"creator\":");
        quote_mac(o, &h->finder.fdCreator, 4);
        print_json(o, ",\"finderFlags\":%u,\"dataBytes\":%ld,\"resourceBytes\":%ld}",
                   (unsigned)h->finder.fdFlags, (long)h->data, (long)h->resources);
    }
    puts_json(o, "]}");
}
static OSErr fork_open(FSSpec *f, bool rf, int permission, int16_t *fd) {
    return rf ? FSpOpenRF(f, permission, fd) : FSpOpenDF(f, permission, fd);
}
/* Copy and verify one fork with fixed storage. Check actual read and write
   counts as well as OS errors, including the final close. */
static OSErr fork_pass(FSSpec *src, FSSpec *stage, bool rf, int32_t length, bool verify) {
    if (!length)
        return noErr;
    int16_t in, out;
    OSErr err = fork_open(src, rf, fsRdPerm, &in);
    if (err)
        return err;
    err = fork_open(stage, rf, verify ? fsRdPerm : fsWrPerm, &out);
    if (!err) {
        int32_t size;
        err = GetEOF(in, &size);
        if (!err && size != length)
            err = ioErr;
        while (!err && length > 0) {
            pump(0);
            if (!kit_live()) {
                err = userCanceledErr;
                break;
            }
            int32_t n = length < BlockSize ? length : BlockSize, got = n;
            err = FSRead(in, &got, work.copy.block);
            if (!err && got != n)
                err = ioErr;
            if (err)
                break;
            if (verify) {
                err = FSRead(out, &got, work.copy.check);
                if (!err && (got != n || memcmp(work.copy.block, work.copy.check, n)))
                    err = ioErr;
            } else {
                err = FSWrite(out, &got, work.copy.block);
                if (!err && got != n)
                    err = dskFulErr;
            }
            length -= n;
        }
        OSErr closed = FSClose(out);
        if (!err)
            err = closed;
    }
    OSErr closed = FSClose(in);
    return err ? err : closed;
}
static bool still_source(FSSpec *src, const HFileInfo *initial) {
    CInfoPBRec now;
    if (info(src, &now))
        return false;
    HFileInfo *f = &now.hFileInfo;
    return !(f->ioFlAttrib & FolderFlag) && f->ioDirID == initial->ioDirID &&
           f->ioFlMdDat == initial->ioFlMdDat && f->ioFlLgLen == initial->ioFlLgLen &&
           f->ioFlRLgLen == initial->ioFlRLgLen &&
           !memcmp(&f->ioFlFndrInfo, &initial->ioFlFndrInfo, sizeof(FInfo));
}
static void copy_file(Output *o, FSSpec *src, FSSpec *dst, HFileInfo *f) {
    if (f->ioFlLgLen < 0 || f->ioFlRLgLen < 0 || f->ioFlRLgLen > KitMaxFile ||
        f->ioFlLgLen > KitMaxFile - f->ioFlRLgLen) {
        error_result(o, "Combined forks exceed 128 MiB");
        return;
    }
    FSSpec stage = *dst;
    OSErr err = dupFNErr;
    for (int i = 0; err == dupFNErr && i < 16; i++) {
        char leaf[32];
        stage.name[0] =
            snprintf(leaf, sizeof leaf, "CMCP-copy-%08lx-%d", (unsigned long)TickCount(), i);
        memcpy(stage.name + 1, leaf, stage.name[0]);
        if (!EqualString(stage.name, dst->name, false, true))
            err = FSpCreate(&stage, f->ioFlFndrInfo.fdCreator, f->ioFlFndrInfo.fdType, 0);
    }
    if (err) {
        os_error(o, "Cannot create staging file", err);
        return;
    }
    CInfoPBRec tmp;
    err = info(&stage, &tmp);
    if (err) {
        os_error(o, "Cannot identify staging file. Inspect destination folder", err);
        return;
    }
    int32_t id = tmp.hFileInfo.ioDirID;
    for (int pass = 0; pass < 2 && !err; pass++) {
        for (int rf = 0; rf < 2 && !err; rf++) {
            if (!same_file(&stage, id) || !still_source(src, f))
                err = ioErr;
            else
                err = fork_pass(src, &stage, rf, rf ? f->ioFlRLgLen : f->ioFlLgLen, pass != 0);
        }
    }
    if (!err && (!kit_live() || !still_source(src, f)))
        err = ioErr;
    if (!err)
        err = info(&stage, &tmp);
    HFileInfo *t = &tmp.hFileInfo;
    if (!err && (t->ioDirID != id || t->ioFlLgLen != f->ioFlLgLen || t->ioFlRLgLen != f->ioFlRLgLen))
        err = ioErr;
    if (!err) {
        t->ioFlFndrInfo = f->ioFlFndrInfo;
        t->ioFlXFndrInfo = f->ioFlXFndrInfo;
        /* Finder comment IDs and put-away folder IDs are volume-local. */
        t->ioFlXFndrInfo.fdComment = 0;
        t->ioFlXFndrInfo.fdPutAway = 0;
        t->ioFlCrDat = f->ioFlCrDat;
        t->ioFlMdDat = f->ioFlMdDat;
        t->ioFlBkDat = f->ioFlBkDat;
        t->ioDirID = stage.parID;
        err = PBSetCatInfoSync(&tmp);
    }
    if (!err)
        err = info(&stage, &tmp);
    if (!err && (t->ioDirID != id || memcmp(&t->ioFlFndrInfo, &f->ioFlFndrInfo, sizeof(FInfo))))
        err = ioErr;
    if (!err && kit_live())
        err = FSpRename(&stage, dst->name);
    else if (!err)
        err = userCanceledErr;
    if (err) {
        if (!same_file(&stage, id) || FSpDelete(&stage))
            os_error(o, "Copy failed. Inspect staging file", err);
        else
            os_error(o, "Copy or verification failed", err);
        return;
    }
    text_result(o, "Copied and verified both forks", 30, false);
}
void file_tool(Call *c, Output *o) {
    if (c->id == T_Search) {
        find_files(c, o);
        return;
    }
    FSSpec src, dst;
    CInfoPBRec pb;
    OSErr err = spec_for(c->s[SourcePath], &src);
    if (!err)
        err = info(&src, &pb);
    if (err) {
        os_error(o, "Cannot open source", err);
        return;
    }
    if (pb.hFileInfo.ioFlAttrib & FolderFlag) {
        error_result(o, "Source must be a file");
        return;
    }
    if (c->id == T_RenameFile) {
        dst = src;
        dst.name[0] = strlen(c->s[LeafName]);
        memcpy(dst.name + 1, c->s[LeafName], dst.name[0]);
        CInfoPBRec exists;
        err = info(&dst, &exists);
    } else
        err = spec_for(c->s[DestPath], &dst);
    if (err != fnfErr) {
        if (err)
            os_error(o, "Cannot resolve destination", err);
        else
            error_result(o, "Destination exists. Replacement is not supported");
        return;
    }
    if (!kit_live()) {
        o->failed = true;
        return;
    }
    if (c->id == T_CopyFile) {
        copy_file(o, &src, &dst, &pb.hFileInfo);
        return;
    }
    if (c->id == T_RenameFile)
        err = FSpRename(&src, dst.name);
    else {
        if (src.vRefNum != dst.vRefNum) {
            error_result(o, "Cross-volume move refused. Source left intact");
            return;
        }
        if (src.parID == dst.parID || !EqualString(src.name, dst.name, true, true)) {
            error_result(o, "Move requires another folder and the same filename");
            return;
        }
        CMovePBRec move = {0};
        move.ioVRefNum = src.vRefNum;
        move.ioNamePtr = src.name;
        move.ioDirID = src.parID;
        move.ioNewDirID = dst.parID;
        err = PBCatMoveSync(&move);
    }
    if (err)
        os_error(o, "File Manager operation failed", err);
    else
        text_result(o, "OK", 2, false);
}
