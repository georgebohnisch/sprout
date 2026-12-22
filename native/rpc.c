#include "lab.h"
#include "yyjson.h"
#include <stdio.h>
#include <string.h>

/* The parser and ID encoder share a fixed arena. Insitu parsing needs four
   spare bytes after the last body byte, even when a request fills both limits. */
_Static_assert(YYJSON_PADDING_SIZE <= 4, "update Exchange padding");
static uint64_t arena[6144];

#define TOOL_FIELDS                                                                                    \
    "\"inputSchema\":{\"type\":\"object\",\"properties\":{},\"additionalProperties\":false},"          \
    "\"annotations\":{\"readOnlyHint\":true,\"destructiveHint\":false,\"openWorldHint\":false}"
#define PING "classic_mac_ping"
#define ABOUT "classic_mac_get_about"

static const char hello[] = "{\"protocolVersion\":\"" LAB_VERSION "\","
                            "\"serverInfo\":{\"name\":\"native-os9-lab\",\"version\":\"0.1.0\"},"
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
    return message(x, id, "result", json, 200);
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
    bool init = yyjson_equals_str(method, "initialize");
    if (!init && !x->version)
        return 400;
    if (!request_id) {
        /* This server has no notification actions. Never dispatch a tool without an ID. */
        return !strncmp(yyjson_get_str(method), "notifications/", 14) ? 202 : 400;
    }
    if (!yyjson_is_int(request_id) && !(yyjson_is_str(request_id) && yyjson_get_len(request_id) <= 128))
        return invalid(x);
    const char *id = yyjson_val_write_opts(request_id, 0, &pool, NULL, NULL);
    if (!id)
        return invalid(x);
    if (init) {
        yyjson_val *client = yyjson_obj_get(params, "clientInfo");
        if (!object(client) || !yyjson_is_str(yyjson_obj_get(client, "name")) ||
            !yyjson_is_str(yyjson_obj_get(client, "version")) ||
            !yyjson_is_str(yyjson_obj_get(params, "protocolVersion")) ||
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
