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
#define PING "ping"
#define ABOUT "get_about"

#define VERSIONS "[\"" STATELESS_VERSION "\",\"" LAB_VERSION "\"]"
#ifdef KIT_HTTPS
#include "secure/secure.h"
#ifdef CLASSIC_MCP
#include "classic/version.h"
#define SERVER_INFO "{\"name\":\"Sprout\",\"title\":\"Sprout\",\"version\":\"" CLASSIC_VERSION "\"}"
#else
#define SERVER_INFO "{\"name\":\"classic-mac-https\",\"version\":\"0.2.0\"}"
#endif
#else
#define SERVER_INFO "{\"name\":\"native-os9-lab\",\"version\":\"0.1.0\"}"
#endif
#define META_PREFIX "io.modelcontextprotocol/"

static const char discover[] = "{\"supportedVersions\":" VERSIONS ",\"capabilities\":{\"tools\":{}},"
                               "\"_meta\":{\"" META_PREFIX "serverInfo\":" SERVER_INFO "}}";
static const char hello[] = "{\"protocolVersion\":\"" LAB_VERSION "\","
                            "\"serverInfo\":" SERVER_INFO ","
                            "\"capabilities\":{\"tools\":{\"listChanged\":false}}}";
#ifndef KIT_HTTPS
static const char catalog[] =
    "{\"tools\":["
    "{\"name\":\"" PING "\",\"description\":\"Check the native PowerPC server.\"," TOOL_FIELDS "},"
    "{\"name\":\"" ABOUT
    "\",\"description\":\"Read guest OS version, physical RAM and uptime in ticks.\"," TOOL_FIELDS
    ",\"outputSchema\":{\"type\":\"object\",\"additionalProperties\":false,"
    "\"properties\":{\"os\":{\"type\":\"string\"},\"ramKiB\":{\"type\":\"integer\"},"
    "\"ticks\":{\"type\":\"integer\"}},\"required\":[\"os\",\"ramKiB\",\"ticks\"]}}]}";

#endif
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
#ifndef KIT_HTTPS
        json == catalog ||
#endif
                json == discover
            ? ",\"ttlMs\":0,\"cacheScope\":\"private\""
            : "";
    int n = snprintf(x->reply, sizeof x->reply,
                     "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":{\"resultType\":\"complete\"%s%s%s}",
                     id, cache, json[1] == '}' ? "" : ",", json + 1);
    if (n < 0 || (size_t)n >= sizeof x->reply) {
        x->reply[0] = 0;
        return 500;
    }
    return 200;
}

/* The only values logged are the static description and numeric code
   used in this reply. The request ID and optional data remain private. */
static int rpc_failure(Exchange *x, const char *id, int code, const char *description, int status,
                       const char *requested) {
    char error[220];
    int n;
    if (requested)
        n = snprintf(error, sizeof error,
                     "{\"code\":%d,\"message\":\"%s\","
                     "\"data\":{\"supported\":" VERSIONS ",\"requested\":%s}}",
                     code, description, requested);
    else
        n = snprintf(error, sizeof error, "{\"code\":%d,\"message\":\"%s\"}", code, description);
    if (n < 0 || (size_t)n >= sizeof error)
        return 500;
#ifdef CLASSIC_MCP
    activity_rpc_error(code, description);
#endif
    return message(x, id, "error", error, status);
}

static int invalid(Exchange *x) {
    return rpc_failure(x, "null", -32600, "Invalid Request", 400, NULL);
}

static int parameters(Exchange *x, const char *id) {
    return rpc_failure(x, id, -32602, "Invalid params", 200, NULL);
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

#ifndef KIT_HTTPS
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

#endif
static int mismatch(Exchange *x, const char *id) {
    return rpc_failure(x, id, -32020, "Header mismatch", 400, NULL);
}

/* Compare canonical ASCII names or the MCP Base64 header envelope. */
static bool matches_name(const char *header, yyjson_val *name) {
    if (!header || !yyjson_is_str(name))
        return false;
    if (yyjson_equals_str(name, header))
        return true;
#ifdef KIT_HTTPS
    size_t n = strlen(header);
    if (n < 11 || n > 98 || strncmp(header, "=?base64?", 9) || strcmp(header + n - 2, "?="))
        return false;
    char buf[89];
    n -= 11;
    memcpy(buf, header + 9, n);
    buf[n] = 0;
    return decode64(buf, &n) && yyjson_equals_strn(name, buf, n);
#else
    return (yyjson_equals_str(name, PING) && !strcmp(header, "=?base64?cGluZw==?=")) ||
           (yyjson_equals_str(name, ABOUT) && !strcmp(header, "=?base64?Z2V0X2Fib3V0?="));
#endif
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
        return rpc_failure(x, id, -32022, "Unsupported protocol version", 400, requested);
    }
    x->modern = true;
    yyjson_val *client = yyjson_obj_get(meta, META_PREFIX "clientInfo");
    if (!object(meta) || !yyjson_is_str(version) ||
        !object(yyjson_obj_get(meta, META_PREFIX "clientCapabilities")) ||
        (client && !client_info(client)))
        return rpc_failure(x, id, -32602, "Invalid request metadata", 400, NULL);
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
#ifdef CLASSIC_MCP
    activity_stage(body, x->length);
#endif
    memset(body + x->length, 0, YYJSON_PADDING_SIZE);
    /* A full upload is mainly one string. Keep the parser arena independent
       of the string's length and still require a single complete JSON value. */
    yyjson_doc *doc =
        yyjson_read_opts(body, x->length, YYJSON_READ_INSITU | YYJSON_READ_STOP_WHEN_DONE, &pool, NULL);
    if (doc) {
        size_t n = yyjson_doc_get_read_size(doc);
        while (n < x->length &&
               (body[n] == ' ' || body[n] == '\n' || body[n] == '\t' || body[n] == '\r'))
            n++;
        if (n != x->length)
            doc = NULL;
    }
    if (!doc)
        return rpc_failure(x, "null", -32700, "Parse error", 400, NULL);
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
#ifdef CLASSIC_MCP
    activity_method(yyjson_get_str(method), yyjson_get_len(method));
#endif
    if (!request_id) {
        /* This server has no notification actions. Never dispatch a tool without an ID. */
        int status = x->version && !strcmp(x->version, LAB_VERSION) && !x->method && !x->name &&
                             !strncmp(yyjson_get_str(method), "notifications/", 14)
                         ? 202
                         : 400;
        return status;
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
#ifdef CLASSIC_MCP
    /* GUI actions may leave another process tracking a modal event long
       past the idle connection window. Finish the reply on this socket. */
    if (x->reuse && yyjson_equals_str(method, "tools/call")) {
        yyjson_val *tool = yyjson_obj_get(params, "name");
        yyjson_val *after = yyjson_obj_get(yyjson_obj_get(params, "arguments"), "then");
        if ((after && !yyjson_equals_str(after, "none")) ||
            yyjson_equals_str(tool, "click_control") || yyjson_equals_str(tool, "click") ||
            yyjson_equals_str(tool, "mouse_drag") ||
            yyjson_equals_str(tool, "key_press") || yyjson_equals_str(tool, "type_text") ||
            yyjson_equals_str(tool, "menu_select") || yyjson_equals_str(tool, "launch_app") ||
            yyjson_equals_str(tool, "open_document") || yyjson_equals_str(tool, "quit_app") ||
            yyjson_equals_str(tool, "send_appleevent") || yyjson_equals_str(tool, "execute_applescript"))
            x->reuse = false;
    }
#endif
#ifdef KIT_HTTPS
    if (yyjson_equals_str(method, "tools/list") || yyjson_equals_str(method, "tools/call"))
        return secure_dispatch(root, id, x->modern);
#else
    if (yyjson_equals_str(method, "tools/list")) {
        if (yyjson_obj_get(params, "cursor"))
            return parameters(x, id);
        return result(x, id, catalog);
    }
    if (yyjson_equals_str(method, "tools/call"))
        return call(x, id, params);
#endif
    return rpc_failure(x, id, -32601, "Method not found", 200, NULL);
}
