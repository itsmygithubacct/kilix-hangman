/* Hand-lettered geometric capitals for the flight board. */
#include "hm_font.h"

#include <math.h>
#include <string.h>

typedef struct glyph {
    char ch;
    uint8_t rows[7];
} glyph;

#define G(c, a, b, d, e, f, g, h) {c, {a, b, d, e, f, g, h}}

static const glyph glyphs[] = {
    G('A', 0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11), G('B', 0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e),
    G('C', 0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e), G('D', 0x1c, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1c),
    G('E', 0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f), G('F', 0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10),
    G('G', 0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f), G('H', 0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11),
    G('I', 0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e), G('J', 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0c),
    G('K', 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11), G('L', 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f),
    G('M', 0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11), G('N', 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11),
    G('O', 0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e), G('P', 0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10),
    G('Q', 0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d), G('R', 0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11),
    G('S', 0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e), G('T', 0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04),
    G('U', 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e), G('V', 0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04),
    G('W', 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a), G('X', 0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11),
    G('Y', 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04), G('Z', 0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f),
    G('0', 0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e), G('1', 0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e),
    G('2', 0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f), G('3', 0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e),
    G('4', 0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02), G('5', 0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e),
    G('6', 0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e), G('7', 0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08),
    G('8', 0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e), G('9', 0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c),
    G('!', 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04), G('?', 0x0e, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04),
    G('+', 0x00, 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00), G('-', 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00),
    G(':', 0x00, 0x0c, 0x0c, 0x00, 0x0c, 0x0c, 0x00), G('.', 0x00, 0x00, 0x00, 0x00, 0x00, 0x0c, 0x0c),
    G('\'', 0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00), G('/', 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10),
    G('&', 0x0c, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0d), G('x', 0x00, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x00),
    G(',', 0x00, 0x00, 0x00, 0x00, 0x0c, 0x04, 0x08), G('#', 0x0a, 0x0a, 0x1f, 0x0a, 0x1f, 0x0a, 0x0a),
    G('%', 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03), G('*', 0x00, 0x04, 0x15, 0x0e, 0x15, 0x04, 0x00),
};

static const uint8_t *rows_for(char c)
{
    size_t i;
    if (c >= 'a' && c <= 'z' && c != 'x') c = (char)(c - 'a' + 'A');
    for (i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); ++i)
        if (glyphs[i].ch == c) return glyphs[i].rows;
    return NULL;
}

bool hm_font_has(char c)
{
    return c == ' ' || rows_for(c) != NULL;
}

static bool dot(const uint8_t *rows, int x, int y)
{
    if (x < 0 || x > 4 || y < 0 || y > 6) return false;
    return (rows[y] >> (4 - x)) & 1u;
}

float hm_font_width(const char *text, float height)
{
    float cell = height / 7.0f;
    size_t n = text ? strlen(text) : 0;
    if (n == 0) return 0.0f;
    return cell * (6.0f * (float)n - 1.0f);
}

/* Each pair is a pen position on a four-by-six drafting grid. A space
 * lifts the pen for a crossbar or a separate stroke. */
static const char *const capitals[26] = {
    "062046 1434", "0006364544340300 003041423303", "4130100105163645",
    "0600304145453606", "40000646 0333", "400006 0333",
    "4130100105163645454323", "0006 4046 0343", "0040 2026 0646",
    "4045351605", "0006 400346", "000646", "0600234046",
    "06004640", "103041453616050110", "0600304142320300",
    "103041453616050110 2446", "0600304142320300 2346",
    "413010010212334445361605", "0040 2026", "000516364540",
    "002640", "0006234640", "0046 4006", "002340 2326",
    "00400646"
};

static void draw_capital(sr_canvas *c, const char *path, float x, float y,
                         float cell, float width, uint32_t rgb, float alpha)
{
    float last_x = 0, last_y = 0;
    bool connected = false;
    while (*path) {
        if (*path == ' ') {
            ++path;
            connected = false;
            continue;
        }
        float px = x + ((float)(*path++ - '0') + 0.5f) * cell;
        float py = y + ((float)(*path++ - '0') + 0.5f) * cell;
        if (connected) sr_line(c, last_x, last_y, px, py, width, rgb, alpha, 0, 0);
        last_x = px;
        last_y = py;
        connected = true;
    }
}

static void draw_glyph(sr_canvas *c, const uint8_t *rows, float x, float y, float cell, float width, uint32_t rgb,
                       float alpha)
{
    int gx, gy;
    for (gy = 0; gy < 7; ++gy)
        for (gx = 0; gx < 5; ++gx) {
            float cx, cy;
            if (!dot(rows, gx, gy)) continue;
            cx = x + ((float)gx + 0.5f) * cell;
            cy = y + ((float)gy + 0.5f) * cell;
            /* lone dots still get a round blob */
            sr_fill_circle(c, cx, cy, width * 0.5f, rgb, alpha);
            if (dot(rows, gx + 1, gy)) sr_line(c, cx, cy, cx + cell, cy, width, rgb, alpha, 0, 0);
            if (dot(rows, gx, gy + 1)) sr_line(c, cx, cy, cx, cy + cell, width, rgb, alpha, 0, 0);
            if (dot(rows, gx + 1, gy + 1) && !dot(rows, gx + 1, gy) && !dot(rows, gx, gy + 1))
                sr_line(c, cx, cy, cx + cell, cy + cell, width, rgb, alpha, 0, 0);
            if (dot(rows, gx - 1, gy + 1) && !dot(rows, gx - 1, gy) && !dot(rows, gx, gy + 1))
                sr_line(c, cx, cy, cx - cell, cy + cell, width, rgb, alpha, 0, 0);
        }
}

/* Glyphs are drawn once per size into white coverage sprites and then
 * tinted onto the frame: dozens of anti-aliased strokes become one blit,
 * and overlapping strokes no longer double up at partial alpha. */
#define GLYPH_CACHE 256

typedef struct glyph_sprite {
    uint32_t key;
    uint32_t used;
    int pad;
    sr_canvas img;
} glyph_sprite;

static glyph_sprite cache[GLYPH_CACHE];
static uint32_t cache_clock;

void hm_font_cache_clear(void)
{
    unsigned i;
    for (i = 0; i < GLYPH_CACHE; ++i) sr_canvas_free(&cache[i].img);
    memset(cache, 0, sizeof(cache));
}

static const glyph_sprite *glyph_for(char ch, float cell, float width)
{
    uint32_t hq = (uint32_t)(cell * 8.0f + 0.5f), wq = (uint32_t)(width * 8.0f + 0.5f);
    uint32_t key = ((uint32_t)(unsigned char)ch << 24) ^ (hq << 12) ^ wq ^ 0x80000000u;
    unsigned i, victim = 0;
    glyph_sprite *g;
    const uint8_t *rows = rows_for(ch);
    int pad, w, h;
    if (!rows || hq == 0 || hq > 4000u) return NULL;
    ++cache_clock;
    for (i = 0; i < GLYPH_CACHE; ++i) {
        if (cache[i].key == key && cache[i].img.px) {
            cache[i].used = cache_clock;
            return &cache[i];
        }
        if (cache[i].used < cache[victim].used) victim = i;
    }
    g = &cache[victim];
    sr_canvas_free(&g->img);
    g->key = 0;
    pad = (int)ceilf(width * 0.5f) + 2;
    w = (int)ceilf(cell * 5.0f) + pad * 2;
    h = (int)ceilf(cell * 7.0f) + pad * 2;
    if (!sr_canvas_init(&g->img, w, h)) return NULL;
    char upper = ch >= 'a' && ch <= 'z' && ch != 'x' ? (char)(ch - 32) : ch;
    if (upper >= 'A' && upper <= 'Z')
        draw_capital(&g->img, capitals[upper - 'A'], (float)pad, (float)pad, cell, width, 0xffffff, 1.0f);
    else draw_glyph(&g->img, rows, (float)pad, (float)pad, cell, width, 0xffffff, 1.0f);
    g->pad = pad;
    g->key = key;
    g->used = cache_clock;
    return g;
}

static void glyph_blit(sr_canvas *c, char ch, float x, float y, float cell, float width, uint32_t rgb, float alpha)
{
    const glyph_sprite *g = glyph_for(ch, cell, width);
    if (g) {
        sr_blit_tint(c, &g->img, (int)floorf(x + 0.5f) - g->pad, (int)floorf(y + 0.5f) - g->pad, rgb, alpha);
    } else {
        const uint8_t *rows = rows_for(ch);
        if (rows) draw_glyph(c, rows, x, y, cell, width, rgb, alpha);
    }
}

float hm_font_draw(sr_canvas *c, float x, float y, float height, const char *text, uint32_t rgb, float alpha,
                   uint32_t outline, float outline_px)
{
    float cell = height / 7.0f, width = cell * 1.05f, pen;
    size_t i, n = text ? strlen(text) : 0;
    if (height < 3.0f || n == 0) return 0.0f;
    if (outline_px > 0.0f) {
        pen = x;
        for (i = 0; i < n; ++i, pen += cell * 6.0f)
            if (text[i] != ' ') glyph_blit(c, text[i], pen, y, cell, width + 2.0f * outline_px, outline, alpha);
    }
    pen = x;
    for (i = 0; i < n; ++i, pen += cell * 6.0f)
        if (text[i] != ' ') glyph_blit(c, text[i], pen, y, cell, width, rgb, alpha);
    return hm_font_width(text, height);
}

float hm_font_draw_center(sr_canvas *c, float cx, float y, float height, const char *text, uint32_t rgb,
                          float alpha, uint32_t outline, float outline_px)
{
    return hm_font_draw(c, cx - hm_font_width(text, height) * 0.5f, y, height, text, rgb, alpha, outline,
                        outline_px);
}
