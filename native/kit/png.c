#include "kit.h"
#include <string.h>
#include <zlib.h>

/* Consume the existing guest RGB555 packets one complete run at a time.
   Each 4 KiB block of the same deflate stream gets its own IDAT. */
static struct {
    z_stream z;
    Encoder b64;
    uint8_t row[1 + 4096 * 3], compressed[4096];
    uint32_t width, height, x, y;
    bool started;
} png;
static uint64_t arena[6144];
static size_t used;
static voidpf reserve(voidpf ctx, uInt count, uInt size) {
    (void)ctx;
    if (!size || count > (sizeof arena - used) / size)
        return NULL;
    void *p = (uint8_t *)arena + used;
    used += (count * size + 7) & ~7u;
    memset(p, 0, count * size);
    return p;
}
static void release(voidpf ctx, voidpf ptr) {
    (void)ctx;
    (void)ptr;
}
static void be32(uint8_t *b, uint32_t v) {
    b[0] = v >> 24;
    b[1] = v >> 16;
    b[2] = v >> 8;
    b[3] = v;
}
static bool chunk(const char *type, const uint8_t *data, unsigned len) {
    uint8_t h[8], sum[4];
    be32(h, len);
    memcpy(h + 4, type, 4);
    uLong crc = crc32(0, h + 4, 4);
    if (len)
        crc = crc32(crc, data, len);
    be32(sum, (uint32_t)crc);
    return base64_add(&png.b64, h, 8) && (!len || base64_add(&png.b64, data, len)) &&
           base64_add(&png.b64, sum, 4);
}
void png_reset(void) {
    if (png.started)
        deflateEnd(&png.z);
    memset(&png, 0, sizeof png);
    used = 0;
}
static bool start(Output *out, const uint8_t *p) {
    png.width = p[0] * 256u + p[1];
    png.height = p[2] * 256u + p[3];
    if (!png.width || !png.height || png.width > 4096 || png.height > 4096 ||
        png.width * png.height > 4194304)
        return false;
    png.z.zalloc = reserve;
    png.z.zfree = release;
    if (deflateInit2(&png.z, 1, Z_DEFLATED, 12, 4, Z_DEFAULT_STRATEGY) != Z_OK)
        return false;
    png.started = true;
    png.b64.out = out;
    png.z.next_out = png.compressed;
    png.z.avail_out = sizeof png.compressed;
    uint8_t header[13] = {0};
    be32(header, png.width);
    be32(header + 4, png.height);
    header[8] = 8;
    header[9] = 2;
    const uint8_t sig[] = {137, 80, 78, 71, 13, 10, 26, 10};
    return puts_json(out, "\"content\":[{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\"") &&
           base64_add(&png.b64, sig, sizeof sig) && chunk("IHDR", header, sizeof header);
}
static bool compress_row(bool last) {
    z_stream *z = &png.z;
    z->next_in = png.row;
    z->avail_in = 1 + png.width * 3;
    do {
        int status = deflate(z, last ? Z_FINISH : Z_NO_FLUSH);
        if (status != Z_OK && status != Z_STREAM_END)
            return false;
        if (!z->avail_out || status == Z_STREAM_END) {
            unsigned size = sizeof png.compressed - z->avail_out;
            if (size && !chunk("IDAT", png.compressed, size))
                return false;
            z->next_out = png.compressed;
            z->avail_out = sizeof png.compressed;
        }
        if (status == Z_STREAM_END)
            return last && !z->avail_in;
    } while (z->avail_in || last);
    return true;
}
static uint8_t expand(int v) {
    v &= 31;
    return (v << 3) | (v >> 2);
}
bool png_packet(Output *out, const uint8_t *p, size_t n, bool end) {
    if (!png.started) {
        if (n < 4 || !start(out, p))
            return false;
        p += 4;
        n -= 4;
    }
    while (n) {
        int tag = *p++;
        --n;
        unsigned count = 1 + (tag & 127), bytes = (tag & 128) ? 2 : count * 2;
        if (bytes > n || png.x + count > png.width || png.y >= png.height)
            return false;
        for (unsigned i = 0; i < count; i++) {
            const uint8_t *sample = p + ((tag & 128) ? 0 : i * 2);
            int color = sample[0] + 256 * sample[1];
            uint8_t *dest = png.row + 1 + 3 * png.x++;
            dest[0] = expand(color >> 10);
            dest[1] = expand(color >> 5);
            dest[2] = expand(color);
        }
        p += bytes;
        n -= bytes;
        if (png.x == png.width) {
            png.x = 0;
            png.y++;
            if (!compress_row(png.y == png.height))
                return false;
            if (!(png.y & 15)) {
                yield_tool();
                if (!kit_live())
                    return false;
            }
        }
    }
    if (!end)
        return true;
    bool valid = png.y == png.height && !png.x && chunk("IEND", NULL, 0) && base64_end(&png.b64) &&
                 puts_json(out, "\"}]");
    png_reset();
    return valid;
}
