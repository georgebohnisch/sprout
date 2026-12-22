#include "lab.h"
#include "yyjson.h"
#include <stdio.h>
#include <string.h>

/* The parser and ID encoder share a fixed arena. Insitu parsing needs four
   spare bytes after the last body byte, even when a request fills both limits. */
_Static_assert(YYJSON_PADDING_SIZE <= 4, "update Exchange padding");
static uint64_t arena[6400];

#define TOOL_FIELDS                                                                                    \
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false},"          \
    "\"annotations\":{\"readOnlyHint\":true,\"destructiveHint\":false,\"openWorldHint\":false}"
#define PING "classic_mac_ping"
#define ABOUT "classic_mac_get_about"

#define VERSIONS "[\"" STATELESS_VERSION "\",\"" LAB_VERSION "\"]"
#define SERVER_INFO "{\"name\":\"native-os9-lab\",\"version\":\"0.1.0\"}"
#define META_PREFIX "io.modelcontextprotocol/"

static const char discover[] = "{\"supportedVersions\":" VERSIONS ",\"capabilities\":{\"tools\":{}},"
                               "\"_meta\":{\"" META_PREFIX "serverInfo\":" SERVER_INFO "}}";
static const char hello[] = "{\"protocolVersion\":\"" LAB_VERSION "\","
                            "\"serverInfo\":" SERVER_INFO ","
                            "\"capabilities\":{\"tools\":{\"listChanged\":false}}}";
static const char catalog[] =
    "{\"tools\":["
    "{\"name\":\"" PING "\",\"description\":\"Check the native PowerPC server.\"," TOOL_FIELDS "},"
    "{\"name\":\"" ABOUT
    "\",\"description\":\"Read guest OS version, physical RAM and uptime in ticks.\"," TOOL_FIELDS
    ",\"outputSchema\":{\"type\":\"object\",\"additionalProperties\":false,"
    "\"properties\":{\"os\":{\"type\":\"string\"},\"ramKiB\":{\"type\":\"integer\"},"
    "\"ticks\":{\"type\":\"integer\"}},\"required\":[\"os\",\"ramKiB\",\"ticks\"]}}]}";

static int message(Exchange *x, const char *id, const char *field, const char *json, int status) {
    int n = snprintf(x->reply, sizeof x->reply, "{\"jsonrpc\":\"2.0\",\"id\":%s,\"%s\":%s}", id, field,
                     json);
    if (n < 0 || (size_t)n >= sizeof x->reply) {
        x->reply[0] = 0;
        return 500;
    }
    return status;
}

static int result(Exchange *x, const char *id, const char *json) {
    if (!x->modern)
        return message(x, id, "result", json, 200);
    /* The 2026 catalog and discovery schemas require cache policy. Nothing
       here should be reused for a different bearer or across lab runs. */
    const char *cache =
        json == catalog || json == discover ? ",\"ttlMs\":0,\"cacheScope\":\"private\"" : "";
    int n = snprintf(x->reply, sizeof x->reply,
                     "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"resultType\":\"complete\"%s%s%s}",
                     id, cache, json[1] == '}' ? "" : ",", json + 1);
    if (n < 0 || (size_t)n >= sizeof x->reply) {
        x->reply[0] = 0;
        return 500;
    }
    return 200;
}

static int invalid(Exchange *x) {
    return message(x, "null", "error", "{\"code\":-32600,\"message\":\"Invalid Request\"}", 400);
}

static int parameters(Exchange *x, const char *id) {
    return message(x, id, "error", "{\"code\":-32602,\"message\":\"Invalid params\"}", 200);
}

/* Reject ambiguous dispatch objects and escaped duplicate keys. */
static bool object(yyjson_val *v) {
    if (!yyjson_is_obj(v) || yyjson_obj_size(v) > 32)
        return false;
    size_t i, count;
    yyjson_val *key, *value;
    yyjson_obj_foreach(v, i, count, key, value) {
        const char *s = yyjson_get_str(key);
        if (strlen(s) != yyjson_get_len(key) || yyjson_obj_get(v, s) != value)
            return false;
    }
    return true;
}

static int call(Exchange *x, const char *id, yyjson_val *params) {
    yyjson_val *name = yyjson_obj_get(params, "name");
    yyjson_val *args = yyjson_obj_get(params, "arguments");
    if (!yyjson_is_str(name) || (args && (!yyjson_is_obj(args) || yyjson_obj_size(args))))
        return parameters(x, id);
    if (yyjson_equals_str(name, PING))
        return result(x, id, "{\"content\":[{\"type\":\"text\",\"text\":\"pong\"}]}");
    if (!yyjson_equals_str(name, ABOUT))
        return parameters(x, id);

    About a = guest_about();
    if (!a.major || !a.ram_kib)
        return result(
            x, id,
            "{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"Gestalt unavailable\"}]}");
    char info[420];
    int n = snprintf(info, sizeof info,
                     "{\"content\":[{\"type\":\"text\",\"text\":\"Mac OS %x.%x.%x on PowerPC, %lu KiB "
                     "RAM, %lu ticks\"}],"
                     "\"structuredContent\":{\"os\":\"%x.%x.%x\",\"ramKiB\":%lu,\"ticks\":%lu}}",
                     a.major, a.minor, a.patch, a.ram_kib, a.ticks, a.major, a.minor, a.patch,
                     a.ram_kib, a.ticks);
    return n > 0 && (size_t)n < sizeof info ? result(x, id, info) : 500;
}

static int mismatch(Exchange *x, const char *id) {
    return message(x, id, "error", "{\"code\":-32020,\"message\":\"Header mismatch\"}", 400);
}

/* The two allowlisted names are ASCII. Compare the optional Base64 envelope
   to their canonical encodings as well, without decoding into a new buffer. */
static bool matches_name(const char *header, yyjson_val *name) {
    if (!header || !yyjson_is_str(name))
        return false;
    if (yyjson_equals_str(name, header))
        return true;
    return (yyjson_equals_str(name, PING) && !strcmp(header, "=?base64?Y2xhc3NpY19tYWNfcGluZw==?=")) ||
           (yyjson_equals_str(name, ABOUT) &&
            !strcmp(header, "=?base64?Y2xhc3NpY19tYWNfZ2V0X2Fib3V0?="));
}

static bool client_info(yyjson_val *v) {
    return object(v) && yyjson_is_str(yyjson_obj_get(v, "name")) &&
           yyjson_is_str(yyjson_obj_get(v, "version"));
}

/* Select the revision per request. Never keep a global "initialized" bit
   that could carry one client's version or capabilities into another. */
static int check_version(Exchange *x, const char *id, yyjson_val *method, yyjson_val *params,
                         yyjson_alc *pool) {
    yyjson_val *meta = yyjson_obj_get(params, "_meta");
    yyjson_val *version = yyjson_obj_get(meta, META_PREFIX "protocolVersion");
    if (!x->version) {
        if (x->method || x->name || version)
            return mismatch(x, id);
        return yyjson_equals_str(method, "initialize") ? 0 : 400;
    }
    if (!strcmp(x->version, LAB_VERSION)) {
        return x->method || x->name || version ? mismatch(x, id) : 0;
    }
    if (strcmp(x->version, STATELESS_VERSION)) {
        /* Encode only a short version date. Never reflect arbitrary headers. */
        if (!yyjson_is_str(version) || yyjson_get_len(version) != 10 ||
            !yyjson_equals_str(version, x->version) || strspn(x->version, "-0123456789") != 10)
            return 400;
        const char *requested = yyjson_val_write_opts(version, 0, pool, NULL, NULL);
        if (!requested)
            return invalid(x);
        char error[220];
        snprintf(error, sizeof error,
                 "{\"code\":-32022,\"message\":\"Unsupported protocol version\","
                 "\"data\":{\"supported\":" VERSIONS ",\"requested\":%s}}",
                 requested);
        return message(x, id, "error", error, 400);
    }
    x->modern = true;
    yyjson_val *client = yyjson_obj_get(meta, META_PREFIX "clientInfo");
    if (!object(meta) || !yyjson_is_str(version) ||
        !object(yyjson_obj_get(meta, META_PREFIX "clientCapabilities")) ||
        (client && !client_info(client)))
        return message(x, id, "error", "{\"code\":-32602,\"message\":\"Invalid request metadata\"}",
                       400);
    if (!x->method || !yyjson_equals_str(method, x->method) || !yyjson_equals_str(version, x->version))
        return mismatch(x, id);
    bool named = yyjson_equals_str(method, "tools/call") || yyjson_equals_str(method, "prompts/get") ||
                 yyjson_equals_str(method, "resources/read");
    if (named) {
        const char *field = yyjson_equals_str(method, "resources/read") ? "uri" : "name";
        if (!matches_name(x->name, yyjson_obj_get(params, field)))
            return mismatch(x, id);
    } else if (x->name)
        return mismatch(x, id);
    return 0;
}

int handle_rpc(Exchange *x) {
    yyjson_alc pool;
    if (!yyjson_alc_pool_init(&pool, arena, sizeof arena))
        return 500;
    char *body = x->input + x->head;
    memset(body + x->length, 0, YYJSON_PADDING_SIZE);
    yyjson_doc *doc = yyjson_read_opts(body, x->length, YYJSON_READ_INSITU, &pool, NULL);
    if (!doc)
        return message(x, "null", "error", "{\"code\":-32700,\"message\":\"Parse error\"}", 400);
    /* All allocations live in arena and are reclaimed together on the next request. */
    yyjson_val *root = yyjson_doc_get_root(doc);
    if (!object(root) || !yyjson_equals_str(yyjson_obj_get(root, "jsonrpc"), "2.0") ||
        yyjson_obj_get(root, "result") || yyjson_obj_get(root, "error"))
        return invalid(x);
    yyjson_val *method = yyjson_obj_get(root, "method");
    yyjson_val *params = yyjson_obj_get(root, "params");
    yyjson_val *request_id = yyjson_obj_get(root, "id");
    if (!yyjson_is_str(method) || (params && !object(params)))
        return invalid(x);
    if (!request_id) {
        /* This server has no notification actions. Never dispatch a tool without an ID. */
        return x->version && !strcmp(x->version, LAB_VERSION) && !x->method && !x->name &&
                       !strncmp(yyjson_get_str(method), "notifications/", 14)
                   ? 202
                   : 400;
    }
    if (!yyjson_is_int(request_id) && !(yyjson_is_str(request_id) && yyjson_get_len(request_id) <= 128))
        return invalid(x);
    const char *id = yyjson_val_write_opts(request_id, 0, &pool, NULL, NULL);
    if (!id)
        return invalid(x);
    int error = check_version(x, id, method, params, &pool);
    if (error)
        return error;
    if (x->modern && yyjson_equals_str(method, "server/discover"))
        return result(x, id, discover);
    if (!x->modern && yyjson_equals_str(method, "initialize")) {
        yyjson_val *client = yyjson_obj_get(params, "clientInfo");
        if (!client_info(client) || !yyjson_is_str(yyjson_obj_get(params, "protocolVersion")) ||
            !object(yyjson_obj_get(params, "capabilities")))
            return parameters(x, id);
        return result(x, id, hello);
    }
    if (yyjson_equals_str(method, "ping"))
        return result(x, id, "{}");
    if (yyjson_equals_str(method, "tools/list")) {
        if (yyjson_obj_get(params, "cursor"))
            return parameters(x, id);
        return result(x, id, catalog);
    }
    if (yyjson_equals_str(method, "tools/call"))
        return call(x, id, params);
    return message(x, id, "error", "{\"code\":-32601,\"message\":\"Method not found\"}", 200);
}
