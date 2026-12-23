#include "extra.h"
/* PBXGetVolInfoSync returns two wide fields following the HVolumeParam.
   Never request the volume name. No user, process or file names in this tool. */
#pragma pack(push, 2)
typedef struct {
    HVolumeParam v;
    uint64_t capacity, available;
} Space;
#pragma pack(pop)
extern OSErr PBXGetVolInfoSync(Space *);

static const char *cpu_name(int32_t selector) {
    switch (selector) {
    case gestaltCPU601:
        return "601";
    case gestaltCPU603:
        return "603";
    case gestaltCPU604:
        return "604";
    case gestaltCPU603e:
        return "603e";
    case gestaltCPU603ev:
        return "603ev";
    case gestaltCPU750:
        return "750";
    case gestaltCPU604e:
        return "604e";
    case gestaltCPU604ev:
        return "604ev";
    case gestaltCPUG4:
        return "G4";
    default:
        return NULL;
    }
}
static void measurement(Output *out, OSType selector) {
    int32_t v = 0;
    if (Gestalt(selector, &v) || !v || v == -1)
        puts_json(out, "null");
    else
        print_json(out, "%lu", (unsigned long)(uint32_t)v);
}
/* Retro68's small printf consumes only the high word for %llu. Format
   the full File Manager wide values without narrowing to a 32-bit long. */
static void bytes64(Output *out, uint64_t value) {
    char digits[21];
    char *p = digits + sizeof digits;
    *--p = 0;
    do {
        *--p = '0' + value % 10;
        value /= 10;
    } while (value);
    puts_json(out, p);
}
void system_info(Output *out) {
    int32_t system = 0, cpu = 0;
    const char *model = Gestalt('cput', &cpu) ? NULL : cpu_name(cpu);
    puts_json(out, "\"content\":[{\"type\":\"text\",\"text\":\"Reported Mac OS, processor, memory, "
                   "disks and displays\"}],\"structuredContent\":{\"os\":");
    if (Gestalt('sysv', &system) || !system)
        puts_json(out, "null");
    else
        print_json(out, "\"%x.%x.%x\"", (int)(system >> 8) & 255, (int)(system >> 4) & 15,
                   (int)system & 15);
    puts_json(out, ",\"cpuModel\":");
    if (model)
        print_json(out, "\"PowerPC %s\"", model);
    else
        puts_json(out, "null");
    puts_json(out, ",\"cpuCode\":");
    measurement(out, 'cput');
    puts_json(out, ",\"clockHz\":");
    measurement(out, 'pclk');
    puts_json(out, ",\"physicalBytes\":");
    measurement(out, 'ram ');
    puts_json(out, ",\"logicalBytes\":");
    measurement(out, 'lram');
    int32_t temp = TempFreeMem();
    puts_json(out, ",\"freePhysicalBytes\":null,\"freeTemporaryBytes\":");
    if (temp < 0)
        puts_json(out, "null");
    else
        print_json(out, "%ld", (long)temp);
    puts_json(out, ",\"volumes\":[");
    int i;
    bool complete = false;
    for (i = 1; i <= 32; i++) {
        Space d = {0};
        d.v.ioVolIndex = i;
        OSErr err = PBXGetVolInfoSync(&d);
        if (err == nsvErr) {
            complete = true;
            break;
        }
        if (err)
            break;
        print_json(out, "%s{\"index\":%d,\"capacityBytes\":", i == 1 ? "" : ",", i);
        bytes64(out, d.capacity);
        puts_json(out, ",\"freeBytes\":");
        bytes64(out, d.available);
        puts_json(out, "}");
    }
    print_json(out, "],\"volumesComplete\":%s,\"displays\":[", complete ? "true" : "false");
    GDHandle dev = GetDeviceList(), main = GetMainDevice();
    int shown = 0;
    for (i = 0; i < 16 && dev && *dev; i++, dev = GetNextDevice(dev)) {
        if (dev != main && (!TestDeviceAttribute(dev, 13) || !TestDeviceAttribute(dev, 15)))
            continue;
        Rect r = (**dev).gdRect;
        PixMapHandle map = (**dev).gdPMap;
        print_json(out, "%s{\"main\":%s,\"x\":%d,\"y\":%d,\"width\":%d,\"height\":%d,\"depth\":",
                   shown++ ? "," : "", dev == main ? "true" : "false", r.left, r.top, r.right - r.left,
                   r.bottom - r.top);
        if (map && *map)
            print_json(out, "%d", (**map).pixelSize);
        else
            puts_json(out, "null");
        puts_json(out, "}");
    }
    print_json(out, "],\"displaysComplete\":%s}", dev ? "false" : "true");
}
