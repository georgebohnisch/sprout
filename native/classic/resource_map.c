#include "resource_map.h"
#include <string.h>

static uint16_t word(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | p[1];
}
static uint32_t number(const uint8_t *p) {
    return ((uint32_t)word(p) << 16) | word(p + 2);
}
static bool fits(uint32_t start, uint32_t length, uint32_t end) {
    return start <= end && length <= end - start;
}

/* A fork contains a data area followed by a map. Map offsets, reference
   offsets, name offsets and data offsets each have a different base. */
bool resource_page(ResourceFork *f, const char *type, const int16_t *id,
                   uint32_t skip, unsigned limit, ResourcePage *page) {
    uint8_t header[16], offsets[4], count[2];
    page->count = page->total = 0;
    if (!f->length)
        return true;
    if (limit > 32 || f->length < 16 || !f->read(f->context, 0, header, 16))
        return false;
    uint32_t body = number(header), map = number(header + 4);
    uint32_t dataSize = number(header + 8), mapSize = number(header + 12);
    if (body < 16 || !fits(body, dataSize, map) || !fits(map, mapSize, f->length) ||
        mapSize < 30 || !f->read(f->context, map + 24, offsets, 4))
        return false;
    uint32_t typeBase = word(offsets), names = word(offsets + 2);
    if (typeBase < 28 || names > mapSize || !fits(typeBase, 2, names) ||
        !f->read(f->context, map + typeBase, count, 2))
        return false;
    uint32_t types = (uint16_t)(word(count) + 1);
    uint32_t table = 2 + types * 8;
    if (!fits(typeBase, table, names))
        return false;
    uint32_t refsLeft = (names - typeBase - table) / 12;
    for (uint32_t t = 0; t < types; ++t) {
        uint8_t kind[8];
        if (!f->read(f->context, map + typeBase + 2 + t * 8, kind, 8))
            return false;
        uint32_t n = (uint16_t)(word(kind + 4) + 1), refs = word(kind + 6);
        if (!n || n > refsLeft || refs < table || !fits(refs, n * 12, names - typeBase))
            return false;
        refsLeft -= n;
        if (type && memcmp(type, kind, 4))
            continue;
        if (!id && (page->count == limit || page->total + n <= skip)) {
            page->total += n;
            continue;
        }
        for (uint32_t i = 0; i < n; ++i) {
            if (!id && (page->total < skip || page->count == limit)) {
                ++page->total;
                continue;
            }
            uint8_t ref[12], size[4];
            if (!f->read(f->context, map + typeBase + refs + i * 12, ref, 12))
                return false;
            int16_t rid = (int16_t)word(ref);
            if (id && *id != rid)
                continue;
            if (page->total++ < skip || page->count >= limit)
                continue;
            uint32_t offset = number(ref + 4) & 0xffffff;
            if (!fits(offset, 4, dataSize) || !f->read(f->context, body + offset, size, 4) ||
                !fits(offset + 4, number(size), dataSize))
                return false;
            ResourceEntry *e = &page->rows[page->count++];
            memcpy(e->type, kind, 4);
            e->id = rid;
            e->attributes = ref[4];
            e->offset = body + offset + 4;
            e->bytes = number(size);
            e->name[0] = 0;
            uint32_t name = word(ref + 2);
            if (name == 0xffff)
                continue;
            if (!fits(name, 1, mapSize - names) ||
                !f->read(f->context, map + names + name, e->name, 1) ||
                !fits(name + 1, e->name[0], mapSize - names) ||
                (e->name[0] && !f->read(f->context, map + names + name + 1, e->name + 1, e->name[0])))
                return false;
        }
    }
    return true;
}

/* The caller supplies KitBlock + 1 bytes. Require one literal occurrence,
   including overlapping matches, before changing any byte. */
const char *replace_once(char *text, size_t length, const char *from, const char *to) {
    if (length > KitBlock || !*from || memchr(text, 0, length) || memchr(text, '\n', length))
        return "Expected Mac Roman TEXT with classic CR line endings";
    text[length] = 0;
    char *found = strstr(text, from);
    if (!found)
        return "Text not found. No changes made.";
    if (strstr(found + 1, from))
        return "Multiple matches. Supply more surrounding text.";
    size_t oldSize = strlen(from), newSize = strlen(to);
    if (newSize > KitBlock - (length - oldSize))
        return "Edited text would exceed 32 KiB";
    memmove(found + newSize, found + oldSize, length - (found - text) - oldSize + 1);
    memcpy(found, to, newSize);
    return NULL;
}
