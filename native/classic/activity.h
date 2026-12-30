#ifndef CLASSIC_MCP_ACTIVITY_H
#define CLASSIC_MCP_ACTIVITY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* No pointers into the request arena are retained. */
enum ActivityKind {
    LogHTTP,
    LogTLS,
    LogPeer,
    LogUnknown,
    LogInitialize,
    LogReady,
    LogDiscovery,
    LogPing,
    LogList,
    LogCall,
    LogToolBase
};
enum ActivityResult { LogRunning, LogOK, LogInvalid, LogDenied, LogError, LogFailed };
enum { IndexPage = 64, DetailBytes = 2048, ErrorBytes = 320 };
typedef struct {
    uint32_t seconds, peer;
    uint16_t bytes;
    uint8_t kind, result;
    uint32_t file, end;
    uint16_t stored, diagnostic; /* 0 in earlier releases, otherwise prefix length */
    uint32_t check;
} LogRow;
void activity_stage(const char *body, size_t length);
void activity_open(void);
void activity_close(void);
void activity_flush(uint32_t now);
bool activity_read(unsigned index, unsigned offset, void *dest, unsigned n);
extern int log_problem;
typedef struct {
    uint32_t requests, errors, revision;
    unsigned count;
} LogStats;
extern LogStats log_stats;
uint32_t activity_clock(void);
void activity_client(uint32_t ip);
void activity_denied(enum ActivityKind kind);
void activity_method(const char *method, size_t length);
void activity_tool(unsigned index);
void activity_error(enum ActivityResult status);
void activity_tool_error(const void *text, size_t length);
void activity_rpc_error(int code, const char *message);
void activity_interrupted(const char *reason);
bool activity_diagnostic(unsigned index, char dest[ErrorBytes]);
void activity_finish(int http, size_t bytes);
const LogRow *activity_row(unsigned index);
const char *activity_name(uint8_t kind);
const char *activity_result(uint8_t status);
bool activity_clear(void);
#endif
