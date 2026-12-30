#include "json_view.h"
#include <stddef.h>

/* Accepted requests are already validated. Reflow just the whitespace on the
   visible page, preserving escape sequences, number spellings and key order. */
static void append(JsonView *v, char ch, unsigned color) {
    if (!v)
        return;
    unsigned pos = v->length++;
    if (pos >= sizeof v->text)
        return;
    v->text[pos] = ch;
    if (!color || v->count > JsonSpanLimit)
        return;
    JsonSpan *prev = v->count ? &v->spans[v->count - 1] : NULL;
    if (prev && prev->end == pos && prev->color == color)
        prev->end++;
    else if (v->count < JsonSpanLimit)
        v->spans[v->count++] = (JsonSpan){pos, pos + 1, color};
    else
        v->count++; /* Too many style runs. Keep the indentation in plain text. */
}

static void indent(JsonView *v, unsigned depth) {
    append(v, '\r', JsonPlain);
    /* Leave room for the value in the 59-column Monaco view. */
    for (unsigned i = 0; i < depth && i < 12; i++) {
        append(v, ' ', JsonPlain);
        append(v, ' ', JsonPlain);
    }
}

bool json_view(JsonCursor *c, const char *page, unsigned size, JsonView *v) {
    if (v)
        v->length = v->count = 0;
    for (unsigned i = 0; i < size; i++) {
        char ch = page[i];
        if (c->token == JsonKey || c->token == JsonString) {
            append(v, ch, c->token);
            if (!c->escaped && ch == '"')
                c->token = JsonPlain;
            c->escaped = !c->escaped && ch == '\\';
            continue;
        }
        bool space = ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t';
        bool close = ch == ']' || ch == '}';
        if (c->token == JsonLiteral && !space && ch != ',' && !close) {
            append(v, ch, JsonLiteral);
            continue;
        }
        c->token = JsonPlain;
        if (space)
            continue;
        bool first = c->previous == '{' || c->previous == '[';
        if (close) {
            if (c->depth)
                c->depth--;
            if (!first)
                indent(v, c->depth);
        } else if (first || c->previous == ',')
            indent(v, c->depth);
        else if (c->previous == ':')
            append(v, ' ', JsonPlain);

        if (ch == '{' || ch == '[') {
            if (c->depth < 32) {
                uint32_t bit = 1UL << c->depth;
                c->objects = ch == '{' ? c->objects | bit : c->objects & ~bit;
            }
            c->depth++;
        } else if (ch == '"') {
            bool object = c->depth && c->depth <= 32 && (c->objects & (1UL << (c->depth - 1)));
            c->token = object && c->previous != ':' ? JsonKey : JsonString;
        } else if (!close && ch != ':' && ch != ',')
            c->token = JsonLiteral;
        append(v, ch, c->token);
        c->previous = c->token ? 'v' : ch; /* Keep punctuation only. */
    }
    if (!v || !v->length || v->length > sizeof v->text)
        return false;
    if (v->count > JsonSpanLimit)
        v->count = 0;
    return true;
}
