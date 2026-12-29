#include "glue.h"

/* The exchange file on the Python host becomes an ordered stream of request
   payloads. A single chunk stays in the caller's buffer. Larger uploads use
   one app-owned temporary data fork until the existing atomic save can run. */
static struct {
    bool active, binary, overwrite;
    FSSpec file;
    int16_t fd;
    uint32_t total, next, updated;
    char path[256], label[256], kind[5], creator[5];
} stage;
static struct {
    uint8_t *memory;
#ifdef CLASSIC_MCP
    bool editing;
#endif
    uint32_t at, data_left, resource_at, resource_left;
} feed;
static uint8_t block[KitBlock];

void discard_upload(void) {
    if (stage.active) {
        FSClose(stage.fd);
        FSpDelete(&stage.file);
    }
    memset(&stage, 0, sizeof stage);
    memset(&feed, 0, sizeof feed);
}
void expire_upload(void) {
    if (stage.active && (uint32_t)(TickCount() - stage.updated) >= 120u * 60u)
        discard_upload();
}
static bool make_stage(Call *c, uint32_t total) {
    Str255 path;
    path[0] = strlen(c->s[Path]);
    memcpy(path + 1, c->s[Path], path[0]);
    FSSpec dest;
    OSErr err = FSMakeFSSpec(0, 0, path, &dest);
    if (err && err != fnfErr)
        return false;
    if (!err && !c->n[Overwrite])
        return false;
    stage.file = dest;
    for (int attempt = 0; attempt < 16; attempt++) {
        char leaf[32];
        snprintf(leaf, sizeof leaf, "Kit-%08lx-%d", (unsigned long)TickCount(), attempt);
        stage.file.name[0] = strlen(leaf);
        memcpy(stage.file.name + 1, leaf, stage.file.name[0]);
        if (EqualString(stage.file.name, dest.name, false, true))
            continue;
        err = FSpCreate(&stage.file, 'McKt', 'BINA', 0);
        if (err == dupFNErr)
            continue;
        if (err)
            return false;
        if (FSpOpenDF(&stage.file, fsRdWrPerm, &stage.fd)) {
            FSpDelete(&stage.file);
            return false;
        }
        stage.active = true;
        stage.total = total;
        stage.binary = c->n[MacBinary];
        stage.overwrite = c->n[Overwrite];
        strcpy(stage.path, c->s[Path]);
        strcpy(stage.label, c->s[Filename]);
        strcpy(stage.kind, c->s[FileType]);
        strcpy(stage.creator, c->s[Creator]);
        return true;
    }
    return false;
}
static bool matches(Call *c, uint32_t total) {
    return stage.active && stage.total == total && stage.next == c->n[Offset] &&
           stage.binary == c->n[MacBinary] && stage.overwrite == c->n[Overwrite] &&
           !strcmp(stage.path, c->s[Path]) && !strcmp(stage.label, c->s[Filename]) &&
           !strcmp(stage.kind, c->s[FileType]) && !strcmp(stage.creator, c->s[Creator]);
}
static bool read_at(int16_t fd, uint32_t pos, uint8_t *dst, uint32_t n) {
    int32_t size = n;
    return !SetFPos(fd, fsFromStart, pos) && !FSRead(fd, &size, dst) && size == (int32_t)n;
}
int receive_chunk(void **out) {
#ifdef CLASSIC_MCP
    /* The validated TEXT replacement fits one in-memory block. Keep the
       original read and staged save in one cooperative time slice. */
    if (!feed.editing)
#endif
        yield_tool();
    if (!kit_live())
        return -1;
    uint32_t *remaining = feed.data_left ? &feed.data_left : &feed.resource_left;
    if (!*remaining)
        return -1;
    uint32_t n = *remaining > KitBlock ? KitBlock : *remaining;
    if (feed.memory)
        *out = feed.memory + feed.at;
    else {
        if (!stage.active || !read_at(stage.fd, feed.at, block, n))
            return -1;
        *out = block;
    }
    *remaining -= n;
    feed.at += n;
    if (remaining == &feed.data_left && !feed.data_left)
        feed.at = feed.resource_at;
    return n;
}

static void result(Output *out, Call *c, uint32_t total, uint32_t next, const uint8_t *data,
                   uint32_t size) {
    bool download = c->id == T_Download;
    print_json(out,
               "\"content\":[{\"type\":\"text\",\"text\":\"%s %lu of %lu bytes\"}],"
               "\"structuredContent\":{\"filename\":",
               download        ? "Read through"
               : next == total ? "Saved"
                               : "Staged",
               (unsigned long)next, (unsigned long)total);
    quote_mac(out, c->s[Filename], strlen(c->s[Filename]));
    print_json(out, ",\"macbinary\":%s,\"total\":%lu,\"nextOffset\":%lu,\"eof\":%s",
               c->n[MacBinary] ? "true" : "false", (unsigned long)total, (unsigned long)next,
               next == total ? "true" : "false");
    if (download) {
        puts_json(out, ",\"data\":\"");
        Encoder enc = {.out = out};
        base64_add(&enc, data, size);
        base64_end(&enc);
        puts_json(out, "\"");
    }
    puts_json(out, "}");
}
static void upload(Call *c, Output *out) {
    bool plain = c->id == T_WriteText;
    bool binary = !plain && c->n[MacBinary];
    uint8_t *data = (uint8_t *)c->s[plain ? Text : Data];
    size_t length = strlen((char *)data);
    if (!plain && !decode64((char *)data, &length)) {
        error_result(out, "Invalid base64 block");
        return;
    }
    uint32_t total = c->present[Total] ? c->n[Total] : length, offset = c->n[Offset];
    if (total > KitMaxFile + (binary ? 382 : 0) || offset > total || length > total - offset ||
        (total && !length) || (binary && total < 128)) {
        error_result(out, "Invalid transfer extent");
        return;
    }
    if (!plain && !offset)
        discard_upload();
    if (!plain && (offset || total != length)) {
        if (!offset && !make_stage(c, total)) {
            error_result(out, "Cannot stage upload");
            return;
        }
        if (!matches(c, total)) {
            error_result(out, "Unexpected offset or changed transfer arguments");
            return;
        }
        int32_t size = length;
        if (FSWrite(stage.fd, &size, data) || size != (int32_t)length) {
            discard_upload();
            error_result(out, "Cannot write staging file");
            return;
        }
        stage.next += length;
        stage.updated = TickCount();
        if (stage.next < total) {
            result(out, c, total, stage.next, NULL, 0);
            return;
        }
        data = NULL;
    }
    ForkInfo info = {0};
    if (binary) {
        uint8_t header[128];
        if (data)
            memcpy(header, data, sizeof header);
        if ((!data && !read_at(stage.fd, 0, header, 128)) || !macbinary_parse(header, total, &info)) {
            discard_upload();
            error_result(out, "Invalid or incomplete MacBinary file");
            return;
        }
    } else {
        memcpy(info.kind, plain ? "TEXT" : c->s[FileType], 4);
        memcpy(info.creator, c->s[Creator], 4);
        info.data = total;
    }
    feed.memory = data;
#ifdef CLASSIC_MCP
    feed.editing = c->edit_file != NULL;
#endif
    feed.data_left = info.data;
    feed.resource_left = info.resources;
    feed.at = binary ? 128 : 0;
    feed.resource_at = feed.at + info.data + pad128(info.data);
    bool ok = save_stream(c, out, &info);
    if (!plain)
        discard_upload();
    else
        memset(&feed, 0, sizeof feed);
    if (!ok)
        return;
    if (plain)
        text_result(out, "Saved", 5, false);
    else
        result(out, c, total, total, NULL, 0);
}

/* Read only the overlap with each virtual MacBinary region. Large downloads
   require neither a duplicate file nor rereading previous ranges. */
static bool fork_slice(FSSpec *file, bool rf, uint32_t start, uint32_t length, uint32_t a, uint32_t b) {
    uint32_t lo = start > a ? start : a, hi = start + length < b ? start + length : b;
    if (hi <= lo)
        return true;
    int16_t fd;
    int err = rf ? FSpOpenRF(file, fsRdPerm, &fd) : FSpOpenDF(file, fsRdPerm, &fd);
    if (err)
        return false;
    bool ok = read_at(fd, lo - start, block + lo - a, hi - lo);
    FSClose(fd);
    return ok;
}
static void download(Call *c, Output *out) {
    Str255 path;
    path[0] = strlen(c->s[Path]);
    memcpy(path + 1, c->s[Path], path[0]);
    FSSpec file;
    int err = FSMakeFSSpec(0, 0, path, &file);
    CInfoPBRec pb = {0};
    HFileInfo *info = &pb.hFileInfo;
    if (!err) {
        info->ioNamePtr = file.name;
        info->ioVRefNum = file.vRefNum;
        info->ioDirID = file.parID;
        err = PBGetCatInfoSync(&pb);
    }
    if (err || (info->ioFlAttrib & 16)) {
        error_result(out, "File required");
        return;
    }
    ForkInfo fi = {
        .data = info->ioFlLgLen, .resources = info->ioFlRLgLen, .flags = info->ioFlFndrInfo.fdFlags};
    memcpy(fi.kind, &info->ioFlFndrInfo.fdType, 4);
    memcpy(fi.creator, &info->ioFlFndrInfo.fdCreator, 4);
    bool binary = c->n[MacBinary];
    if (!binary && fi.resources) {
        error_result(out, "Resource fork present. Use MacBinary.");
        return;
    }
    if (fi.data > KitMaxFile || fi.resources > KitMaxFile - fi.data) {
        error_result(out, "Transfer exceeds 128 MiB");
        return;
    }
    uint32_t start = binary ? 128 : 0, rf = start + fi.data + (binary ? pad128(fi.data) : 0);
    uint32_t total = rf + fi.resources + pad128(fi.resources);
    uint32_t a = c->n[Offset], b = a + c->n[Length];
    if (a > total) {
        error_result(out, "Offset beyond file");
        return;
    }
    if (b > total)
        b = total;
    memset(block, 0, b - a);
    if (binary && a < 128) {
        uint8_t header[128];
        if (!macbinary_header(header, strrchr(c->s[Path], ':') + 1, &fi)) {
            error_result(out, "Invalid MacBinary filename");
            return;
        }
        memcpy(block, header + a, (b < 128 ? b : 128) - a);
    }
    if (!fork_slice(&file, false, start, fi.data, a, b) ||
        !fork_slice(&file, true, rf, fi.resources, a, b)) {
        error_result(out, "Could not read fork range");
        return;
    }
    result(out, c, total, b, block, b - a);
}
void transfer(Call *c, Output *out) {
    if (c->id == T_Download)
        download(c, out);
    else
        upload(c, out);
}
