#include "bridge.h"
#include "monocypher.h"
#include <stdarg.h>

/* Open Transport's classic application ABI (not in Multiversal).
   The client record layout follows Aura's ot.h. See docs/credits.md. */
typedef void *Endpoint;
typedef struct {
    uint32_t max, len;
    void *data;
} OTBuffer;
typedef struct {
    OTBuffer addr, options, data;
    int32_t sequence;
} OTCall;
typedef struct {
    uint16_t family, port;
    uint32_t host;
    uint8_t unused[8];
} Inet;
typedef struct {
    OTBuffer addr;
    uint32_t queue;
} OTBinding;
typedef struct {
    uint32_t reserved[2], *words[3], pad[3];
    uint8_t application, tail[7];
} Client;
extern int32_t InitOpenTransportPriv(uint32_t, Client *);
extern void CloseOpenTransportPriv(Client *);
extern void *OTCreateConfiguration(const char *);
extern Endpoint OTOpenEndpointPriv(void *, uint32_t, void *, int32_t *, Client *);
extern int32_t OTCloseProviderPriv(Endpoint, Client *);
extern int32_t OTSetNonBlocking(Endpoint);
extern int32_t OTBind(Endpoint, OTBinding *, OTBinding *);
extern int32_t OTLook(Endpoint);
extern int32_t OTListen(Endpoint, OTCall *);
extern int32_t OTAccept(Endpoint, Endpoint, OTCall *);
extern int32_t OTSndDisconnect(Endpoint, OTCall *);
extern int32_t OTRcvDisconnect(Endpoint, void *);
extern int32_t OTSndOrderlyDisconnect(Endpoint);
extern int32_t OTRcvOrderlyDisconnect(Endpoint);
extern int32_t OTSnd(Endpoint, void *, uint32_t, uint32_t);
extern int32_t OTRcv(Endpoint, void *, uint32_t, uint32_t *);
enum { kListen = 1, kDisconnect = 16, kOrderly = 128, kFlow = -3161, kNoData = -3162 };

/* Only the IPv4 address at the beginning of InetInterfaceInfo is used. */
typedef struct {
    uint32_t address;
    uint8_t rest[548];
} Interface;
extern int32_t OTInetGetInterfaceInfo(Interface *, int32_t);
extern void OTInetHostToString(uint32_t, char *);

static Client client;
static char ip[32];
static uint32_t lastActivity;

const char *local_ip(void) {
    return ip;
}

/* Back off to about six checks a second while idle. */
int sleep_ticks(void) {
    return (uint32_t)(TickCount() - lastActivity) < 90 ? 1 : 10;
}
static uint32_t words[3];
static Endpoint listener, peer;
static bool initialized, failed;
static uint8_t key[32], nonce[24], input[kChunk + 16], output[4 + 1 + kChunk + 16];
static uint32_t hello[4], sequence, lastYield;
static size_t used;
const char *startup_step = "Find application";

int key_file(FSSpec *spec) {
    startup_step = "Find application";
    ProcessSerialNumber psn;
    ProcessInfoRec info = {0};
    FSSpec app;
    Str255 name;
    info.processInfoLength = sizeof(info);
    info.processName = name;
    info.processAppSpec = &app;
    int err = GetCurrentProcess(&psn);
    if (!err)
        err = GetProcessInformation(&psn, &info);
    if (err)
        return err;
    /* The startup disk is local. For other disks, check the file server
       address before offering to create any pairing material. */
    startup_step = "Check disk";
    int16_t startup;
    int32_t systemDir;
    const int16_t systemDisk = -32768; /* kOnSystemDisk */
    if (FindFolder(systemDisk, kSystemFolderType, false, &startup, &systemDir) ||
        startup != app.vRefNum) {
        HParamBlockRec pb = {0};
        GetVolParmsInfoBuffer volume = {0};
        pb.ioParam.ioVRefNum = app.vRefNum;
        pb.ioParam.ioBuffer = (Ptr)&volume;
        pb.ioParam.ioReqCount = sizeof volume;
        err = PBHGetVolParmsSync(&pb);
        if (err)
            return err;
        if (pb.ioParam.ioActCount < 14)
            return kUnknownVolume;
        if (volume.vMServerAdr)
            return kNetworkVolume;
    }
    startup_step = "Find Classic Key";
    return FSMakeFSSpec(app.vRefNum, app.parID, (Byte *)"\013Classic Key", spec);
}

/* Reserve a new session number on disk before opening any port. */
static int read_key(void) {
    FSSpec spec;
    int err = key_file(&spec);
    int16_t fd;
    if (!err) {
        startup_step = "Open Classic Key";
        err = FSpOpenDF(&spec, fsRdWrPerm, &fd);
    }
    if (err)
        return err;
    int32_t size, n = 32;
    startup_step = "Read Classic Key";
    err = GetEOF(fd, &size);
    if (!err && size != 36)
        err = paramErr;
    if (!err)
        err = FSRead(fd, &n, key);
    n = 4;
    if (!err)
        err = FSRead(fd, &n, &hello[1]);
    if (!err && !++hello[1])
        err = paramErr;
    if (!err) {
        startup_step = "Update Classic Key";
        err = SetFPos(fd, fsFromStart, 32);
    }
    if (!err)
        err = FSWrite(fd, &n, &hello[1]);
    int closeErr = FSClose(fd);
    if (!err)
        err = closeErr;
    if (!err)
        err = FlushVol(NULL, spec.vRefNum);
    hello[0] = 'CMC1';
    ReadDateTime(&hello[2]);
    return err;
}

static Endpoint endpoint(int32_t *err) {
    void *config = OTCreateConfiguration("tcp");
    if (!config) {
        *err = memFullErr;
        return NULL;
    }
    return OTOpenEndpointPriv(config, 0, NULL, err, &client);
}

int start_network(void) {
    int32_t err = read_key();
    if (err)
        return err;
    startup_step = "Validate Classic Key";
    uint8_t nonzero = 0;
    for (size_t i = 0; i < sizeof key; ++i)
        nonzero |= key[i];
    if (!nonzero)
        return paramErr;
    for (int i = 0; i < 3; ++i)
        client.words[i] = &words[i];
    client.application = 1;
    startup_step = "Start Open Transport";
    err = InitOpenTransportPriv(3, &client);
    if (err)
        return err;
    initialized = true;
    startup_step = "Open TCP";
    listener = endpoint(&err);
    if (err || !listener)
        return err ? err : -1;
    Inet addr = {2, kPort, 0, {0}}, bound = {0};
    OTBinding req = {{sizeof addr, sizeof addr, &addr}, 1};
    OTBinding ret = {{sizeof bound, 0, &bound}, 0};
    startup_step = "Bind TCP port 19849";
    err = OTBind(listener, &req, &ret);
    if (!err && (bound.port != kPort || !ret.queue))
        return -2;
    Interface iface = {0};
    if (!err && !OTInetGetInterfaceInfo(&iface, -1) && iface.address)
        OTInetHostToString(iface.address, ip);
    if (err)
        return err;
    startup_step = "Set nonblocking TCP";
    return OTSetNonBlocking(listener);
}

void stop_network(void) {
    if (listener)
        OTCloseProviderPriv(listener, &client);
    if (initialized)
        CloseOpenTransportPriv(&client);
    crypto_wipe(key, sizeof key);
}

static bool transfer(bool send, void *data, uint32_t size) {
    uint8_t *p = data;
    uint32_t start = TickCount();
    while (size && !failed && !quitting) {
        uint32_t flags = 0;
        int32_t result = send ? OTSnd(peer, p, size, 0) : OTRcv(peer, p, size, &flags);
        if (result > 0) {
            p += result;
            size -= result;
        } else if (result != kFlow && result != kNoData && result != 0) {
            failed = true;
        } else if ((uint32_t)(TickCount() - start) > 300) {
            failed = true;
        }
        if (result <= 0 || (uint32_t)(TickCount() - lastYield) >= 4) {
            pump(result > 0 ? 0 : 1);
            lastYield = TickCount();
        }
    }
    if (size)
        failed = true;
    return !failed;
}

/* PowerPC is big-endian. Give each direction a disjoint nonce range. */
static void next_nonce(bool response) {
    uint32_t counter = sequence++ | (response ? 0x80000000u : 0u);
    memcpy(nonce + 20, &counter, 4);
}

int receive_chunk(void **out) {
    uint32_t n;
    if (!transfer(false, &n, 4) || n <= 16 || n > sizeof(input)) {
        failed = true;
        return -1;
    }
    if (!sequence && !transfer(false, nonce, 20))
        return -1;
    if (!transfer(false, input, n))
        return -1;
    n -= 16;
    next_nonce(false);
    if (crypto_aead_unlock(input, input + n, key, nonce, (uint8_t *)hello, sizeof hello, input, n)) {
        failed = true;
        return -1;
    }
    *out = input;
    return n;
}

bool send_frame(int status, const void *data, size_t len) {
    if (failed || len > kChunk)
        return false;
    uint32_t n = len + 17;
    memcpy(output, &n, 4);
    output[4] = status;
    if (len && data != output + 5)
        memcpy(output + 5, data, len);
    next_nonce(true);
    crypto_aead_lock(output + 4, output + 5 + len, key, nonce, (uint8_t *)hello, sizeof hello,
                     output + 4, len + 1);
    return transfer(true, output, n + 4);
}

void done(void) {
    send_frame(kOK, NULL, 0);
}
void reply_text(const char *s) {
    send_frame(kOK, s, strlen(s));
}
void fail(const char *reason, int error) {
    char buf[240];
    if (error)
        snprintf(buf, sizeof buf, "%s (Mac OS error %d)", reason, error);
    else
        snprintf(buf, sizeof buf, "%s", reason);
    send_frame(kError, buf, strlen(buf));
}

bool append(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf((char *)output + 5 + used, kChunk - used, fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= kChunk - used)
        return false;
    used += n;
    return true;
}

void finish_text(void) {
    send_frame(kOK, output + 5, used);
}

static bool parse(Request *r, uint8_t *data, int len) {
    uint8_t *p = memchr(data, 0, len), *end = data + len;
    if (!p)
        return false;
    r->op = (char *)data;
    r->count = 0;
    p++;
    while (p != end) {
        if (r->count == kMaxArgs || end - p < 2)
            return false;
        int n = p[0] * 256 + p[1];
        p += 2;
        if (end - p < n)
            return false;
        r->len[r->count] = n;
        r->arg[r->count++] = p;
        p += n;
    }
    return true;
}

bool string_arg(Request *r, int i, Str255 s) {
    if (i >= r->count || r->len[i] > 255 || memchr(r->arg[i], 0, r->len[i]))
        return false;
    s[0] = r->len[i];
    memcpy(s + 1, r->arg[i], s[0]);
    return true;
}

int32_t num(Request *r, int i) {
    int32_t value;
    if (i >= r->count || r->len[i] != 4)
        return -1;
    memcpy(&value, r->arg[i], 4);
    return value;
}

void network_step(void) {
    int32_t event = OTLook(listener);
    if (event == kDisconnect) {
        OTRcvDisconnect(listener, NULL);
        return;
    }
    if (event != kListen)
        return;
    Inet address;
    OTCall call = {{sizeof address, 0, &address}, {0}, {0}, 0};
    if (OTListen(listener, &call))
        return;
    int32_t err = 0;
    peer = endpoint(&err);
    if (!peer || OTAccept(listener, peer, &call)) {
        OTSndDisconnect(listener, &call);
        if (peer)
            OTCloseProviderPriv(peer, &client);
        return;
    }
    failed = OTSetNonBlocking(peer) != 0;
    sequence = used = 0;
    lastYield = TickCount();
    if (!++hello[3])
        quitting = true;
    void *data;
    if (transfer(true, hello, sizeof hello)) {
        int n = receive_chunk(&data);
        if (n > 0) {
            Request r;
            if (parse(&r, data, n)) {
                dispatch(&r);
                lastActivity = TickCount();
            } else
                fail("Malformed command", 0);
        }
    }
    if (!failed && !quitting) {
        OTSndOrderlyDisconnect(peer);
        uint32_t start = TickCount();
        while (!quitting && (uint32_t)(TickCount() - start) < 30) {
            event = OTLook(peer);
            if (event == kOrderly) {
                OTRcvOrderlyDisconnect(peer);
                break;
            }
            if (event == kDisconnect) {
                OTRcvDisconnect(peer, NULL);
                break;
            }
            pump(1);
        }
    }
    OTCloseProviderPriv(peer, &client);
    crypto_wipe(input, sizeof input);
    peer = NULL;
}
