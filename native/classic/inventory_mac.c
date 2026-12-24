/* Mac OS 9 inventory. Follow Folder Manager IDs, never a client path,
   and use FindFolder's no-create mode even for the disabled folders. */
#include "bridge.h"
#include "inventory.h"

enum {
    SystemDisk = -32768, RootID = 2, FolderFlag = 0x10, AliasFlag = 0x8000,
    DisabledExtensions = 'extD', DisabledPanels = 'ctrD', Additions = 0xc4736372u,
    MaxTicks = 480, MaxFamilies = 4096, MaxInstances = 512
};

static int check(Inventory *p) {
    pump(0);
    if (!kit_live())
        return userCanceledErr;
    return (uint32_t)(TickCount() - p->start) >= MaxTicks ? errAETimeout : noErr;
}

/* Reconstruct the actual HFS path, including the localized System Folder
   and boot volume. Query parents by ID, without resolving aliases. */
static OSErr folder_path(int16_t volume, int32_t directory, char path[256]) {
    path[0] = 0;
    size_t used = 0;
    for (unsigned depth = 0; depth < 32; ++depth) {
        Str255 name;
        CInfoPBRec pb = {0};
        pb.dirInfo.ioNamePtr = name;
        pb.dirInfo.ioVRefNum = volume;
        pb.dirInfo.ioDrDirID = directory;
        pb.dirInfo.ioFDirIndex = -1;
        OSErr err = PBGetCatInfoSync(&pb);
        if (err)
            return err;
        size_t n = name[0];
        if (!n || n + 1 + used >= 256 || memchr(name + 1, 0, n))
            return bdNamErr;
        memmove(path + n + 1, path, used + 1);
        memcpy(path, name + 1, n);
        path[n] = ':';
        used += n + 1;
        if (directory == RootID)
            return noErr;
        directory = pb.dirInfo.ioDrParID;
    }
    return bdNamErr;
}

/* Read at most 262 bytes. Don't preload unrelated resources, load
   decompressors, or fall through to a different file's version. */
static OSErr version(FSSpec *spec, char text[256]) {
    int16_t saved = CurResFile();
    SetResLoad(false);
    int16_t ref = FSpOpenResFile(spec, fsRdPerm);
    OSErr err = ResError();
    Handle h = NULL;
    if (!err && ref != -1) {
        UseResFile(ref);
        err = ResError();
        if (!err) {
            h = Get1Resource('vers', 1);
            err = ResError();
        }
    }
    SetResLoad(true);
    if (err == resNotFound || err == resFNotFound)
        err = noErr;
    if (h && !err && !(GetResAttrs(h) & resCompressed)) {
        uint8_t data[7 + 255];
        Size n = GetResourceSizeOnDisk(h);
        err = ResError();
        if (!err && n < 7)
            err = eofErr;
        if (!err) {
            if (n > (Size)sizeof data)
                n = sizeof data;
            ReadPartialResource(h, 0, (Ptr)data, n);
            err = ResError();
            if (!err && !inventory_version(data, n, text))
                err = eofErr;
        }
    }
    if (ref > 0 && ref != saved)
        CloseResFile(ref);
    UseResFile(saved);
    return err;
}

static void file_details(InventoryItem *row, FSSpec *spec, const HFileInfo *f,
                         const char *parent, OSErr pathError) {
    memcpy(row->type, &f->ioFlFndrInfo.fdType, 4);
    memcpy(row->creator, &f->ioFlFndrInfo.fdCreator, 4);
    row->data = f->ioFlLgLen;
    row->resources = f->ioFlRLgLen;
    row->volume = spec->vRefNum;
    row->directory = spec->parID;
    row->file = true;
    row->alias = (f->ioFlFndrInfo.fdFlags & AliasFlag) != 0;
    size_t n = pathError ? 0 : strlen(parent);
    if (pathError || n + spec->name[0] >= sizeof row->path)
        row->error = pathError ? pathError : bdNamErr;
    else {
        memcpy(row->path, parent, n);
        memcpy(row->path + n, spec->name + 1, spec->name[0]);
    }
    if (!row->alias && row->resources > 0) {
        OSErr err = version(spec, row->version);
        if (err && !row->error)
            row->error = err;
    }
}

static int folder(Inventory *p, OSType type, bool enabled) {
    int16_t volume;
    int32_t directory;
    OSErr err = FindFolder(SystemDisk, type, false, &volume, &directory);
    if (err == fnfErr || err == dirNFErr)
        return noErr; /* An optional folder need never have been created. */
    if (err)
        return err;
    char path[256];
    OSErr pathError = noErr;
    bool resolved = false;
    for (int index = 1; index <= 32767; ++index) {
        if ((index & 15) == 1 && (err = check(p)))
            return err;
        Str255 name;
        CInfoPBRec pb = {0};
        HFileInfo *f = &pb.hFileInfo;
        f->ioNamePtr = name;
        f->ioVRefNum = volume;
        f->ioDirID = directory;
        f->ioFDirIndex = index;
        err = PBGetCatInfoSync(&pb);
        if (err == fnfErr)
            return noErr;
        if (err)
            return err;
        if ((f->ioFlAttrib & FolderFlag) || name[0] > 31 ||
            private_leaf((const char *)name + 1, name[0]))
            continue;
        InventoryItem *row = inventory_match(p, name, enabled);
        if (!row || !p->call->n[Detailed])
            continue;
        if ((err = check(p)))
            return err;
        if (!resolved) {
            pathError = folder_path(volume, directory, path);
            resolved = true;
        }
        FSSpec spec = {.vRefNum = volume, .parID = directory};
        memcpy(spec.name, name, name[0] + 1);
        file_details(row, &spec, f, path, pathError);
    }
    return paramErr;
}

/* Only positive identification of the same file proves it is running.
   Never use a shared creator code or process name as a proxy. */
static void running_files(Inventory *p) {
    ProcessSerialNumber psn = {0, 0};
    Str255 name;
    FSSpec file;
    ProcessInfoRec info = {0};
    info.processInfoLength = sizeof info;
    info.processAppSpec = &file;
    info.processName = name;
    while (!GetNextProcess(&psn)) {
        if (GetProcessInformation(&psn, &info))
            continue;
        for (unsigned i = 0; i < p->count; ++i) {
            InventoryItem *r = &p->items[i];
            if (r->volume == file.vRefNum && r->directory == file.parID &&
                strlen(r->name) == file.name[0] && !memcmp(r->name, file.name + 1, file.name[0]))
                r->running = true;
        }
    }
}

/* The non-Carbon Font Manager returns registered families, including
   multiple families in one suitcase. Resolve it here so its absence
   cannot prevent other tools from working. Retro68 lacks these headers. */
typedef struct { uint32_t reserved[16]; } FontIterator;
enum { AllFamilies = 1, EndFonts = -980 };
typedef struct {
    int32_t (*start)(const void *, void *, uint32_t, FontIterator *);
    int32_t (*next)(FontIterator *, int16_t *);
    int32_t (*finish)(FontIterator *);
    int32_t (*name)(int16_t, Str255);
    int32_t (*instances)(int16_t, FontIterator *);
    int32_t (*instance)(FontIterator *, uint32_t *, int16_t *, int16_t *);
    int32_t (*dispose)(FontIterator *);
    int32_t (*container)(uint32_t, FSSpec *);
} Fonts;

static OSErr font_api(ConnectionID library, Fonts *fm) {
    Str255 key;
    Ptr address;
    SymClass kind;
#define FONT_API(field, function) do {                                                     \
        key[0] = sizeof(function) - 1;                                                     \
        memcpy(key + 1, function, key[0]);                                                 \
        OSErr e = FindSymbol(library, key, &address, &kind);                               \
        if (e || !address || kind != kPEFTVectorSymbol)                                    \
            return e ? e : paramErr;                                                      \
        fm->field = (__typeof__(fm->field))address;                                        \
    } while (0)
    FONT_API(start, "FMCreateFontFamilyIterator");
    FONT_API(next, "FMGetNextFontFamily");
    FONT_API(finish, "FMDisposeFontFamilyIterator");
    FONT_API(name, "FMGetFontFamilyName");
    FONT_API(instances, "FMCreateFontFamilyInstanceIterator");
    FONT_API(instance, "FMGetNextFontFamilyInstance");
    FONT_API(dispose, "FMDisposeFontFamilyInstanceIterator");
    FONT_API(container, "FMGetFontContainer");
#undef FONT_API
    return noErr;
}

static void family_details(Inventory *p, InventoryItem *row, const Fonts *fm) {
    FontIterator iter;
    row->error = fm->instances(row->family, &iter);
    if (row->error)
        return;
    FSSpec file;
    int32_t fileError = fnfErr;
    for (;;) {
        uint32_t font;
        int16_t style, size;
        int32_t err = fm->instance(&iter, &font, &style, &size);
        if (err == EndFonts)
            break;
        if (err || row->instances == MaxInstances) {
            row->error = err ? err : paramErr;
            break;
        }
        if (size == 0)
            row->outline = true;
        else
            row->bitmap = true;
        ++row->instances;
        if (fileError)
            fileError = fm->container(font, &file);
        if (!(row->instances & 15) && (row->error = check(p)))
            break;
    }
    fm->dispose(&iter);
    if (row->error) {
        row->instances = 0;
        return;
    }
    if (fileError || !file.name[0] || file.name[0] > 31 ||
        private_leaf((const char *)file.name + 1, file.name[0])) {
        row->error = fileError ? fileError : bdNamErr;
        return;
    }
    CInfoPBRec pb = {0};
    pb.hFileInfo.ioNamePtr = file.name;
    pb.hFileInfo.ioVRefNum = file.vRefNum;
    pb.hFileInfo.ioDirID = file.parID;
    row->error = PBGetCatInfoSync(&pb);
    if (!row->error) {
        char path[256];
        OSErr err = folder_path(file.vRefNum, file.parID, path);
        file_details(row, &file, &pb.hFileInfo, path, err);
    }
}

static int32_t families(Inventory *p) {
    Str255 message;
    Ptr mainAddress;
    ConnectionID library = NULL;
    int32_t err = GetSharedLibrary((const unsigned char *)"\013FontManager", kPowerPCArch,
                                   kReferenceCFrag, &library, &mainAddress, message);
    if (err)
        return err;
    Fonts fm;
    FontIterator it;
    err = font_api(library, &fm);
    if (!err)
        err = fm.start(NULL, NULL, AllFamilies, &it);
    if (!err) {
        for (unsigned i = 0; ; ++i) {
            if (!(i & 15) && (err = check(p)))
                break;
            int16_t id;
            Str255 name;
            err = fm.next(&it, &id);
            if (err == EndFonts) {
                err = noErr;
                break;
            }
            if (err || i >= MaxFamilies) {
                if (!err)
                    err = paramErr;
                break;
            }
            if ((err = fm.name(id, name)))
                break;
            InventoryItem *row = inventory_match(p, name, true);
            if (row && p->call->n[Detailed]) {
                if ((err = check(p)))
                    break;
                row->family = id;
                family_details(p, row, &fm);
            }
        }
        fm.finish(&it);
    }
    CloseConnection(&library);
    return err;
}

int32_t scan_inventory(Inventory *p) {
    OSType active, disabled = 0;
    switch (p->call->id) {
    case T_Extensions:
        active = kExtensionFolderType;
        disabled = DisabledExtensions;
        break;
    case T_ControlPanels:
        active = kControlPanelFolderType;
        disabled = DisabledPanels;
        break;
    case T_ScriptingAdditions:
        active = Additions;
        break;
    case T_Fonts:
        return families(p);
    default:
        return paramErr;
    }
    int32_t err = folder(p, active, true);
    if (!err && disabled)
        err = folder(p, disabled, false);
    if (!err && p->count && p->call->n[Detailed])
        running_files(p);
    return err;
}
