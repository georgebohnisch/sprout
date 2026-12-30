/* Construct the request from a numeric asset ID. Never use URLs, release
   notes or executable names supplied in the JSON. */
#include "release.h"
#include <string.h>
#include <stdio.h>
#include <yyjson.h>

static bool version_number(const char *s, uint64_t *out) {
    uint64_t n = 0;
    for (unsigned i = 0; i < 3; i++) {
        if (i && *s++ != '.')
            return false;
        if (*s < '0' || *s > '9' || (*s == '0' && s[1] >= '0' && s[1] <= '9'))
            return false;
        unsigned v = 0;
        do {
            v = v * 10 + (unsigned)(*s++ - '0');
            if (v > 9999)
                return false;
        } while (*s >= '0' && *s <= '9');
        n = n * 10000 + v;
    }
    *out = n;
    return !*s;
}

int compare_release(const char *a, const char *b) {
    uint64_t x, y;
    if (!version_number(a, &x) || !version_number(b, &y))
        return 0;
    return (x > y) - (x < y);
}

static bool digest(yyjson_val *value, uint8_t out[32]) {
    const char *s = yyjson_get_str(value);
    if (!s || yyjson_get_len(value) != 71 || memcmp(s, "sha256:", 7))
        return false;
    for (int i = 0; i < 64; i++) {
        char c = s[7 + i];
        int n = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (n < 0)
            return false;
        if (i & 1) out[i / 2] |= n;
        else out[i / 2] = n << 4;
    }
    return true;
}

static bool published(yyjson_val *root, Release *out) {
    yyjson_val *tag = yyjson_obj_get(root, "tag_name");
    const char *s = yyjson_get_str(tag);
    uint64_t n;
    if (!s || *s != 'v' || strlen(s) != yyjson_get_len(tag) || !version_number(s + 1, &n) ||
        !yyjson_is_false(yyjson_obj_get(root, "draft")) ||
        !yyjson_is_false(yyjson_obj_get(root, "prerelease")))
        return false;
    char binary[32];
    snprintf(binary, sizeof binary, "Sprout-%s.bin", s + 1);
    yyjson_val *asset, *assets = yyjson_obj_get(root, "assets");
    size_t i, count;
    yyjson_arr_foreach(assets, i, count, asset) {
        uint64_t id = yyjson_get_uint(yyjson_obj_get(asset, "id"));
        uint64_t size = yyjson_get_uint(yyjson_obj_get(asset, "size"));
        if (id && size >= 128 && size <= 128u * 1024 * 1024 &&
            yyjson_equals_str(yyjson_obj_get(asset, "name"), binary) &&
            yyjson_equals_str(yyjson_obj_get(asset, "state"), "uploaded") &&
            digest(yyjson_obj_get(asset, "digest"), out->sha256)) {
            strcpy(out->version, s + 1);
            out->id = id;
            out->size = size;
            return true;
        }
    }
    return false;
}

/* Caller supplies writable storage with YYJSON_PADDING_SIZE bytes to spare. */
bool read_release(char *json, size_t length, Release *release) {
    if (!length || length > ReleaseLimit)
        return false;
    yyjson_doc *doc = yyjson_read_opts(json, length, YYJSON_READ_INSITU, NULL, NULL);
    if (!doc)
        return false;
    Release parsed = {0};
    bool ok = published(yyjson_doc_get_root(doc), &parsed);
    yyjson_doc_free(doc);
    if (ok)
        *release = parsed;
    return ok;
}

/* ClassicNet drops long optional header fields. Read just Location from
   the original, already parsed header block without enlarging every slot. */
bool asset_redirect(const char *headers, size_t length, char path[AssetPathSize]) {
    static const char url[] = "https://" ASSET_HOST "/github-production-release-asset/";
    static const char field[] = "location:";
    const char *p = headers, *end = p + length;
    bool found = false;
    while (p < end) {
        const char *nl = memchr(p, '\n', end - p);
        if (!nl || nl == p || nl[-1] != '\r')
            return false;
        const char *e = nl - 1, *s = p;
        p = nl + 1;
        if (s == e)
            return found && p == end;
        unsigned i = 0;
        while (i < sizeof field - 1 && s < e && (*s | 32) == field[i]) {
            ++i;
            ++s;
        }
        if (i != sizeof field - 1)
            continue;
        while (s < e && (*s == ' ' || *s == '\t'))
            s++;
        if (found || e - s <= (int)sizeof url - 1 || memcmp(s, url, sizeof url - 1))
            return false;
        s += sizeof("https://" ASSET_HOST) - 1;
        if (e - s >= AssetPathSize)
            return false;
        for (const char *c = s; c < e; c++)
            if (*c <= ' ' || *c > '~' || *c == '#' || *c == '\\')
                return false;
        memcpy(path, s, e - s);
        path[e - s] = 0;
        found = true;
    }
    return false;
}

/* Launch is independent of the previous run. Unsigned subtraction also
   handles a TickCount wrap while Sprout stays open. */
bool release_due(uint32_t ticks, uint32_t last, bool checked) {
    return !checked || (uint32_t)(ticks - last) >= 86400u * 60u;
}
