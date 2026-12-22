/* One synchronous exchange at a time, even on a persistent TLS connection.
   The active row is visible while a long Toolbox operation yields. */
#include "activity.h"
#include "../kit/kit.h"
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
void activity_clear(void) {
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
