/* The private disk journal owns completed rows. At most one page of entries
   and a pending operation are in memory, irrespective of log length. */
#include "activity.h"
#include "journal.h"
#include "../kit/kit.h"
#include <monocypher.h>
#include "pink.h"
#include <string.h>

static LogRow cache[IndexPage], current;
static unsigned pageStart, pageCount;
/* The in-place JSON parser modifies the wire body. Reserve exactly one
   request buffer to preserve original bytes without per-call allocations. */
static uint8_t staging[KitLimit];
static size_t staged;
static bool pending;
int log_problem;
static uint32_t client_ip;
static enum ActivityResult outcome;
LogStats log_stats;
_Static_assert(sizeof(LogRow) == 28, "Journal format requires 28-byte entries");
_Static_assert(LogToolBase + ToolCount <= 256, "Log operation must fit in a byte");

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

static void problem(int err) {
    if (err && log_problem != err) {
        log_problem = err;
        log_stats.revision++;
    }
}
void activity_open(void) {
    log_stats = (LogStats){0};
    pending = false;
    pageCount = 0;
    log_problem = journal_open(&log_stats.count);
}
static void discard_body(void) {
    if (staged)
        crypto_wipe(staging, staged);
    staged = 0;
}
void activity_close(void) {
    discard_body();
    problem(journal_close());
    pageCount = 0;
}
const LogRow *activity_row(unsigned index) {
    if (index >= log_stats.count)
        return NULL;
    unsigned diskRows = log_stats.count - (pending ? 1 : 0);
    if (pending && index == diskRows)
        return &current;
    if (index < pageStart || index >= pageStart + pageCount) {
        pageStart = index - index % IndexPage;
        pageCount = diskRows - pageStart;
        if (pageCount > IndexPage)
            pageCount = IndexPage;
        int err = journal_rows(pageStart, pageCount, cache);
        if (err) {
            problem(err);
            pageCount = 0;
            return NULL;
        }
    }
    return &cache[index - pageStart];
}
bool activity_read(unsigned index, unsigned offset, void *dest, unsigned n) {
    const LogRow *r = activity_row(index);
    if (!r || !r->stored || offset > r->stored || n > r->stored - offset)
        return false;
    int err = journal_read(r, offset, dest, n);
    problem(err);
    return !err;
}
/* This is called only after the full HTTP gate, right before in-place JSON
   parsing. Nothing is written until the RPC outcome is known. */
void activity_stage(const char *body, size_t length) {
    discard_body();
    if (!body || !length || length > KitLimit)
        return;
    memcpy(staging, body, length);
    staged = length;
}
bool activity_clear(void) {
    int err = journal_clear();
    if (err) {
        problem(err);
        return false;
    }
    log_problem = 0;
    pageCount = 0;
    /* Clear completed requests only. A running RPC still owns its buffer. */
    log_stats.count = pending ? 1 : 0;
    log_stats.revision++;
    return true;
}
void activity_client(uint32_t ip) {
    client_ip = ip;
}
static void begin(enum ActivityKind kind) {
    if (pending)
        return;
    current =
        (LogRow){.seconds = activity_clock(), .peer = client_ip, .kind = kind, .result = LogRunning};
    pending = true;
    log_stats.count++;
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
    if (pending && current.kind == LogCall && index < ToolCount)
        current.kind = (uint8_t)(LogToolBase + index);
}
void activity_error(enum ActivityResult status) {
    if (!pending)
        begin(LogHTTP);
    outcome = status;
}
/* Headers never enter staging. If a caller repeats this installation's
   actual token in the JSON itself, mask just that literal in the disk copy. */
static void protect_token(void) {
    if (!options.token[0] || staged < TokenChars)
        return;
    for (size_t i = 0; i <= staged - TokenChars; ++i) {
        if (staging[i] == (uint8_t)options.token[0] &&
            !crypto_verify32(staging + i, (const uint8_t *)options.token)) {
            memset(staging + i, '*', TokenChars);
            i += TokenChars - 1;
        }
    }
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
    current.bytes = bytes <= KitLimit ? (uint16_t)bytes : 0;
    current.result = outcome;
    /* Keep per-run error counters, but never append denied, malformed,
       or failed exchanges to the persistent log. */
    bool accepted = outcome == LogOK || outcome == LogError;
    int err = 0;
    if (accepted) {
        protect_token();
        err = staged && staged == bytes ? journal_add(&current, staging, staged) : -39;
    }
    discard_body();
    if (err || !accepted) {
        log_stats.count--;
        problem(err);
    } else if (pageCount < IndexPage && pageStart + pageCount == log_stats.count - 1) {
        cache[pageCount++] = current;
    }
    pending = false;
    log_stats.revision++;
}
void activity_denied(enum ActivityKind kind) {
    begin(kind);
    activity_finish(403, 0);
}
