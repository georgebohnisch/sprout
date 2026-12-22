/* One synchronous exchange at a time, even on a persistent TLS connection.
   The active row is visible while a long Toolbox operation yields. */
#include "activity.h"
#include "../kit/kit.h"
#include <monocypher.h>
#include <yyjson.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static LogRow history[HistoryCapacity];
_Static_assert(sizeof history <= 1536, "Keep log storage within 1.5 KiB");
_Static_assert(LogToolBase + ToolCount <= 256, "Log operation must fit in a byte");
static uint32_t client_ip;
static unsigned next;
static LogRow *pending;
static enum ActivityResult outcome;
LogStats log_stats;

static const char *const operations[] = {"HTTP request",    "TLS handshake",
                                         "Connection",      "Unknown method",
                                         "initialize",      "notifications/initialized",
                                         "server/discover", "ping (MCP)",
                                         "tools/list",      "tools/call"};
_Static_assert(sizeof operations / sizeof operations[0] == LogToolBase, "Missing activity name");
const char *activity_name(uint8_t kind) {
    if (kind < LogToolBase)
        return operations[kind];
    unsigned id = kind - LogToolBase;
    return id < ToolCount ? tools[id].name : operations[LogUnknown];
}
const char *activity_result(uint8_t status) {
    static const char *const labels[] = {"Running", "OK", "Invalid", "Denied", "Error", "Failed"};
    return status <= LogFailed ? labels[status] : "Failed";
}
const LogRow *activity_row(unsigned index) {
    if (index >= log_stats.count)
        return NULL;
    return &history[(next + HistoryCapacity - log_stats.count + index) % HistoryCapacity];
}

/* Only store a bounded reconstruction, never raw JSON, headers, filenames,
   arbitrary keys, identifiers supplied as strings, typed text or file data.
   Capture is opt-in for this launch. A slot can outlive its row or vice versa. */
typedef struct {
    unsigned row;
    LogDetail view;
} BodySlot;
static BodySlot *slots;
static unsigned cursor;
enum { Absent, Evicted, Stored };
static uint8_t details[HistoryCapacity];
_Static_assert(sizeof(BodySlot) * DetailCount < 8400, "Request preview budget");
static void clear_bodies(void) {
    if (slots)
        crypto_wipe(slots, sizeof(*slots) * DetailCount);
    memset(details, Absent, sizeof details);
    cursor = 0;
}
bool activity_capturing(void) {
    return slots != NULL;
}
bool activity_capture(bool enable) {
    if (enable == activity_capturing())
        return true;
    if (enable) {
        slots = calloc(DetailCount, sizeof(*slots));
        if (!slots)
            return false;
    } else {
        clear_bodies();
        free(slots);
        slots = NULL;
    }
    log_stats.revision++;
    return true;
}
const LogDetail *activity_detail(const LogRow *row, bool *expired) {
    *expired = false;
    if (!slots || !row)
        return NULL;
    unsigned index = row - history;
    if (index >= HistoryCapacity)
        return NULL;
    unsigned mark = details[index];
    *expired = mark == Evicted;
    return mark >= Stored ? &slots[mark - Stored].view : NULL;
}
typedef struct {
    LogDetail *body;
    size_t used;
} Preview;
static void add(Preview *out, const char *s) {
    size_t n = strlen(s);
    size_t remaining = DetailBytes - 1 - out->used;
    if (n > remaining) {
        out->body->truncated = true;
        n = remaining;
    }
    memcpy(out->body->text + out->used, s, n);
    out->used += n;
    out->body->text[out->used] = 0;
}
static void redact(Preview *out) {
    out->body->redacted = true;
    add(out, "\"[redacted]\"");
}
static void quoted(Preview *out, const char *s) {
    add(out, "\"");
    add(out, s);
    add(out, "\"");
}
static void number(Preview *out, yyjson_val *value) {
    /* The Retro68 printf subset reads only one word of a 64-bit number.
       Unsigned subtraction also handles the most negative signed ID. */
    bool negative = yyjson_is_sint(value) && yyjson_get_sint(value) < 0;
    uint64_t n = yyjson_is_uint(value) ? yyjson_get_uint(value) : (uint64_t)yyjson_get_sint(value);
    if (negative)
        n = 0 - n;
    char digits[22], *p = digits + sizeof digits;
    *--p = 0;
    do {
        *--p = '0' + n % 10;
        n /= 10;
    } while (n);
    if (negative)
        *--p = '-';
    add(out, p);
}
/* Traverse only the envelope, params, and arguments. No recursion into
   attacker-controlled metadata, arrays, or additional nested objects. */
static void preview_object(Preview *out, yyjson_val *obj, unsigned level) {
    static const char *const envelope[] = {"jsonrpc", "id", "method", "params", NULL};
    static const char *const params[] = {"name",       "arguments",    "_meta",  "protocolVersion",
                                         "clientInfo", "capabilities", "cursor", NULL};
    const char *const *allowed = level ? params : envelope;
    size_t i, n;
    yyjson_val *key, *val;
    add(out, "{");
    yyjson_obj_foreach(obj, i, n, key, val) {
        if (out->body->truncated)
            return;
        const char *label = NULL;
        int f = FNone;
        if (level == 2) {
            for (int j = 1; j < FieldCount; j++)
                if (yyjson_equals_str(key, field_name(j))) {
                    label = field_name(j);
                    f = j;
                    break;
                }
        } else {
            for (int j = 0; allowed[j]; j++)
                if (yyjson_equals_str(key, allowed[j])) {
                    label = allowed[j];
                    break;
                }
        }
        if (i)
            add(out, ",");
        add(out, "\r");
        for (unsigned j = 0; j <= level; j++)
            add(out, "  ");
        if (!label) {
            char tag[32];
            snprintf(tag, sizeof tag, "[other %u]", (unsigned)i + 1);
            quoted(out, tag);
            add(out, ": ");
            redact(out);
            continue;
        }
        quoted(out, label);
        add(out, ": ");
        if (level < 2 && !strcmp(label, level ? "arguments" : "params") && yyjson_is_obj(val))
            preview_object(out, val, level + 1);
        else if (!level && !strcmp(label, "jsonrpc"))
            quoted(out, "2.0");
        else if (!level && !strcmp(label, "method") && pending->kind != LogUnknown)
            quoted(out, pending->kind == LogPing ? "ping" : activity_name(pending->kind));
        else if (!level && !strcmp(label, "id") && yyjson_is_int(val))
            number(out, val);
        else if (level == 1 && !strcmp(label, "name")) {
            char tool[64];
            int j;
            for (j = 0; j < ToolCount; j++) {
                snprintf(tool, sizeof tool, "classic_mac_%s", tools[j].name);
                if (yyjson_equals_str(val, tool)) {
                    quoted(out, tool);
                    break;
                }
            }
            if (j == ToolCount)
                redact(out);
        } else if (level == 2 && yyjson_is_int(val) &&
                   ((f >= X && f <= Step) || (f >= Clicks && f <= Y2) || f == Offset || f == Length ||
                    f == Total || f == TimeoutMs || f == Depth || f == Limit))
            number(out, val);
        else if ((f == Overwrite || f == MacBinary) && yyjson_is_bool(val))
            add(out, yyjson_get_bool(val) ? "true" : "false");
        else if (f == Target && yyjson_equals_str(val, "local"))
            quoted(out, "local");
        else if (yyjson_is_null(val))
            add(out, "null");
        else
            redact(out);
    }
    if (yyjson_obj_size(obj)) {
        add(out, "\r");
        for (unsigned j = 0; j < level; j++)
            add(out, "  ");
    }
    add(out, "}");
}
void activity_body(yyjson_val *root, size_t length) {
    if (!slots || !pending || !yyjson_is_obj(root))
        return;
    BodySlot *slot = &slots[cursor];
    if (details[slot->row] == cursor + Stored)
        details[slot->row] = Evicted;
    crypto_wipe(slot, sizeof(*slot));
    slot->row = pending - history;
    details[slot->row] = cursor + Stored;
    cursor = (cursor + 1) % DetailCount;
    Preview out = {&slot->view, 0};
    preview_object(&out, root, 0);
    if (length >= DetailBytes)
        slot->view.truncated = true;
}

void activity_clear(void) {
    clear_bodies();
    /* Keep session totals, and never orphan an operation in progress. */
    LogRow active = {0};
    if (pending)
        active = *pending;
    memset(history, 0, sizeof history);
    next = 0;
    if (pending) {
        pending = &history[next++];
        *pending = active;
    }
    log_stats.count = next;
    log_stats.revision++;
}
void activity_client(uint32_t ip) {
    client_ip = ip;
}
static void begin(enum ActivityKind kind) {
    if (pending)
        return;
    details[next] = Absent;
    pending = &history[next];
    next = (next + 1) % HistoryCapacity;
    if (log_stats.count < HistoryCapacity)
        log_stats.count++;
    *pending = (LogRow){activity_clock(), client_ip, 0, kind, LogRunning};
    outcome = LogOK;
    log_stats.requests++;
    log_stats.revision++;
}
void activity_method(const char *method, size_t length) {
    /* Compare the whole JSON string, including any embedded zero bytes. */
    for (int i = LogInitialize; i < LogToolBase; i++) {
        const char *known = i == LogPing ? "ping" : operations[i];
        if (length == strlen(known) && !memcmp(method, known, length)) {
            begin((enum ActivityKind)i);
            return;
        }
    }
    begin(LogUnknown);
}
void activity_tool(unsigned index) {
    if (pending && pending->kind == LogCall && index < ToolCount)
        pending->kind = (uint8_t)(LogToolBase + index);
}
void activity_error(enum ActivityResult status) {
    if (!pending)
        begin(LogHTTP);
    outcome = status;
}
void activity_finish(int http, size_t bytes) {
    if (!pending)
        begin(LogHTTP);
    if (http == 403 || http == 401 || http == 429)
        outcome = LogDenied;
    else if (!http || http >= 500 || http == 408)
        outcome = LogFailed;
    else if (http != 200 && http != 202)
        outcome = LogInvalid;
    if (outcome != LogOK)
        log_stats.errors++;
    pending->bytes = bytes <= KitLimit ? (uint16_t)bytes : 0;
    pending->result = outcome;
    pending = NULL;
    log_stats.revision++;
}
void activity_denied(enum ActivityKind kind) {
    begin(kind);
    activity_finish(403, 0);
}
