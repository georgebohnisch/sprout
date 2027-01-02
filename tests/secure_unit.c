/* Portable guard tests for the exact HTTPS HTTP, RPC and tool parsers.
   The real certificate checks and Toolbox effects are tested in QEMU. */
#include "secure.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool verified, consent, revoke;
static int invoked;
static char sink[65536];
static size_t used;
static Exchange x;
#ifdef CLASSIC_MCP
#include "classic.h"
#include "profile.h"
#include <monocypher.h>
#define TEST_HOST "orchard.home.arpa"
#include "journal.h"
#include "lan.h"
#include "terminology.h"
#include "inventory.h"
/* One 'aete' suite with an odd-length field, quoted text, a command,
   a class, a property, an element, comparison and enumeration. */
static const uint8_t dictionary[] =
    "\001\000\000\000\000\000\000\001"
    "\004Test\000" "test" "\000\001\000\001"
    "\000\001" "\004echo\002\"!" "test" "echo"
    "TEXT\000\000\000\000" "TEXT\000\000\000\000"
    "\000\001" "\002as\000" "kind" "TEXT\000\000\000\000"
    "\000\001" "\004item\000" "cobj" "\000\000"
    "\000\001" "\004name\000" "pnam" "TEXT\000\000\000\000"
    "\000\001" "cobj" "\000\001" "indx"
    "\000\001" "\002is\000" "=   " "\000\000"
    "\000\001" "TEST" "\000\001" "\002ok\000" "okay" "\000\000";
static size_t dictionary_size;
static bool dictionary_dynamic;


#include "../native/inet.h"
#define SAMPLE_TOKEN "00112233445566778899aabbccddeeff"
Options options = {.https = true, .bearer = true, .port = DefaultPort, .token = SAMPLE_TOKEN, .hostname = TEST_HOST};
static const char *credential = "Authorization: Bearer " SAMPLE_TOKEN "\r\n";
static uint32_t tick = 100;
const char *bound_ip(void) {
    return "10.0.2.15";
}
int classic_authorize(const char *value) {
    return verified && consent ? check_authorization(value, tick, 0x0a000202) : 403;
}
#else
static const char *credential = "";
#endif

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
#ifdef CLASSIC_MCP
    if (inventory_tool(c->id)) {
        static Inventory page;
        list_inventory(c, out, &page);
        return;
    }
    if (c->id == T_Dictionary) {
        assert(kit_live());
        terminology(dictionary, dictionary_size, c->n[Offset], c->n[Limit],
                    dictionary_dynamic, out);
        return;
    }
    if (c->id == T_Network) {
        assert(kit_live());
        network_info(out);
        return;
    }
    if (c->id == T_Upload) {
        assert(kit_live() && !strcmp(c->s[Data], "YWJjZA=="));
        if (c->n[Overwrite])
            error_result(out, "Synthetic transfer failure");
        else
            text_result(out, "sent", 4, false);
        return;
    }
    if (c->id == T_WaitVolume) {
        assert(kit_live());
        wait_for_volume(c, out);
        return;
    }
#endif
    assert(kit_live() && c->id == T_Ping);
    invoked++;
    text_result(out, "pong", 4, false);
}
int secure_dispatch(yyjson_val *root, const char *id, bool modern) {
    Output o = {.write = capture};
    return kit_secure_parsed(root, id, modern, &o) ? 200 : 500;
}
static int post_host(const char *body, const char *headers, const char *host) {
    static char wire[KitLimit + 512];
    int n = snprintf(wire, sizeof wire,
                     "POST /mcp HTTP/1.1\r\nHost: %s\r\n"
                     "Accept: application/json, text/event-stream\r\nContent-Type: application/json\r\n"
                     "Content-Length: %zu\r\n%s%s\r\n%s",
                     host, strlen(body), credential, headers, body);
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
#ifdef CLASSIC_MCP
    activity_finish(status, x.length);
#endif
    return status;
}
static int post(const char *body, const char *headers) {
#ifdef CLASSIC_MCP
    return post_host(body, headers, TEST_HOST ":19862");
#else
    return post_host(body, headers, LAB_AUTHORITY);
#endif
}
#define LEGACY "MCP-Protocol-Version: " LAB_VERSION "\r\n"
#define MODERN "MCP-Protocol-Version: " STATELESS_VERSION "\r\nMCP-Method: tools/call\r\n"
#define START                                                                                          \
    "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/"                                                \
    "call\",\"params\":{\"name\":\"ping\""
#define PING START "}}"
#define NEWCALL                                                                                        \
    START ",\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"" STATELESS_VERSION               \
          "\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}"

#ifdef CLASSIC_MCP
static uint32_t seconds;
uint32_t activity_clock(void) {
    return ++seconds;
}

static const LogRow *latest(void) {
    return activity_row(log_stats.count - 1);
}

/* Use the production JSON-RPC dispatch and result encoder with a synthetic
   Open Transport interface. Only the guest tests call the real providers. */
static Interface iface;
static bool connected;
static int32_t dhcp_error;
static unsigned queries;
static DHCPOption message_type, identifier, resolvers;

bool active_interface(Interface *dest) {
    *dest = iface;
    return connected;
}
void OTInetHostToString(uint32_t ip, char *s) {
    snprintf(s, 16, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
}
int32_t OTInetGetDHCPConfigInfo(DHCPOption *dest, uint32_t size, int32_t index, int32_t tag) {
    assert(size == sizeof *dest && index == -1 && (tag == 53 || tag == 54 || tag == 6));
    ++queries;
    *dest = tag == 53 ? message_type : tag == 54 ? identifier : resolvers;
    return dhcp_error;
}
static void read_network(unsigned expected, const char *result) {
    queries = 0;
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\","
                "\"params\":{\"name\":\"get_network_info\",\"arguments\":{}}}", LEGACY) == 200);
    assert(queries == expected && strstr(sink, result) && latest()->kind == LogToolBase + T_Network);
    yyjson_doc *doc = yyjson_read(sink, used, 0);
    assert(doc && yyjson_obj_get(yyjson_doc_get_root(doc), "result"));
    yyjson_doc_free(doc);
    assert(!strstr(sink, SAMPLE_TOKEN));
}
static void test_network(void) {
    const uint8_t mac[] = {0x02, 0x01, 0xab, 0xc0, 0, 0xff};
    iface = (Interface){.address = 0x0a00020f, .mask = 0xffffff00, .broadcast = 0x0a0002ff,
                        .gateway = 0x0a000202, .dns = 0x0a00020a, .mtu = 1500,
                        .hardware = mac, .hardwareLength = 6};
    connected = false;
    read_network(0, "\"isError\":true");
    assert(!strstr(sink, "10.0.2.") && latest()->result == LogError);
    connected = true;
    message_type = (DHCPOption){53, 1, {5}};
    identifier = (DHCPOption){54, 4, {10, 0, 2, 2}};
    resolvers = (DHCPOption){6, 8, {10, 0, 2, 3, 10, 0, 2, 4}};
    read_network(3, "\"dhcpEnabled\":true");
    assert(strstr(sink, "\"ipAddress\":\"10.0.2.15\"") && latest()->result == LogOK);
    assert(strstr(sink, "\"subnetMask\":\"255.255.255.0\""));
    assert(strstr(sink, "\"broadcastAddress\":\"10.0.2.255\""));
    assert(strstr(sink, "\"gateway\":\"10.0.2.2\"") && strstr(sink, "\"mtu\":1500"));
    assert(strstr(sink, "\"macAddress\":\"02:01:AB:C0:00:FF\""));
    assert(strstr(sink, "\"dnsServers\":[\"10.0.2.10\"]"));
    assert(strstr(sink, "\"dhcpServer\":\"10.0.2.2\""));
    assert(strstr(sink, "\"dhcpDnsServers\":[\"10.0.2.3\",\"10.0.2.4\"]"));
    iface.hardwareLength = 8;
    identifier.tag = 1;
    resolvers.length = 7;
    read_network(3, "\"macAddress\":null");
    assert(strstr(sink, "\"dhcpDnsServers\":null") && strstr(sink, "\"dhcpServer\":null"));
    iface.hardwareLength = 6;
    iface.hardware = NULL;
    iface.gateway = iface.dns = iface.broadcast = iface.mtu = 0;
    dhcp_error = -3221;
    read_network(1, "\"dhcpEnabled\":false");
    assert(strstr(sink, "\"gateway\":null") && strstr(sink, "\"dnsServers\":null") &&
           strstr(sink, "\"broadcastAddress\":null") && strstr(sink, "\"mtu\":null") &&
           strstr(sink, "\"macAddress\":null"));
    dhcp_error = -3160;
    read_network(1, "\"dhcpEnabled\":null");
    dhcp_error = 0;
    message_type.length = 0;
    read_network(1, "\"dhcpEnabled\":null");
    message_type.length = 1;
    message_type.value[0] = 2; /* An offer alone cannot establish DHCP configuration. */
    read_network(1, "\"dhcpEnabled\":null");
    message_type.value[0] = 5;
    resolvers.length = 252;
    memset(resolvers.value, 1, 252);
    read_network(3, "\"dhcpDnsServers\":[\"1.1.1.1\"");
    resolvers.length = 255;
    read_network(3, "\"dhcpDnsServers\":null");
    puts("PASS 9 network cases: inactive interface, DHCP, overrides, manual and unknown status, "
         "unavailable fields, malformed options and maximum DNS list");
}

#include "bridge.h"
enum { Online, Insert, Eject, Offline, ForeignOnline, ReadError, Overflow, Cancel };
static unsigned scenario, scans;
static uint32_t elapsed;
uint32_t TickCount(void) {
    return UINT32_MAX - 10 + elapsed; /* exercise wrapping deadlines */
}
void pump(int ticks) {
    assert(ticks > 0 && ticks <= 15 && elapsed < 601);
    ++elapsed; /* early event every tick must not make us rescan every tick */
    if (scenario == Cancel)
        consent = false;
}
int EqualString(const unsigned char *a, const unsigned char *b, int casesig, int diacsig) {
    assert(!casesig && diacsig);
    return *a == *b && !strncasecmp((const char *)a + 1, (const char *)b + 1, *a);
}
int PBHGetVInfoSync(HParamBlockRec *pb) {
    int i = pb->volumeParam.ioVolIndex;
    if (i == 1)
        ++scans;
    if (i == 2 && scenario == ReadError)
        return -36;
    if (scenario != Overflow && (i > 2 || (i == 2 && scenario == Insert && elapsed < 30)))
        return nsvErr;
    if (i == 2 && (scenario == Offline || (scenario == Eject && elapsed >= 30))) {
        pb->volumeParam.ioVDrvInfo = 0;
        pb->volumeParam.ioVDRefNum = 5;
        pb->volumeParam.ioVFSID = 0;
    } else if (i == 2 && scenario == ForeignOnline) {
        pb->volumeParam.ioVDrvInfo = 0;
        pb->volumeParam.ioVDRefNum = -50;
        pb->volumeParam.ioVFSID = 0x4146;
    } else {
        pb->volumeParam.ioVDrvInfo = i;
        pb->volumeParam.ioVDRefNum = -32 - i;
        pb->volumeParam.ioVFSID = 0;
    }
    const char *label = i == 1 ? "Disk" : (scenario == ForeignOnline ? "Server" : "Test CD");
    unsigned char *s = pb->volumeParam.ioNamePtr;
    *s = strlen(label);
    memcpy(s + 1, label, *s);
    return 0;
}
static void volume_case(unsigned kind, const char *args, const char *expected, unsigned polls) {
    scenario = kind;
    scans = elapsed = 0;
    char json[1024];
    snprintf(json, sizeof json, "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\","
             "\"params\":{\"name\":\"wait_for_volume\",\"arguments\":%s}}", args);
    int status = post(json, LEGACY);
    assert(status == (kind == Cancel ? 500 : 200) && scans == polls && !kit_live());
    if (kind == Cancel) {
        assert(!consent && !strstr(sink, "\"matched\":true"));
        consent = true;
        return;
    }
    assert(strstr(sink, expected) && latest()->kind == LogToolBase + T_WaitVolume);
    assert(latest()->result == (strstr(sink, "\"isError\":true") ? LogError : LogOK));
}
static void test_volume(void) {
    volume_case(Online, "{\"name\":\"test cd:\",\"timeout_ms\":0}", "\"path\":\"Test CD:\"", 1);
    volume_case(Offline, "{\"name\":\"Test CD\",\"state\":\"unmounted\"}", "\"path\":null", 1);
    volume_case(ForeignOnline, "{\"name\":\"Server\",\"timeout_ms\":0}", "\"path\":\"Server:\"", 1);
    volume_case(Insert, "{\"name\":\"Test CD\"}", "\"elapsedMs\":500", 3);
    volume_case(Eject, "{\"name\":\"Test CD\",\"state\":\"unmounted\"}", "\"elapsedMs\":500", 3);
    volume_case(Insert, "{\"previous_names\":[\"disk:\"],\"timeout_ms\":500}", "\"name\":\"Test CD\"", 3);
    volume_case(Eject, "{\"previous_names\":[\"Disk\",\"Test CD\"],\"state\":\"unmounted\"}",
                "\"name\":\"Test CD\"", 3);
    volume_case(Online, "{\"previous_names\":[\"Old\"]}", "Multiple volumes changed", 1);
    volume_case(Online, "{\"name\":\"Missing\"}", "\"timedOut\":true", 41);
    assert(elapsed == 600);
    volume_case(Online, "{\"name\":\"Disk\",\"state\":\"unmounted\",\"timeout_ms\":3000}",
                "\"timedOut\":true", 13);
    assert(elapsed == 180);
    volume_case(ReadError, "{\"name\":\"Test CD\",\"state\":\"unmounted\"}", "Mac OS error -36", 1);
    volume_case(Overflow, "{\"name\":\"Missing\",\"state\":\"unmounted\"}", "exceeded 128", 1);
    volume_case(Cancel, "{\"name\":\"Missing\"}", NULL, 1);
    puts("PASS 13 volume cases including online/offline, foreign AFP, deadline, wrap, paced early wakeups, "
         "ambiguous changes, scan errors and consent withdrawal");
}

static void test_dictionary(void) {
    const char *query = "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\","
        "\"params\":{\"name\":\"get_script_dictionary\",\"arguments\":"
        "{\"path\":\"Test:App\",\"limit\":1}}}";
    dictionary_dynamic = false;
    const size_t size = sizeof dictionary - 1;
    for (dictionary_size = 0; dictionary_size < size; ++dictionary_size) {
        assert(post(query, LEGACY) == 200 && strstr(sink, "\"isError\":true") &&
               !strstr(sink, "entries") && latest()->result == LogError);
    }
    assert(post(query, LEGACY) == 200 && strstr(sink, "\"nextOffset\":1") &&
           strstr(sink, "\"dynamicTerminology\":false"));
    assert(strstr(sink, "\"parameters\":[\"as\"]") && strstr(sink, "Command echo"));
    yyjson_doc *doc = yyjson_read(sink, used, 0);
    assert(doc);
    yyjson_doc_free(doc);
    dictionary_dynamic = true;
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\","
                "\"params\":{\"name\":\"get_script_dictionary\",\"arguments\":"
                "{\"app\":\"Demo\",\"offset\":1}}}", LEGACY) == 200 &&
           strstr(sink, "\"properties\":[\"name\"]") && strstr(sink, "\"nextOffset\":null") &&
           strstr(sink, "\"dynamicTerminology\":true") &&
           strstr(sink, "scsz 0x8000"));
    dictionary_dynamic = false;
    dictionary_size = sizeof dictionary;
    assert(post(query, LEGACY) == 200 && strstr(sink, "\"isError\":true"));
    dictionary_size = MaxTerminology + 1;
    assert(post(query, LEGACY) == 200 && strstr(sink, "\"isError\":true"));
    printf("PASS dictionary pages, nested records, escaping, dynamic flag, %zu truncated lengths, trailing and oversized data\n",
           size);
    char body[8500];
    snprintf(body, sizeof body, "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\","
             "\"params\":{\"name\":\"execute_applescript\",\"arguments\":{\"source\":\"%-8193s\"}}}",
             "return 0");
    assert(post(body, LEGACY "Connection: keep-alive\r\n") == 200 &&
           strstr(sink, "\"isError\":true") && !x.reuse && latest()->result == LogInvalid);
    puts("PASS 8193-byte source rejected and action connection released");
}

/* Feed the real inventory pager and encoder with synthetic matches.
   The QEMU tests use the actual Folder Manager and Font Manager. */
static int details_read;
static int scan_error;
int32_t scan_inventory(Inventory *p) {
    assert(kit_live() && inventory_tool(p->call->id));
    if (scan_error)
        return scan_error;
    for (int i = 0; i < 65; ++i) {
        unsigned char name[64];
        name[0] = snprintf((char *)name + 1, 63, "Fixture %02d", i);
        InventoryItem *row = inventory_match(p, name, i < 32);
        if (!row || !p->call->n[Detailed])
            continue;
        ++details_read;
        row->file = true;
        row->data = 122;
        row->resources = 898;
        memcpy(row->type, "INIT", 4);
        memcpy(row->creator, "Q\"T\\", 4);
        strcpy(row->version, "2.0");
        row->running = i == 0;
        row->family = 99;
        row->instances = 2;
        row->bitmap = true;
        if (i == 64)
            row->error = -54;
    }
    return 0;
}

static void sample_inventory(enum ToolID id, const char *args, int details, const char *expected) {
    char body[512];
    snprintf(body, sizeof body, "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\","
             "\"params\":{\"name\":\"%s\",\"arguments\":%s}}", tools[id].name, args);
    details_read = 0;
    assert(post(body, LEGACY) == 200 && details_read == details && strstr(sink, expected));
    assert(latest()->kind == LogToolBase + id && latest()->result == (scan_error ? LogError : LogOK));
    assert((strstr(sink, "\"version\":") != NULL) == (details > 0));
    yyjson_doc *doc = yyjson_read(sink, used, 0);
    assert(doc);
    yyjson_doc_free(doc);
}

static void test_inventory(void) {
    _Static_assert(sizeof(Inventory) <= KitBlock, "Inventory must fit the transfer buffer");
    uint8_t vers[262] = {1, 0, 0x80, 0, 0, 0, 3, '1', '.', '0'};
    char text[256];
    for (size_t n = 0; n < 10; ++n)
        assert(!inventory_version(vers, n, text));
    assert(inventory_version(vers, 10, text) && !strcmp(text, "1.0"));
    vers[6] = 255;
    assert(!inventory_version(vers, sizeof vers, text)); /* Embedded zero */
    memset(vers + 7, 'x', 255);
    assert(inventory_version(vers, sizeof vers, text) && strlen(text) == 255);
    for (int i = T_Extensions; i <= T_Fonts; ++i) {
        sample_inventory(i, "{}", 0, "\"total\":65,\"offset\":0,\"nextOffset\":32");
        sample_inventory(i, "{\"offset\":32,\"limit\":2,\"detailed\":true}", 2,
                         i == T_Fonts ? "\"familyId\":99" : "\"enabled\":false");
        assert(strstr(sink, "\"sizeBytes\":1020") && strstr(sink, "\"nextOffset\":34"));
        sample_inventory(i, "{\"name\":\"fixture 00\",\"detailed\":true}", 1,
                         i == T_Fonts ? "\"bitmap\":true" : "\"loaded\":true");
        assert(strstr(sink, "\"total\":1") && strstr(sink, "\"nextOffset\":null"));
        sample_inventory(i, "{\"offset\":64,\"detailed\":true}", 1, "\"detailError\":-54");
        sample_inventory(i, "{\"name\":\"Fixture\",\"detailed\":true}", 0, "\"items\":[]");
        sample_inventory(i, "{\"offset\":2147483647}", 0, "\"items\":[]");
        scan_error = -36;
        sample_inventory(i, "{}", 0, "Mac OS error -36");
        scan_error = 0;
    }
    puts("PASS 28 inventory cases, 13 version record checks, exact names, pages, lazy details and errors");
}

static void test_upload_summary(void) {
    assert(activity_clear());
    /* Escaped key, escaped base64 and escaped quote in the transfer path.
       The tool must still receive its full value, including on failure. */
    for (int failed = 0; failed < 2; failed++) {
        char sample[512];
        snprintf(sample, sizeof sample,
                 "{\"jsonrpc\":\"2.0\",\"id\":\"up\",\"method\":\"tools/call\","
                 "\"params\":{\"name\":\"upload_file\",\"arguments\":{"
                 "\"d\\u0061ta\":\"YWJj\\u005aA==\",\"filename\":\"test.bin\","
                 "\"path\":\"Disk:A\\\"B\",\"offset\":4,\"total\":8,"
                 "\"macbinary\":false,\"overwrite\":%s}}}", failed ? "true" : "false");
        assert(post(sample, LEGACY) == 200);
        activity_close();
        activity_open();
        const LogRow *row = latest();
        assert(row && row->kind == LogToolBase + T_Upload && row->bytes == strlen(sample));
        assert(row->result == (failed ? LogError : LogOK));
        assert(row->stored && row->stored < sizeof sample);
        assert(activity_read(failed, 0, sample, row->stored));
        sample[row->stored] = 0;
        assert(!strstr(sample, "YWJj") && strstr(sample, "[binary data omitted]"));
        yyjson_doc *doc = yyjson_read(sample, row->stored, 0);
        assert(doc);
        yyjson_val *args = yyjson_obj_get(yyjson_obj_get(yyjson_doc_get_root(doc), "params"), "arguments");
        assert(yyjson_equals_str(yyjson_obj_get(args, "path"), "Disk:A\"B"));
        assert(yyjson_get_uint(yyjson_obj_get(args, "offset")) == 4);
        assert(yyjson_get_uint(yyjson_obj_get(args, "total")) == 8);
        assert(yyjson_is_false(yyjson_obj_get(args, "macbinary")));
        yyjson_doc_free(doc);
    }
    assert(activity_clear());
    puts("PASS upload bytes intact at dispatch, binary omitted on success, failure and journal reopen");
}

static void test_activity(void) {
    const uint32_t ip = 0xc0a85622;
    activity_clear();
    activity_client(ip);
    unsigned errors = log_stats.errors, requests = log_stats.requests;
    assert(!activity_row(0));
    for (unsigned i = 0; i < 10000; i++) {
        activity_client(ip + i);
        activity_method("tools/call", sizeof "tools/call" - 1);
        activity_tool(i % ToolCount);
        assert(latest()->result == LogRunning);
        activity_stage("{}", 2);
        activity_finish(200, 2);
    }
    assert(log_stats.count == 10000 && !activity_row(10000) && sizeof(LogRow) * IndexPage <= 2048);
    assert(log_stats.requests == requests + 10000 && log_stats.errors == errors);
    for (unsigned n = 0; n < 10000; n++) {
        unsigned i = n;
        const LogRow *r = activity_row(n);
        assert(r->peer == ip + i && r->seconds == seconds - 9999 + n && r->bytes == 2 &&
               r->stored == 2);
        assert(r->kind == LogToolBase + i % ToolCount && r->result == LogOK);
        assert(!strcmp(activity_name(r->kind), tools[i % ToolCount].name));
        assert(strlen(activity_name(r->kind)) <= 31);
    }
    activity_client(ip);
    activity_method("tools/call", sizeof "tools/call" - 1);
    activity_tool(T_SetClip);
    activity_stage("{}", 2);
    activity_clear();
    assert(log_stats.count == 1 && latest()->kind == LogToolBase + T_SetClip &&
           latest()->result == LogRunning);
    activity_error(LogError);
    activity_finish(200, 2);
    assert(latest()->result == LogError && latest()->stored == 2);
    activity_denied(LogTLS);
    assert(log_stats.count == 2 && latest()->peer == ip && !latest()->stored);
    activity_finish(408, 0);
    assert(log_stats.count == 3 && latest()->result == LogFailed && !latest()->stored);
    assert(log_stats.errors == errors + 3);
    activity_clear();
    assert(log_stats.requests == requests + 10003 && !log_stats.count && !activity_row(0));
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"private-method\"}", LEGACY) == 200);
    assert(latest()->result == LogInvalid && !latest()->stored);
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"ping\\u0000trailer\"}", LEGACY) == 200);
    assert(latest()->result == LogInvalid && !latest()->stored);
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"ping\"}", LEGACY) == 200);
    assert(latest()->kind == LogPing && latest()->result == LogOK);
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/"
                "call\",\"params\":{\"name\":\"private-name\"}}",
                LEGACY) == 200);
    assert(log_stats.count == 4 && latest()->result == LogInvalid && !latest()->stored);
    assert(post(PING, LEGACY) == 200);
    assert(latest()->kind == LogToolBase + T_Ping && latest()->result == LogOK &&
           latest()->bytes == strlen(PING));
    puts("PASS 10,000 exchanges, 64-row index cache, current and retired tool IDs, source IP, clock, errors, "
         "private names and mid-call clear");
}

static void test_diagnostics(void) {
    extern int simulate_full;
    extern void assert_no_text(const char *);
    const char *valid = credential;
    char text[ErrorBytes], body[64];
    const char *reason = "Cannot open source (Mac OS error -43)";
    assert(activity_clear());
    activity_method("tools/call", 10);
    activity_tool(T_SetClip);
    activity_stage("{\"sample\":1}", 12);
    activity_tool_error(reason, strlen(reason));
    activity_finish(200, 12);
    assert(latest()->result == LogError && latest()->diagnostic == strlen(reason));
    assert(activity_diagnostic(0, text) && !strcmp(text, reason));
    assert(activity_read(0, 0, body, 12) && !memcmp(body, "{\"sample\":1}", 12));
    credential = "Authorization: Bearer bad-test-secret\r\n";
    assert(post("private-denied-data", LEGACY) == 401);
    credential = valid;
    assert(post("private-parse-data", LEGACY) == 400);
    assert(post(START ",\"arguments\":{\"private-invalid-data\":42}}}", LEGACY) == 200);
    assert(strstr(sink, "Unknown argument") && !strstr(sink, "private-"));
    assert(post(PING, LEGACY "Origin: private-origin\r\n") == 403);
    activity_denied(LogPeer);
    activity_denied(LogTLS);
    activity_finish(408, 0);
    activity_interrupted("Request Timeout. The read deadline expired.");
    activity_finish(0, 0);
    activity_tool_error(SAMPLE_TOKEN, TokenChars);
    activity_finish(0, 0);
    activity_close();
    activity_open();
    assert(!log_problem && log_stats.count == 10);
    const char *expect[] = {reason,
                            "HTTP 401  Unauthorized",
                            "JSON-RPC -32700  Parse error",
                            "Unknown argument",
                            "HTTP 403  Forbidden",
                            "Connection refused",
                            "TLS handshake failed",
                            "HTTP 408",
                            "No complete reply",
                            "********"};
    for (unsigned i = 0; i < 10; ++i) {
        assert(activity_diagnostic(i, text) && strstr(text, expect[i]));
        if (i)
            assert(!activity_row(i)->stored && !activity_read(i, 0, body, 1));
    }
    assert(activity_diagnostic(9, text) && strstr(text, "No complete reply"));
    assert_no_text("private-");
    assert_no_text("bad-test-secret");
    assert_no_text("Authorization");
    assert_no_text(SAMPLE_TOKEN);
    for (int step = 1; step <= 3; step++) {
        simulate_full = step;
        activity_stage("{}", 2);
        activity_tool_error(reason, strlen(reason));
        activity_finish(200, 2);
        simulate_full = 0;
        assert(log_problem == -34 && log_stats.count == 10);
        activity_close();
        activity_open();
        assert(!log_problem && log_stats.count == 10 && activity_diagnostic(0, text) &&
               !strcmp(text, reason));
    }
    assert(activity_clear() && !activity_diagnostic(0, text));
    assert_no_text(reason);
    extern int flush_count, flush_error;
    assert(activity_clear());
    activity_denied(LogPeer);
    int baseline = flush_count;
    activity_flush(1799);
    assert(flush_count == baseline);
    flush_error = -36;
    activity_flush(1800);
    assert(flush_count == baseline + 1 && log_problem == -36);
    flush_error = 0;
    activity_flush(3600);
    activity_flush(5400);
    assert(flush_count == baseline + 2 && activity_clear() && !log_problem);
    puts("PASS batched log flush, error, retry and clean idle interval");
    puts("PASS exact tool errors, RPC code and message, transport status, no rejected data, partial "
         "error/body/index writes, restart and clear");
}

static void test_recovery(void) {
    /* Simulate death between writes, without journal_add's orderly cleanup. */
    assert(activity_clear());
    activity_close();
    unsigned n;
    char result[8];
    LogRow one = {.kind = LogPing, .result = LogOK, .bytes = 4};
    LogRow future = {.kind = 249, .result = LogOK, .bytes = 4};
    assert(!journal_open(&n) && !n);
    assert(!journal_add(&one, "keep", 4, NULL));
    assert(!journal_add(&future, "next", 4, NULL));
    assert(!journal_close());
    assert(!log_write_at(1, future.end, "unindexed", 9));
    assert(!log_write_at(0, 8 + 2 * sizeof one, &one, 9));
    activity_open();
    assert(!log_problem && log_stats.count == 2);
    assert(!strcmp(activity_name(latest()->kind), "Unknown tool"));
    assert(activity_read(1, 0, result, 4) && !memcmp(result, "next", 4));
    activity_close();
    extern void assert_body_file(unsigned, const void *, unsigned);
    assert_body_file(1, "keepnext", 8);
    assert(!log_trim(1, future.end - 1));
    activity_open();
    assert(!log_problem && log_stats.count == 1 && activity_read(0, 0, result, 4));
    assert(!memcmp(result, "keep", 4) && post(PING, LEGACY) == 200 && log_stats.count == 2);
    activity_close();
    LogRow bad = {0};
    assert(!log_write_at(0, 8 + sizeof one, &bad, sizeof bad));
    activity_open();
    assert(!log_problem && log_stats.count == 1);
    activity_close();
    assert(!log_write_at(0, 8 + sizeof one, &bad, sizeof bad));
    assert(!log_write_at(0, 8 + 2 * sizeof one, &bad, sizeof bad));
    activity_open();
    assert(log_problem && !log_stats.count);
    assert(activity_clear() && !log_problem);
    assert(post(PING, LEGACY) == 200 && log_stats.count == 1);
    assert(activity_clear());
    /* A crash just after rolling to a new segment must not poison it. */
    activity_close();
    assert(!journal_open(&n) && !n);
    static char big[KitLimit];
    one.bytes = sizeof big;
    assert(!journal_add(&one, big, sizeof big, NULL));
    LogFile fd;
    uint32_t size;
    assert(!log_open_file(&fd, 2, true, &size) && !log_write_at(fd, 8, "orphan", 6));
    assert(!log_close_file(fd) && !journal_close() && !journal_open(&n) && n == 1);
    assert(!journal_add(&one, big, sizeof big, NULL) && one.file == 2);
    assert(!journal_close());
    activity_open();
    assert(log_stats.count == 2 && activity_clear());
    puts("PASS torn index, future tool ID, orphaned body, short body, damaged tail, explicit recovery and rollover");
}

static void test_bodies(void) {
    extern int simulate_full;
    const char *valid = credential;
    const char *plain = "{ \"jsonrpc\" : \"2.0\", \"id\":17,\"method\":\"ping\" }\n";
    char output[KitLimit + 1] = {0};
    assert(activity_clear());
    /* The first authorized request is saved without any capture setting.
       Check the exact disk bytes, not just the inspector's length. */
    extern void assert_body_file(unsigned file, const void *body, unsigned length);
    assert(post(plain, LEGACY) == 200 && latest()->stored == strlen(plain));
    assert_body_file(1, plain, strlen(plain));
    assert(activity_read(0, 0, output, strlen(plain)) && !memcmp(output, plain, strlen(plain)));
    credential = "";
    assert(post(PING, LEGACY) == 401 && !latest()->stored);
    credential = valid;
    assert(post(PING, LEGACY "Origin: null\r\n") == 403 && !latest()->stored);
    assert(post("{", LEGACY) == 400 && !latest()->stored);
    assert(post(START ",\"arguments\":{\"x\":42}}}", LEGACY) == 200 && !latest()->stored);
    assert(!activity_read(2, 0, output, 1));
    assert(post("{\"jsonrpc\":\"2.0\",\"method\":\"tools/"
                "call\",\"id\":5,\"params\":{\"name\":\"read_text\",\"arguments\":{\"path\":\"Untitled:"
                "System Folder:Preferences:MCP TLS Bodies 1\"}}}",
                LEGACY) == 200);
    assert(latest()->result == LogInvalid && !latest()->stored && strstr(sink, "\"isError\":true"));
    assert(post("{\"jsonrpc\":\"2.0\",\"method\":\"tools/"
                "call\",\"id\":5,\"params\":{\"name\":\"read_text\",\"arguments\":{\"path\":\"Untitled:"
                "System Folder:Preferences:MCP TLS Log Index\"}}}",
                LEGACY) == 200);
    assert(latest()->result == LogInvalid && !latest()->stored && strstr(sink, "\"isError\":true"));
    assert(activity_clear());
    assert(post(plain, LEGACY) == 200);
    const char *echo =
        "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"ping\",\"params\":{\"code\":\"" SAMPLE_TOKEN "\"}}";
    assert(post(echo, LEGACY) == 200 && activity_read(1, 0, output, strlen(echo)));
    assert(strstr(output, "********************************") && !strstr(output, SAMPLE_TOKEN));
    const char *notice = "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}";
    assert(post(notice, LEGACY) == 202 && activity_read(2, 0, output, strlen(notice)) &&
           !memcmp(output, notice, strlen(notice)));
    char large[KitLimit + 1];
    const char *start = "{\"jsonrpc\":\"2.0\",\"method\":\"ping\",\"id\":42,\"params\":{\"text\":\"";
    const char *last = "END\\n\\u2603\"}}";
    memset(large, 'x', KitLimit);
    memcpy(large, start, strlen(start));
    memcpy(large + KitLimit - strlen(last), last, strlen(last) + 1);
    unsigned first = log_stats.count;
    for (int i = 0; i < 3; i++) {
        assert(post(large, LEGACY) == 200 && latest()->stored == KitLimit);
    }
    for (int i = 0; i < 350; i++)
        assert(post(plain, LEGACY) == 200);
    unsigned saved = log_stats.count;
    activity_close();
    activity_open();
    assert(!log_problem && log_stats.count == saved);
    assert(activity_row(first + 1)->file > activity_row(first)->file);
    for (unsigned i = 0; i < 3; i++) {
        assert(activity_read(first + i, 0, output, KitLimit) && !memcmp(output, large, KitLimit));
        assert(!activity_read(first + i, KitLimit - 1, output, 2));
        assert(activity_read(first + i, KitLimit - 8, output, 8) &&
               !memcmp(output, large + KitLimit - 8, 8));
    }

    for (int step = 1; step <= 2; step++) {
        simulate_full = step;
        assert(post(plain, LEGACY) == 200 && log_problem == -34 && log_stats.count == saved);
        simulate_full = 0;
        assert(post(plain, LEGACY) == 200 && log_stats.count == ++saved);
        activity_close();
        activity_open();
        assert(!log_problem && log_stats.count == saved);
        assert(activity_read(saved - 1, 0, output, strlen(plain)) &&
               !memcmp(output, plain, strlen(plain)));
        assert(activity_read(first, 0, output, KitLimit) && !memcmp(output, large, KitLimit));
    }
    assert(activity_read(0, 0, output, strlen(plain)));
    assert(activity_clear() && !log_stats.count);
    activity_close();
    activity_open();
    assert(!log_problem && !activity_row(0) && !log_stats.count);
    puts("PASS automatic capture, header exclusion, token masking, notifications, exact 49152-byte "
         "bodies, paging, segment rollover, restart, denied requests, partial "
         "data/index disk-full recovery, clear");
}
#endif

int main(void) {
#ifdef CLASSIC_MCP
    activity_open();
    assert(!log_problem);
#endif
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
#ifdef CLASSIC_MCP
    assert(same_lan(0x0a00020f, 0xffffff00, 0x0a000202));
    assert(same_lan(0xac1ffff1, 0xffffffc0, 0xac1fffee));
    assert(!same_lan(0xc0a80106, 0xffffff80, 0xc0a80182));
    assert(!same_lan(0x0a00020f, 0xffff0000, 0x0a000302));
    assert(!same_lan(0x0a00020f, 0xffffff00, 0x0a0002ff));
    assert(!same_lan(0x0a00020f, 0xffffff00, 0x0a00020f));
    assert(!same_lan(0x08080808, 0xffffff00, 0x08080809));
    assert(!private_interface(0xac200002, 0xffffff00));
    assert(!private_interface(0xc0a80108, 0xff00ff00));
    assert(!private_interface(0xc0a80108, 0));
    puts("PASS private interfaces, valid subnet masks, same subnet and /24 limit");
    Options decoded;
    char blank[TokenChars] = {0};
    assert(decode_options(&decoded, 'PM02', 0, 0, SAMPLE_TOKEN, true) && decoded.https &&
           decoded.bearer && decoded.port == DefaultPort && !decoded.autoStart);
    assert(!decode_options(NULL, 'PM02', 0, 0, SAMPLE_TOKEN, false));
    assert(!decode_options(NULL, 'PM02', 'H', 'N', SAMPLE_TOKEN, true));
    assert(!decode_options(NULL, 'PM03', 0, 0, blank, false));
    assert(!decode_options(NULL, 'PM03', 'S', 'N', blank, false));
    assert(!decode_options(NULL, 'PM03', 'H', 'B', blank, false));
    assert(!decode_options(NULL, 'PM04', 'H', 'N', blank, false));
    for (int t = 0; t < 2; t++)
        for (int b = 0; b < 2; b++) {
            assert(decode_options(&decoded, 'PM03', t ? 'S' : 'H', b ? 'B' : 'N',
                                  b ? SAMPLE_TOKEN : blank, t));
            assert(decoded.https == t && decoded.bearer == b && decoded.port == DefaultPort &&
                   !decoded.autoStart);
            const uint16_t ports[] = {DefaultPort, 60443, 1, 65535};
            for (unsigned i = 0; i < sizeof ports / sizeof *ports; ++i)
                for (int automatic = 0; automatic < 2; ++automatic) {
                    uint32_t version = profile_version(ports[i], automatic);
                    assert(decode_options(&decoded, version, t ? 'S' : 'H', b ? 'B' : 'N',
                                          b ? SAMPLE_TOKEN : blank, t));
                    assert(decoded.port == ports[i] && decoded.autoStart == automatic &&
                           decoded.https == t && decoded.bearer == b);
                }
        }
    assert(profile_version(DefaultPort, false) == 'PM03');
    assert(profile_version(60443, false) == (0x50340000u | 60443));
    for (int automatic = 0; automatic < 2; ++automatic) {
        assert(!decode_options(NULL, profile_version(0, automatic), 'H', 'N', blank, false));
        assert(!decode_options(NULL, profile_version(8181, automatic), 'S', 'B', SAMPLE_TOKEN, false));
        assert(!decode_options(NULL, profile_version(8181, automatic), 'H', 'B', blank, true));
    }
    assert(!decode_options(NULL, 0x50360001u, 'H', 'N', blank, false));
    puts("PASS launch opt-in, legacy defaults, port and protection settings in all four modes");
    assert(parse_port("1", 1) == 1 && parse_port("65535", 5) == 65535);
    const char *bad[] = {"", "0", "01", " 42", "+80", "-1", "80a", "80 ", "65536", "123456"};
    for (unsigned j = 0; j < sizeof bad / sizeof *bad; ++j)
        assert(parse_port(bad[j], strlen(bad[j])) == 0);
    puts("PASS port range, canonical decimals and profile round trips in all four modes");
    char dns[HostChars + 1];
    assert(parse_hostname(dns, "Orchard.HOME.Arpa", strlen(TEST_HOST)) && !strcmp(dns, TEST_HOST));
    const char *longest = "123456789012345678901.home.arpa";
    assert(strlen(longest) == HostChars && parse_hostname(dns, longest, HostChars));
    assert(!parse_hostname(dns, "a.b\0c", 5));
    const char *badName[] = {"", "-x.home", "x-.home", ".home", "a..b", "a.b.", "a.b:443",
        "a.b/mcp", " x.y", "a.b ", "a._b", "a.\xff", "a.localhost", "localhost", "a", "*.home",
        "10.0.2.15", "https://a.b", "a@b.c", "a.123", "a.b\r\n", "1234567890123456789012.home.arpa"};
    for (unsigned j = 0; j < sizeof badName / sizeof badName[0]; ++j)
        assert(!parse_hostname(dns, badName[j], strlen(badName[j])));
    Profile saved = {.version = profile_version(60443, true), .auth = 'B', .transport = 'S',
                     .rootLen = 1, .certLen = 1, .keyLen = 1, .token = SAMPLE_TOKEN};
    crypto_blake2b((uint8_t *)saved.hostname, 32, (const uint8_t *)&saved, LegacyBytes - 32);
    assert(!check_profile(&saved, LegacyBytes - 1));
    assert(check_profile(&saved, LegacyBytes) && !strcmp(saved.hostname, "pink-mac.home.arpa"));
    assert(saved.version == profile_version(60443, true) && !memcmp(saved.token, SAMPLE_TOKEN, TokenChars));
    /* Reproduce the extended fixed-name profile written by 0.5.7. Its
       next save must also be readable by the fixed-name application. */
    crypto_blake2b(saved.checksum, sizeof saved.checksum, (const uint8_t *)&saved,
                   offsetof(Profile, checksum));
    assert(check_profile(&saved, sizeof saved));
    Profile encoded;
    size_t bytes = encode_profile(&encoded, &saved);
    assert(bytes == LegacyBytes);
    assert(check_profile(&encoded, bytes) && !memcmp(&saved, &encoded, offsetof(Profile, checksum)));
    encoded.token[1] ^= 1;
    assert(!check_profile(&encoded, bytes));
    assert(parse_hostname(saved.hostname, TEST_HOST, strlen(TEST_HOST)));
    bytes = encode_profile(&encoded, &saved);
    assert(bytes == sizeof saved && check_profile(&encoded, bytes));
    assert(!memcmp(&saved, &encoded, offsetof(Profile, checksum)));
    puts("PASS fixed-name identity round trip in original layout and lossless custom name");
    crypto_blake2b(saved.checksum, 32, (const uint8_t *)&saved, offsetof(Profile, checksum));
    assert(check_profile(&saved, sizeof saved));
    assert(!check_profile(&saved, LegacyBytes));
    saved.hostname[0] = '-';
    assert(!check_profile(&saved, sizeof saved));
    crypto_blake2b(saved.checksum, 32, (const uint8_t *)&saved, offsetof(Profile, checksum));
    assert(!check_profile(&saved, sizeof saved));
    puts("PASS hostname syntax, case folding, legacy identity, corrupt and malformed profiles");
    puts("PASS legacy protected settings, all four new modes and fail-closed decoding");
    const char *valid = credential;
    assert(post(PING, LEGACY "aUthorization: Bearer bogus\r\n") == 400);
    assert(post(PING, LEGACY "Origin: null\r\n") == 403);
    credential = "";
    options = (Options){.port = DefaultPort, .hostname = TEST_HOST};
    options.port = 60443;
    const char *badHost[] = {"pink-mac.home.arpa:60443", "alias.home.arpa:60443", TEST_HOST, TEST_HOST ":19862", "10.0.2.15:60443:80",
                             "10.0.2.15:060443", TEST_HOST ":+60443", "10.0.2.15:60443,foo"};
    for (unsigned i = 0; i < sizeof badHost / sizeof *badHost; ++i)
        assert(post_host(PING, LEGACY, badHost[i]) == 403);
    const char *probe = "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"ping\"}";
    assert(post_host(probe, LEGACY, TEST_HOST ":60443") == 200);
    assert(post_host(probe, LEGACY, "10.0.2.15:60443") == 200);
    assert(post_host(probe, LEGACY "Host: " TEST_HOST ":60443\r\n", TEST_HOST ":60443") == 400);
    options.port = 80;
    assert(post_host(probe, LEGACY, "10.0.2.15") == 200);
    options.https = true;
    assert(post_host(probe, LEGACY, "10.0.2.15") == 403);
    options.port = 443;
    assert(post_host(probe, LEGACY, TEST_HOST) == 200);
    options.https = false;
    assert(post_host(probe, LEGACY, TEST_HOST) == 403);
    options.port = DefaultPort;
    puts("PASS exact Host port, duplicate and ambiguous ports, HTTP 80 / HTTPS 443 omission");
    const char *discovery = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/list\"}";
    assert(post(discovery, LEGACY) == 200 && strstr(sink, "\"name\":\"ping\""));
    assert(post(discovery, LEGACY "Origin: null\r\n") == 403);
    assert(post(discovery, LEGACY "X-Forwarded-For: 10.0.2.2\r\n") == 403);
    assert(post(discovery, LEGACY "Authorization: Bearer abc\r\n") == 400);
    consent = false;
    assert(post(discovery, LEGACY) == 403);
    consent = true;
    options = (Options){.https = true, .bearer = true, .port = DefaultPort, .token = SAMPLE_TOKEN, .hostname = TEST_HOST};
    assert(post(discovery, LEGACY) == 401);
    assert(post(PING, LEGACY "Authorization: Bearer bogus\r\n") == 401);
    assert(post(PING, LEGACY "Authorization: Bearer  " SAMPLE_TOKEN "\r\n") == 401);
    assert(post(PING, LEGACY "Authorization: Bearer " SAMPLE_TOKEN ",bad\r\n") == 401);
    assert(post(PING, LEGACY "Authorization: Basic " SAMPLE_TOKEN "\r\n") == 401);
    credential = valid;
    assert(post(PING, LEGACY) == 429);
    assert(check_authorization("Bearer " SAMPLE_TOKEN, tick, 0x0a000203) == 0);
    assert(check_authorization("Bearer " SAMPLE_TOKEN, tick, 0x0a000202) == 429);
    assert(check_authorization("Bearer " SAMPLE_TOKEN, tick + 180, 0x0a000202) == 0);
    assert(!invoked && !used);
    tick += 181;
    puts("PASS bearer, discovery, duplicate, malformed headers, Origin and throttling");
#else
    assert(post(PING, LEGACY "Authorization: Bearer bogus\r\n") == 403);
#endif
    assert(post(PING, LEGACY "Connection: keep-alive\r\nConnection: close\r\n") == 400);
    assert(post(PING "{}", LEGACY) == 400);
    assert(post(START ",\"arguments\":{\"x\":1,\"x\":2}}}", LEGACY) == 200 && strstr(sink, "-32602"));
    /* MCP ping (protocol method) and tools/call with name ping are distinct.
       Old names must fail at routing, never invoke a tool or enter previews. */
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"ping\"}", LEGACY) == 200 &&
           strstr(x.reply, "\"result\":{}"));
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/"
                "call\",\"params\":{\"name\":\"classic_mac_ping\"}}",
                LEGACY) == 200 &&
           strstr(sink, "-32602"));
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/"
                "call\",\"params\":{\"name\":\"ping\\u0000suffix\"}}",
                LEGACY) == 200 &&
           strstr(sink, "-32602"));
    assert(post(NEWCALL, MODERN "MCP-Name: classic_mac_ping\r\n") == 400);
    assert(post(NEWCALL, MODERN "MCP-Name: screenshot\r\n") == 400);
    assert(!invoked);
    assert(post(NEWCALL, MODERN "MCP-Name: =?base64?cGluZw==?=\r\n") == 200);
    assert(strstr(sink, "\"resultType\":\"complete\"") && !x.reuse && invoked == 1);
    assert(post(PING, LEGACY "Connection: keep-alive\r\n") == 200 && x.reuse && invoked == 2);
    assert(strstr(sink, "pong") && !kit_live());
#ifdef CLASSIC_MCP
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\","
                "\"params\":{\"name\":\"click\",\"arguments\":{}}}",
                LEGACY "Connection: keep-alive\r\n") == 200);
    assert(!x.reuse && strstr(sink, "\"isError\":true") && invoked == 2);
    assert(post(START ",\"arguments\":[]}}", LEGACY) == 200 && strstr(sink, "-32602"));
    assert(post(START ",\"arguments\":{\"private\":\"hidden\"},"
                "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"" STATELESS_VERSION
                "\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}",
                MODERN "MCP-Name: ping\r\n") == 200);
    assert(strstr(sink, "\"result\":{\"resultType\":\"complete\",\"isError\":true") &&
           strstr(sink, "Unknown argument") && !strstr(sink, "private") && !strstr(sink, "hidden"));
    assert(!latest()->stored && latest()->result == LogInvalid && invoked == 2);
    const char *retired[] = {"list_targets", "heartbeat", "get_about"};
    for (size_t i = 0; i < sizeof retired / sizeof retired[0]; ++i) {
        char body[160];
        snprintf(body, sizeof body, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\","
                 "\"params\":{\"name\":\"%s\",\"arguments\":{}}}", retired[i]);
        assert(post(body, LEGACY) == 200 && strstr(sink, "-32602") && !latest()->stored);
    }
    /* A deferred observation cannot run after revocation. The busy path
       closes the original success without dispatching another command. */
    Output deferred = {.write = capture, .after_action = AfterFront};
    consent = false;
    used = 0;
    assert(!kit_observe(&deferred, false) && !used && !kit_live());
    consent = true;
    assert(kit_observe(&deferred, true) && !kit_live() && invoked == 2);
    assert(strstr(sink, "Action sent. State unavailable: Mac OS is busy") &&
           strstr(sink, "Do not repeat") && !strstr(sink, "isError"));
    puts("PASS deferred observation revocation and no replay during a blocking alert");
    unsigned valid_count = log_stats.count;
    char too_many[64 + 4 * MaxVolumes] = "{\"previous_names\":[\"D\"";
    for (int i = 0; i < MaxVolumes; i++)
        strcat(too_many, ",\"D\"");
    strcat(too_many, "]}");
#endif
    const char *invalid[][2] = {
#ifdef CLASSIC_MCP
        {"get_front_state", "{\"owner\":42}"},
        {"get_front_state", "{\"label\":\"Passwords\"}"},
        {"click", "{\"x\":10,\"y\":30,\"then\":\"again\"}"},
        {"type_text", "{\"text\":\"hello\",\"then\":true}"},
        {"ping", "{\"then\":\"screenshot\"}"},
        {"screenshot", "{\"then\":\"front_state\"}"},
        {"screenshot", "{\"max_width\":0}"},
        {"screenshot", "{\"max_width\":4097}"},
        {"wait_for_screen_change", "{\"max_width\":-1}"},
        {"click_control", "{}"},
        {"click_control", "{\"label\":\"X\",\"x\":4}"},
        {"get_dialog_text", "{\"owner\":123}"},
        {"get_menu_state", "{\"menu\":\"File\"}"},
        {"wait_for_process", "{\"name\":\"Finder\",\"state\":\"stopped\"}"},
        {"wait_for_process", "{\"name\":\"Finder\",\"timeout_ms\":-1}"},
        {"wait_for_file", "{\"path\":\"Disk:file\",\"stable_ms\":200}"},
        {"wait_for_file", "{\"path\":\"Disk:file\",\"state\":\"stable\",\"stable_ms\":0}"},
        {"wait_for_file", "{\"path\":\"Disk:file\",\"state\":\"stable\",\"timeout_ms\":100}"},
        {"wait_for_file", "{\"path\":\"Disk:file\",\"state\":\"missing\"}"},
        {"wait_for_screen_change", "{\"since\":\"ZZ\"}"},
        {"wait_for_screen_change", "{\"step\":3}"},
        {"screenshot", "{\"window\":true,\"x\":0}"},
        {"screenshot", "{\"window\":false,\"owner\":\"Finder\"}"},
        {"screenshot", "{\"color\":\"gray\"}"},
        {"screenshot", "{\"since\":\"ABCD1234\"}"},
        {"screenshot", "{\"detailed\":1}"},
        {"get_file_info", "{\"path\":\"Disk:System Folder:Preferences:MCP TLS Server\"}"},
        {"get_file_info", "{\"path\":\"Disk:System Folder:Preferences:MCP TLS Updates\"}"},
        {"get_application_info", "{\"path\":\"relative\"}"},
        {"get_resource", "{\"path\":\"Disk:item\",\"id\":32768,\"resource_type\":\"SIZE\"}"},
        {"get_resource", "{\"path\":\"Disk:item\",\"id\":18446744073709551615,\"resource_type\":\"SIZE\"}"},
        {"get_resource", "{\"path\":\"Disk:item\",\"id\":-32769,\"resource_type\":\"SIZE\"}"},
        {"get_resource", "{\"path\":\"Disk:item\",\"id\":1,\"resource_type\":\"txt\"}"},
        {"get_resource", "{\"path\":\"Disk:item\",\"id\":1.5,\"resource_type\":\"vers\"}"},
        {"list_resources", "{\"path\":\"Disk:item\",\"limit\":33}"},
        {"get_resource", "{\"path\":\"Disk:item\",\"resource_type\":\"vers\"}"},
        {"compare_files", "{\"source\":\"Disk:item\",\"destination\":\"Disk:System Folder:Preferences:MCP TLS Log Index\"}"},
        {"edit_text", "{\"path\":\"Disk:item\",\"old_text\":\"\",\"new_text\":\"A\"}"},
        {"edit_text", "{\"path\":\"Disk:item\",\"old_text\":\"x\"}"},
        {"edit_text", "{\"path\":\"Disk:item\",\"old_text\":\"x\",\"new_text\":false}"},
        {"edit_text", "{\"path\":\"Disk:item\",\"old_text\":\"x\",\"new_text\":\"Y\",\"overwrite\":true}"},
        {"ping", "{\"target\":\"local\"}"},
        {"list_extensions", "{\"name\":\"\"}"},
        {"list_extensions", "{\"name\":\"01234567890123456789012345678901\"}"},
        {"list_extensions", "{\"name\":\"Bad:Path\"}"},
        {"list_extensions", "{\"name\":\"A\\u0000B\"}"},
        {"list_extensions", "{\"detailed\":1}"},
        {"list_control_panels", "{\"detailed\":\"true\"}"},
        {"list_control_panels", "{\"name\":false}"},
        {"list_control_panels", "{\"offset\":-1}"},
        {"list_control_panels", "{\"limit\":0}"},
        {"list_scripting_additions", "{\"limit\":33}"},
        {"list_scripting_additions", "{\"name\":\"\\n\"}"},
        {"list_scripting_additions", "{\"detailed\":null}"},
        {"list_scripting_additions", "{\"target\":\"other\"}"},
        {"list_fonts", "{\"name\":\"\\u2603\"}"},
        {"list_fonts", "{\"detailed\":{}}"},
        {"list_fonts", "{\"path\":\"Disk:Fonts:\"}"},
        {"list_fonts", "{\"limit\":1.25}"},
        {"execute_applescript", "{}"},
        {"execute_applescript", "{\"source\":\"\"}"},
        {"execute_applescript", "{\"source\":\"  \\n\\t\"}"},
        {"execute_applescript", "{\"source\":true}"},
        {"execute_applescript", "{\"source\":\"return 1\\u0000\"}"},
        {"execute_applescript", "{\"source\":\"return 1\",\"timeout_ms\":99}"},
        {"execute_applescript", "{\"source\":\"return 1\",\"timeout_ms\":10001}"},
        {"execute_applescript", "{\"source\":\"return 1\",\"timeout_ms\":0.5}"},
        {"execute_applescript", "{\"source\":\"return 1\",\"target\":\"other\"}"},
        {"get_script_dictionary", "{}"},
        {"get_script_dictionary", "{\"path\":\"Finder\"}"},
        {"get_script_dictionary", "{\"path\":\"Disk:Classic Key\"}"},
        {"get_script_dictionary", "{\"path\":\"Disk:App\",\"app\":\"Finder\"}"},
        {"get_script_dictionary", "{\"app\":\"Finder\",\"offset\":-1}"},
        {"get_script_dictionary", "{\"app\":\"Finder\",\"limit\":65}"},
        {"get_script_dictionary", "{\"app\":\"Finder\",\"limit\":0}"},
        {"get_network_info", "{\"host\":\"10.0.2.2\"}"},
        {"get_network_info", "{\"target\":\"other\"}"},
        {"wait_for_volume", "{}"},
        {"wait_for_volume", "{\"name\":\"\"}"},
        {"wait_for_volume", "{\"name\":\":\"}"},
        {"wait_for_volume", "{\"name\":\"Disk:Folder\"}"},
        {"wait_for_volume", "{\"name\":\"Disk::\"}"},
        {"wait_for_volume", "{\"name\":\"\\n\"}"},
        {"wait_for_volume", "{\"name\":\"01234567890123456789012345678901\"}"},
        {"wait_for_volume", "{\"name\":\"X\",\"state\":\"mount\"}"},
        {"wait_for_volume", "{\"name\":\"X\",\"timeout_ms\":10001}"},
        {"wait_for_volume", "{\"name\":\"X\",\"timeout_ms\":-1}"},
        {"wait_for_volume", "{\"name\":\"X\",\"timeout_ms\":0.4}"},
        {"wait_for_volume", "{\"name\":\"X\",\"previous_names\":[\"A\"]}"},
        {"wait_for_volume", "{\"name\":\"Disk\\u0000B\"}"},
        {"wait_for_volume", "{\"name\":\"\\u2603\"}"},
        {"wait_for_volume", too_many},
        {"wait_for_volume", "{\"previous_names\":[]}"},
        {"wait_for_volume", "{\"previous_names\":[\"Disk\",null]}"},
        {"wait_for_volume", "{\"previous_names\":[\"Disk:Doc\"]}"},
        {"wait_for_volume", "{\"previous_names\":\"Disk\"}"},
#endif
        {"wait_for_window", "{\"timeout_ms\":10001}"},
        {"wait_for_dialog", "{\"timeout_ms\":-1}"},
        {"get_window_controls", "{\"owner\":\"\"}"},
        {"get_system_info", "{\"username\":true}"},
        {"search_files", "{\"name\":\"test\"}"},
        {"search_files", "{\"path\":\"Disk:Folder\"}"},
        {"search_files", "{\"path\":\"Disk:\",\"name\":\"x\",\"pattern\":\"*\"}"},
        {"search_files", "{\"path\":\"Disk:\",\"pattern\":\"*\",\"limit\":65}"},
        {"search_files", "{\"path\":\"Disk:\",\"pattern\":\"*\",\"max_depth\":5}"},
        {"rename_file", "{\"source\":\"Disk:Before\",\"new_name\":\"Bad:Leaf\"}"},
        {"rename_file", "{\"source\":\"Disk:Before\",\"new_name\":\"Classic Key\"}"},
        {"copy_file", "{\"source\":\"Disk:Before\",\"destination\":\"Disk:After\",\"overwrite\":true}"},
        {"read_text", "{\"path\":\"Disk:mCp idEntity\"}"},
        {"rename_file", "{\"source\":\"Disk:Before\",\"new_name\":\"MCP Identity\"}"},
        {"copy_file",
         "{\"source\":\"Disk:Before\",\"destination\":\"Disk:Prefs:MCP TLS 0011223344556677\"}"},
        {"move_file", "{\"source\":\"Run Keys:Private\",\"destination\":\"Disk:Private\"}"},
    };
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        char body[1024];
        snprintf(body, sizeof body,
                 "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/"
                 "call\",\"params\":{\"name\":\"%s\",\"arguments\":%s}}",
                 invalid[i][0], invalid[i][1]);
        assert(post(body, LEGACY) == 200 && invoked == 2);
#ifdef CLASSIC_MCP
        if (!strstr(sink, "\"isError\":true"))
            fprintf(stderr, "Unexpected reply for case %zu (%s): %s\n", i, invalid[i][0], sink);
        assert(strstr(sink, "\"result\":{\"isError\":true") && !strstr(sink, "\"error\":"));
        assert(latest()->result == LogInvalid && !latest()->stored);
#else
        assert(strstr(sink, "-32602"));
#endif
    }
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/list\"}", LEGACY) == 200);
    yyjson_doc *catalog = yyjson_read(sink, used, 0);
    assert(catalog);
    yyjson_val *result = yyjson_obj_get(yyjson_doc_get_root(catalog), "result");
    yyjson_val *listing = yyjson_obj_get(result, "tools");
#ifdef CLASSIC_MCP
    assert(T_System == 37 && T_WaitVolume == 38 && T_Network == 39 &&
           T_ExecuteScript == 40 && T_Dictionary == 41 && T_Extensions == 42 &&
           T_ControlPanels == 43 && T_ScriptingAdditions == 44 && T_Fonts == 45 &&
           T_ClickControl == 46 && T_Compare == 57 && T_FrontState == 58 && T_Status == 59 && ToolCount == 60);
    const int published_count = 57;
#else
    assert(ToolCount == 38);
    const int published_count = ToolCount;
#endif
    assert(yyjson_arr_size(listing) == (size_t)published_count);
    int row = 0;
    for (int i = 0; i < ToolCount; i++) {
#ifdef CLASSIC_MCP
        if (i == T_Targets || i == T_Heartbeat || i == T_AboutMac)
            continue;
#endif
        yyjson_val *name = yyjson_obj_get(yyjson_arr_get(listing, row++), "name");
        assert(yyjson_equals_str(name, tools[i].name));
        assert(tool_id(name) == (enum ToolID)i && !strstr(tools[i].name, "classic_mac_"));
    }
    printf("PASS all %d short names match dispatch, protocol ping separate, stale names rejected\n", published_count);
#ifdef CLASSIC_MCP
    int hints = 0;
    size_t idx, count;
    yyjson_val *entry;
    yyjson_arr_foreach(listing, idx, count, entry) {
        yyjson_val *annotations = yyjson_obj_get(entry, "annotations");
        int id = tool_id(yyjson_obj_get(entry, "name"));
        assert(yyjson_is_bool(yyjson_obj_get(annotations, "openWorldHint")));
        bool external = yyjson_get_bool(yyjson_obj_get(annotations, "openWorldHint"));
        if (external)
            hints++;
        assert(!external || !tools[id].read);
        if (id == T_Launch || id == T_OpenDocument || id == T_ExecuteScript)
            assert(external && yyjson_is_true(yyjson_obj_get(annotations, "destructiveHint")));
        yyjson_val *props = yyjson_obj_get(yyjson_obj_get(entry, "inputSchema"), "properties");
        const char *arg = id == T_Screen ? "since" : id == T_WaitFile ? "stable_ms" :
                          id == T_WaitVolume ? "previous_names" : id == T_Upload ? "total" : NULL;
        if (arg)
            assert(yyjson_is_str(yyjson_obj_get(yyjson_obj_get(props, arg), "description")));
    }
    assert(hints == 13);
    printf("PASS tool annotations and argument descriptions (%zu bytes)\n", used);
#endif
    yyjson_doc_free(catalog);
#ifdef CLASSIC_MCP
    assert(log_stats.count == valid_count + sizeof invalid / sizeof invalid[0] + 1 &&
           latest()->kind == LogList && latest()->result == LogOK);
    test_network();
    test_volume();
    test_dictionary();
    test_inventory();
    test_upload_summary();
    test_activity();
    test_bodies();
    test_recovery();
    test_diagnostics();
    int before = invoked;
    assert(post("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{"
                "\"name\":\"read_text\",\"arguments\":{\"path\":"
                "\"Disk:System Folder:Preferences:mCp TlS Server\"}}}",
                LEGACY) == 200);
    assert(strstr(sink, "\"isError\":true") && before == invoked);
    activity_close();
    puts("PASS internal server preference paths refused before Toolbox dispatch");
#endif
    printf("PASS %d tool schemas and %zu invalid extension argument cases\n", published_count,
           sizeof invalid / sizeof invalid[0]);
    puts("PASS HTTPS guards, mid-call revocation, byte fragmentation, framing, metadata and routing");
}
