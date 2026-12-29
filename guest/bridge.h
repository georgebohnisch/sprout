#ifndef BRIDGE_H
#define BRIDGE_H
#include <Multiverse.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { kChunk = 32768, kPort = 19849, kMaxArgs = 8, kOK = 0, kError, kMore, kReady };
typedef struct {
    char *op;
    int count;
    uint8_t *arg[kMaxArgs];
    uint16_t len[kMaxArgs];
} Request;

extern pascal OSErr GetFrontProcess(ProcessSerialNumber *);
extern bool quitting;
void pump(int ticks);
static inline void str255(Str255 out, const char *s) {
    size_t n = strlen(s);
    out[0] = n > 255 ? 255 : n;
    memcpy(out + 1, s, out[0]);
}
static inline bool string_arg(Request *r, int i, Str255 s) {
    if (i >= r->count || r->len[i] > 255 || memchr(r->arg[i], 0, r->len[i]))
        return false;
    s[0] = r->len[i];
    memcpy(s + 1, r->arg[i], s[0]);
    return true;
}

static inline int32_t num(Request *r, int i) {
    int32_t value;
    if (i >= r->count || r->len[i] != 4)
        return -1;
    memcpy(&value, r->arg[i], 4);
    return value;
}
int start_network(void);
int key_file(FSSpec *spec);
extern const char *startup_step;
enum { kNetworkVolume = -32001, kUnknownVolume = -32002 };
void network_step(void);
int sleep_ticks(void);
const char *local_ip(void);
void stop_network(void);
bool send_frame(int status, const void *data, size_t len);
int receive_chunk(void **out);
void fail(const char *reason, int error);
void done(void);
void reply_text(const char *str);
bool append(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void finish_text(void);
void dispatch(Request *request);
void file_command(Request *request);
OSErr file_catalog(FSSpec *file, CInfoPBRec *pb);
OSErr open_fork(FSSpec *file, bool resource, int mode, int16_t *fd);
OSErr stage_file(FSSpec *destination, FSSpec *temp, OSType type, OSType creator);
void screenshot(Request *request);
#endif
