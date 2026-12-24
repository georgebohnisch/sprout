#include "bridge.h"
#include "inventory.h"

/* 'vers' 1 starts with NumVersion (4 bytes), region (2) and a short
   Pascal string. Ignore the localized long description. */
bool inventory_version(const uint8_t *p, size_t n, char out[256]) {
    if (n < 7 || p[6] > n - 7 || memchr(p + 7, 0, p[6]))
        return false;
    memcpy(out, p + 7, p[6]);
    out[p[6]] = 0;
    return true;
}

/* Match before paging. A skipped entry never opens a resource fork. */
InventoryItem *inventory_match(Inventory *p, const uint8_t *name, bool enabled) {
    if (!name[0] || memchr(name + 1, 0, name[0]) ||
        (p->wanted[0] && !EqualString(p->wanted, name, false, true)))
        return NULL;
    if (p->total++ < p->call->n[Offset] || p->count >= p->call->n[Limit])
        return NULL;
    InventoryItem *item = &p->items[p->count++];
    memset(item, 0, sizeof *item);
    memcpy(item->name, name + 1, name[0]);
    item->enabled = enabled;
    return item;
}

static void optional_string(Output *out, const char *text) {
    if (*text)
        quote_mac(out, text, strlen(text));
    else
        puts_json(out, "null");
}

static void details(Output *out, const InventoryItem *row, bool font) {
    puts_json(out, ",\"path\":");
    optional_string(out, row->path);
    puts_json(out, ",\"version\":");
    optional_string(out, row->version);
    if (row->file) {
        puts_json(out, ",\"file_type\":");
        quote_mac(out, row->type, 4);
        puts_json(out, ",\"creator\":");
        quote_mac(out, row->creator, 4);
        print_json(out, ",\"dataBytes\":%ld,\"resourceBytes\":%ld,\"sizeBytes\":%lu,\"alias\":%s",
                   (long)row->data, (long)row->resources,
                   (unsigned long)row->data + (unsigned long)row->resources,
                   row->alias ? "true" : "false");
    } else
        puts_json(out, ",\"file_type\":null,\"creator\":null,\"dataBytes\":null,"
                       "\"resourceBytes\":null,\"sizeBytes\":null,\"alias\":null");
    if (font) {
        print_json(out, ",\"familyId\":%d", (int)row->family);
        if (row->instances)
            print_json(out, ",\"instances\":%u,\"bitmap\":%s,\"outline\":%s",
                       (unsigned)row->instances, row->bitmap ? "true" : "false",
                       row->outline ? "true" : "false");
        else
            puts_json(out, ",\"instances\":null,\"bitmap\":null,\"outline\":null");
    } else {
        /* A startup INIT can install patches and disappear. Absence from
           the Process Manager is not evidence of a failed load. */
        puts_json(out, row->running ? ",\"loaded\":true" : ",\"loaded\":null");
    }
    if (row->error)
        print_json(out, ",\"detailError\":%ld", (long)row->error);
}

static void describe(Output *out, const InventoryItem *row, bool font, bool detailed) {
    puts_json(out, "\\n");
    escape_mac(out, row->name, strlen(row->name));
    if (!font)
        puts_json(out, row->enabled ? " (enabled)" : " (disabled)");
    if (!detailed)
        return;
    if (row->version[0]) {
        puts_json(out, " v");
        escape_mac(out, row->version, strlen(row->version));
    }
    if (row->running)
        puts_json(out, " (running)");
    if (font && row->instances)
        print_json(out, " (family %d, %u instances%s%s)", (int)row->family, (unsigned)row->instances,
                   row->bitmap ? ", bitmap" : "", row->outline ? ", outline" : "");
    if (row->file) {
        puts_json(out, " | ");
        escape_mac(out, row->type, 4);
        puts_json(out, "/");
        escape_mac(out, row->creator, 4);
        print_json(out, " | %ld + %ld bytes", (long)row->data, (long)row->resources);
    }
    if (*row->path) {
        puts_json(out, " | ");
        escape_mac(out, row->path, strlen(row->path));
    }
    if (row->error)
        print_json(out, " (detail error %ld)", (long)row->error);
}

void list_inventory(const Call *c, Output *out, Inventory *p) {
    p->call = c;
    p->count = p->total = 0;
    p->wanted[0] = c->s[Name] ? strlen(c->s[Name]) : 0;
    if (p->wanted[0])
        memcpy(p->wanted + 1, c->s[Name], p->wanted[0]);
    p->start = TickCount();
    int32_t err = scan_inventory(p);
    if (!kit_live()) {
        out->failed = true;
        return;
    }
    if (err) {
        char reason[120];
        snprintf(reason, sizeof reason, "Could not enumerate %s (Mac OS error %ld)",
                 c->id == T_Fonts ? "registered font families" : "system folder", (long)err);
        error_result(out, reason);
        return;
    }
    const bool font = c->id == T_Fonts, detailed = c->n[Detailed];
    const uint32_t offset = c->n[Offset], next = offset + p->count;
    print_json(out, "\"content\":[{\"type\":\"text\",\"text\":\"%lu of %lu matches",
               (unsigned long)p->count, (unsigned long)p->total);
    if (next < p->total)
        print_json(out, " (next offset %lu)", (unsigned long)next);
    for (unsigned i = 0; i < p->count && !out->failed; ++i)
        describe(out, &p->items[i], font, detailed);
    print_json(out, "\"}],\"structuredContent\":{\"total\":%lu,\"offset\":%lu,\"nextOffset\":",
               (unsigned long)p->total, (unsigned long)offset);
    if (next < p->total)
        print_json(out, "%lu", (unsigned long)next);
    else
        puts_json(out, "null");
    puts_json(out, ",\"items\":[");
    for (unsigned i = 0; i < p->count && !out->failed; ++i) {
        const InventoryItem *row = &p->items[i];
        puts_json(out, i ? ",{\"name\":" : "{\"name\":");
        quote_mac(out, row->name, strlen(row->name));
        if (font)
            puts_json(out, ",\"registered\":true");
        else
            puts_json(out, row->enabled ? ",\"enabled\":true" : ",\"enabled\":false");
        if (detailed)
            details(out, row, font);
        puts_json(out, "}");
    }
    puts_json(out, "]}");
}
