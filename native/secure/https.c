/* One serial MCP endpoint. Only the Sprout build can select plain HTTP.
   The chosen connection type is fixed for the full local approval. */
#include "secure.h"
#include "identity.h"
#include "glue.h"
#ifdef CLASSIC_MCP
#include "../classic/classic.h"
static bool authorized;
static void *http_peer;
static uint32_t progress, action_time;
static unsigned observation;
#endif
#include <mbedtls/platform_util.h>

_Static_assert((int)BodyLimit == (int)KitLimit, "MCP input limit");
extern int32_t OTSnd(void *, void *, uint32_t, uint32_t);
extern int32_t OTRcv(void *, void *, uint32_t, uint32_t *);
enum {
    Flow = -3161,
    NoData = -3162,
    HandshakeTicks = 600,
    ReadTicks = 300,
    WriteTicks = 300,
    RequestTicks = 7200,
#ifdef CLASSIC_MCP
    IdleTicks = 30 * 60,
    ModalIdleTicks = 30,
    ModalTotalTicks = 5 * 60,
#else
    IdleTicks = 60,
#endif
    MaxBurst = 16,
    Block = 4096
};
static mbedtls_ssl_config config;
static mbedtls_ssl_context ssl;
static bool verified, streaming, ready, can_notify;
static uint32_t started;
static Exchange request;
#ifndef CLASSIC_MCP
int last_tls_error;
#endif

int secure_setup(void) {
    static const int suites[] = {MBEDTLS_TLS1_3_CHACHA20_POLY1305_SHA256, 0};
    static const char *protocols[] = {"http/1.1", NULL};
    mbedtls_ssl_config_init(&config);
    int err = load_identity();
    if (err)
        return err;
#ifdef CLASSIC_MCP
    if (!has_certificate())
        return BadChain;
#endif
    err = mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                      MBEDTLS_SSL_PRESET_DEFAULT);
    if (!err) {
        mbedtls_ssl_conf_min_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_3);
        mbedtls_ssl_conf_max_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_3);
        mbedtls_ssl_conf_ciphersuites(&config, suites);
#ifdef CLASSIC_MCP
        mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_NONE); /* no TLS client certificate */
#else
        mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
#endif
        err = mbedtls_ssl_conf_alpn_protocols(&config, protocols);
    }
    if (!err)
        err = configure_identity(&config);
    ready = !err;
    return err;
}
void secure_teardown(void) {
    verified = ready = false;
    discard_upload();
    mbedtls_ssl_config_free(&config);
    free_identity();
}
int send_transport(void *peer, const unsigned char *p, size_t len) {
    int32_t n = OTSnd(peer, (void *)p, len, 0);
#ifdef CLASSIC_MCP
    if (n > 0 && modal_service)
        progress = TickCount();
#endif
    if (!n || n == Flow || n == NoData)
        return MBEDTLS_ERR_SSL_WANT_WRITE;
    return n > 0 ? n : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
int recv_transport(void *peer, unsigned char *p, size_t len) {
    uint32_t flags = 0;
    int32_t n = OTRcv(peer, p, len, &flags);
#ifdef CLASSIC_MCP
    if (n > 0 && modal_service)
        progress = TickCount();
#endif
    if (!n || n == Flow || n == NoData)
        return MBEDTLS_ERR_SSL_WANT_READ;
    return n > 0 ? n : MBEDTLS_ERR_SSL_CONN_EOF;
}
static bool retry(int n) {
    if (n != MBEDTLS_ERR_SSL_WANT_WRITE && n != MBEDTLS_ERR_SSL_WANT_READ)
        return false;
#ifdef CLASSIC_MCP
    /* Never let an idle or slow peer monopolize another app's event loop. */
    if (modal_service && (uint32_t)(TickCount() - progress) >= ModalIdleTicks)
        return false;
#endif
    pump(1);
    return true;
}
static bool within(uint32_t mark, uint32_t ticks) {
#ifdef CLASSIC_MCP
    if (modal_service && modal_elapsed() >= ModalTotalTicks)
        return false;
#endif
    return (uint32_t)(TickCount() - mark) < ticks;
}
static bool transport_live(void) {
#ifdef CLASSIC_MCP
    if (!options.https)
        return http_peer != NULL && within(started, RequestTicks);
#endif
    return ready && verified && within(started, RequestTicks);
}
static bool allowed(void) {
    return transport_live() && remote_consent();
}
bool secure_session(void) {
#ifdef CLASSIC_MCP
    return transport_live() && authorized;
#else
    return transport_live();
#endif
}
#ifdef CLASSIC_MCP
int classic_authorize(const char *auth) {
    authorized = false;
    if (!allowed() || !address_current())
        return 403;
    int status = check_authorization(auth, TickCount(), peer_address());
    authorized = status == 0;
    return status;
}
#endif
static bool send_all(const void *data, size_t n) {
    const uint8_t *p = data;
    uint32_t mark = TickCount();
    while (n && allowed() && within(mark, WriteTicks)) {
        int written;
#ifdef CLASSIC_MCP
        if (http_peer)
            written = send_transport(http_peer, p, n);
        else
#endif
            written = mbedtls_ssl_write(&ssl, p, n);
        if (written > 0) {
            n -= written;
            p += written;
        } else if (!retry(written))
            return false;
    }
    return n == 0;
}

/* Pack JSON and base64 fragments into one TLS record per HTTP chunk.
   Reserve space for the chunk size and CRLFs in the same buffer. */
static struct {
    uint8_t bytes[Block];
    size_t start, used;
} chunk;
enum { Prefix = 5, Tail = 2 + 5 };
static bool flush(bool last) {
    size_t length = chunk.start;
    if (chunk.used) {
        char header[Prefix + 1];
        if (snprintf(header, sizeof header, "%03x\r\n", (unsigned)chunk.used) != Prefix)
            return false;
        memcpy(chunk.bytes + length, header, Prefix);
        length += Prefix + chunk.used;
        memcpy(chunk.bytes + length, "\r\n", 2);
        length += 2;
    }
    if (last) {
        memcpy(chunk.bytes + length, "0\r\n\r\n", 5);
        length += 5;
    }
#ifdef CLASSIC_MCP
    /* A key or click may open a non-yielding dialog as soon as the
       foreground gets time. Send its final chunk before switching away. */
    if (!last || request.reuse)
#endif
        pump(0);
    bool ok = send_all(chunk.bytes, length);
    chunk.used = chunk.start = 0;
    return ok;
}
static bool append_chunk(void *ctx, const void *bytes, size_t n) {
    (void)ctx;
    const uint8_t *p = bytes;
    while (n) {
        size_t capacity = Block - chunk.start - Prefix - Tail;
        size_t len = capacity - chunk.used;
        if (len > n)
            len = n;
        memcpy(chunk.bytes + chunk.start + Prefix + chunk.used, p, len);
        chunk.used += len;
        p += len;
        n -= len;
        if (chunk.used == capacity && !flush(false))
            return false;
    }
    return true;
}
int secure_dispatch(yyjson_val *root, const char *id, bool modern) {
    if (!allowed() || !secure_session() || streaming)
        return 403;
    streaming = true;
    int n = snprintf((char *)chunk.bytes, Block,
                     "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                     "Cache-Control: no-store\r\nConnection: %s\r\nTransfer-Encoding: chunked\r\n\r\n",
                     request.reuse ? "keep-alive" : "close");
    if (n <= 0 || n >= Block - Prefix - Tail)
        return 500;
    chunk.start = (size_t)n;
    Output out = {.write = append_chunk};
    if (!kit_secure_parsed(root, id, modern, &out))
        return 500;
#ifdef CLASSIC_MCP
    if (out.after_action) {
        observation = out.after_action;
        action_time = TickCount();
        return 200;
    }
#endif
    return flush(true) ? 200 : 500;
}
enum { IdleEnd = -1 };
static int receive(bool continuing) {
    uint32_t mark = TickCount();
    while (allowed() && within(mark, ReadTicks)) {
        size_t space = HeaderLimit + BodyLimit - request.used;
        if (!space)
            return 413;
        uint8_t *dest = (uint8_t *)request.input + request.used;
        int n;
#ifdef CLASSIC_MCP
        if (http_peer)
            n = recv_transport(http_peer, dest, space);
        else
#endif
            n = mbedtls_ssl_read(&ssl, dest, space);
        if (n > 0) {
            if (!request.used)
                mark = TickCount();
            request.used += n;
#ifdef CLASSIC_MCP
            /* Refuse a TLS record or any binary preface on the HTTP listener.
               Never probe a different protocol when parsing fails. */
            if (http_peer && (request.input[0] < 'A' || request.input[0] > 'Z')) {
                activity_interrupted("Expected an HTTP request on this port.");
                return 0;
            }
#endif
            int status = handle_http(&request, NULL);
            if (status)
                return status;
            pump(0);
        } else if (continuing && !request.used && n == MBEDTLS_ERR_SSL_WANT_READ &&
                   !within(mark, IdleTicks)) {
            /* A cooperative yield can outlast the idle window. Only expire
               a quiet socket after checking for a queued request. */
            return IdleEnd;
        } else if (!retry(n)) {
            /* Stop using the context after a fatal read. A peer that
               closed an idle connection has no pending operation. */
            can_notify = n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
            return continuing && !request.used ? IdleEnd : 0;
        }
    }
#ifdef CLASSIC_MCP
    if (!allowed())
        activity_interrupted("Server stopped while reading the request.");
    else
        activity_interrupted("Request Timeout. The read deadline expired.");
#endif
    return 408;
}
static int exchange(bool continuing) {
    if (!allowed())
        return 0;
    int status = receive(continuing);
    if (status == IdleEnd)
        return IdleEnd;
    if (streaming)
        return status == 200 ? 200 : 0; /* no second response on truncation */
    if (!status || !allowed())
        return 0;
    char headers[320];
    int n = response_headers(&request, status, headers, sizeof headers);
    return n && send_all(headers, n) && send_all(request.reply, strlen(request.reply)) ? status : 0;
}
/* A connection still belongs to one client at a time. Keep the TLS
   context only between complete, independently authorized exchanges. */
static bool begin_session(void *peer) {
    if (!remote_consent())
        return false;
    started = TickCount();
    verified = streaming = false;
#ifdef CLASSIC_MCP
    authorized = false;
    if (!address_current())
        return false;
    if (!options.https) {
        http_peer = peer;
        return true;
    }
    if (!has_certificate())
        return false;
#endif
    if (!ready)
        return false;
    mbedtls_ssl_init(&ssl);
    int err = mbedtls_ssl_setup(&ssl, &config);
    if (!err) {
        mbedtls_ssl_set_bio(&ssl, peer, send_transport, recv_transport, NULL);
        do {
            err = mbedtls_ssl_handshake(&ssl);
        } while (retry(err) && remote_consent() && within(started, HandshakeTicks));
        if (!err && remote_consent() && within(started, HandshakeTicks) &&
            mbedtls_ssl_get_version_number(&ssl) == MBEDTLS_SSL_VERSION_TLS1_3
#ifndef CLASSIC_MCP
            && !mbedtls_ssl_get_verify_result(&ssl) && pinned_client(mbedtls_ssl_get_peer_cert(&ssl))
#endif
        ) {
            can_notify = true;
            verified = true;
            return true;
        } else if (!err)
            err = -107;
    }
#ifdef CLASSIC_MCP
    if (err && remote_consent())
        activity_denied(LogTLS);
#else
    last_tls_error = err;
#endif
    mbedtls_ssl_free(&ssl);
    return false;
}

static void end_session(bool notify) {
#ifdef CLASSIC_MCP
    authorized = false;
    if (http_peer) {
        http_peer = NULL;
        return;
    }
#endif
    verified = false;
    if (notify && can_notify) {
        uint32_t mark = TickCount();
        while (remote_consent() && within(mark, 20) && retry(mbedtls_ssl_close_notify(&ssl))) {
        }
    }
    mbedtls_ssl_free(&ssl);
}

#ifdef CLASSIC_MCP
/* Yield only between complete TLS operations. A pending observation owns
   this peer and its reply until completion. An idle peer can be replaced. */
static unsigned completed;
static uint32_t idle_since;
bool https_idle(void) {
    return completed != 0;
}
bool https_pending(void) {
    return observation != AfterNone;
}
static void finish_request(int status) {
    if (status != IdleEnd)
        activity_finish(status, request.length);
    authorized = false;
    observation = AfterNone;
    mbedtls_platform_zeroize(&request, sizeof request);
    mbedtls_platform_zeroize(&chunk, sizeof chunk);
}
bool https_buffered(void) {
    return !http_peer && verified && mbedtls_ssl_check_pending(&ssl);
}
bool https_expired(void) {
    return !within(idle_since, IdleTicks) || !remote_consent();
}
void https_drop(void) {
    if (https_pending()) {
        activity_interrupted("Server stopped before the observation.");
        finish_request(0);
    }
    completed = 0;
    end_session(true);
}
#endif

int https_serve(void *peer) {
#ifdef CLASSIC_MCP
    progress = TickCount();
    if (https_pending()) {
        /* The only peer allowed here owns the unfinished response. If
           WaitNextEvent stayed inside another app, the system task can
           complete the acknowledgement without inspecting that app. */
        if (!modal_service && (uint32_t)(progress - action_time) < 6)
            return 0;
        Output out = {.write = append_chunk, .after_action = observation};
        bool ok = allowed() && address_current() && kit_observe(&out, modal_service) && flush(true);
        finish_request(ok ? 200 : 0);
        end_session(ok);
        return ok ? 200 : 0;
    }
    unsigned i = completed;
    completed = 0;
#else
    unsigned i = 0;
#endif
    if (!i && !begin_session(peer))
        return 0;
    int result = 0;
    for (; i < MaxBurst; i++) {
        /* Handshake and idle time have their own limits. Never renew this
           deadline on a partial read or during an in-flight tool. */
        started = TickCount();
        if (!allowed())
            break;
#ifdef CLASSIC_MCP
        if (options.https && !has_certificate())
            break;
#else
        if (!keys_absent()) {
            quitting = true;
            break;
        }
#endif
        expire_upload();
        request.reuse = i + 1 < MaxBurst;
#ifdef CLASSIC_MCP
        if (modal_service)
            request.reuse = false;
#endif
        streaming = false;
#ifdef CLASSIC_MCP
        authorized = false;
#endif
        int status = exchange(i != 0);
        bool again = request.reuse;
#ifdef CLASSIC_MCP
        if (status == 200 && https_pending()) {
            /* Keep only the acknowledgement, framing and request length. */
            mbedtls_platform_zeroize(request.input, sizeof request.input);
            return 0;
        }
        finish_request(status);
#else
        mbedtls_platform_zeroize(&request, sizeof request);
        mbedtls_platform_zeroize(&chunk, sizeof chunk);
#endif
        if (status == IdleEnd) {
#ifdef CLASSIC_MCP
            result = IdleEnd;
#endif
            break;
        }
        if (result)
            ++accepted;
        result = status;
        if (!again || (status != 200 && status != 202))
            break;
#ifdef CLASSIC_MCP
        completed = i + 1;
        idle_since = TickCount();
        return result;
#endif
    }
    end_session(result != 0);
#ifndef CLASSIC_MCP
    if (!result)
        discard_upload();
#endif
    /* Sprout uploads span independent requests. Only the transfer handler,
       expiry or local shutdown can discard the staged file. */
    return result;
}
