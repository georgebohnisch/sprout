#ifndef SPROUT_JSON_VIEW_H
#define SPROUT_JSON_VIEW_H

#include <stdbool.h>
#include <stdint.h>

/* Only layout state crosses the viewer's 2 KiB page boundaries. */
typedef struct {
    uint32_t objects;
    uint16_t depth;
    char previous;
    uint8_t token;
    bool escaped;
} JsonCursor;

enum { JsonPlain, JsonKey, JsonString, JsonLiteral };
enum { JsonSpanLimit = 128 };
typedef struct {
    uint16_t start, end;
    uint8_t color;
} JsonSpan;
typedef struct {
    char text[8192];
    JsonSpan spans[JsonSpanLimit];
    unsigned length, count;
} JsonView;

/* Advances the cursor even when the caller must display the original page. */
bool json_view(JsonCursor *cursor, const char *page, unsigned size, JsonView *view);

#endif
