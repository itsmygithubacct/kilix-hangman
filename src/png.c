#include "hm_png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_table[256];
static bool crc_ready;

static void crc_init(void)
{
    uint32_t n, k;
    for (n = 0; n < 256u; ++n) {
        uint32_t c = n;
        for (k = 0; k < 8u; ++k) c = (c & 1u) ? 0xedb88320u ^ (c >> 1) : c >> 1;
        crc_table[n] = c;
    }
    crc_ready = true;
}

static uint32_t crc_update(uint32_t crc, const uint8_t *p, size_t n)
{
    size_t i;
    if (!crc_ready) crc_init();
    for (i = 0; i < n; ++i) crc = crc_table[(crc ^ p[i]) & 255u] ^ (crc >> 8);
    return crc;
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static bool chunk(FILE *f, const char *type, const uint8_t *data, size_t size)
{
    uint8_t head[8], tail[4];
    uint32_t crc;
    be32(head, (uint32_t)size);
    memcpy(head + 4, type, 4);
    crc = crc_update(0xffffffffu, head + 4, 4);
    crc = crc_update(crc, data, size) ^ 0xffffffffu;
    be32(tail, crc);
    return fwrite(head, 1, 8, f) == 8 && (size == 0 || fwrite(data, 1, size, f) == size) &&
           fwrite(tail, 1, 4, f) == 4;
}

bool hm_png_write(const sr_canvas *c, const char *path)
{
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    size_t row = (size_t)c->w * 3u + 1u, raw_size = row * (size_t)c->h, blocks, z_size, i, pos = 0;
    uint8_t *raw, *z, ihdr[13];
    uint32_t a = 1, b = 0;
    FILE *f;
    bool ok;
    int x, y;
    if (!c->px || c->w <= 0 || c->h <= 0) return false;
    raw = malloc(raw_size);
    blocks = (raw_size + 65534u) / 65535u;
    z_size = 2u + raw_size + blocks * 5u + 4u;
    z = malloc(z_size);
    if (!raw || !z) {
        free(raw);
        free(z);
        return false;
    }
    for (y = 0; y < c->h; ++y) {
        uint8_t *r = raw + (size_t)y * row;
        r[0] = 0;
        for (x = 0; x < c->w; ++x) {
            uint32_t p = c->px[(size_t)y * (size_t)c->w + (size_t)x];
            r[1 + x * 3] = (uint8_t)(p >> 16);
            r[2 + x * 3] = (uint8_t)(p >> 8);
            r[3 + x * 3] = (uint8_t)p;
        }
    }
    z[pos++] = 0x78;
    z[pos++] = 0x01;
    for (i = 0; i < raw_size; i += 65535u) {
        size_t n = raw_size - i < 65535u ? raw_size - i : 65535u;
        z[pos++] = (uint8_t)(i + n >= raw_size ? 1 : 0);
        z[pos++] = (uint8_t)(n & 255u);
        z[pos++] = (uint8_t)(n >> 8);
        z[pos++] = (uint8_t)(~n & 255u);
        z[pos++] = (uint8_t)((~n >> 8) & 255u);
        memcpy(z + pos, raw + i, n);
        pos += n;
    }
    for (i = 0; i < raw_size; ++i) {
        a = (a + raw[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    be32(z + pos, (b << 16) | a);
    pos += 4;
    be32(ihdr, (uint32_t)c->w);
    be32(ihdr + 4, (uint32_t)c->h);
    ihdr[8] = 8;
    ihdr[9] = 2;
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    f = fopen(path, "wb");
    ok = f && fwrite(sig, 1, 8, f) == 8 && chunk(f, "IHDR", ihdr, 13) && chunk(f, "IDAT", z, pos) &&
         chunk(f, "IEND", NULL, 0);
    if (f && fclose(f) != 0) ok = false;
    free(raw);
    free(z);
    return ok;
}
