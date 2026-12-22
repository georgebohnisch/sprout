/* Fixed vectors only. Never print real screen, process, file or scrap data. */
#include "bench.h"
#include "yyjson.h"
#include <stdarg.h>
#include <zlib.h>

#define CHECK(t, expr) record(T_##t, (expr), __LINE__)
#define VERIFY(expr) guard((expr), __LINE__)
static char request[KitLimit + 4], response[KitLimit + 1];
static size_t size;
static yyjson_doc *doc;
static yyjson_val *result, *content, *structured;
static const char *text;
static char directory[80], source[96], dest[96];

static bool capture(void *ctx, const void *bytes, size_t n) {
    (void)ctx;
    if (n > KitLimit - size)
        return false;
    memcpy(response + size, bytes, n);
    size += n;
    response[size] = 0;
    return true;
}
static bool execute(void) {
    size = 0;
    response[0] = 0;
    text = "";
    result = content = structured = NULL;
    if (doc)
        yyjson_doc_free(doc);
    doc = NULL;
    Output out = {capture, NULL, false};
    if (!kit_fixture(request, strlen(request), &out) || !size)
        return false;
    doc = yyjson_read(response, size, 0);
    yyjson_val *root = yyjson_doc_get_root(doc);
    if (!yyjson_equals_str(yyjson_obj_get(root, "jsonrpc"), "2.0") ||
        yyjson_get_int(yyjson_obj_get(root, "id")) != 9)
        return false;
    result = yyjson_obj_get(root, "result");
    content = yyjson_arr_get_first(yyjson_obj_get(result, "content"));
    structured = yyjson_obj_get(result, "structuredContent");
    const char *s = yyjson_get_str(yyjson_obj_get(content, "text"));
    if (s)
        text = s;
    return result && !yyjson_is_true(yyjson_obj_get(result, "isError"));
}
static bool call(enum ToolID id, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static bool call(enum ToolID id, const char *fmt, ...) {
    if (!bench_consent())
        return false;
    int start = snprintf(request, sizeof request,
                         "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/"
                         "call\",\"params\":{\"name\":\"classic_mac_%s\",\"arguments\":",
                         tools[id].name);
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(request + start, KitLimit - start, fmt, args);
    va_end(args);
    if (n < 0 || start + n + 2 > KitLimit)
        return false;
    strcpy(request + start + n, "}}");
    return execute() && content;
}
static bool front(const char *title) {
    for (int i = 0; i < 30 && bench_consent(); i++) {
        wait_ticks(5);
        if (call(T_Heartbeat, "{}") && strstr(text, title))
            return true;
    }
    return false;
}
static bool window_has(const char *s) {
    for (int i = 0; i < 6 && bench_consent(); i++) {
        wait_ticks(6);
        if (call(T_FrontWindow, "{}") && strstr(text, s))
            return true;
    }
    return false;
}
static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static bool swatch(unsigned step) {
    Point p = test_crop();
    if (!call(T_Screen, "{\"x\":%d,\"y\":%d,\"width\":128,\"height\":32,\"step\":%u}", p.h, p.v,
              step) ||
        !yyjson_equals_str(yyjson_obj_get(content, "type"), "image") ||
        !yyjson_equals_str(yyjson_obj_get(content, "mimeType"), "image/png"))
        return false;
    uint8_t *b = (uint8_t *)yyjson_get_str(yyjson_obj_get(content, "data"));
    size_t n;
    if (!b || !decode64((char *)b, &n) || n < 57 || memcmp(b, "\211PNG\r\n\032\n", 8))
        return false;
    unsigned w = 128 / step, h = 32 / step;
    if (be32(b + 16) != w || be32(b + 20) != h || b[24] != 8 || b[25] != 2)
        return false;
    size_t off = 8, used = 0;
    while (off + 12 <= n) {
        uint32_t len = be32(b + off);
        if (len > n - off - 12 || crc32(0, b + off + 4, len + 4) != be32(b + off + 8 + len))
            return false;
        if (!memcmp(b + off + 4, "IDAT", 4)) {
            memmove(b + used, b + off + 8, len);
            used += len;
        }
        off += len + 12;
    }
    static uint8_t pixels[32 * (1 + 128 * 3)];
    uLongf length = sizeof pixels;
    if (off != n || uncompress(pixels, &length, b, used) != Z_OK || length != h * (1 + w * 3))
        return false;
    for (unsigned y = 0; y < h; y++) {
        const uint8_t *row = pixels + y * (1 + w * 3);
        if (row[0])
            return false;
        for (unsigned x = 0; x < w * 3; x++)
            if (row[x + 1] != (x < w * 3 / 2 ? 0 : 255))
                return false;
    }
    return true;
}

static uint8_t sample[36864];
static char encoded[43693];
static bool collect(void *ctx, const void *bytes, size_t n) {
    unsigned *p = ctx;
    if (*p + n >= sizeof encoded)
        return false;
    memcpy(encoded + *p, bytes, n);
    *p += n;
    encoded[*p] = 0;
    return true;
}
static bool send_block(uint32_t off, uint32_t total, uint32_t n) {
    unsigned count = 0;
    Output out = {collect, &count, false};
    Encoder enc = {.out = &out};
    if (!base64_add(&enc, sample + off, n) || !base64_end(&enc))
        return false;
    return call(T_Upload,
                "{\"filename\":\"Forks.bin\",\"path\":\"%s\",\"data\":\"%s\","
                "\"total\":%lu,\"offset\":%lu}",
                dest, encoded, (unsigned long)total, (unsigned long)off) &&
           yyjson_get_uint(yyjson_obj_get(structured, "nextOffset")) == off + n &&
           yyjson_is_true(yyjson_obj_get(structured, "eof")) == (off + n == total);
}
static bool compare_file(uint32_t total, const ForkInfo *fi) {
    for (uint32_t off = 0; off < total;) {
        if (!call(T_Download,
                  "{\"filename\":\"Forks.bin\",\"path\":\"%s\",\"offset\":%lu,\"length\":21531}", dest,
                  (unsigned long)off))
            return false;
        char *data = (char *)yyjson_get_str(yyjson_obj_get(structured, "data"));
        size_t n;
        if (!data || !decode64(data, &n) || !n || n > total - off ||
            yyjson_get_uint(yyjson_obj_get(structured, "total")) != total ||
            yyjson_get_uint(yyjson_obj_get(structured, "nextOffset")) != off + n ||
            yyjson_is_true(yyjson_obj_get(structured, "eof")) != (off + n == total))
            return false;
        unsigned skip = 0;
        if (!off) {
            ForkInfo got;
            if (n < 128 || !macbinary_parse((uint8_t *)data, total, &got) || got.data != fi->data ||
                got.resources != fi->resources || memcmp(got.kind, fi->kind, 4) ||
                memcmp(got.creator, fi->creator, 4))
                return false;
            skip = 128;
        }
        if (memcmp(sample + off + skip, data + skip, n - skip))
            return false;
        off += n;
    }
    return true;
}
static void forks(void) {
    ForkInfo fi = {{'T', 'E', 'X', 'T'}, {'T', 's', 't', '9'}, 33001, 157, 0};
    uint32_t rf = 128 + fi.data + pad128(fi.data), total = rf + fi.resources + pad128(fi.resources);
    memset(sample, 0, sizeof sample);
    for (uint32_t i = 0; i < fi.data; i++)
        sample[128 + i] = (uint8_t)(i * 23 + 9);
    for (uint32_t i = 0; i < fi.resources; i++)
        sample[rf + i] = (uint8_t)(i * 17 + 1);
    VERIFY(macbinary_header(sample, "Forks", &fi));
    sample[124] ^= 1;
    VERIFY(!send_block(0, total, KitBlock) || !send_block(KitBlock, total, total - KitBlock));
    sample[124] ^= 1;
    bool ok = send_block(0, total, KitBlock);
    if (ok) {
        VERIFY(!send_block(KitBlock - 1, total, total - KitBlock + 1));
        VERIFY(call(T_Folder, "{\"path\":\"%s:\"}", directory) && !strstr(text, "Forks\t"));
        ok = send_block(KitBlock, total, total - KitBlock);
    }
    CHECK(Upload, ok && call(T_Folder, "{\"path\":\"%s:\"}", directory) && strstr(text, "TEXT/Tst9") &&
                      strstr(text, "33001 + 157 bytes"));
    if (!ok)
        return;
    CHECK(Download, compare_file(total, &fi));
    VERIFY(!call(T_Download, "{\"path\":\"%s\",\"filename\":\"raw\",\"macbinary\":false}", dest));
    VERIFY(call(T_WriteText, "{\"path\":\"%s\",\"text\":\"New\",\"overwrite\":true}", dest));
    memmove(sample + 256, sample + rf, fi.resources);
    memset(sample + 128, 0, 128);
    memcpy(sample + 128, "New", 3);
    memset(sample + 256 + fi.resources, 0, pad128(fi.resources));
    fi.data = 3;
    VERIFY(compare_file(512, &fi));
    VERIFY(call(T_Upload,
                "{\"filename\":\"raw\",\"path\":\"%s:Raw\",\"data\":\"AAEC/w==\",\"macbinary\":false}",
                directory));
    VERIFY(
        call(T_Download, "{\"filename\":\"raw\",\"path\":\"%s:Raw\",\"macbinary\":false}", directory) &&
        yyjson_equals_str(yyjson_obj_get(structured, "data"), "AAEC/w=="));
    VERIFY(call(T_Upload,
                "{\"filename\":\"raw\",\"path\":\"%s:Raw\",\"data\":\"Ag==\",\"total\":3,\"macbinary\":"
                "false,\"overwrite\":true}",
                directory));
    discard_upload();
    VERIFY(
        call(T_Download, "{\"filename\":\"raw\",\"path\":\"%s:Raw\",\"macbinary\":false}", directory) &&
        yyjson_equals_str(yyjson_obj_get(structured, "data"), "AAEC/w=="));
    VERIFY(call(T_Folder, "{\"path\":\"%s:\"}", directory) && !strstr(text, "Kit-") &&
           !strstr(text, "CMCP-"));
}
static void files(void) {
    snprintf(directory, sizeof directory, "Untitled:Bench %08lx", (unsigned long)TickCount());
    snprintf(source, sizeof source, "%s:Source.c", directory);
    snprintf(dest, sizeof dest, "%s:Forks", directory);
    bool created = call(T_CreateFolder, "{\"path\":\"%s\"}", directory);
    CHECK(CreateFolder, created);
    if (!created)
        return;
    CHECK(WriteText,
          call(T_WriteText, "{\"path\":\"%s\",\"text\":\"caf\\u00e9\\r\\nline 2\"}", source));
    VERIFY(!call(T_WriteText, "{\"path\":\"%s\",\"text\":\"replacement\"}", source));
    CHECK(ReadText,
          call(T_ReadText, "{\"path\":\"%s\"}", source) && !strcmp(text, "caf\xc3\xa9\nline 2"));
    VERIFY(call(T_ReadText, "{\"path\":\"%s\",\"offset\":5,\"length\":4}", source) &&
           !strcmp(text, "line"));
    CHECK(Folder, call(T_Folder, "{\"path\":\"%s:\"}", directory) && strstr(text, "Source.c") &&
                      strstr(text, "TEXT/ttxt"));
    forks();
}
static void ui(void) {
    if (!call(T_Processes, "{}") || strstr(text, "ToolTarget"))
        return;
    bool launched =
        call(T_Launch, "{\"path\":\"MCP Tools:ToolTarget\"}") && front("Front: ToolTarget,");
    CHECK(Launch, launched);
    if (!launched)
        return;
    CHECK(Windows, call(T_Windows, "{}") && strstr(text, "Fixture O"));
    CHECK(FrontWindow, window_has("Fixture O"));
    CHECK(Menus, call(T_Menus, "{}") && strstr(text, "File"));
    CHECK(MenuItems, call(T_MenuItems, "{\"menu\":\"File\"}") && strstr(text, "Mark\tM"));
    bool initial = window_has("Fixture O1");
    CHECK(AppleEventTool, call(T_AppleEventTool, "{\"app\":\"ToolTarget\",\"event\":\"oapp\"}") &&
                              window_has(initial ? "Fixture O2" : "Fixture O1"));
    CHECK(OpenDocument, *source &&
                            call(T_OpenDocument, "{\"app\":\"ToolTarget\",\"path\":\"%s\"}", source) &&
                            window_has(" D1 "));
    if (!front("Front: ToolTarget,"))
        return;
    CHECK(MenuSelect,
          call(T_MenuSelect, "{\"menu\":\"File\",\"item\":\"Mark\"}") && window_has(" M1 "));
    CHECK(Move, call(T_Move, "{\"x\":403,\"y\":202}") && front("pointer 403,202"));
    CHECK(Click, call(T_Click, "{\"x\":245,\"y\":222}") && window_has(" C1 "));
    CHECK(Drag, call(T_Drag, "{\"x1\":270,\"y1\":240,\"x2\":376,\"y2\":280}") && window_has(" G1 "));
    if (!front("Front: ToolTarget,"))
        return;
    CHECK(TypeText, call(T_TypeText, "{\"text\":\"Hello 9\"}") && window_has(" T7"));
    CHECK(Key, call(T_Key, "{\"key\":\"return\"}") && window_has(" K1 "));
    CHECK(Activate, call(T_Activate, "{\"name\":\"ToolBench\"}") && front("Front: ToolBench,") &&
                        call(T_Activate, "{\"name\":\"ToolTarget\"}") && front("Front: ToolTarget,"));
    bool exited = call(T_QuitApp, "{\"name\":\"ToolTarget\"}");
    for (int i = 0; exited && i < 20; i++) {
        wait_ticks(6);
        if (call(T_Processes, "{}") && !strstr(text, "ToolTarget"))
            break;
    }
    CHECK(QuitApp, exited && call(T_Processes, "{}") && !strstr(text, "ToolTarget"));
}
void exercise(void) {
    strcpy(request, "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/list\"}");
    Output out = {capture, NULL, false};
    VERIFY(!kit_remote(request, strlen(request), &out) && !size);
    VERIFY(execute() && yyjson_arr_size(yyjson_obj_get(result, "tools")) == ToolCount);
    CHECK(Targets, call(T_Targets, "{}") && !strcmp(text, "local: pong"));
    CHECK(Ping, call(T_Ping, "{\"target\":\"local\"}") && !strcmp(text, "pong"));
    CHECK(Heartbeat, front("Front: ToolBench,"));
    CHECK(AboutMac,
          call(T_AboutMac, "{}") && strstr(text, "Mac OS 9.2.1") && strstr(text, "98304 KiB"));
    CHECK(Processes, call(T_Processes, "{}") && strstr(text, "ToolBench") && strstr(text, "Finder"));
    CHECK(Volumes, call(T_Volumes, "{}") && (strstr(text, "Untitled:") || strstr(text, "untitled:")) &&
                       strstr(text, "MCP Tools:"));
    CHECK(Screen, swatch(1) && swatch(2) && swatch(4));
    bool wrote = call(T_SetClip, "{\"text\":\"Test scrap \\u00e9\\n\"}");
    CHECK(SetClip, wrote);
    CHECK(GetClip, wrote && call(T_GetClip, "{}") && !strcmp(text, "Test scrap \xc3\xa9\n"));
    files();
    ui();
    if (doc)
        yyjson_doc_free(doc);
    doc = NULL;
}
