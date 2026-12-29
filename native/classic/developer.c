#include "glue.h"
#include "inventory.h"
#include "resource_map.h"

_Static_assert(sizeof(ResourcePage) <= KitBlock, "Use transfer scratch only");

static const char *flag(bool b) { return b ? "true" : "false"; }

static void report(Output *out, const char *why, int err) {
    char message[128];
    snprintf(message, sizeof message, "%s (Mac OS error %d)", why, err);
    error_result(out, message);
}
static OSErr lookup(const char *path, FSSpec *file, HFileInfo *info) {
    Str255 name;
    str255(name, path);
    OSErr err = FSMakeFSSpec(0, 0, name, file);
    if (err)
        return err;
    CInfoPBRec pb = {0};
    pb.hFileInfo.ioNamePtr = file->name;
    pb.hFileInfo.ioVRefNum = file->vRefNum;
    pb.hFileInfo.ioDirID = file->parID;
    err = PBGetCatInfoSync(&pb);
    if (err)
        return err;
    *info = pb.hFileInfo;
    return (info->ioFlAttrib & 16) || info->ioFlLgLen < 0 || info->ioFlRLgLen < 0 ? paramErr : noErr;
}

static bool unchanged(const char *path, const HFileInfo *f) {
    FSSpec now;
    HFileInfo current;
    return !lookup(path, &now, &current) && now.vRefNum == f->ioVRefNum &&
           current.ioDirID == f->ioDirID && current.ioFlLgLen == f->ioFlLgLen &&
           current.ioFlRLgLen == f->ioFlRLgLen && current.ioFlMdDat == f->ioFlMdDat &&
           current.ioFlFndrInfo.fdType == f->ioFlFndrInfo.fdType;
}

static OSErr read_exact(int16_t fd, void *dest, int32_t n) {
    int32_t got = n;
    OSErr err = n ? FSRead(fd, &got, dest) : noErr;
    return err ? err : got == n ? noErr : eofErr;
}

static OSErr compare_fork(FSSpec *a, FSSpec *b, int32_t left, bool resource,
                          uint8_t *work, bool *equal) {
    int16_t in, other;
    *equal = true;
    if (!left)
        return noErr;
    OSErr err = resource ? FSpOpenRF(a, fsRdPerm, &in) : FSpOpenDF(a, fsRdPerm, &in);
    if (err)
        return err;
    err = resource ? FSpOpenRF(b, fsRdPerm, &other) : FSpOpenDF(b, fsRdPerm, &other);
    if (!err) {
        while (!err && left > 0 && *equal) {
            pump(0);
            if (!kit_live()) {
                err = userCanceledErr;
                break;
            }
            int32_t n = left > KitBlock / 2 ? KitBlock / 2 : left;
            err = read_exact(in, work, n);
            if (!err)
                err = read_exact(other, work + KitBlock / 2, n);
            if (!err)
                *equal = !memcmp(work, work + KitBlock / 2, n);
            left -= n;
        }
        OSErr closed = FSClose(other);
        if (!err)
            err = closed;
    }
    OSErr closed = FSClose(in);
    return err ? err : closed;
}

static void compare(Call *c, Output *out, uint8_t *work) {
    FSSpec a, b;
    HFileInfo f, g;
    OSErr err = lookup(c->s[SourcePath], &a, &f);
    if (!err)
        err = lookup(c->s[DestPath], &b, &g);
    if (err) {
        report(out, "Cannot inspect file for comparison", err);
        return;
    }
    bool data = f.ioFlLgLen == g.ioFlLgLen, resources = f.ioFlRLgLen == g.ioFlRLgLen;
    if ((data && f.ioFlLgLen > KitMaxFile) || (resources && f.ioFlRLgLen > KitMaxFile)) {
        error_result(out, "Compare supports up to 128 MiB per fork");
        return;
    }
    if (data)
        err = compare_fork(&a, &b, f.ioFlLgLen, false, work, &data);
    if (!err && resources)
        err = compare_fork(&a, &b, f.ioFlRLgLen, true, work, &resources);
    if (err)
        report(out, "Read fork for comparison", err);
    else if (!unchanged(c->s[SourcePath], &f) || !unchanged(c->s[DestPath], &g))
        error_result(out, "File changed during comparison");
    else
        print_json(out, "\"content\":[{\"type\":\"text\",\"text\":\"Data forks %s, resource forks %s\"}],"
                   "\"structuredContent\":{\"equal\":%s,\"dataEqual\":%s,\"resourceEqual\":%s}",
                   data ? "match" : "differ", resources ? "match" : "differ", flag(data && resources),
                   flag(data), flag(resources));
}

static void edit(Call *c, Output *out, FSSpec *file, const HFileInfo *f, uint8_t *work) {
    if (f->ioFlFndrInfo.fdType != 'TEXT' || f->ioFlLgLen > KitBlock ||
        (f->ioFlFndrInfo.fdFlags & 0x8000) || (f->ioFlAttrib & 1)) {
        error_result(out, "Select an unlocked TEXT file up to 32 KiB, not an alias");
        return;
    }
    int16_t fd;
    OSErr err = FSpOpenDF(file, fsRdPerm, &fd);
    if (!err) {
        err = read_exact(fd, work, f->ioFlLgLen);
        OSErr closed = FSClose(fd);
        if (!err)
            err = closed;
    }
    if (err) {
        report(out, "Read text for edit", err);
        return;
    }
    const char *reason = replace_once((char *)work, f->ioFlLgLen, c->s[OldText], c->s[NewText]);
    if (reason) {
        error_result(out, reason);
        return;
    }
    if (!kit_live() || !unchanged(c->s[Path], f)) {
        error_result(out, "File changed before edit");
        return;
    }
    /* Use write_text's staged exchange, keeping both resource fork and
       creator. The parsed request and its logged tool ID remain unmodified. */
    Call save = *c;
    save.id = T_WriteText;
    save.s[Text] = (char *)work;
    save.n[Overwrite] = 1;
    save.n[Offset] = 0;
    save.present[Total] = false;
    save.edit_file = f;
    transfer(&save, out);
}

typedef struct {
    int16_t fd;
    OSErr error;
    uint32_t start, reads;
} Reader;
static bool range(void *context, uint32_t offset, void *dest, uint32_t n) {
    Reader *r = context;
    if (!(r->reads++ & 31)) {
        pump(0);
        if (!kit_live() || (uint32_t)(TickCount() - r->start) >= 480) {
            r->error = userCanceledErr;
            return false;
        }
    }
    r->error = SetFPos(r->fd, fsFromStart, offset);
    if (!r->error)
        r->error = read_exact(r->fd, dest, n);
    return !r->error;
}

typedef struct {
    char version[256];
    bool ppc, m68k, size;
    uint32_t minimum, preferred;
} Application;
static uint32_t long_value(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static bool application_info(ResourceFork *fork, ResourcePage *page, Application *app) {
    static const struct { const char *type; int16_t id; } records[] = {
        {"vers", 1}, {"CODE", 0}, {"cfrg", 0}, {"SIZE", 0}, {"SIZE", 1}, {"SIZE", -1}
    };
    for (unsigned i = 0; i < sizeof records / sizeof records[0]; ++i) {
        if (!resource_page(fork, records[i].type, &records[i].id, 0, 1, page))
            return false;
        if (!page->count)
            continue;
        ResourceEntry *entry = &page->rows[0];
        if (i == 1) {
            app->m68k = entry->bytes != 0;
            continue;
        }
        if (entry->attributes & 1) /* Do not load decompressors. */
            continue;
        uint8_t value[262];
        uint32_t n = entry->bytes < sizeof value ? entry->bytes : sizeof value;
        if (!fork->read(fork->context, entry->offset, value, n))
            return false;
        if (!i)
            inventory_version(value, n, app->version);
        else if (i == 2 && n >= 36 && long_value(value + 28)) {
            app->ppc = !memcmp(value + 32, "pwpc", 4);
            app->m68k |= !memcmp(value + 32, "m68k", 4);
        } else if (i >= 3 && n >= 10) {
            app->preferred = long_value(value + 2);
            app->minimum = long_value(value + 6);
            app->size = true;
            break;
        }
    }
    return true;
}

static void metadata(Call *c, Output *out, const HFileInfo *f, Application *app) {
    const FInfo *finder = &f->ioFlFndrInfo;
    puts_json(out, "\"content\":[{\"type\":\"text\",\"text\":\"");
    escape_mac(out, c->s[Path], strlen(c->s[Path]));
    print_json(out, " | %ld data + %ld resource bytes", (long)f->ioFlLgLen, (long)f->ioFlRLgLen);
    if (app && app->version[0]) {
        puts_json(out, " | v");
        escape_mac(out, app->version, strlen(app->version));
    }
    puts_json(out, "\"}],\"structuredContent\":{\"path\":");
    quote_mac(out, c->s[Path], strlen(c->s[Path]));
    puts_json(out, ",\"file_type\":");
    quote_mac(out, &finder->fdType, 4);
    puts_json(out, ",\"creator\":");
    quote_mac(out, &finder->fdCreator, 4);
    print_json(out, ",\"fileId\":%ld,\"parentId\":%ld,\"dataBytes\":%ld,\"resourceBytes\":%ld,"
               "\"finderFlags\":%u,\"alias\":%s,\"invisible\":%s,\"locked\":%s",
               (long)f->ioDirID, (long)f->ioFlParID, (long)f->ioFlLgLen, (long)f->ioFlRLgLen,
               (unsigned)finder->fdFlags, flag(finder->fdFlags & 0x8000),
               flag(finder->fdFlags & 0x4000), flag(f->ioFlAttrib & 1));
    print_json(out, ",\"createdMacSeconds\":%lu,\"modifiedMacSeconds\":%lu,\"backupMacSeconds\":%lu",
               (unsigned long)f->ioFlCrDat, (unsigned long)f->ioFlMdDat, (unsigned long)f->ioFlBkDat);
    if (app) {
        puts_json(out, ",\"version\":");
        if (*app->version)
            quote_mac(out, app->version, strlen(app->version));
        else
            puts_json(out, "null");
        print_json(out, ",\"architecture\":%s", app->ppc ? (app->m68k ? "\"fat\"" : "\"PowerPC\"") :
                   app->m68k ? "\"68K\"" : "null");
        if (app->size)
            print_json(out, ",\"preferredBytes\":%lu,\"minimumBytes\":%lu",
                       (unsigned long)app->preferred, (unsigned long)app->minimum);
        else
            puts_json(out, ",\"preferredBytes\":null,\"minimumBytes\":null");
    }
    puts_json(out, "}");
}

static void entries(Call *c, Output *out, ResourcePage *page) {
    uint32_t next = c->n[Offset] + page->count;
    print_json(out, "\"content\":[{\"type\":\"text\",\"text\":\"%lu of %lu resources",
               (unsigned long)page->count, (unsigned long)page->total);
    if (next < page->total)
        print_json(out, " (next offset %lu)", (unsigned long)next);
    for (unsigned i = 0; i < page->count; ++i) {
        ResourceEntry *e = &page->rows[i];
        puts_json(out, "\\n");
        escape_mac(out, e->type, 4);
        print_json(out, " %d (%lu bytes) ", (int)e->id, (unsigned long)e->bytes);
        escape_mac(out, e->name + 1, e->name[0]);
    }
    print_json(out, "\"}],\"structuredContent\":{\"offset\":%lu,\"total\":%lu,\"nextOffset\":",
               (unsigned long)c->n[Offset], (unsigned long)page->total);
    if (next < page->total)
        print_json(out, "%lu", (unsigned long)next);
    else
        puts_json(out, "null");
    puts_json(out, ",\"items\":[");
    for (unsigned i = 0; i < page->count; ++i) {
        ResourceEntry *e = &page->rows[i];
        puts_json(out, i ? ",{\"type\":" : "{\"type\":");
        quote_mac(out, e->type, 4);
        print_json(out, ",\"id\":%d,\"bytes\":%lu,\"attributes\":%u,\"name\":",
                   (int)e->id, (unsigned long)e->bytes, (unsigned)e->attributes);
        quote_mac(out, e->name + 1, e->name[0]);
        puts_json(out, "}");
    }
    puts_json(out, "]}");
}
static void emit_bytes(Call *c, Output *out, const ResourceEntry *e, uint8_t *work, uint32_t n) {
    unsigned long next = c->n[Offset] + n;
    print_json(out, "\"content\":[{\"type\":\"text\",\"text\":\"Read %lu of %lu resource bytes\"}],"
              "\"structuredContent\":{\"type\":", (unsigned long)n, (unsigned long)e->bytes);
    quote_mac(out, e->type, 4);
    print_json(out, ",\"id\":%d,\"compressed\":%s,\"total\":%lu,\"nextOffset\":%lu,"
               "\"eof\":%s,\"data\":\"", (int)e->id, flag(e->attributes & 1),
               (unsigned long)e->bytes, next, flag(next == e->bytes));
    Encoder encoder = {.out = out};
    if (!base64_add(&encoder, work, n) || !base64_end(&encoder))
        out->failed = true;
    puts_json(out, "\"}");
}

void developer_tool(Call *c, Output *out, uint8_t *work) {
    if (c->id == T_Compare) {
        compare(c, out, work);
        return;
    }
    FSSpec file;
    HFileInfo f;
    OSErr err = lookup(c->s[Path], &file, &f);
    if (err) {
        report(out, "Cannot inspect file", err);
        return;
    }
    if (c->id == T_EditText) {
        edit(c, out, &file, &f, work);
        return;
    }
    if (c->id == T_FileInfo) {
        metadata(c, out, &f, NULL);
        return;
    }
    if (c->id == T_AppInfo && f.ioFlFndrInfo.fdType != 'APPL') {
        error_result(out, "Select an APPL file");
        return;
    }
    Reader reader = {.start = TickCount()};
    ResourceFork fork = {&reader, range, f.ioFlRLgLen};
    if (fork.length && (err = FSpOpenRF(&file, fsRdPerm, &reader.fd))) {
        report(out, "Open resource fork", err);
        return;
    }
    ResourcePage *page = (ResourcePage *)work;
    Application app = {0};
    ResourceEntry entry = {0};
    const char *problem = NULL;
    uint32_t n = 0;
    int16_t id = (int16_t)c->n[ResourceID];
    if (c->id == T_AppInfo) {
        if (!application_info(&fork, page, &app))
            problem = "Invalid application resource map";
    } else if (!resource_page(&fork, c->s[ResourceType], c->id == T_Resource ? &id : NULL,
                              c->id == T_Resource ? 0 : c->n[Offset], c->n[Limit], page))
        problem = "Invalid resource map";
    else if (c->id == T_Resource) {
        if (page->total != 1)
            problem = page->total ? "Duplicate resource type and ID" : "Resource not found";
        else {
            entry = page->rows[0]; /* Reuse page memory for the returned byte range. */
            uint32_t offset = c->n[Offset];
            if (offset > entry.bytes)
                problem = "Offset beyond resource";
            else {
                n = entry.bytes - offset;
                if (n > c->n[Length])
                    n = c->n[Length];
                if (n && !range(&reader, entry.offset + offset, work, n))
                    problem = "Read resource range";
            }
        }
    }
    if (fork.length)
        err = FSClose(reader.fd);
    if (!kit_live())
        out->failed = true;
    else if (reader.error || err)
        report(out, "Inspect resource fork", reader.error ? reader.error : err);
    else if (problem)
        error_result(out, problem);
    else if (!unchanged(c->s[Path], &f))
        error_result(out, "File changed during resource inspection");
    else if (c->id == T_Resources)
        entries(c, out, page);
    else if (c->id == T_AppInfo)
        metadata(c, out, &f, &app);
    else
        emit_bytes(c, out, &entry, work, n);
}
