#ifndef PINK_ACTIVITY_H
#define PINK_ACTIVITY_H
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
enum { HistoryCapacity = 128, DetailCount = 8, DetailBytes = 1024 };
typedef struct {
    char text[DetailBytes];
    bool redacted, truncated;
} LogDetail;
struct yyjson_val;
bool activity_capturing(void);
bool activity_capture(bool enable);
void activity_body(struct yyjson_val *root, size_t length);
typedef struct {
    uint32_t seconds, peer;
    uint16_t bytes;
    uint8_t kind, result;
} LogRow;
const LogDetail *activity_detail(const LogRow *row, bool *expired);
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
void activity_finish(int http, size_t bytes);
const LogRow *activity_row(unsigned index);
const char *activity_name(uint8_t kind);
const char *activity_result(uint8_t status);
void activity_clear(void);
#endif
