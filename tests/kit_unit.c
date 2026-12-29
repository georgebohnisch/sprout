#include "kit.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static bool approved;
static unsigned runs, yields;
static char request[KitLimit + 4];
static char buffer[1024 * 1024];
static size_t used;
static bool sink(void *ctx, const void *p, size_t size) {
    (void)ctx;
    if (size >= sizeof buffer - used)
        return false;
    memcpy(buffer + used, p, size);
    used += size;
    buffer[used] = 0;
    return true;
}
static Output out = {sink, NULL, false};
static void reset(void) {
    used = 0;
    out.failed = false;
    buffer[0] = 0;
}
bool bench_consent(void) {
    return approved;
}
void yield_tool(void) {
    yields++;
}
void run_tool(Call *c, Output *o) {
    assert(kit_live());
    ++runs;
    if (c->id == T_Screen) {
        assert(c->n[Step] == 1 && c->n[Width] == 0);
        uint8_t bad[] = {0, 1, 0, 1, 129, 1, 2};
        Output discard = {sink, NULL, false};
        size_t pos = used;
        assert(!png_packet(&discard, bad, sizeof bad, true));
        png_reset();
        used = pos;
        for (int y = 0; y < 128; y++) {
            uint8_t packet[4 + 1 + 256] = {0, 128, 0, 128, 127};
            for (int x = 0; x < 128; x++) {
                uint16_t v = (y * 1237 + x * 239 + (x * y) * 13) & 32767;
                packet[5 + x * 2] = v;
                packet[6 + x * 2] = v >> 8;
            }
            assert(png_packet(o, packet + (y ? 4 : 0), sizeof packet - (y ? 4 : 0), y == 127));
        }
        return;
    }
    if (c->id == T_WriteText) {
        assert(!strcmp(c->s[Path], "HD:Hello"));
        assert(!strcmp(c->s[Text], "caf\x8e\rMac\r9"));
        assert(!strcmp(c->s[Creator], "ttxt") && !c->n[Overwrite]);
        text_result(o, c->s[Text], strlen(c->s[Text]), false);
        return;
    }
    if (c->id == T_Upload) {
        size_t count;
        assert(decode64(c->s[Data], &count) && count == KitBlock);
        for (size_t i = 0; i < count; i++)
            assert((uint8_t)c->s[Data][i] == (uint8_t)(i * 7));
    }
    text_result(o, tools[c->id].name, strlen(tools[c->id].name), false);
}
static void run(const char *name, const char *args, bool pass) {
    int n = snprintf(request, sizeof request,
                     "{\"jsonrpc\":\"2.0\",\"method\":\"tools/"
                     "call\",\"id\":1,\"params\":{\"name\":\"%s\",\"arguments\":%s}}",
                     name, args);
    assert(n > 0 && n <= KitLimit);
    unsigned before = runs;
    reset();
    assert(!kit_remote(request, n, &out) && !used);
    assert(kit_fixture(request, n, &out));
    if (pass) {
        assert(runs == before + 1);
        puts(buffer);
    } else {
        assert(runs == before);
        assert(strstr(buffer, "\"error\""));
    }
}
int main(void) {
    strcpy(request, "{\"jsonrpc\":\"2.0\",\"method\":\"tools/list\",\"id\":\"a\\\"b\"}");
    assert(!kit_fixture(request, strlen(request), &out) && !used);
    approved = true;
    assert(!kit_remote(request, strlen(request), &out) && !used);
    assert(kit_fixture(request, strlen(request), &out));
    puts(buffer);
    assert(!kit_fixture(request, KitLimit + 1, &out));
    run("ping", "{}}} {\"malformed\":1,\"x\":{\"y\":{}", false);
    run("ping", "{\"target\":\"other\"}", false);
    run("ping", "{\"localConsent\":true,\"secure\":true}", false);
    run("list_targets", "{\"target\":\"local\"}", false);
    run("screenshot", "{\"step\":3}", false);
    run("screenshot", "{\"x\":-1}", false);
    run("click", "{\"x\":4,\"\\u0078\":6,\"y\":4}", false);
    run("click", "{\"x\":4}", false);
    run("click", "{\"x\":1.2,\"y\":2}", false);
    run("mouse_drag", "{\"x1\":1,\"x2\":40,\"y1\":4}", false);
    run("launch_app", "{}", false);
    run("launch_app", "{\"path\":\"HD:App\",\"creator\":\"ttxt\"}", false);
    run("send_appleevent", "{\"app\":\"name\",\"event\":\"bad\"}", false);
    run("read_text", "{\"path\":\"HD::x\"}", false);
    run("read_text", "{\"path\":\"HD:Classic Key\"}", false);
    run("read_text", "{\"path\":\"HD:host.key\"}", false);
    run("read_text", "{\"path\":\"HD:Folder:Pairing Code.txt\"}", false);
    run("read_text", "{\"path\":\"HD:x\",\"length\":32769}", false);
    run("read_text", "{\"path\":\"HD:x\\u0000y\"}", false);
    run("upload_file", "{\"path\":\"HD:x\",\"filename\":\"../bad\",\"data\":\"AA==\"}", false);
    run("type_text", "{\"text\":\"\\ud83d\\udc37\"}", false);
    run("key_press", "{\"key\":\"f1\",\"other\":0}", false);
    run("foo", "{}", false);
    run("write_text", "{\"path\":\"HD:Hello\",\"text\":\"caf\\u00e9\\r\\nMac\\n9\"}", true);
    run("screenshot", "{}", true);
    assert(yields == 8);
    run("ping", "{\"target\":\"local\"}", true);
    run("list_targets", "{}", true);
    int msg, mask;
    assert(key_codes("C", " cmd , opt ", &msg, &mask) && msg == 0x0863 && mask == 0x900);
    assert(key_codes("!", "", &msg, &mask) && msg == 0x1221 && mask == 512);
    assert(key_codes("f12", "ctrl", &msg, &mask) && msg == 0x6f10 && mask == 4096);
    assert(!key_codes("f13", "", &msg, &mask));
    assert(!key_codes("a", "super", &msg, &mask));
    uint8_t block[KitBlock];
    for (unsigned i = 0; i < sizeof block; i++)
        block[i] = i * 7;
    reset();
    Encoder e = {.out = &out};
    for (unsigned i = 0; i < sizeof block; i += 5)
        assert(base64_add(&e, block + i, sizeof block - i < 5 ? sizeof block - i : 5));
    assert(base64_end(&e) && used == 43692);
    static char args[KitLimit];
    assert(snprintf(args, sizeof args, "{\"filename\":\"file\",\"path\":\"HD:Demo\",\"data\":\"%s\"}",
                    buffer) > 0);
    run("upload_file", args, true);
    /* Same encoded length as a full block, but one byte over without padding. */
    size_t decoded;
    memset(args, 'A', 43692);
    args[43692] = 0;
    assert(!decode64(args, &decoded));
    char valid[] = "AP8+/w==";
    assert(decode64(valid, &decoded) && decoded == 4 && !memcmp(valid, "\0\xff>\xff", 4));
    const char *bad[] = {"a", "AAAAA", "A===", "XX=X", "XX==", "AA/=", "!!!!", "AA==AAAA",
                         "=AAA", "A=AA", "A-AA", "AA_A", "AA\200A", "AA A"};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        char s[20];
        size_t n;
        strcpy(s, bad[i]);
        assert(!decode64(s, &n));
    }
    ForkInfo before = {{'T', 'E', 'X', 'T'}, {'t', 't', 'x', 't'}, 129, 3, 0x2400}, after;
    uint8_t hdr[128];
    assert(macbinary_header(hdr, "Demo", &before));
    assert(macbinary_parse(hdr, 512, &after) && after.data == 129 && after.resources == 3 &&
           after.flags == 0x2400);
    assert(!macbinary_parse(hdr, 386, &after));
    reset();
    Encoder h = {.out = &out};
    assert(base64_add(&h, hdr, 128) && base64_end(&h));
    printf("{\"header\":\"%s\"}\n", buffer);
    hdr[23] ^= 1;
    assert(!macbinary_parse(hdr, 512, &after));
    approved = false;
    reset();
    assert(!kit_fixture(request, 2, &out) && !used);
    fprintf(stderr, "PASS C request, authorization, keys, PNG, Mac Roman, transfer and error cases\n");
    return 0;
}
