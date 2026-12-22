/* Portable guard tests for the exact HTTPS HTTP, RPC and tool parsers.
   The real certificate checks and Toolbox effects are tested in QEMU. */
#include "secure.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool verified, consent, revoke;
static int invoked;
static char sink[24576];
static size_t used;
static Exchange x;

bool secure_session(void) {
    return verified;
}
bool remote_consent(void) {
    return consent;
}
static bool capture(void *context, const void *data, size_t n) {
    (void)context;
    assert(used + n < sizeof sink);
    memcpy(sink + used, data, n);
    used += n;
    sink[used] = 0;
    if (revoke)
        consent = false;
    return true;
}
void run_tool(Call *c, Output *out) {
    assert(kit_live() && c->id == T_Ping);
    invoked++;
    text_result(out, "pong", 4, false);
}
int secure_dispatch(yyjson_val *root, const char *id, bool modern) {
    Output o = {.write = capture};
    return kit_secure_parsed(root, id, modern, &o) ? 200 : 500;
}
static int post(const char *body, const char *headers) {
    char wire[4096];
    int n = snprintf(wire, sizeof wire,
                     "POST /mcp HTTP/1.1\r\nHost: " LAB_AUTHORITY "\r\n"
                     "Accept: application/json, text/event-stream\r\nContent-Type: application/json\r\n"
                     "Content-Length: %zu\r\n%s\r\n%s",
                     strlen(body), headers, body);
    assert(n > 0 && n < (int)sizeof wire);
    memset(&x, 0, sizeof x);
    used = 0;
    sink[0] = 0;
    x.reuse = true;
    int status = 0;
    for (int i = 0; i < n && !status; i++) {
        x.input[x.used++] = wire[i];
        status = handle_http(&x, NULL);
    }
    return status;
}
#define LEGACY "MCP-Protocol-Version: " LAB_VERSION "\r\n"
#define MODERN "MCP-Protocol-Version: " STATELESS_VERSION "\r\nMCP-Method: tools/call\r\n"
#define START                                                                                          \
    "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/"                                                \
    "call\",\"params\":{\"name\":\"classic_mac_ping\""
#define PING START "}}"
#define NEWCALL                                                                                        \
    START ",\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"" STATELESS_VERSION               \
          "\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}"
int main(void) {
    yyjson_doc *doc = yyjson_read(PING, strlen(PING), 0);
    assert(doc);
    for (int i = 0; i < 3; i++) {
        consent = i & 1;
        verified = i & 2;
        assert(post(PING, LEGACY "X-Verified: true\r\nX-Consent: true\r\n") == 403);
        assert(secure_dispatch(yyjson_doc_get_root(doc), "4", false) == 500);
        assert(!invoked && !used && !kit_live());
    }
    yyjson_doc_free(doc);
    consent = verified = true;
    revoke = true;
    assert(post(PING, LEGACY) == 500 && !invoked && !kit_live());
    revoke = false;
    consent = true;
    assert(post(PING, LEGACY "Authorization: Bearer bogus\r\n") == 403);
    assert(post(PING, LEGACY "Connection: keep-alive\r\nConnection: close\r\n") == 400);
    assert(post(PING "{}", LEGACY) == 400);
    assert(post(START ",\"arguments\":{\"x\":1,\"x\":2}}}", LEGACY) == 200 && strstr(sink, "-32602"));
    assert(post(NEWCALL, MODERN "MCP-Name: classic_mac_screenshot\r\n") == 400);
    assert(!invoked);
    assert(post(NEWCALL, MODERN "MCP-Name: =?base64?Y2xhc3NpY19tYWNfcGluZw==?=\r\n") == 200);
    assert(strstr(sink, "\"resultType\":\"complete\"") && !x.reuse && invoked == 1);
    assert(post(PING, LEGACY "Connection: keep-alive\r\n") == 200 && x.reuse && invoked == 2);
    assert(strstr(sink, "pong") && !kit_live());
    puts("PASS HTTPS guards, mid-call revocation, byte fragmentation, framing, metadata and routing");
}
