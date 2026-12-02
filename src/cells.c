#include "hm_tui.h"

#include <stdlib.h>
#include <string.h>

bool hm_cells_init(hm_cells *g, int cols, int rows)
{
    memset(g, 0, sizeof(*g));
    if (cols < 1 || rows < 1 || cols > 1000 || rows > 500) return false;
    g->cell = calloc((size_t)cols * (size_t)rows, sizeof(hm_cell));
    if (!g->cell) return false;
    g->cols = cols;
    g->rows = rows;
    hm_cells_clear(g, 0xffffff, 0);
    return true;
}

void hm_cells_free(hm_cells *g)
{
    free(g->cell);
    memset(g, 0, sizeof(*g));
}

void hm_cells_clear(hm_cells *g, uint32_t fg, uint32_t bg)
{
    int i, n = g->cols * g->rows;
    for (i = 0; i < n; ++i) {
        g->cell[i].ch = ' ';
        g->cell[i].fg = fg;
        g->cell[i].bg = bg;
        g->cell[i].attr = 0;
    }
}

hm_cell *hm_cells_at(hm_cells *g, int x, int y)
{
    if (x < 0 || y < 0 || x >= g->cols || y >= g->rows) return NULL;
    return &g->cell[y * g->cols + x];
}

/* Characters the renderers, the rasterizer and any terminal font agree are
 * one column wide. */
bool hm_cells_supported(uint32_t ch)
{
    if (ch >= 32 && ch < 127) return true;
    switch (ch) {
    case 0x2580: case 0x2584: case 0x2588: case 0x258c: case 0x2590: /* ▀ ▄ █ ▌ ▐ */
    case 0x2591: case 0x2592: case 0x2593:                           /* ░ ▒ ▓ */
    case 0x2596: case 0x2597: case 0x2598: case 0x259d:              /* ▖ ▗ ▘ ▝ */
    case 0x2599: case 0x259b: case 0x259c: case 0x259f:              /* ▙ ▛ ▜ ▟ */
    case 0x2500: case 0x2502: case 0x256d: case 0x256e: case 0x256f: case 0x2570: /* ─ │ ╭ ╮ ╯ ╰ */
    case 0x250c: case 0x2510: case 0x2514: case 0x2518:              /* ┌ ┐ └ ┘ */
    case 0x2571: case 0x2572:                                        /* ╱ ╲ */
    case 0x00b7: case 0x2022: case 0x00d7:                           /* · • × */
    case 0x2581: case 0x2594:                                        /* ▁ ▔ */
        return true;
    default: return false;
    }
}

void hm_cells_put(hm_cells *g, int x, int y, uint32_t ch, uint32_t fg, uint32_t bg, uint8_t attr)
{
    hm_cell *c = hm_cells_at(g, x, y);
    if (!c) return;
    c->ch = hm_cells_supported(ch) ? ch : '?';
    c->fg = fg;
    if (bg != HM_KEEP_BG) c->bg = bg;
    c->attr = attr;
}

static uint32_t decode(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t c = s[0];
    if (c < 0x80) {
        *p += 1;
        return c;
    }
    if ((c & 0xe0) == 0xc0 && s[1]) {
        *p += 2;
        return ((c & 0x1f) << 6) | (s[1] & 0x3fu);
    }
    if ((c & 0xf0) == 0xe0 && s[1] && s[2]) {
        *p += 3;
        return ((c & 0x0f) << 12) | ((s[1] & 0x3fu) << 6) | (s[2] & 0x3fu);
    }
    *p += 1;
    return '?';
}

int hm_cells_text(hm_cells *g, int x, int y, const char *s, uint32_t fg, uint32_t bg, uint8_t attr)
{
    int n = 0;
    while (s && *s) {
        uint32_t ch = decode(&s);
        hm_cells_put(g, x + n, y, ch, fg, bg, attr);
        ++n;
    }
    return n;
}

void hm_cells_fill(hm_cells *g, int x, int y, int w, int h, uint32_t ch, uint32_t fg, uint32_t bg)
{
    int i, j;
    for (j = 0; j < h; ++j)
        for (i = 0; i < w; ++i) hm_cells_put(g, x + i, y + j, ch, fg, bg, 0);
}

void hm_cells_box(hm_cells *g, int x, int y, int w, int h, uint32_t fg, uint32_t bg, bool rounded)
{
    int i;
    if (w < 2 || h < 2) return;
    hm_cells_fill(g, x, y, w, h, ' ', fg, bg);
    for (i = 1; i < w - 1; ++i) {
        hm_cells_put(g, x + i, y, 0x2500, fg, bg, 0);
        hm_cells_put(g, x + i, y + h - 1, 0x2500, fg, bg, 0);
    }
    for (i = 1; i < h - 1; ++i) {
        hm_cells_put(g, x, y + i, 0x2502, fg, bg, 0);
        hm_cells_put(g, x + w - 1, y + i, 0x2502, fg, bg, 0);
    }
    hm_cells_put(g, x, y, rounded ? 0x256d : 0x250c, fg, bg, 0);
    hm_cells_put(g, x + w - 1, y, rounded ? 0x256e : 0x2510, fg, bg, 0);
    hm_cells_put(g, x, y + h - 1, rounded ? 0x2570 : 0x2514, fg, bg, 0);
    hm_cells_put(g, x + w - 1, y + h - 1, rounded ? 0x256f : 0x2518, fg, bg, 0);
}

static int utf8(uint32_t c, char *out)
{
    if (c < 0x80) {
        out[0] = (char)c;
        return 1;
    }
    if (c < 0x800) {
        out[0] = (char)(0xc0 | (c >> 6));
        out[1] = (char)(0x80 | (c & 0x3f));
        return 2;
    }
    out[0] = (char)(0xe0 | (c >> 12));
    out[1] = (char)(0x80 | ((c >> 6) & 0x3f));
    out[2] = (char)(0x80 | (c & 0x3f));
    return 3;
}

bool hm_cells_write_ansi(const hm_cells *g, FILE *out, bool color)
{
    int x, y;
    char buf[8];
    for (y = 0; y < g->rows; ++y) {
        for (x = 0; x < g->cols; ++x) {
            const hm_cell *c = &g->cell[y * g->cols + x];
            int n = utf8(c->ch, buf);
            if (color)
                fprintf(out, "\x1b[0;%s38;2;%u;%u;%u;48;2;%u;%u;%um", (c->attr & HM_ATTR_BOLD) ? "1;" : "",
                        (c->fg >> 16) & 255u, (c->fg >> 8) & 255u, c->fg & 255u, (c->bg >> 16) & 255u,
                        (c->bg >> 8) & 255u, c->bg & 255u);
            if (fwrite(buf, 1, (size_t)n, out) != (size_t)n) return false;
        }
        if (color) fputs("\x1b[0m", out);
        if (fputc('\n', out) == EOF) return false;
    }
    return !ferror(out);
}

unsigned hm_color_to_256(uint32_t rgb)
{
    static const int levels[6] = {0, 95, 135, 175, 215, 255};
    int r = (int)((rgb >> 16) & 255u), gg = (int)((rgb >> 8) & 255u), b = (int)(rgb & 255u);
    int ri, gi, bi, best_cube, gray, gray_idx, dc, dg, k;
    ri = gi = bi = 0;
    for (k = 0; k < 6; ++k) {
        if (abs(levels[k] - r) < abs(levels[ri] - r)) ri = k;
        if (abs(levels[k] - gg) < abs(levels[gi] - gg)) gi = k;
        if (abs(levels[k] - b) < abs(levels[bi] - b)) bi = k;
    }
    best_cube = 16 + 36 * ri + 6 * gi + bi;
    dc = (levels[ri] - r) * (levels[ri] - r) + (levels[gi] - gg) * (levels[gi] - gg) + (levels[bi] - b) * (levels[bi] - b);
    gray = (r + gg + b) / 3;
    gray_idx = gray < 8 ? 0 : gray > 238 ? 23 : (gray - 8) / 10;
    k = 8 + gray_idx * 10;
    dg = (k - r) * (k - r) + (k - gg) * (k - gg) + (k - b) * (k - b);
    return (unsigned)(dg < dc ? 232 + gray_idx : best_cube);
}

typedef struct sink {
    char *buf;
    size_t cap, len;
    bool full;
} sink;

static void put(sink *s, const char *p, size_t n)
{
    if (s->full || s->len + n > s->cap) {
        s->full = true;
        return;
    }
    memcpy(s->buf + s->len, p, n);
    s->len += n;
}

static void puts_sink(sink *s, const char *p)
{
    put(s, p, strlen(p));
}

static void sgr(sink *s, const hm_cell *c, hm_color_mode mode)
{
    char b[96];
    int n;
    if (mode == HM_COLOR_TRUE)
        n = snprintf(b, sizeof(b), "\x1b[0;%s%s38;2;%u;%u;%u;48;2;%u;%u;%um", (c->attr & HM_ATTR_BOLD) ? "1;" : "",
                     (c->attr & HM_ATTR_UNDERLINE) ? "4;" : "", (c->fg >> 16) & 255u, (c->fg >> 8) & 255u,
                     c->fg & 255u, (c->bg >> 16) & 255u, (c->bg >> 8) & 255u, c->bg & 255u);
    else
        n = snprintf(b, sizeof(b), "\x1b[0;%s%s38;5;%u;48;5;%um", (c->attr & HM_ATTR_BOLD) ? "1;" : "",
                     (c->attr & HM_ATTR_UNDERLINE) ? "4;" : "", hm_color_to_256(c->fg), hm_color_to_256(c->bg));
    if (n > 0) put(s, b, (size_t)n);
}

static bool same(const hm_cell *a, const hm_cell *b)
{
    return a->ch == b->ch && a->fg == b->fg && a->bg == b->bg && a->attr == b->attr;
}

size_t hm_cells_diff(const hm_cells *prev, const hm_cells *next, hm_color_mode mode, char *buf, size_t cap)
{
    sink s = {buf, cap, 0, false};
    bool full = !prev || prev->cols != next->cols || prev->rows != next->rows;
    int x, y, cx = -1, cy = -1;
    const hm_cell *last = NULL;
    char b[32];
    puts_sink(&s, "\x1b[?2026h");
    if (full) puts_sink(&s, "\x1b[0m\x1b[2J");
    for (y = 0; y < next->rows; ++y) {
        for (x = 0; x < next->cols; ++x) {
            const hm_cell *c = &next->cell[y * next->cols + x];
            char u[4];
            int n;
            if (!full && same(c, &prev->cell[y * prev->cols + x])) continue;
            /* the bottom-right cell would scroll some terminals */
            if (x == next->cols - 1 && y == next->rows - 1) continue;
            if (cx != x || cy != y) {
                n = snprintf(b, sizeof(b), "\x1b[%d;%dH", y + 1, x + 1);
                put(&s, b, (size_t)n);
            }
            if (!last || last->fg != c->fg || last->bg != c->bg || last->attr != c->attr) sgr(&s, c, mode);
            last = c;
            n = utf8(c->ch, u);
            put(&s, u, (size_t)n);
            cx = x + 1;
            cy = y;
        }
    }
    puts_sink(&s, "\x1b[0m\x1b[?2026l");
    return s.full ? 0 : s.len;
}

/* ---- rasterizer --------------------------------------------------------- */

#define CW 16
#define CH 32

static void quad(sr_canvas *c, int x, int y, unsigned mask, uint32_t fg)
{
    /* bits: 1 top-left, 2 top-right, 4 bottom-left, 8 bottom-right */
    if (mask & 1u) sr_fill_rect(c, (float)x, (float)y, CW / 2, CH / 2, fg, 1.0f);
    if (mask & 2u) sr_fill_rect(c, (float)(x + CW / 2), (float)y, CW / 2, CH / 2, fg, 1.0f);
    if (mask & 4u) sr_fill_rect(c, (float)x, (float)(y + CH / 2), CW / 2, CH / 2, fg, 1.0f);
    if (mask & 8u) sr_fill_rect(c, (float)(x + CW / 2), (float)(y + CH / 2), CW / 2, CH / 2, fg, 1.0f);
}

static void glyph(sr_canvas *c, int x, int y, const hm_cell *cell)
{
    float fx = (float)x, fy = (float)y, mx = fx + CW / 2.0f, my = fy + CH / 2.0f, lw = 2.0f;
    uint32_t fg = cell->fg;
    switch (cell->ch) {
    case 0x2580: sr_fill_rect(c, fx, fy, CW, CH / 2, fg, 1.0f); return;
    case 0x2584: sr_fill_rect(c, fx, fy + CH / 2, CW, CH / 2, fg, 1.0f); return;
    case 0x2588: sr_fill_rect(c, fx, fy, CW, CH, fg, 1.0f); return;
    case 0x258c: sr_fill_rect(c, fx, fy, CW / 2, CH, fg, 1.0f); return;
    case 0x2590: sr_fill_rect(c, fx + CW / 2, fy, CW / 2, CH, fg, 1.0f); return;
    case 0x2591: sr_fill_rect(c, fx, fy, CW, CH, fg, 0.25f); return;
    case 0x2592: sr_fill_rect(c, fx, fy, CW, CH, fg, 0.5f); return;
    case 0x2593: sr_fill_rect(c, fx, fy, CW, CH, fg, 0.75f); return;
    case 0x2596: quad(c, x, y, 4u, fg); return;
    case 0x2597: quad(c, x, y, 8u, fg); return;
    case 0x2598: quad(c, x, y, 1u, fg); return;
    case 0x259d: quad(c, x, y, 2u, fg); return;
    case 0x2599: quad(c, x, y, 1u | 4u | 8u, fg); return;
    case 0x259b: quad(c, x, y, 1u | 2u | 4u, fg); return;
    case 0x259c: quad(c, x, y, 1u | 2u | 8u, fg); return;
    case 0x259f: quad(c, x, y, 2u | 4u | 8u, fg); return;
    case 0x2581: sr_fill_rect(c, fx, fy + CH - CH / 8.0f, CW, CH / 8.0f, fg, 1.0f); return;
    case 0x2594: sr_fill_rect(c, fx, fy, CW, CH / 8.0f, fg, 1.0f); return;
    case 0x2500: sr_fill_rect(c, fx, my - lw / 2, CW, lw, fg, 1.0f); return;
    case 0x2502: sr_fill_rect(c, mx - lw / 2, fy, lw, CH, fg, 1.0f); return;
    case 0x250c: case 0x256d:
        sr_fill_rect(c, mx - lw / 2, my - lw / 2, CW / 2.0f + lw / 2, lw, fg, 1.0f);
        sr_fill_rect(c, mx - lw / 2, my - lw / 2, lw, CH / 2.0f + lw / 2, fg, 1.0f);
        return;
    case 0x2510: case 0x256e:
        sr_fill_rect(c, fx, my - lw / 2, CW / 2.0f + lw / 2, lw, fg, 1.0f);
        sr_fill_rect(c, mx - lw / 2, my - lw / 2, lw, CH / 2.0f + lw / 2, fg, 1.0f);
        return;
    case 0x2514: case 0x2570:
        sr_fill_rect(c, mx - lw / 2, my - lw / 2, CW / 2.0f + lw / 2, lw, fg, 1.0f);
        sr_fill_rect(c, mx - lw / 2, fy, lw, CH / 2.0f + lw / 2, fg, 1.0f);
        return;
    case 0x2518: case 0x256f:
        sr_fill_rect(c, fx, my - lw / 2, CW / 2.0f + lw / 2, lw, fg, 1.0f);
        sr_fill_rect(c, mx - lw / 2, fy, lw, CH / 2.0f + lw / 2, fg, 1.0f);
        return;
    case 0x2571: sr_line(c, fx + CW, fy, fx, fy + CH, lw, fg, 1.0f, 0, 0); return;
    case 0x2572: sr_line(c, fx, fy, fx + CW, fy + CH, lw, fg, 1.0f, 0, 0); return;
    case 0x00b7: sr_fill_circle(c, mx, my, 2.0f, fg, 1.0f); return;
    case 0x2022: sr_fill_circle(c, mx, my, 4.0f, fg, 1.0f); return;
    case 0x00d7:
        sr_line(c, fx + 4, my - 5, fx + CW - 4, my + 5, lw, fg, 1.0f, 0, 0);
        sr_line(c, fx + CW - 4, my - 5, fx + 4, my + 5, lw, fg, 1.0f, 0, 0);
        return;
    default: break;
    }
    if (cell->ch > 32 && cell->ch < 127) {
        char s[2] = {(char)cell->ch, 0};
        sr_text_in(SR_FONT_FIXED_8X16, c, fx, fy, s, fg, 1.0f, 2);
        if (cell->attr & HM_ATTR_BOLD) sr_text_in(SR_FONT_FIXED_8X16, c, fx + 1, fy, s, fg, 1.0f, 2);
    }
    if (cell->attr & HM_ATTR_UNDERLINE) sr_fill_rect(c, fx, fy + CH - 3, CW, 2, fg, 1.0f);
}

bool hm_cells_rasterize(const hm_cells *g, sr_canvas *out)
{
    int x, y;
    if (!sr_canvas_init(out, g->cols * CW, g->rows * CH)) return false;
    for (y = 0; y < g->rows; ++y)
        for (x = 0; x < g->cols; ++x) {
            const hm_cell *c = &g->cell[y * g->cols + x];
            sr_fill_rect(out, (float)(x * CW), (float)(y * CH), CW, CH, c->bg, 1.0f);
            glyph(out, x * CW, y * CH, c);
        }
    return true;
}
