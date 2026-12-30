/* One anonymous HTTPS exchange at a time. The outer event loop owns
   all TLS state, the Save dialog and the temporary download. */
#include "updates.h"
#include "version.h"
#include "download.h"
#include "windows.h"
#include "secure.h"
#include <classicnet/cn_request.h>
#include <classicnet/cn_errors.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <monocypher.h>
#include <yyjson.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const char connectionError[] = "Cannot reach GitHub. Check TCP/IP and DNS.";
static const unsigned char root[] = {
#include "github_root.inc"
};
static const unsigned char assetRoot[] = {
#include "asset_root.inc"
};
typedef struct {
    CNTransport transport;
    CNRequest request;
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    mbedtls_x509_crt ca;
    void *socket;
    uint32_t started, activity, drawn;
    int pending, error;
    size_t used;
    bool download, redirected;
    unsigned reads;
    union {
        char json[ReleaseLimit + YYJSON_PADDING_SIZE];
        struct {
            Download file;
            char path[AssetPathSize];
        } save;
    };
} Check;
static Check *check;
static char status[72];
static uint32_t lastAttempt;
static bool scheduled, checked, savePending;
static Release release;

/* Keep the SU01 layout. The automatic bit used to mean weekly, so an
   existing opt-out survives upgrades. Only a missing record gets defaults. */
typedef struct {
    uint32_t magic, attempted;
    uint8_t automatic, success;
    char latest[VersionSize];
    uint8_t checksum[16];
} Settings;
static Settings settings;
static FSSpec path;
static bool writable;

static void checksum(const Settings *s, uint8_t out[16]) {
    crypto_blake2b(out, 16, (const uint8_t *)s, offsetof(Settings, checksum));
}
static bool read_settings(Settings *s) {
    FInfo info;
    int16_t fd;
    if (FSpGetFInfo(&path, &info) || info.fdCreator != 'McPk' || info.fdType != 'SpUp' ||
        (info.fdFlags & 0x8000) || FSpOpenDF(&path, fsRdPerm, &fd))
        return false;
    int32_t n;
    bool ok = !GetEOF(fd, &n) && n == sizeof *s && !FSRead(fd, &n, s) && n == sizeof *s;
    if (FSClose(fd) || !ok || s->magic != 'SU01' || s->automatic > 1 || s->success > 1 ||
        s->latest[VersionSize - 1])
        return false;
    uint8_t digest[16];
    checksum(s, digest);
    return !memcmp(s->checksum, digest, sizeof digest);
}
static void describe_release(void) {
    snprintf(status, sizeof status, update_available() ? "Sprout %s is available."
                                                     : "Up to date. Latest release is %s.", settings.latest);
}
void load_updates(void) {
    int16_t volume;
    int32_t dir;
    if (FindFolder(-32768, kPreferencesFolderType, true, &volume, &dir))
        return;
    /* Use the private filename prefix already excluded by the MCP tools. */
    int err = FSMakeFSSpec(volume, dir, (Byte *)"\017MCP TLS Updates", &path);
    Settings saved;
    if (err == fnfErr) {
        settings.automatic = true;
        writable = true;
    } else if (!err && read_settings(&saved)) {
        writable = true;
        settings = saved;
        if (settings.success)
            describe_release();
        else if (settings.attempted)
            strcpy(status, "The last check failed. Try again later.");
    }
}
static bool store(Settings *s) {
    if (!writable)
        return false;
    s->magic = 'SU01';
    checksum(s, s->checksum);
    OSErr err = FSpCreate(&path, 'McPk', 'SpUp', 0);
    Settings old;
    if (err && (err != dupFNErr || !read_settings(&old)))
        return false;
    int16_t fd;
    if (FSpOpenDF(&path, fsWrPerm, &fd))
        return false;
    int32_t n = sizeof *s;
    bool ok = !FSWrite(fd, &n, s) && n == sizeof *s;
    return !FSClose(fd) && ok && read_settings(&old) && !memcmp(&old, s, sizeof old);
}
bool automatic_updates(void) { return settings.automatic; }
bool update_busy(void) { return check != NULL || savePending; }
bool downloading(void) { return savePending || (check && check->download); }
bool can_download(void) { return release.id && !update_busy(); }
const Release *download_info(void) { return release.id ? &release : NULL; }
void request_download(void) { savePending = can_download(); }
const char *update_message(void) { return status; }
uint32_t last_check_time(void) { return settings.attempted; }
const char *update_available(void) {
    return compare_release(settings.latest, CLASSIC_VERSION) > 0 ? settings.latest : NULL;
}
bool save_updates(bool automatic) {
    if (automatic == automatic_updates())
        return true;
    Settings next = settings;
    next.automatic = automatic;
    if (!store(&next)) {
        strcpy(status, "Cannot save update settings. Check the Preferences folder.");
        return false;
    }
    settings = next;
    if (!automatic && scheduled)
        cancel_update();
    return true;
}

static OSStatus progress(CNTransport *t) {
    Check *c = (Check *)t;
    if (c->pending) {
        c->pending = update_connected(c->socket);
        if (c->pending)
            return c->pending == 1 ? kCNErrWouldBlock : kCNErrNetIo;
    }
    int e = mbedtls_ssl_handshake(&c->ssl);
    if (e == MBEDTLS_ERR_SSL_WANT_READ || e == MBEDTLS_ERR_SSL_WANT_WRITE)
        return kCNErrWouldBlock;
    if (e || mbedtls_ssl_get_verify_result(&c->ssl)) {
        c->error = e;
        return kCNErrTlsHandshake;
    }
    return noErr;
}

static OSStatus transfer(int n, UInt32 *count) {
    if (n == MBEDTLS_ERR_SSL_WANT_READ || n == MBEDTLS_ERR_SSL_WANT_WRITE)
        n = 0;
    *count = n > 0 ? (UInt32)n : 0;
    return n < 0 ? kCNErrTlsIo : noErr;
}
static OSStatus send_bytes(CNTransport *t, const void *p, UInt32 len, UInt32 *sent) {
    return transfer(mbedtls_ssl_write(&((Check *)t)->ssl, p, len), sent);
}
static OSStatus receive(CNTransport *t, void *p, UInt32 cap, UInt32 *got, Boolean *eof) {
    Check *c = (Check *)t;
    *eof = false;
    *got = 0;
    /* Bound each pass even if a peer sends endless interim responses. */
    if (c->error || !c->reads)
        return noErr;
    --c->reads;
    int n = mbedtls_ssl_read(&c->ssl, p, cap);
    if (n == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
        *eof = true;
        return noErr;
    }
    return n ? transfer(n, got) : kCNErrConnClosed;
}
static Boolean accept_body(CNRequest *r, const void *p, UInt32 len, void *context) {
    Check *c = context;
    if (r->resp.status != 200 || c->error)
        return false;
    size_t limit = c->download ? release.size : ReleaseLimit;
    if (len > limit - c->used) {
        c->error = c->download ? BadPackage : kCNErrResponseTooLarge;
        return false;
    }
    if (c->download)
        c->error = write_download(&c->save.file, p, len);
    else
        memcpy(c->json + c->used, p, len);
    c->used += len;
    c->activity = TickCount();
    return !c->error;
}

static int connect_request(Check *c, const char *resource) {
    const char *host = c->redirected ? ASSET_HOST : RELEASE_HOST;
    const CNHeaderKV headers[] = {
        {"User-Agent", "Sprout"},
        {"Accept", c->download ? "application/octet-stream" : "application/vnd.github+json"},
        {"Connection", "close"}
    };
    const CNRequestCallbacks cb = {.onData = accept_body};
    int e = mbedtls_ssl_setup(&c->ssl, &c->conf);
    if (e || (e = mbedtls_ssl_set_hostname(&c->ssl, host)))
        return e;
    c->pending = update_connect(&c->socket, c->redirected);
    if (c->pending != 0 && c->pending != 1)
        return c->pending;
    mbedtls_ssl_set_bio(&c->ssl, c->socket, send_transport, recv_transport, NULL);
    return CN_RequestStart(&c->request, &c->transport, "GET", resource, host,
                           headers, sizeof headers / sizeof *headers, &cb, c);
}

static int begin(Check *c, const FSSpec *dest) {
    static const int suites[] = {MBEDTLS_TLS1_3_CHACHA20_POLY1305_SHA256, 0};
    c->started = c->activity = TickCount();
    c->download = dest != NULL;
    c->transport = (CNTransport){.poll = progress, .send = send_bytes, .recv = receive};
    mbedtls_ssl_config_init(&c->conf);
    mbedtls_ssl_init(&c->ssl);
    mbedtls_x509_crt_init(&c->ca);
    int e = update_crypto();
    if (!e)
        e = mbedtls_x509_crt_parse_der_nocopy(&c->ca, root, sizeof root);
    if (!e)
        e = mbedtls_x509_crt_parse_der_nocopy(&c->ca, assetRoot, sizeof assetRoot);
    if (!e)
        e = mbedtls_ssl_config_defaults(&c->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                        MBEDTLS_SSL_PRESET_DEFAULT);
    if (e)
        return e;
    mbedtls_ssl_conf_ciphersuites(&c->conf, suites);
    mbedtls_ssl_conf_authmode(&c->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&c->conf, &c->ca, NULL);
    if (!dest)
        return connect_request(c, RELEASE_PATH);
    e = begin_download(&c->save.file, dest);
    if (e)
        return e;
    char id[21];
    snprintf(c->save.path, sizeof c->save.path, RELEASE_BASE "assets/%s", decimal64(id, release.id));
    return connect_request(c, c->save.path);
}

/* One GitHub API redirect, to the exact HTTPS asset host. Never forward
   credentials or follow another redirect from the asset server. */
static int follow_asset(Check *c) {
    if (!asset_redirect(c->request.buf, c->request.resp.bodyOffset, c->save.path))
        return BadPackage;
    update_close(c->socket);
    c->socket = NULL;
    mbedtls_ssl_free(&c->ssl);
    mbedtls_ssl_init(&c->ssl);
    c->redirected = true;
    return connect_request(c, c->save.path);
}

static void dispose_check(void) {
    update_close(check->socket);
    mbedtls_ssl_free(&check->ssl);
    mbedtls_ssl_config_free(&check->conf);
    mbedtls_x509_crt_free(&check->ca);
    if (check->download && check->save.file.staged)
        discard_download(&check->save.file);
    update_crypto_done();
    if (check->download)
        crypto_wipe(check, sizeof *check); /* Includes the short-lived signed URL. */
    free(check);
    check = NULL;
    scheduled = false;
}
void cancel_update(void) {
    savePending = false;
    if (check) {
        strcpy(status, check->download ? "Download cancelled." : "Check cancelled.");
        dispose_check();
        updates_changed();
    }
}

static void finish(const char *reason, int code) {
    bool download = downloading();
    if (!download) {
        settings.attempted = activity_clock();
        settings.success = !reason;
        if (reason)
            release.id = 0;
    }
    if (reason && code)
        snprintf(status, sizeof status, "%s (%d)", reason, code);
    else if (reason)
        strcpy(status, reason);
    else if (download)
        snprintf(status, sizeof status, "Sprout %s saved and verified.", release.version);
    else
        describe_release();
    if (check)
        dispose_check();
    savePending = false;
    if (!download && settings.automatic && !store(&settings))
        strcpy(status, "Could not save the last check. Check the Preferences folder.");
    updates_changed();
}

static void file_error(int e) {
    if (e == userCanceledErr)
        finish("Download cancelled.", 0);
    else if (e == dupFNErr)
        finish("File already exists. Choose a new name.", 0);
    else if (e == SavedNotFlushed)
        finish("Saved but disk flush failed. Check the file.", 0);
    else if (e == BadDigest || e == BadPackage)
        finish("Verification failed. Download discarded.", 0);
    else
        finish("Cannot save the file. Check the disk.", e);
}

static void start(bool automatic, const FSSpec *dest) {
    if (check || panel.phase == SetupFailure)
        return;
    if (!dest && (automatic || !checked)) {
        lastAttempt = TickCount();
        checked = true;
    }
    check = calloc(1, sizeof *check);
    if (!check) {
        finish("Not enough memory for the update.", 0);
        return;
    }
    scheduled = automatic;
    int e = begin(check, dest);
    if (e == BadClock)
        finish("Check Date & Time and the time zone.", e);
    else if (e && check->pending)
        finish(connectionError, e);
    else if (e && dest)
        file_error(e);
    else if (e)
        finish("Cannot start a secure update check.", e);
    else {
        strcpy(status, "Connecting to GitHub...");
        updates_changed();
    }
}
void request_update(void) {
    if (!update_busy())
        start(false, NULL);
}

static void completed(void) {
    if (check->download) {
        int e = check->used == release.size ? finish_download(&check->save.file, &release) : BadPackage;
        if (e) {
            file_error(e);
            return;
        }
    } else {
        if (!read_release(check->json, check->used, &release)) {
            finish("GitHub returned an unexpected release.", 0);
            return;
        }
        strcpy(settings.latest, release.version);
    }
    finish(NULL, 0);
}

void poll_update(void) {
    uint32_t now = TickCount();
    if (savePending) {
        /* Never enter a modal loop from inside a running MCP tool. */
        FSSpec dest;
        int e = choose_download(&release, &dest);
        if (e)
            file_error(e);
        else
            start(false, &dest);
        savePending = false;
        return;
    }
    if (!check) {
        if (settings.automatic && stored_keys() && release_due(now, lastAttempt, checked) && update_allowed())
            start(true, NULL);
        return;
    }
    if (now - check->activity >= 20 * 60 || now - check->started >= (check->download ? 300u : 20u) * 60) {
        finish("GitHub did not respond in time.", 0);
        return;
    }
    check->reads = check->download ? 8 : 1;
    int err = CN_RequestPump(&check->request);
    int http = check->request.resp.bodyOffset ? check->request.resp.status : 0;
    if (err == kCNErrNetIo)
        finish(connectionError, check->pending);
    else if (err == kCNErrTlsHandshake)
        finish("TLS verification or handshake failed.", check->error);
    else if (check->error == kCNErrResponseTooLarge || err == kCNErrResponseTooLarge)
        finish("Release information is too large. Use Copy Link.", 0);
    else if (check->error && check->download)
        file_error(check->error);
    else if (err || check->error)
        finish("Could not read the release.", err ? err : check->error);
    else if (http == 302 && check->download && !check->redirected) {
        int e = follow_asset(check);
        if (e)
            finish("Cannot follow the GitHub download link.", e);
    } else if (http > 200)
        finish(check->redirected ? "Asset server returned HTTP" : "GitHub returned HTTP", http);
    else if (CN_RequestDone(&check->request))
        completed();
    else if (check->download && check->used && now - check->drawn >= 15) {
        check->drawn = now;
        snprintf(status, sizeof status, "Downloading %s   %lu of %lu KB", release.version,
                 (unsigned long)(check->used / 1024), (unsigned long)((release.size + 1023) / 1024));
        updates_changed();
    }
}
