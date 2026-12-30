#include "json_view.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void split_pages(void) {
    const char input[] = " { \"key\" \n: [ \"a\\\"b\\\\c  :{}\", -1.20e+3, true,false,null,{},[] ],"
                         " \"next\" : { \"text\" : \"\\n\\u00e9\" } } ";
    const char expected[] = "{\r  \"key\": [\r    \"a\\\"b\\\\c  :{}\",\r    -1.20e+3,\r    true,"
                            "\r    false,\r    null,\r    {},\r    []\r  ],"
                            "\r  \"next\": {\r    \"text\": \"\\n\\u00e9\"\r  }\r}";
    JsonView full, p;
    JsonCursor c = {0};
    assert(json_view(&c, input, strlen(input), &full));
    assert(full.length == strlen(expected) && !memcmp(full.text, expected, full.length));
    const unsigned colors[] = {JsonKey, JsonString, JsonLiteral, JsonLiteral, JsonLiteral,
                               JsonLiteral, JsonKey, JsonKey, JsonString};
    unsigned char palette[sizeof expected] = {0};
    assert(full.count == sizeof colors / sizeof *colors);
    for (unsigned i = 0; i < full.count; i++) {
        JsonSpan s = full.spans[i];
        assert(s.color == colors[i] && s.start < s.end && s.end <= full.length);
        memset(palette + s.start, s.color, s.end - s.start);
    }
    /* Split at every possible byte, including an escaped quote or exponent. */
    for (unsigned split = 0; split <= strlen(input); split++) {
        c = (JsonCursor){0};
        unsigned pos = 0;
        for (int part = 0; part < 2; part++) {
            unsigned start = part ? split : 0;
            unsigned n = part ? strlen(input) - split : split;
            bool ok = json_view(&c, input + start, n, &p);
            assert(ok == (p.length > 0));
            assert(pos + p.length <= full.length && !memcmp(p.text, expected + pos, p.length));
            unsigned char page[sizeof expected] = {0};
            for (unsigned i = 0; i < p.count; i++) {
                JsonSpan s = p.spans[i];
                assert(s.start < s.end && s.end <= p.length);
                memset(page + s.start, s.color, s.end - s.start);
            }
            assert(!memcmp(page, palette + pos, p.length));
            pos += p.length;
        }
        assert(pos == full.length && !c.depth && !c.token && !c.escaped);
    }
}

static void limits(void) {
    JsonCursor c = {0};
    JsonView v;
    char page[2048];
    memset(page, '[', sizeof page);
    assert(!json_view(&c, page, sizeof page, &v));
    assert(c.depth == sizeof page);
    memset(page, ']', sizeof page);
    assert(!json_view(&c, page, sizeof page, &v));
    assert(!c.depth);
    /* No formatting buffer on the first page. The following page still
       starts in a string and the key that follows it has the correct style. */
    assert(!json_view(&c, "{\"file\":\"ab\\", 12, NULL));
    const char tail[] = "\"cd\",\"k\":1}";
    assert(json_view(&c, tail, strlen(tail), &v));
    assert(v.count == 3 && v.spans[0].color == JsonString && v.spans[1].color == JsonKey);
    strcpy(page, "[0");
    for (unsigned i = 0; i < 150; i++)
        strcat(page, ",1");
    strcat(page, "]");
    assert(json_view(&c, page, strlen(page), &v));
    assert(!v.count && v.length > strlen(page) && v.text[v.length - 1] == ']');
}

int main(void) {
    split_pages();
    limits();
    puts("PASS JSON display, colors, every byte split, bounded fallback and low memory");
    return 0;
}
