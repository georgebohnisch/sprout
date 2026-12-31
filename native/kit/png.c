#include "kit.h"
#include <string.h>
#include <zlib.h>

/* Sprout supplies RGB555 or native indexed scanlines. The older kit unpacks run-length
   packets into the same encoder. Each 4 KiB deflate block gets its own IDAT. */
static struct {
    z_stream z;
    Encoder b64;
    uint8_t row[1 + 4096 * 3], compressed[4096];
    uint32_t width, height;
#ifndef CLASSIC_MCP
    uint32_t x, y;
#endif
    bool started;
#ifdef CLASSIC_MCP
    unsigned mode;
    uint32_t bytes;
    uint8_t level[32];
#endif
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
#ifdef CLASSIC_MCP
    png.bytes += 12 + len;
#endif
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
#ifdef CLASSIC_MCP
    png.bytes = 8;
    if (png.mode == ScreenMono) {
        header[8] = 1;
        header[9] = 0;
    } else if (png.mode == ScreenIndexed)
        header[9] = 3;
#endif
    const uint8_t sig[] = {137, 80, 78, 71, 13, 10, 26, 10};
    return begin_content(out) && puts_json(out, "{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\"") &&
           base64_add(&png.b64, sig, sizeof sig) && chunk("IHDR", header, sizeof header);
}
static bool compress_row(bool last) {
    z_stream *z = &png.z;
    z->next_in = png.row;
    z->avail_in = 1 + png.width * 3;
#ifdef CLASSIC_MCP
    if (png.mode == ScreenMono)
        z->avail_in = 1 + (png.width + 7) / 8;
    else if (png.mode == ScreenIndexed)
        z->avail_in = 1 + png.width;
#endif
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
#ifdef CLASSIC_MCP
/* Sprout can stream native scanlines directly. The earlier kit also
   accepts run-length packets through png_packet below. */
void png_options(int mode) {
    /* capture_screen resets after every scan, including failed writes. */
    png.mode = mode;
}
uint32_t png_bytes(void) {
    return png.bytes;
}

static bool palette(const CaptureBuffer *b) {
    if (b->indexed)
        return chunk("PLTE", (const uint8_t *)b->palette, sizeof b->palette);
    /* 216 colors plus all 32 grays, preserving the Platinum interface. */
    uint8_t colors[248 * 3];
    for (int i = 0; i < 216; ++i) {
        colors[3*i] = i / 36 * 51;
        colors[3*i+1] = i / 6 % 6 * 51;
        colors[3*i+2] = i % 6 * 51;
    }
    for (int i = 0; i < 32; ++i) {
        memset(colors + (216 + i) * 3, expand(i), 3);
        png.level[i] = (i * 5 + 15) / 31; /* Map RGB555 to the six levels once per image. */
    }
    return chunk("PLTE", colors, sizeof colors);
}

static inline void mono_pixel(uint8_t *dest, unsigned i, unsigned r, unsigned g, unsigned b) {
    if (r * 30 + g * 59 + b * 11 >= 1550)
        dest[i >> 3] |= 128u >> (i & 7);
}

static void indexed_row(const CaptureBuffer *b, uint8_t *dest, unsigned width) {
    const uint8_t *index = b->source.index;
    if (png.mode == ScreenIndexed) {
        memcpy(dest, index, width);
    } else if (png.mode == ScreenRGB) {
        for (unsigned i = 0; i < width; ++i)
            memcpy(dest + 3 * i, b->palette[index[i]], 3);
    } else {
        for (unsigned i = 0; i < width; ++i) {
            const uint8_t *color = b->palette[index[i]];
            mono_pixel(dest, i, color[0] >> 3, color[1] >> 3, color[2] >> 3);
        }
    }
}

static void direct_row(const uint16_t *pixels, uint8_t *data, unsigned width) {
    const unsigned mode = png.mode;
    if (mode == ScreenRGB) {
        for (unsigned i = 0; i < width; ++i) {
            unsigned rgb = pixels[i];
            *data++ = expand(rgb >> 10);
            *data++ = expand(rgb >> 5);
            *data++ = expand(rgb);
        }
        return;
    }
    for (unsigned i = 0; i < width; ++i) {
        unsigned rgb = pixels[i], r = rgb >> 10, g = (rgb >> 5) & 31, b = rgb & 31;
        if (mode == ScreenMono)
            mono_pixel(data, i, r, g, b);
        else
            data[i] = r == g && g == b ? 216 + r :
                      (png.level[r] * 6u + png.level[g]) * 6u + png.level[b];
    }
}

bool png_line(Output *out, const CaptureBuffer *b, unsigned width, unsigned height, unsigned y) {
    if (!y) {
        uint8_t header[4] = {width >> 8, width, height >> 8, height};
        if (!start(out, header) || (png.mode == ScreenIndexed && !palette(b)))
            return false;
    }
    uint8_t *data = png.row + 1;
    if (png.mode == ScreenMono)
        memset(data, 0, (width + 7) / 8);
    if (b->indexed)
        indexed_row(b, data, width);
    else
        direct_row(b->rgb555, data, width);
    bool last = y + 1 == height;
    return compress_row(last) && (!last || (chunk("IEND", NULL, 0) &&
           base64_end(&png.b64) && puts_json(out, "\"}]")));
}
#else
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
#endif
