#include "kit.h"
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <ctype.h>

static const uint16_t roman[128] = {
    0xc4,   0xc5,   0xc7,   0xc9,   0xd1,   0xd6,  0xdc,   0xe1,   0xe0,   0xe2,   0xe4,   0xe3,
    0xe5,   0xe7,   0xe9,   0xe8,   0xea,   0xeb,  0xed,   0xec,   0xee,   0xef,   0xf1,   0xf3,
    0xf2,   0xf4,   0xf6,   0xf5,   0xfa,   0xf9,  0xfb,   0xfc,   0x2020, 0xb0,   0xa2,   0xa3,
    0xa7,   0x2022, 0xb6,   0xdf,   0xae,   0xa9,  0x2122, 0xb4,   0xa8,   0x2260, 0xc6,   0xd8,
    0x221e, 0xb1,   0x2264, 0x2265, 0xa5,   0xb5,  0x2202, 0x2211, 0x220f, 0x3c0,  0x222b, 0xaa,
    0xba,   0x3a9,  0xe6,   0xf8,   0xbf,   0xa1,  0xac,   0x221a, 0x192,  0x2248, 0x2206, 0xab,
    0xbb,   0x2026, 0xa0,   0xc0,   0xc3,   0xd5,  0x152,  0x153,  0x2013, 0x2014, 0x201c, 0x201d,
    0x2018, 0x2019, 0xf7,   0x25ca, 0xff,   0x178, 0x2044, 0x20ac, 0x2039, 0x203a, 0xfb01, 0xfb02,
    0x2021, 0xb7,   0x201a, 0x201e, 0x2030, 0xc2,  0xca,   0xc1,   0xcb,   0xc8,   0xcd,   0xce,
    0xcf,   0xcc,   0xd3,   0xd4,   0xf8ff, 0xd2,  0xda,   0xdb,   0xd9,   0x131,  0x2c6,  0x2dc,
    0xaf,   0x2d8,  0x2d9,  0x2da,  0xb8,   0x2dd, 0x2db,  0x2c7};

bool to_mac(char *s, size_t n) {
    uint8_t *d = (uint8_t *)s;
    for (size_t i = 0; i < n; i++) {
        uint32_t c = (uint8_t)s[i];
        if (!c)
            return false;
        if (c < 128) {
            if (c == '\r' && i + 1 < n && s[i + 1] == '\n')
                i++;
            *d++ = c == '\n' ? '\r' : c;
        } else {
            if (c < 194 || c >= 240)
                return false;
            unsigned k = c < 224 ? 1 : 2;
            c &= k == 1 ? 31 : 15;
            while (k--) {
                if (++i >= n || (s[i] & 192) != 128)
                    return false;
                c = (c << 6) | (s[i] & 63);
            }
            if (c < 128)
                return false;
            int j = 0;
            while (j < 128 && roman[j] != c)
                j++;
            if (j == 128)
                return false;
            *d++ = 128 + j;
        }
    }
    *d = 0;
    return true;
}
bool emit(Output *o, const void *p, size_t n) {
    if (!o->failed && n && !o->write(o->context, p, n))
        o->failed = true;
    return !o->failed;
}
bool puts_json(Output *o, const char *s) {
    return emit(o, s, strlen(s));
}
bool print_json(Output *o, const char *fmt, ...) {
    char b[256];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(b, sizeof b, fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof b)
        o->failed = true;
    return !o->failed && emit(o, b, n);
}
/* Escape runs of Mac Roman directly into the result. No UTF-8 copy of a scrap. */
bool escape_mac(Output *o, const void *bytes, size_t len) {
    const uint8_t *s = bytes;
    for (size_t i = 0; i < len && !o->failed;) {
        size_t start = i;
        while (i < len && s[i] >= 32 && s[i] < 127 && s[i] != '\\' && s[i] != '"')
            ++i;
        if (i > start)
            emit(o, s + start, i - start);
        if (i == len)
            break;
        uint16_t c = s[i++];
        if (c == '\r' || c == '\n')
            puts_json(o, "\\n");
        else if (c == '"')
            puts_json(o, "\\\"");
        else if (c == '\\')
            puts_json(o, "\\\\");
        else if (c >= 128) {
            c = roman[c - 128];
            uint8_t b[3];
            int p = 0;
            if (c < 2048)
                b[p++] = 192 | (c >> 6);
            else {
                b[p++] = 224 | (c >> 12);
                b[p++] = 128 | ((c >> 6) & 63);
            }
            b[p++] = 128 | (c & 63);
            emit(o, b, p);
        } else
            print_json(o, "\\u%04x", (unsigned)c);
    }
    return !o->failed;
}
bool quote_mac(Output *o, const void *bytes, size_t len) {
    return puts_json(o, "\"") && escape_mac(o, bytes, len) && puts_json(o, "\"");
}
bool begin_content(Output *o) {
#ifdef CLASSIC_MCP
    if (o->after_action)
        return puts_json(o, ",");
#endif
    return puts_json(o, "\"content\":[");
}
void text_result(Output *o, const void *data, size_t n, bool error) {
#ifdef CLASSIC_MCP
    if (error && o->after_action) {
        /* A failed observation must never invite replay of successful input. */
        puts_json(o, ",{\"type\":\"text\",\"text\":\"Action sent. State unavailable: ");
        escape_mac(o, data, n);
        puts_json(o, ". Do not repeat the action.\"}]");
        return;
    }
    if (error)
        activity_tool_error(data, n);
#endif
    if (error)
        puts_json(o, "\"isError\":true,");
    begin_content(o);
    puts_json(o, "{\"type\":\"text\",\"text\":");
    quote_mac(o, data, n);
    puts_json(o, "}]");
}
void error_result(Output *o, const char *s) {
    text_result(o, s, strlen(s), true);
}

static const struct {
    const char *s;
    uint8_t position, ascii;
} named[] = {{"return", 36, 13},
             {"tab", 48, 9},
             {"space", 49, 32},
             {"delete", 51, 8},
             {"escape", 53, 27},
             {"enter", 76, 3},
             {"home", 115, 1},
             {"end", 119, 4},
             {"pageup", 116, 11},
             {"pagedown", 121, 12},
             {"forwarddelete", 117, 127},
             {"left", 123, 28},
             {"right", 124, 29},
             {"down", 125, 31},
             {"up", 126, 30},
             {"f1", 122, 16},
             {"f2", 120, 16},
             {"f3", 99, 16},
             {"f4", 118, 16},
             {"f5", 96, 16},
             {"f6", 97, 16},
             {"f7", 98, 16},
             {"f8", 100, 16},
             {"f9", 101, 16},
             {"f10", 109, 16},
             {"f11", 103, 16},
             {"f12", 111, 16}};
bool key_codes(const char *key, const char *mods, int *msg, int *flags) {
    *flags = 0;
    while (*mods) {
        char word[8];
        size_t n = 0;
        while (*mods == ' ')
            mods++;
        while (*mods && *mods != ',' && *mods != ' ') {
            if (n == sizeof word - 1)
                return false;
            word[n++] = tolower((unsigned char)*mods++);
        }
        word[n] = 0;
        while (*mods == ' ')
            mods++;
        if (*mods && *mods++ != ',')
            return false;
        if (!n)
            continue;
        if (!strcmp(word, "cmd"))
            *flags |= 256;
        else if (!strcmp(word, "shift"))
            *flags |= 512;
        else if (!strcmp(word, "opt"))
            *flags |= 2048;
        else if (!strcmp(word, "ctrl"))
            *flags |= 4096;
        else
            return false;
    }
    if (!*key)
        return false;
    if (key[1] || key[0] == ' ') {
        char lower[24];
        if (strlen(key) >= sizeof lower)
            return false;
        for (int i = 0;; i++) {
            lower[i] = tolower((unsigned char)key[i]);
            if (!key[i])
                break;
        }
        for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++) {
            if (!strcmp(named[i].s, lower) || (!strcmp(lower, " ") && named[i].ascii == 32)) {
                *msg = (named[i].position << 8) | named[i].ascii;
                return true;
            }
        }
        return false;
    }
    const char positions[] = "asdfhgzxcv\0bqweryt123465=97-80]ou[ip\0lj'k;\\,/nm.\0\0`";
    const char shift[] = "!@#$%^&*()_+{}|:\"<>?~", plain[] = "1234567890-=[]\\;',./`";
    int c = (uint8_t)key[0];
    const char *p = strchr(shift, c);
    if (p || (isupper(c) && !(*flags & 256)))
        *flags |= 512;
    int base = p ? plain[p - shift] : tolower(c);
    p = memchr(positions, base, sizeof positions - 1);
    if (!p)
        return false;
    int pos = p - positions;
    p = strchr(plain, base);
    c = (*flags & 512) ? (p ? shift[p - plain] : toupper(base)) : base;
    *msg = (pos << 8) | c;
    return true;
}
