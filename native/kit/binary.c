#include "kit.h"
#include <string.h>

static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void quad(const uint8_t *p, char *d) {
    d[0] = alphabet[p[0] >> 2];
    d[1] = alphabet[((p[0] & 3) << 4) | (p[1] >> 4)];
    d[2] = alphabet[((p[1] & 15) << 2) | (p[2] >> 6)];
    d[3] = alphabet[p[2] & 63];
}
bool base64_add(Encoder *e, const uint8_t *p, size_t n) {
    char out[512];
    if (e->used) {
        while (n && e->used < 3) {
            e->carry[e->used++] = *p++;
            --n;
        }
        if (e->used < 3)
            return true;
        quad(e->carry, out);
        e->used = 0;
        if (!emit(e->out, out, 4))
            return false;
    }
    while (n >= 3) {
        unsigned k = 0;
        while (n >= 3 && k < sizeof out) {
            quad(p, out + k);
            k += 4;
            p += 3;
            n -= 3;
        }
        if (!emit(e->out, out, k))
            return false;
    }
    while (n--) {
        e->carry[e->used++] = *p++;
    }
    return true;
}
bool base64_end(Encoder *e) {
    if (!e->used)
        return !e->out->failed;
    char out[4];
    memset(e->carry + e->used, 0, 3 - e->used);
    quad(e->carry, out);
    if (e->used == 1)
        out[2] = '=';
    out[3] = '=';
    e->used = 0;
    return emit(e->out, out, 4);
}
static int digit64(unsigned char ch) {
    if (ch >= 'A' && ch <= 'Z')
        return ch - 'A';
    if (ch >= 'a' && ch <= 'z')
        return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9')
        return ch - '0' + 52;
    return ch == '+' ? 62 : ch == '/' ? 63 : -1;
}

bool decode64(char *s, size_t *size) {
    size_t n = strlen(s);
    if (n % 4 || n > 4 * ((KitBlock + 2) / 3))
        return false;
    uint8_t *d = (uint8_t *)s;
    for (size_t i = 0; i < n; i += 4) {
        int pad = (s[i + 3] == '=') + (s[i + 2] == '=');
        if (pad && (i + 4 != n || s[i + 3] != '='))
            return false;
        uint32_t v = 0;
        for (int j = 0; j < 4 - pad; j++) {
            int digit = digit64(s[i + j]);
            if (digit < 0)
                return false;
            v = (v << 6) | (unsigned)digit;
        }
        v <<= 6 * pad;
        if ((pad == 2 && (v & 65535)) || (pad == 1 && (v & 255)))
            return false;
        *d++ = v >> 16;
        if (pad < 2)
            *d++ = v >> 8;
        if (!pad)
            *d++ = v;
    }
    *size = d - (uint8_t *)s;
    return *size <= KitBlock;
}

static uint16_t crc16(const uint8_t *p) {
    uint16_t x = 0;
    for (int i = 0; i < 124; i++) {
        x ^= (uint16_t)p[i] << 8;
        for (int j = 0; j < 8; j++)
            x = (x << 1) ^ ((x & 32768) ? 0x1021 : 0);
    }
    return x;
}
uint32_t pad128(uint32_t n) {
    return (-n) & 127;
}
static uint32_t load32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static void store32(uint8_t *p, uint32_t n) {
    p[0] = n >> 24;
    p[1] = n >> 16;
    p[2] = n >> 8;
    p[3] = n;
}
bool macbinary_parse(const uint8_t *b, uint32_t total, ForkInfo *fi) {
    if (total < 128 || b[0] || !b[1] || b[1] > 63 || b[74] || b[82] || b[120] || b[121] ||
        crc16(b) != ((b[124] << 8) | b[125]))
        return false;
    uint32_t d = load32(b + 83), r = load32(b + 87);
    if (d > KitMaxFile || r > KitMaxFile - d)
        return false;
    uint32_t min = 128 + d + (r ? pad128(d) + r : 0);
    if (total < min || total > min + pad128(min))
        return false;
    fi->data = d;
    fi->resources = r;
    fi->flags = (b[73] << 8) | b[101];
    memcpy(fi->kind, b + 65, 4);
    memcpy(fi->creator, b + 69, 4);
    return true;
}
bool macbinary_header(uint8_t *b, const char *name, const ForkInfo *fi) {
    size_t n = strlen(name);
    if (!n || n > 31 || fi->data > KitMaxFile || fi->resources > KitMaxFile - fi->data)
        return false;
    memset(b, 0, 128);
    b[1] = n;
    memcpy(b + 2, name, n);
    memcpy(b + 65, fi->kind, 4);
    memcpy(b + 69, fi->creator, 4);
    b[73] = fi->flags >> 8;
    b[101] = fi->flags;
    store32(b + 83, fi->data);
    store32(b + 87, fi->resources);
    b[122] = b[123] = 129;
    uint16_t crc = crc16(b);
    b[124] = crc >> 8;
    b[125] = crc;
    return true;
}
