#ifndef CLASSIC_INVENTORY_H
#define CLASSIC_INVENTORY_H
#include "kit.h"

typedef struct {
    char name[256], path[256], version[256];
    uint8_t type[4], creator[4];
    int32_t data, resources, error, directory;
    int16_t volume, family;
    uint16_t instances;
    bool enabled, running, file, alias, bitmap, outline;
} InventoryItem;

typedef struct {
    const Call *call;
    uint8_t wanted[256];
    uint32_t start, total, count;
    InventoryItem items[MaxInventory];
} Inventory;

/* The scanner owns all Toolbox handles. Only plain values leave it. */
void list_inventory(const Call *, Output *, Inventory *);
int32_t scan_inventory(Inventory *);
InventoryItem *inventory_match(Inventory *, const uint8_t *name, bool enabled);
bool inventory_version(const uint8_t *, size_t, char out[256]);
#endif
