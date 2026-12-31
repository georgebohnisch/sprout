/* The private disk journal owns completed rows. At most one page of entries
   and a pending operation are in memory, irrespective of log length. */
#include "activity.h"
#include "journal.h"
#include "../kit/kit.h"
#include <monocypher.h>
#include "classic.h"
#include <string.h>
#include <stdio.h>

static char diagnostic[ErrorBytes];

static LogRow cache[IndexPage], current;
static unsigned pageStart, pageCount;
/* The in-place JSON parser modifies the wire body. Reserve exactly one
   request buffer to preserve original bytes without per-call allocations. */
static uint8_t staging[KitLimit];
static size_t staged;
static bool pending, dirty;
static uint32_t lastFlush;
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
    return id < ToolCount ? tools[id].name : "Unknown tool";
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
/* Batch log writes on the outer event loop. A system-task request must
   never stall the foreground application's dialog for a volume flush. */
void activity_flush(uint32_t now) {
    if (dirty && (uint32_t)(now - lastFlush) >= 30 * 60) {
        lastFlush = now;
        int err = log_flush();
        dirty = err != 0;
        problem(err);
    }
}
void activity_close(void) {
    discard_body();
    problem(journal_close());
    if (dirty)
        problem(log_flush());
    dirty = false;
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
bool activity_diagnostic(unsigned index, char dest[ErrorBytes]) {
    const LogRow *row = activity_row(index);
    dest[0] = 0;
    if (!row || !row->diagnostic)
        return false;
    int err = journal_diagnostic(row, dest);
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
    problem(log_flush());
    dirty = log_problem != 0;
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
    diagnostic[0] = 0;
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
    if (pending && current.kind == LogCall && index < ToolCount) {
        current.kind = (uint8_t)(LogToolBase + index);
        if (index == T_Upload)
            discard_body(); /* Never fall back to the original upload, even on a tool error. */
    }
}
static bool append_summary(void *context, const void *data, size_t count) {
    (void)context;
    if (count > sizeof staging - staged)
        return false;
    memcpy(staging + staged, data, count);
    staged += count;
    return true;
}
/* Rebuild only the validated transfer metadata. This handles escaped JSON
   keys and values without searching raw bytes or copying a base64 string. */
void activity_upload(const Call *call, const char *encoded_id) {
    if (!pending || current.kind != LogToolBase + T_Upload || !encoded_id || staged)
        return;
    Output out = {.write = append_summary};
    puts_json(&out, "{\"jsonrpc\":\"2.0\",\"id\":");
    puts_json(&out, encoded_id);
    puts_json(&out, ",\"method\":\"tools/call\",\"params\":{\"name\":\"upload_file\","
                    "\"arguments\":{\"data\":\"[binary data omitted]\"");
    static const struct {
        int field;
        const char *name;
    } metadata[] = {{Filename, "filename"}, {Path, "path"}, {MacBinary, "macbinary"},
                    {FileType, "file_type"}, {Creator, "creator"}, {Overwrite, "overwrite"},
                    {Offset, "offset"}, {Total, "total"}};
    for (unsigned i = 0; i < sizeof metadata / sizeof metadata[0]; ++i) {
        int field = metadata[i].field;
        if (!call->present[field])
            continue;
        print_json(&out, ",\"%s\":", metadata[i].name);
        if (field == Offset || field == Total)
            print_json(&out, "%lu", (unsigned long)call->n[field]);
        else if (field == MacBinary || field == Overwrite)
            puts_json(&out, call->n[field] ? "true" : "false");
        else
            quote_mac(&out, call->s[field], strlen(call->s[field]));
    }
    puts_json(&out, "}}}");
    if (out.failed)
        discard_body();
}
void activity_error(enum ActivityResult status) {
    if (!pending)
        begin(LogHTTP);
    outcome = status;
}
/* Only locally generated diagnostics belong here. Never pass a request
   field, header, or response envelope to these functions. All existing
   Toolbox failures are fixed ASCII descriptions plus optional OS codes. */
void activity_tool_error(const void *text, size_t length) {
    activity_error(LogError);
    if (!text || !length || length >= sizeof diagnostic || memchr(text, 0, length)) {
        strcpy(diagnostic, "Tool error. The description was unavailable.");
        return;
    }
    memcpy(diagnostic, text, length);
    diagnostic[length] = 0;
}
void activity_rpc_error(int code, const char *message) {
    activity_error(LogInvalid);
    snprintf(diagnostic, sizeof diagnostic, "JSON-RPC %d  %s", code, message);
}
void activity_interrupted(const char *reason) {
    activity_error(LogFailed);
    snprintf(diagnostic, sizeof diagnostic, "%s", reason);
}
static const char *http_reason(int http) {
    switch (http) {
    case 400:
        return "Bad Request";
    case 401:
        return "Unauthorized. Missing or invalid bearer token.";
    case 403:
        return "Forbidden. Request blocked by access policy.";
    case 404:
        return "Not Found. Use /mcp.";
    case 405:
        return "Method Not Allowed. Use POST.";
    case 406:
        return "Not Acceptable. Check the Accept header.";
    case 408:
        return "Request Timeout. Request did not arrive in time.";
    case 411:
        return "Length Required";
    case 413:
        return "Content Too Large";
    case 415:
        return "Unsupported Media Type";
    case 429:
        return "Too Many Requests. Wait before retrying.";
    case 431:
        return "Request Header Fields Too Large";
    default:
        return "Internal Server Error";
    }
}
static void describe_failure(int http) {
    if (current.kind == LogTLS || current.kind == LogPeer)
        return; /* No HTTP response was generated. */
    if (!http) {
        if (!diagnostic[0])
            strcpy(diagnostic, "Connection ended before the exchange completed.");
        size_t len = strlen(diagnostic);
        snprintf(diagnostic + len, sizeof diagnostic - len, "\rNo complete reply.");
    } else if (!diagnostic[0]) {
        if (http >= 400)
            snprintf(diagnostic, sizeof diagnostic, "HTTP %d  %s", http, http_reason(http));
        else
            strcpy(diagnostic, "Tool error. No description was returned.");
    } else if (outcome == LogInvalid || http == 408) {
        size_t len = strlen(diagnostic);
        snprintf(diagnostic + len, sizeof diagnostic - len, "\rHTTP %d", http);
    }
}
/* Headers never enter staging. Mask literal copies of the configured
   secret in bounded server diagnostics and in accepted JSON bodies. */
static void protect_token(uint8_t *bytes, size_t length) {
    if (!options.token[0] || length < TokenChars)
        return;
    for (size_t i = 0; i <= length - TokenChars; ++i) {
        if (bytes[i] == (uint8_t)options.token[0] &&
            !crypto_verify32(bytes + i, (const uint8_t *)options.token)) {
            memset(bytes + i, '*', TokenChars);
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
    if (outcome != LogOK) {
        log_stats.errors++;
        describe_failure(http);
        protect_token((uint8_t *)diagnostic, strlen(diagnostic));
    }
    bool accepted = outcome == LogOK || outcome == LogError;
    current.bytes = accepted && bytes <= KitLimit ? (uint16_t)bytes : 0;
    current.result = outcome;
    if (accepted)
        protect_token(staging, staged);
    /* Rejected exchanges keep only the known kind, peer, time and our
       description. There is no request body or arbitrary error data. */
    int err = accepted && (!staged || (staged != bytes && current.kind != LogToolBase + T_Upload))
                  ? -39
                  : journal_add(&current, accepted ? staging : NULL, accepted ? staged : 0, diagnostic);
    discard_body();
    crypto_wipe(diagnostic, sizeof diagnostic);
    if (err) {
        log_stats.count--;
        problem(err);
    } else if (pageCount < IndexPage && pageStart + pageCount == log_stats.count - 1) {
        cache[pageCount++] = current;
    }
    dirty = true;
    pending = false;
    log_stats.revision++;
}
void activity_denied(enum ActivityKind kind) {
    begin(kind);
    strcpy(diagnostic, kind == LogTLS ? "TLS handshake failed. No HTTP request was accepted."
                                      : "Connection refused by the local network policy.");
    activity_finish(403, 0);
}
