#include "lab.h"
#include <stdio.h>
#include <string.h>

/* Parse one message at a time. Accept only bounded, ASCII, length-framed
   HTTP/1.1. In particular, never forward a body into the old command parser. */
static bool same(const char *s, const char *lowercase) {
    while (*s && *lowercase) {
        char c = *s++;
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        if (c != *lowercase++)
            return false;
    }
    return !*s && !*lowercase;
}

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t')
        ++s;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = 0;
    return s;
}

#ifdef KIT_HTTPS
#include "secure/secure.h"
#else
static bool authorized(const char *s, const char *ticket) {
    if (!ticket || strlen(ticket) != TicketBytes || !s || strncmp(s, "Bearer ", 7) ||
        strlen(s + 7) != TicketBytes)
        return false;
    unsigned mismatch = 0;
    for (unsigned i = 0; i < TicketBytes; i++)
        mismatch |= (unsigned char)s[i + 7] ^ (unsigned char)ticket[i];
    return mismatch == 0;
}

#endif
static bool accepts_both(char *s) {
    bool json = false, sse = false;
    while (s && *s) {
        char *end = strchr(s, ',');
        if (end)
            *end++ = 0;
        char *type = trim(s);
        json |= same(type, "application/json");
        sse |= same(type, "text/event-stream");
        s = end;
    }
    return json && sse;
}

static int parse_headers(Exchange *x, const char *ticket) {
    char *line = x->input;
    /* Validate octets before using C strings. Exclude stray CR, LF and NUL. */
    for (size_t i = 0; i < x->head; i++) {
        unsigned char c = line[i];
        if (c == '\r') {
            if (++i >= x->head || line[i] != '\n')
                return 400;
        } else if ((c < 32 && c != '\t') || c > 126)
            return 400;
    }
    char *end = strstr(line, "\r\n");
    if (!end)
        return 400;
    *end = 0;
    char *path = strchr(line, ' ');
    if (!path)
        return 400;
    *path++ = 0;
    char *version = strchr(path, ' ');
    if (!version)
        return 400;
    *version++ = 0;
    if (strcmp(version, "HTTP/1.1"))
        return 400;
    enum { Host, Auth, Type, Length, Accept, Protocol, Method, Name, Connection, Count };
    static const char *const names[Count] = {"host",           "authorization", "content-type",
                                             "content-length", "accept",        "mcp-protocol-version",
                                             "mcp-method",     "mcp-name",      "connection"};
    char *fields[Count] = {0};
    for (char *p = end + 2; *p != '\r'; p = end + 2) {
        end = strstr(p, "\r\n");
        if (!end)
            return 400;
        *end = 0;
        char *value = strchr(p, ':');
        if (!value || value == p)
            return 400;
        *value++ = 0;
        if (strspn(p,
                   "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'*+-.^_`|~") !=
            strlen(p))
            return 400;
#ifdef CLASSIC_MCP
        if (same(p, "forwarded") || same(p, "via") || same(p, "x-forwarded-for") ||
            same(p, "x-forwarded-host") || same(p, "x-forwarded-proto") || same(p, "x-real-ip"))
            return 403;
#endif
        if (same(p, "origin"))
            return 403; /* native non-browser clients only */
        if (same(p, "transfer-encoding") || same(p, "content-encoding") || same(p, "expect") ||
            same(p, "mcp-session-id"))
            return 400;
        for (int i = 0; i < Count; i++) {
            if (!same(p, names[i]))
                continue;
            if (fields[i])
                return 400;
            fields[i] = trim(value);
        }
    }
#ifdef CLASSIC_MCP
    char local[32], named[HostChars + 7];
    snprintf(local, sizeof local, "%s:%u", bound_ip(), (unsigned)options.port);
    snprintf(named, sizeof named, "%s:%u", options.hostname, (unsigned)options.port);
    /* Standard URL clients omit the port for http:80 and https:443. */
    bool standard = options.port == (options.https ? 443 : 80);
    const char *host = fields[Host];
    if (!host || (strcmp(host, local) && !(standard && !strcmp(host, bound_ip())) &&
                  !(options.hostname[0] && (same(host, named) ||
                    (standard && same(host, options.hostname))))))
#else
    if (!fields[Host] || strcmp(fields[Host], LAB_AUTHORITY))
#endif
        return 403;
    if (strcmp(path, "/mcp"))
        return 404;
#ifdef KIT_HTTPS
    (void)ticket;
    /* The transport sets a per-connection budget. Never opt in a client
       implicitly or accept a comma-separated list of connection options. */
    x->reuse = x->reuse && fields[Connection] && same(fields[Connection], "keep-alive");
#ifdef CLASSIC_MCP
    int denied = classic_authorize(fields[Auth]);
    if (denied)
        return denied;
#else
    if (fields[Auth] || !secure_session() || !remote_consent())
        return 403;
#endif
#else
    if (!authorized(fields[Auth], ticket))
        return 401;
#endif
    if (strcmp(line, "POST"))
        return 405;
    x->version = fields[Protocol];
    x->method = fields[Method];
    x->name = fields[Name];
    if (!accepts_both(fields[Accept]))
        return 406;
    if (!fields[Type] || !(same(fields[Type], "application/json") ||
                           same(fields[Type], "application/json; charset=utf-8") ||
                           same(fields[Type], "application/json;charset=utf-8")))
        return 415;
    if (!fields[Length])
        return 411;
    for (const char *p = fields[Length]; *p; ++p) {
        if (*p < '0' || *p > '9')
            return 400;
        x->length = x->length * 10 + (*p - '0');
        if (x->length > BodyLimit)
            return 413;
    }
    return x->length ? 0 : 400;
}

int handle_http(Exchange *x, const char *ticket) {
    if (x->used > HeaderLimit + BodyLimit)
        return 413;
    if (!x->head) {
        while (x->scan + 4 <= x->used) {
            if (!memcmp(x->input + x->scan, "\r\n\r\n", 4)) {
                x->head = x->scan + 4;
                break;
            }
            x->scan++;
        }
        if (x->head > HeaderLimit || (!x->head && x->used >= HeaderLimit))
            return 431;
        if (!x->head)
            return 0;
        x->input[x->used] = 0;
        int status = parse_headers(x, ticket);
        if (status)
            return status;
    }
    if (x->used < x->head + x->length)
        return 0;
    if (x->used != x->head + x->length)
        return 400;
    return handle_rpc(x);
}

int response_headers(const Exchange *x, int status, char *buf, size_t size) {
    const char *reason, *extra = "";
    switch (status) {
    case 200:
        reason = "OK";
        break;
    case 202:
        reason = "Accepted";
        break;
    case 400:
        reason = "Bad Request";
        break;
#ifdef CLASSIC_MCP
    case 401:
        reason = "Unauthorized";
        extra = "WWW-Authenticate: Bearer realm=\"Sprout\"\r\n";
        break;
    case 429:
        reason = "Too Many Requests";
        extra = "Retry-After: 3\r\n";
        break;
#elif !defined(KIT_HTTPS)
    case 401:
        reason = "Unauthorized";
        extra = "WWW-Authenticate: Bearer realm=\"QEMU lab\"\r\n";
        break;
#endif
    case 403:
        reason = "Forbidden";
        break;
    case 404:
        reason = "Not Found";
        break;
    case 405:
        reason = "Method Not Allowed";
        extra = "Allow: POST\r\n";
        break;
    case 406:
        reason = "Not Acceptable";
        break;
    case 408:
        reason = "Request Timeout";
        break;
    case 411:
        reason = "Length Required";
        break;
    case 413:
        reason = "Content Too Large";
        break;
    case 415:
        reason = "Unsupported Media Type";
        break;
    case 431:
        reason = "Request Header Fields Too Large";
        break;
    default:
        status = 500;
        reason = "Internal Server Error";
        break;
    }
    const char *connection = "close";
#ifdef KIT_HTTPS
    if (x->reuse && (status == 200 || status == 202))
        connection = "keep-alive";
#endif
    int n = snprintf(buf, size,
                     "HTTP/1.1 %d %s\r\n%s%sContent-Length: %lu\r\n"
                     "Cache-Control: no-store\r\nConnection: %s\r\n\r\n",
                     status, reason, extra, x->reply[0] ? "Content-Type: application/json\r\n" : "",
                     (unsigned long)strlen(x->reply), connection);
    return n > 0 && (size_t)n < size ? n : 0;
}
