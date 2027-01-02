/* Apple Event Terminology Extension ('aete'). Pascal strings may start on
   odd bytes. Words and four-character codes always start on even bytes.
   Validate the whole resource before emitting a page. Never cast file data
   to a struct or allocate based on counts from the application. */
#include "terminology.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    const uint8_t *bytes;
    size_t size, pos;
    bool bad, plain;
    uint32_t count, offset, limit, written;
    Output *out;
} Reader;

static const uint8_t *take(Reader *r, size_t count) {
    if (r->bad || count > r->size - r->pos) {
        r->bad = true;
        return NULL;
    }
    const uint8_t *p = r->bytes + r->pos;
    r->pos += count;
    return p;
}
static void align_word(Reader *r) {
    take(r, r->pos & 1);
}
static unsigned word(Reader *r) {
    align_word(r);
    const uint8_t *p = take(r, 2);
    return p ? (p[0] << 8) | p[1] : 0;
}
static const uint8_t *code(Reader *r) {
    align_word(r);
    return take(r, 4);
}
static const uint8_t *string(Reader *r) {
    const uint8_t *p = take(r, 1);
    return p && take(r, *p) ? p : NULL;
}
static void data_type(Reader *r) {
    code(r);
    string(r);
    word(r);
}

static void entry(Reader *r, const uint8_t *suite, bool command) {
    const uint8_t *name = string(r), *description, *eventClass = NULL, *id;
    if (command) {
        description = string(r);
        eventClass = code(r);
        id = code(r);
        data_type(r); /* return type */
        data_type(r); /* direct parameter */
    } else {
        id = code(r);
        description = string(r);
    }
    unsigned count = word(r);
    if (r->bad)
        return;
    Output *out = r->out;
    bool show = out && r->count >= r->offset && r->written < r->limit;
    ++r->count;
    if (show && r->plain) {
        ++r->written;
        puts_json(out, command ? "\\nCommand " : "\\nClass ");
        escape_mac(out, name + 1, *name);
        puts_json(out, " (");
        escape_mac(out, suite + 1, *suite);
        puts_json(out, ") ");
        escape_mac(out, description + 1, *description);
    } else if (show) {
        if (r->written++)
            puts_json(out, ",");
        print_json(out, "{\"kind\":\"%s\",\"suite\":", command ? "command" : "class");
        quote_mac(out, suite + 1, *suite);
        puts_json(out, ",\"name\":");
        quote_mac(out, name + 1, *name);
        puts_json(out, ",\"code\":");
        quote_mac(out, id, 4);
        if (command) {
            puts_json(out, ",\"eventClass\":");
            quote_mac(out, eventClass, 4);
        }
        puts_json(out, ",\"description\":");
        quote_mac(out, description + 1, *description);
        print_json(out, ",\"%s\":[", command ? "parameters" : "properties");
    }
    enum { MaxMembers = 16 };
    for (unsigned i = 0; i < count && !r->bad; ++i) {
        const uint8_t *member = string(r);
        code(r);
        data_type(r);
        if (show && !r->bad && i < MaxMembers) {
            if (r->plain) {
                puts_json(out, i ? ", " : (command ? " | Parameters: " : " | Properties: "));
                escape_mac(out, member + 1, *member);
            } else {
                if (i)
                    puts_json(out, ",");
                quote_mac(out, member + 1, *member);
            }
        }
    }
    if (show && r->plain && count > MaxMembers)
        puts_json(out, ", ...");
    if (show && !r->plain)
        print_json(out, "],\"membersTruncated\":%s}", json_bool(count > MaxMembers));
    if (!command) {
        for (unsigned n = word(r); n && !r->bad; --n) {
            code(r); /* element class and supported key forms */
            take(r, word(r) * 4u);
        }
    }
}
static void terms(Reader *r) {
    for (unsigned n = word(r); n && !r->bad; --n) {
        string(r);
        code(r);
        string(r);
        align_word(r);
    }
}
static void parse(Reader *r) {
    word(r); /* version */
    word(r); /* language */
    if (word(r) != 0) /* only Roman script */
        r->bad = true;
    for (unsigned n = word(r); n && !r->bad; --n) {
        const uint8_t *suite = string(r);
        string(r);
        code(r);
        word(r);
        word(r);
        for (unsigned i = word(r); i && !r->bad; --i)
            entry(r, suite, true);
        for (unsigned i = word(r); i && !r->bad; --i)
            entry(r, suite, false);
        terms(r); /* comparisons */
        for (unsigned i = word(r); i && !r->bad; --i) {
            code(r);
            terms(r); /* enumerators */
        }
    }
}

void terminology(const uint8_t *data, size_t size, uint32_t offset, uint32_t limit,
                 bool dynamic, Output *out) {
    Reader r = {.bytes = data, .size = size, .offset = offset, .limit = limit};
    if (data && size <= MaxTerminology)
        parse(&r);
    else
        r.bad = true;
    if (r.bad || r.pos != size) {
        error_result(out, "Invalid, oversized or non-Roman AppleScript dictionary.");
        return;
    }
    if (!r.count) {
        error_result(out, "The application dictionary declares no commands or classes.");
        return;
    }
    char summary[180];
    uint32_t shown = offset < r.count ? r.count - offset : 0;
    if (shown > limit)
        shown = limit;
    snprintf(summary, sizeof summary,
             "AppleScript dictionary: %lu of %lu commands and classes.%s",
             (unsigned long)shown, (unsigned long)r.count,
             dynamic ? " Dynamic terminology (scsz 0x8000) may add terms at runtime." : "");
    /* Text-only clients still need usable terminology. Walk the same
       locked resource again, with no second copy in the heap. */
    print_json(out, "\"content\":[{\"type\":\"text\",\"text\":\"%s", summary);
    r.pos = r.count = 0;
    r.out = out;
    r.plain = true;
    parse(&r);
    puts_json(out, "\"}]");
    print_json(out, ",\"structuredContent\":{\"total\":%lu,\"offset\":%lu,\"dynamicTerminology\":%s,\"entries\":[",
               (unsigned long)r.count, (unsigned long)offset, json_bool(dynamic));
    r.pos = r.count = r.written = 0;
    r.plain = false;
    parse(&r);
    puts_json(out, "],\"nextOffset\":");
    if (offset < r.count && r.written < r.count - offset)
        print_json(out, "%lu", (unsigned long)(offset + r.written));
    else
        puts_json(out, "null");
    puts_json(out, "}");
}
