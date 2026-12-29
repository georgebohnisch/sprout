#ifndef CLASSIC_RESOURCE_MAP_H
#define CLASSIC_RESOURCE_MAP_H
#include "kit.h"

/* A reader is tied to a single open fork. No Resource Manager lookup chain
   or application-supplied decompressor participates in inspection. */
typedef bool (*ReadRange)(void *, uint32_t, void *, uint32_t);
typedef struct {
    void *context;
    ReadRange read;
    uint32_t length;
} ResourceFork;
typedef struct {
    uint8_t type[4], name[256], attributes;
    int16_t id;
    uint32_t offset, bytes;
} ResourceEntry;
typedef struct {
    ResourceEntry rows[32];
    uint32_t count, total;
} ResourcePage;

bool resource_page(ResourceFork *, const char *type, const int16_t *id,
                   uint32_t skip, unsigned limit, ResourcePage *);
const char *replace_once(char *text, size_t length, const char *from, const char *to);
#endif
