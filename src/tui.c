/* Text edition renderer: the same screens as the graphics edition, laid out
 * in character cells with colour, block-element balloons and ASCII Kilix. */
#include "hm_text.h"
#include "hm_tui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define INK 0x2b2340u
#define INK_SOFT 0x6a6280u
#define CARD 0xfff8ecu
#define CARD2 0xf3ead8u
#define TEAL 0x1f9e9au
#define TEAL_DARK 0x146f6cu
#define ORANGE 0xf28c28u
#define GOLD 0xffc83du
#define RED 0xd6453du
#define GREEN 0x3ea862u
#define LILAC 0x7d62c6u
#define HUD_BG 0x2a2240u
#define CREAM 0xfff3dcu
#define CAT 0xf29a3au
#define WOOD 0xb07a3au

typedef struct tctx {
    hm_app *app;
    hm_cells *g;
    int W, H;
    bool narrow;
    int sx, sy, sw, sh;   /* scene */
    int px, py, pw, ph;   /* panel */
    int ox;               /* shake */
} tctx;

static uint32_t mix(uint32_t a, uint32_t b, float t)
{
    return sr_mix(a, b, t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t);
}

static int tlen(const char *s)
{
    int n = 0;
    for (; *s; ++s)
        if (((unsigned char)*s & 0xc0) != 0x80) ++n;
    return n;
}

static void ctext(tctx *t, int cx, int y, const char *s, uint32_t fg, uint32_t bg, uint8_t attr)
{
    hm_cells_text(t->g, cx - tlen(s) / 2, y, s, fg, bg, attr);
}

static void upper(char *s)
{
    for (; *s; ++s)
        if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 32);
}

/* ---- backgrounds -------------------------------------------------------- */

static void sky(tctx *t, uint32_t top, uint32_t bottom, int y0, int y1)
{
    int y;
    for (y = y0; y < y1; ++y) {
        float f = (float)(y - y0) / (float)(y1 - y0 > 1 ? y1 - y0 - 1 : 1);
        hm_cells_fill(t->g, 0, y, t->W, 1, ' ', 0xffffff, mix(top, bottom, f));
    }
}

static void sky_for(tctx *t, unsigned style)
{
    hm_cells *g = t->g;
    int x, ground = t->H - 2;
    switch (style) {
    case 1: /* sunset */
        sky(t, 0xb98ac6, 0xf6b07c, 0, t->H);
        for (x = 0; x < t->W; ++x) {
            int h = 1 + (int)(1.5 + 1.5 * sin((double)x * 0.35) + sin((double)x * 0.13));
            int y;
            for (y = t->H - h; y < t->H; ++y) hm_cells_put(g, x, y, 0x2588, 0xffd9c2, HM_KEEP_BG, 0);
            hm_cells_put(g, x, t->H - h - 1, 0x2584, 0xffd9c2, HM_KEEP_BG, 0);
        }
        break;
    case 2: /* night */
        sky(t, 0x1d1b4a, 0x5a3f8a, 0, t->H);
        for (x = 0; x < t->W * t->H / 40; ++x) {
            uint32_t h = (uint32_t)x * 2654435761u;
            hm_cells_put(g, (int)(h % (uint32_t)t->W), (int)((h >> 12) % (uint32_t)t->H),
                         (h >> 7) % 3u == 0 ? 0x2022 : 0x00b7, (h >> 9) % 2u ? 0xfff6c8 : 0xc9c3ff, HM_KEEP_BG, 0);
        }
        hm_cells_text(g, 3, 2, "(", 0xfff2b0, HM_KEEP_BG, HM_ATTR_BOLD);
        break;
    default: /* meadow */
        sky(t, 0x6fb6ef, 0xcfeaff, 0, ground);
        for (x = 0; x < t->W; ++x) {
            /* height in half cells for a smooth skyline */
            int h2 = 4 + (int)(2.0 + 1.8 * sin((double)x * 0.06) + 0.9 * sin((double)x * 0.17 + 1.0)), y;
            int top = t->H - 1 - h2 / 2;
            uint32_t grass = 0x6ab84f, deep = 0x4f9a3c;
            for (y = top + 1; y < t->H; ++y)
                hm_cells_put(g, x, y, ' ', grass, mix(grass, deep, (float)(y - top) / 4.0f), 0);
            if (h2 & 1) hm_cells_put(g, x, top, 0x2584, grass, HM_KEEP_BG, 0);
            else hm_cells_put(g, x, top, ' ', grass, grass, 0);
            if ((x * 7) % 11 == 3 && top + 2 < t->H) hm_cells_put(g, x, top + 1, 0x00b7, 0xfff2a0, HM_KEEP_BG, 0);
            if ((x * 5) % 13 == 6 && top + 2 < t->H) hm_cells_put(g, x, top + 2, 0x00b7, 0xf7a8c8, HM_KEEP_BG, 0);
        }
        break;
    }
}

static void cloud(tctx *t, int x, int y, uint32_t color, bool big)
{
    if (big) {
        hm_cells_text(t->g, x + 3, y, "\xe2\x96\x84\xe2\x96\x84\xe2\x96\x84", color, HM_KEEP_BG, 0);
        hm_cells_text(t->g, x + 1, y + 1,
                      "\xe2\x96\x84\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x84\xe2\x96\x84",
                      color, HM_KEEP_BG, 0);
        hm_cells_text(t->g, x, y + 2,
                      "\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80",
                      color, HM_KEEP_BG, 0);
    } else {
        hm_cells_text(t->g, x + 1, y, "\xe2\x96\x84\xe2\x96\x88\xe2\x96\x84\xe2\x96\x84", color, HM_KEEP_BG, 0);
        hm_cells_text(t->g, x, y + 1, "\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80", color,
                      HM_KEEP_BG, 0);
    }
}

static void clouds(tctx *t, unsigned style)
{
    unsigned i;
    uint32_t color = style == 2 ? 0x8a7fc0 : style == 1 ? 0xffe8dc : 0xffffff;
    for (i = 0; i < 4; ++i) {
        double speed = 0.6 + 0.25 * (double)i;
        int x = (int)fmod(t->app->time * speed + (double)i * 23.0, (double)(t->W + 10)) - 8;
        int y = 2 + (int)((i * 5u) % (unsigned)(t->H / 2 > 1 ? t->H / 2 : 1));
        cloud(t, x, y, color, (i & 1u) == 0);
    }
}

/* ---- scene -------------------------------------------------------------- */

static void scene_point(const tctx *t, float nx, float ny, int *x, int *y)
{
    float cw = fminf((float)t->sw, (float)t->sh * 2.0f), cx0 = (float)t->sx + ((float)t->sw - cw) * 0.5f;
    *x = (int)(cx0 + nx * cw) + t->ox;
    *y = (int)((float)t->sy + ny * (float)t->sh);
}

static void string_line(tctx *t, int x0, int y0, int x1, int y1)
{
    int dx = x1 - x0, dy = y1 - y0, steps = dy > 0 ? dy : 1, i;
    for (i = 0; i <= steps; ++i) {
        int x = x0 + dx * i / steps, y = y0 + i;
        int nx = x0 + dx * (i + 1) / steps;
        uint32_t ch = nx > x ? 0x2572 : nx < x ? 0x2571 : 0x2502;
        hm_cell *c = hm_cells_at(t->g, x, y);
        if (!c || (c->ch != ' ' && c->ch != 0x2584 && c->ch != 0x00b7)) continue;
        hm_cells_put(t->g, x, y, ch, 0x7a6a5a, HM_KEEP_BG, 0);
    }
}

/* Kilix in the basket, 11 columns wide, 6 rows from the ears down. */
static const char *const cat_face[HM_POSE_COUNT] = {
    " ( o . o ) ",
    " ( O . O;) ",
    " ( ^ v ^ ) ",
    " ( - . - ) ",
};

static void draw_kilix(tctx *t, int x, int y, hm_pose pose, bool mochi)
{
    hm_cells *g = t->g;
    uint32_t fur = mochi ? 0xf1ebe2 : CAT, eye = mochi ? 0x4a7fd0 : 0x2f8a3a, scarf = mochi ? 0xd23a3a : 0x1fb5b0;
    int i;
    if (pose == HM_POSE_UMBRELLA) {
        hm_cells_text(g, x + 2, y - 2, "\xe2\x96\x84\xe2\x96\x84\xe2\x96\x88\xe2\x96\x88\xe2\x96\x88\xe2\x96\x84\xe2\x96\x84",
                      0x1fb5b0, HM_KEEP_BG, 0);
        hm_cells_text(g, x + 1, y - 1, "\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x88\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80\xe2\x96\x80",
                      0xf6c915, HM_KEEP_BG, 0);
        hm_cells_put(g, x + 5, y - 1, 0x2502, 0x6a4a2a, HM_KEEP_BG, 0);
    }
    if (pose == HM_POSE_CHEER) {
        hm_cells_put(g, x, y + 1, '\\', fur, HM_KEEP_BG, HM_ATTR_BOLD);
        hm_cells_put(g, x + 10, y + 1, '/', fur, HM_KEEP_BG, HM_ATTR_BOLD);
    }
    hm_cells_text(g, x + 2, y, "/\\", fur, HM_KEEP_BG, HM_ATTR_BOLD);
    hm_cells_text(g, x + 7, y, "/\\", fur, HM_KEEP_BG, HM_ATTR_BOLD);
    if (mochi) hm_cells_text(g, x + 4, y, "\xe2\x96\x84\xe2\x96\x88\xe2\x96\x84", 0xd23a3a, HM_KEEP_BG, 0);
    else hm_cells_text(g, x + 4, y, "o=o", 0xd9a441, HM_KEEP_BG, HM_ATTR_BOLD);
    hm_cells_text(g, x, y + 1, cat_face[pose], fur, HM_KEEP_BG, HM_ATTR_BOLD);
    for (i = 0; i < 11; ++i) {
        hm_cell *c = hm_cells_at(g, x + i, y + 1);
        if (!c) continue;
        if (c->ch == 'o' || c->ch == 'O' || c->ch == '^' || c->ch == '-') c->fg = eye;
        if (c->ch == '.' || c->ch == 'v') c->fg = 0xe07a8a;
        if (c->ch == ';') c->fg = 0x5aa0e8;
    }
    hm_cells_text(g, x + 3, y + 2, "~~~~~", scarf, HM_KEEP_BG, HM_ATTR_BOLD);
    hm_cells_put(g, x + 2, y + 2, '(', fur, HM_KEEP_BG, HM_ATTR_BOLD);
    hm_cells_put(g, x + 8, y + 2, ')', fur, HM_KEEP_BG, HM_ATTR_BOLD);
    for (i = 0; i < 11; ++i) hm_cells_put(g, x + i, y + 3, 0x2584, 0xe8b56a, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 3, y + 3, 0x2588, fur, 0xe8b56a, 0);
    hm_cells_put(g, x + 7, y + 3, 0x2588, fur, 0xe8b56a, 0);
    for (i = 0; i < 11; ++i) {
        hm_cells_put(g, x + i, y + 4, i % 2 ? 0x2592 : 0x2593, 0xd9964a, 0x8a5a2a, 0);
        if (i > 0 && i < 10) hm_cells_put(g, x + i, y + 5, 0x2580, 0x8a5a2a, HM_KEEP_BG, 0);
    }
}

/* A balloon 4 cells wide and 3 tall, rounded with quadrant blocks. */
static void draw_balloon(tctx *t, int x, int y, uint32_t color, float grow)
{
    hm_cells *g = t->g;
    uint32_t shine = mix(color, 0xffffff, 0.65f), dark = mix(color, 0x000000, 0.25f);
    if (grow < 0.5f) {
        hm_cells_put(g, x + 1, y + 1, 0x2584, color, HM_KEEP_BG, 0);
        hm_cells_put(g, x + 2, y + 1, 0x2584, color, HM_KEEP_BG, 0);
        return;
    }
    hm_cells_put(g, x, y, 0x2597, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 1, y, 0x2588, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 2, y, 0x2588, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 3, y, 0x2596, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x, y + 1, 0x2588, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 1, y + 1, 0x2588, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 2, y + 1, 0x2588, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 3, y + 1, 0x2588, dark, HM_KEEP_BG, 0);
    hm_cells_put(g, x, y + 2, 0x259d, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 1, y + 2, 0x259c, color, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 2, y + 2, 0x259b, dark, HM_KEEP_BG, 0);
    hm_cells_put(g, x + 3, y + 2, 0x2598, dark, HM_KEEP_BG, 0);
    {
        hm_cell *c = hm_cells_at(g, x + 1, y);
        if (c) {
            c->ch = 0x2597;
            c->fg = shine;
            c->bg = color;
        }
    }
}

static void particles(tctx *t, bool screen)
{
    unsigned i;
    for (i = 0; i < HM_PARTICLE_CAP; ++i) {
        const hm_particle *p = &t->app->particles[i];
        int x, y;
        uint32_t ch;
        if (!p->active || p->screen != screen) continue;
        if (screen) {
            x = (int)(p->x * (float)t->W);
            y = (int)(p->y * (float)t->H);
        } else {
            scene_point(t, p->x, p->y, &x, &y);
        }
        switch (p->kind) {
        case HM_PART_CONFETTI: ch = (i % 3u) == 0 ? '*' : (i % 3u) == 1 ? 0x2022 : '+'; break;
        case HM_PART_SHRED: ch = (i % 2u) ? '\'' : ','; break;
        case HM_PART_SPARK: ch = '*'; break;
        default: ch = '+'; break;
        }
        {
            /* confetti falls behind words: never over a letter */
            const hm_cell *under = hm_cells_at(t->g, x, y);
            if (!under || (under->ch > 32u && under->ch < 127u)) continue;
        }
        hm_cells_put(t->g, x, y, ch, p->color, HM_KEEP_BG, HM_ATTR_BOLD);
    }
}

static void draw_scene(tctx *t)
{
    hm_app *app = t->app;
    const hm_round *r = &app->game.round;
    unsigned i, count = r->balloons > HM_MAX_BALLOONS ? HM_MAX_BALLOONS : r->balloons;
    float bxn, byn;
    int kx, ky;
    hm_pose pose = hm_app_pose(app);
    bool mochi = app->game.mode == HM_MODE_DUEL && app->game.setter == 0 && pose != HM_POSE_UMBRELLA;
    hm_basket_position(app, &bxn, &byn);
    scene_point(t, bxn, byn, &kx, &ky);
    kx -= 5;
    ky += 1;
    if (ky + 6 > t->sy + t->sh) ky = t->sy + t->sh - 6;
    for (i = 0; i < count; ++i) {
        float nx, ny;
        int x, y;
        if (app->balloons[i].popped_at >= 0.0 || app->time < app->balloons[i].born_at) continue;
        hm_balloon_position(i, count, app->time, &nx, &ny);
        scene_point(t, nx, ny, &x, &y);
        string_line(t, x - 1, y + 3, x < kx + 5 ? kx : kx + 10, ky + 3);
    }
    for (i = 0; i < count; ++i) {
        float nx, ny, grow;
        int x, y;
        const hm_balloon_fx *fx = &app->balloons[i];
        hm_balloon_position(i, count, app->time, &nx, &ny);
        scene_point(t, nx, ny, &x, &y);
        if (fx->popped_at >= 0.0) {
            if (app->time - fx->popped_at < 0.35) {
                hm_cells_text(t->g, x - 2, y, "\\ | /", GOLD, HM_KEEP_BG, HM_ATTR_BOLD);
                hm_cells_text(t->g, x - 2, y + 1, "- * -", hm_balloon_color(i), HM_KEEP_BG, HM_ATTR_BOLD);
                hm_cells_text(t->g, x - 2, y + 2, "/ | \\", GOLD, HM_KEEP_BG, HM_ATTR_BOLD);
            }
            continue;
        }
        grow = (float)(app->time - fx->born_at) / 0.3f;
        if (grow <= 0.0f) continue;
        draw_balloon(t, x - 2, y, hm_balloon_color(i), grow);
    }
    draw_kilix(t, kx, ky, pose, mochi);
    particles(t, false);
}

/* ---- HUD and panel -------------------------------------------------------- */

static void hud(tctx *t)
{
    hm_app *app = t->app;
    const hm_game *g = &app->game;
    char left[96], right[64];
    hm_cells_fill(t->g, 0, 0, t->W, 1, ' ', CREAM, HUD_BG);
    switch ((hm_mode)g->mode) {
    case HM_MODE_CLIMB: snprintf(left, sizeof(left), " SKY CLIMB  %s  alt %u", hm_band_name(g->band), g->altitude); break;
    case HM_MODE_DAILY: {
        int y, m, d;
        hm_day_date(g->day, &y, &m, &d);
        snprintf(left, sizeof(left), " DAILY WORD  %04d-%02d-%02d", y, m, d);
        break;
    }
    case HM_MODE_DUEL:
        snprintf(left, sizeof(left), " TWO PLAYERS  round %u  Kilix %u  Mochi %u", g->duel_round, g->duel_score[0],
                 g->duel_score[1]);
        break;
    case HM_MODE_DEMO: snprintf(left, sizeof(left), " DEMO  press any key"); break;
    default: snprintf(left, sizeof(left), " CLASSIC  %s  streak %u", hm_category_name(g->category), g->streak); break;
    }
    hm_cells_text(t->g, 0, 0, left, CREAM, HUD_BG, HM_ATTR_BOLD);
    if (g->mode != HM_MODE_DUEL && g->mode != HM_MODE_DEMO) {
        snprintf(right, sizeof(right), "score %u   yarn %u ", g->score, g->yarn);
        hm_cells_text(t->g, t->W - tlen(right), 0, right, GOLD, HUD_BG, HM_ATTR_BOLD);
    }
}

/* Word tiles. Big 5x3 tiles when they fit, then 3x1, then 1x1. */
static void tiles(tctx *t, int x0, int y0, int w, int h)
{
    static const int steps[4] = {6, 4, 3, 2};
    static const int tile_w[4] = {5, 3, 2, 1};
    static const int tile_h[4] = {3, 1, 1, 1};
    static const int line_h[4] = {4, 2, 2, 1};
    hm_app *app = t->app;
    const hm_round *r = &app->game.round;
    int lines_start[12], lines_len[12], nl = 0, i = 0, li, si;
    int n = (int)r->len;
    bool won = r->state == HM_ROUND_WON, high = app->settings.high_contrast != 0;
    for (si = 0; si < 4; ++si) {
        int cols = (w + 1) / steps[si];
        nl = 0;
        i = 0;
        while (i < n && nl < 12) {
            int start = i, end = i, brk = -1;
            while (end < n && end - start < cols) {
                ++end;
                if (end == n || r->word[end] == ' ') brk = end;
            }
            if (end < n && brk > start) end = brk;
            lines_start[nl] = start;
            lines_len[nl] = end - start;
            ++nl;
            i = end;
            while (i < n && r->word[i] == ' ') ++i;
        }
        if (i >= n && nl * line_h[si] - (line_h[si] - tile_h[si]) <= h) break;
        if (si == 3) break;
    }
    {
        int step = steps[si], tw = tile_w[si], th = tile_h[si];
        int total = nl * line_h[si] - (line_h[si] - th), y = y0 + (h - total) / 2;
        if (y < y0) y = y0;
        for (li = 0; li < nl; ++li) {
            int lw = lines_len[li] * step - (step - tw), x = x0 + (w - lw) / 2, k;
            for (k = 0; k < lines_len[li]; ++k) {
                int pos = lines_start[li] + k, tx = x + k * step, mid = tw / 2, rise = 0;
                char ch = r->word[pos];
                double at = app->tile_at[pos];
                bool shown = at >= 0.0 && app->time >= at;
                uint32_t bg, fg, edge;
                if (ch == ' ') continue;
                if (!shown) {
                    bg = high ? 0x3b3553 : 0xeadfc8;
                    fg = high ? 0xb8b0c8 : 0xb3a588;
                } else {
                    bg = 0xffffff;
                    fg = high ? 0x0d4f4c : TEAL_DARK;
                    if (r->state == HM_ROUND_LOST && !(r->guessed & (1u << (ch - 'A')))) fg = RED, bg = 0xffe9e2;
                    else if (r->hinted & (1u << (ch - 'A'))) fg = LILAC, bg = 0xf3ecff;
                    if (won) {
                        bg = 0xfff3c4;
                        if (!app->settings.reduced_motion && th == 3 && fmod(app->time * 2.0 - k * 0.15, 2.0) < 0.25) rise = 1;
                    }
                    if (app->time - at < 0.25) bg = GOLD;
                }
                edge = mix(bg, 0x000000, 0.18f);
                if (th == 3) {
                    int yy = y - rise;
                    hm_cells_fill(t->g, tx, yy + 1, tw, 1, ' ', fg, bg);
                    hm_cells_put(t->g, tx + mid, yy + 1, shown ? (uint32_t)(unsigned char)ch : 0x00b7, fg, bg,
                                 HM_ATTR_BOLD);
                    for (i = 0; i < tw; ++i) hm_cells_put(t->g, tx + i, yy, 0x2584, bg, HM_KEEP_BG, 0);
                    for (i = 0; i < tw; ++i) hm_cells_put(t->g, tx + i, yy + 2, 0x2580, edge, HM_KEEP_BG, 0);
                    if (!shown) {
                        for (i = 1; i < tw - 1; ++i) hm_cells_put(t->g, tx + i, yy + 1, 0x2581, fg, bg, 0);
                    }
                } else {
                    hm_cells_fill(t->g, tx, y, tw, 1, ' ', fg, bg);
                    hm_cells_put(t->g, tx + (tw - 1) / 2 + (tw == 3 ? 0 : 0), y, shown ? (uint32_t)(unsigned char)ch : '_',
                                 fg, bg, HM_ATTR_BOLD);
                }
            }
            y += line_h[si];
        }
    }
}

static void keyboard(tctx *t, int x0, int y0, int w, int h, bool play_states)
{
    hm_app *app = t->app;
    const hm_round *r = &app->game.round;
    unsigned row;
    int index = 0, gap = h >= 5 ? 2 : 1, kw = w >= 44 ? 4 : 3;
    bool high = app->settings.high_contrast != 0;
    for (row = 0; row < HM_KEY_ROWS; ++row) {
        const char *keys = hm_keyboard_row(app, row);
        int n = (int)strlen(keys), i, rw = n * kw - 1, x = x0 + (w - rw) / 2, y = y0 + (int)row * gap;
        for (i = 0; i < n; ++i, ++index) {
            char ch = keys[i];
            uint32_t bit = 1u << (ch - 'A'), fg = INK, bg = 0xece2cd;
            char s[4] = {' ', ch, ' ', 0};
            bool cursor = index == app->key_cursor &&
                          ((play_states && r->state == HM_ROUND_PLAYING && app->screen == HM_SCREEN_PLAY) ||
                           (app->screen == HM_SCREEN_ENTRY && app->entry_cursor));
            if (play_states && (r->guessed & r->letters & bit)) fg = 0xffffff, bg = high ? 0x1f8a4d : GREEN;
            else if (play_states && (r->guessed & ~r->letters & bit)) fg = high ? 0xffd2cc : 0xb0524b, bg = high ? 0x6f6262 : 0xd8ccc4, s[0] = '-', s[2] = '-';
            else if (play_states && (r->swept & bit)) fg = 0x8f8984, bg = 0xbdb6af;
            if (app->time - app->key_at[ch - 'A'] < 0.15) bg = GOLD, fg = INK;
            if (cursor) bg = ORANGE, fg = 0xffffff;
            if (app->hover_kind == HM_HIT_KEY && app->hover_value == ch && !cursor) bg = mix(bg, 0xffffff, 0.5f);
            hm_cells_text(t->g, x + i * kw, y, s, fg, bg, HM_ATTR_BOLD);
            hm_app_add_hit(app, x + i * kw, y, 3, 1, HM_HIT_KEY, ch);
        }
    }
}

static void button(tctx *t, int x, int y, const char *label, bool enabled, bool active, hm_hit_kind kind, int value)
{
    uint32_t bg = !enabled ? 0xd2c9bd : active ? ORANGE : 0xe9dcc2, fg = !enabled ? 0x968e85 : active ? 0xffffff : INK;
    char buf[64];
    snprintf(buf, sizeof(buf), " %s ", label);
    if (t->app->hover_kind == (int)kind && t->app->hover_value == value && enabled) bg = mix(bg, 0xffffff, 0.4f);
    hm_cells_text(t->g, x, y, buf, fg, bg, HM_ATTR_BOLD);
    if (enabled) hm_app_add_hit(t->app, x, y, tlen(buf), 1, kind, value);
}

static void result_card(tctx *t)
{
    hm_app *app = t->app;
    const hm_game *g = &app->game;
    const hm_round *r = &g->round;
    char l1[96], l2[96], head[48];
    int w = t->pw - 4 < 56 ? t->pw - 4 : 56, h = 9, x, y;
    bool won = r->state == HM_ROUND_WON;
    if (g->mode == HM_MODE_DEMO || app->time - app->round_ended_at < 1.0) return;
    if (w < 30) w = t->W - 2 < 40 ? t->W - 2 : 40;
    x = t->px + (t->pw - w) / 2;
    /* over the keyboard, which is done with, so the revealed word stays in view */
    y = t->py + t->ph - h - 1;
    if (y < t->py + 3) y = t->py + (t->ph - h) / 2;
    if (x < 0) x = 0;
    snprintf(head, sizeof(head), "%s", won ? (r->misses == 0 ? "PERFECT!" : "SOLVED!") : "SOFT LANDING");
    if (won) snprintf(l1, sizeof(l1), "+%u points, %u balloon%s left", g->last_points, hm_round_balloons_left(r),
                      hm_round_balloons_left(r) == 1 ? "" : "s");
    else snprintf(l1, sizeof(l1), "The word was %s", r->word);
    switch ((hm_mode)g->mode) {
    case HM_MODE_CLIMB:
        if (g->run_over) snprintf(head, sizeof(head), "CLIMB OVER"),
            snprintf(l2, sizeof(l2), "Altitude %u, score %u%s", g->altitude, g->score, app->new_record ? ", NEW RECORD!" : "");
        else snprintf(l2, sizeof(l2), "Altitude %u, %u balloons carry on", g->altitude, g->climb_balloons);
        break;
    case HM_MODE_DAILY: snprintf(l2, sizeof(l2), "Daily streak %u. See you tomorrow!", app->profile.daily_streak); break;
    case HM_MODE_DUEL: snprintf(l2, sizeof(l2), "Kilix %u - Mochi %u", g->duel_score[0], g->duel_score[1]); break;
    default: snprintf(l2, sizeof(l2), "Streak %u, best %u, score %u", g->streak, g->best_streak, g->score); break;
    }
    hm_cells_box(t->g, x, y, w, h, won ? TEAL : LILAC, CARD, true);
    hm_cells_fill(t->g, x + 1, y + 1, w - 2, 1, ' ', 0xffffff, won ? TEAL : LILAC);
    ctext(t, x + w / 2, y + 1, head, 0xffffff, won ? TEAL : LILAC, HM_ATTR_BOLD);
    ctext(t, x + w / 2, y + 3, l1, INK, CARD, 0);
    ctext(t, x + w / 2, y + 4, l2, INK_SOFT, CARD, 0);
    if (app->result_ready) {
        const char *next = g->mode == HM_MODE_CLIMB && g->run_over ? (app->new_record ? "Enter: sign in" : "Enter: scores")
                         : g->mode == HM_MODE_DAILY ? "Enter: summary" : "Enter: next";
        button(t, x + 3, y + 6, next, true, true, HM_HIT_ACTION, HM_ACT_CONFIRM);
        button(t, x + w - 14, y + 6, "Esc: menu", true, false, HM_HIT_ACTION, HM_ACT_BACK);
    }
}

static void draw_play(tctx *t)
{
    hm_app *app = t->app;
    const hm_game *g = &app->game;
    const hm_round *r = &g->round;
    unsigned style = g->mode == HM_MODE_CLIMB ? (g->band < 3 ? g->band : 2u) : g->mode == HM_MODE_DAILY ? 1u : 0u;
    int y, kb_h, i;
    char line[96];
    if (g->mode == HM_MODE_DEMO) style = (g->played + 2u) % 3u;
    if (app->time - app->shake_at < 0.25 && !app->settings.reduced_motion) t->ox = ((int)(app->time * 40.0) % 2) ? 1 : -1;
    sky_for(t, style);
    clouds(t, style);
    draw_scene(t);
    t->ox = 0;
    hud(t);
    hm_cells_box(t->g, t->px, t->py, t->pw, t->ph, 0xd8c8a8, CARD, true);
    y = t->py + 1;
    snprintf(line, sizeof(line), " %s ", r->category >= 0 ? hm_category_name(r->category)
                                         : g->mode == HM_MODE_DUEL ? (g->setter == 0 ? "Kilix's word" : "Mochi's word") : "Mixed");
    {
        int tag = hm_cells_text(t->g, t->px + 2, y, line, 0xffffff, TEAL, HM_ATTR_BOLD);
        snprintf(line, sizeof(line), "%s, %u balloons", hm_difficulty_name((hm_difficulty)r->difficulty), r->balloons);
        hm_cells_text(t->g, t->px + 2 + tag + 2, y, line, INK_SOFT, CARD, 0);
    }
    kb_h = t->ph >= 18 ? 5 : 3;
    {
        int tiles_h = t->ph - kb_h - 7;
        tiles(t, t->px + 2, y + 2, t->pw - 4, tiles_h);
        y += 2 + tiles_h;
    }
    hm_cells_text(t->g, t->px + 3, y, "Missed:", INK_SOFT, CARD, 0);
    for (i = 0; i < r->misses; ++i) {
        char s[2] = {r->miss_order[i], 0};
        hm_cells_text(t->g, t->px + 11 + i * 2, y, s, RED, CARD, HM_ATTR_BOLD);
    }
    if (r->misses == 0) hm_cells_text(t->g, t->px + 11, y, "none yet", 0xa79fb5, CARD, 0);
    {
        unsigned left = hm_round_balloons_left(r);
        snprintf(line, sizeof(line), "%u balloon%s left", left, left == 1 ? "" : "s");
        hm_cells_text(t->g, t->px + t->pw - 3 - tlen(line), y, line, left <= 2 ? RED : TEAL_DARK, CARD, HM_ATTR_BOLD);
    }
    y += 2;
    keyboard(t, t->px + 1, y, t->pw - 2, kb_h, true);
    y += kb_h;
    if (g->mode == HM_MODE_DUEL) {
        ctext(t, t->px + t->pw / 2, y, "No hints in two-player games", INK_SOFT, CARD, 0);
    } else if (g->mode != HM_MODE_DEMO) {
        bool ok = hm_game_hints_allowed(g) && g->yarn > 0 && app->screen == HM_SCREEN_PLAY;
        button(t, t->px + 3, y, "1 Reveal", ok, false, HM_HIT_ACTION, HM_ACT_HINT_REVEAL);
        button(t, t->px + 15, y, "2 Sweep", ok, false, HM_HIT_ACTION, HM_ACT_HINT_SWEEP);
        snprintf(line, sizeof(line), "yarn x%u", g->yarn);
        hm_cells_text(t->g, t->px + t->pw - 3 - tlen(line), y, line, TEAL_DARK, CARD, HM_ATTR_BOLD);
    }
    particles(t, true);
    if (app->popup.active && app->time - app->popup.at < 1.4) {
        int py = t->py + t->ph / 3 - (int)((app->time - app->popup.at) * 3.0);
        ctext(t, t->px + t->pw / 2, py, app->popup.text, GOLD, HM_KEEP_BG, HM_ATTR_BOLD);
    }
    if (app->screen == HM_SCREEN_DEMO)
        ctext(t, t->W / 2, t->H - 1, "  DEMO - press any key  ", GOLD, HUD_BG, HM_ATTR_BOLD);
    else
        hm_cells_text(t->g, 1, t->H - 1, "A-Z guess  arrows+Enter  1/2 hints  Esc pause  ? help", 0x3a3450, HM_KEEP_BG, 0);
    if (app->screen == HM_SCREEN_PLAY && r->state != HM_ROUND_PLAYING) result_card(t);
}

/* ---- title ---------------------------------------------------------------- */

/* Big letters from the display font's 5x7 grid, two pixel rows per cell. */
static const uint8_t big_k[7] = {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
static const uint8_t big_i[7] = {0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e};
static const uint8_t big_l[7] = {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f};
static const uint8_t big_x[7] = {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11};

/* Draws a 5x7 bitmap word with half blocks: px columns per pixel, two
 * pixel rows per cell. */
static void big_word(tctx *t, int x, int y, int px, uint32_t color)
{
    const uint8_t *letters[5] = {big_k, big_i, big_l, big_i, big_x};
    int l, gx, gy, k;
    for (l = 0; l < 5; ++l)
        for (gy = 0; gy < 8; gy += 2)
            for (gx = 0; gx < 5; ++gx) {
                bool top = gy < 7 && ((letters[l][gy] >> (4 - gx)) & 1u);
                bool bot = gy + 1 < 7 && ((letters[l][gy + 1] >> (4 - gx)) & 1u);
                uint32_t ch = top && bot ? 0x2588 : top ? 0x2580 : bot ? 0x2584 : 0;
                if (!ch) continue;
                for (k = 0; k < px; ++k) hm_cells_put(t->g, x + (l * 6 + gx) * px + k, y + gy / 2, ch, color, HM_KEEP_BG, 0);
            }
}

static void draw_title(tctx *t)
{
    hm_app *app = t->app;
    int i, mw = 34, mx, my, bx = t->W / 2;
    sky_for(t, 0);
    clouds(t, 0);
    for (i = 0; i < 6; ++i) {
        double speed = 1.2 + 0.4 * (double)(i % 3);
        int x = (int)((double)t->W * fmod((double)i * 0.618 + 0.05, 1.0));
        int y = t->H - 1 - (int)fmod(app->time * speed + (double)i * 7.0, (double)(t->H + 4));
        draw_balloon(t, x, y, hm_balloon_color((unsigned)i), 1.0f);
        string_line(t, x + 1, y + 2, x + 1, y + 3);
    }
    my = 2;
    {
        int px = t->W >= 72 ? 2 : 1, ww = 29 * px;
        big_word(t, bx - ww / 2 + 1, my, px, 0x9a4a12);
        big_word(t, bx - ww / 2, my, px, ORANGE);
    }
    ctext(t, bx, my + 5, "H  A  N  G  M  A  N", TEAL_DARK, HM_KEEP_BG, HM_ATTR_BOLD);
    ctext(t, bx, my + 6, "a balloon word game", 0x2a4a6a, HM_KEEP_BG, 0);
    my += 8;
    if (my + HM_TITLE_COUNT + 4 > t->H) my = t->H - HM_TITLE_COUNT - 4;
    mx = bx - mw / 2;
    hm_cells_box(t->g, mx, my, mw, HM_TITLE_COUNT + 2, 0xd8c8a8, CARD, true);
    for (i = 0; i < HM_TITLE_COUNT; ++i) {
        bool sel = i == app->title_row;
        char lab[48];
        snprintf(lab, sizeof(lab), "%s", hm_title_label((hm_title_item)i));
        upper(lab);
        if (sel) hm_cells_fill(t->g, mx + 1, my + 1 + i, mw - 2, 1, ' ', 0xffffff, ORANGE);
        hm_cells_text(t->g, mx + 4, my + 1 + i, lab, sel ? 0xffffff : INK, sel ? ORANGE : CARD, HM_ATTR_BOLD);
        if (sel) hm_cells_put(t->g, mx + 2, my + 1 + i, 0x2022, 0xffffff, ORANGE, 0);
        if (i == HM_TITLE_DAILY) {
            bool done = hm_profile_daily_done(&app->profile, app->today);
            hm_cells_text(t->g, mx + mw - 8, my + 1 + i, done ? " DONE " : " NEW ", 0xffffff, done ? GREEN : RED, HM_ATTR_BOLD);
        }
        hm_app_add_hit(app, mx + 1, my + 1 + i, mw - 2, 1, HM_HIT_ROW, i);
    }
    ctext(t, bx, my + HM_TITLE_COUNT + 2, hm_title_blurb((hm_title_item)app->title_row), INK, HM_KEEP_BG, 0);
    ctext(t, bx, t->H - 1, "Up/Down choose  Enter select  ? help  Esc quit", 0x2a3040, HM_KEEP_BG, 0);
}

/* ---- menu screens --------------------------------------------------------- */

static void frame(tctx *t, const char *title, int *x, int *y, int *w, int *h)
{
    sky_for(t, 0);
    clouds(t, 0);
    *w = t->W - 4 < 96 ? t->W - 4 : 96;
    *h = t->H - 4;
    *x = (t->W - *w) / 2;
    *y = 2;
    ctext(t, t->W / 2, 0, title, 0xffffff, HUD_BG, HM_ATTR_BOLD);
    hm_cells_box(t->g, *x, *y, *w, *h, 0xd8c8a8, CARD, true);
}

static void footer(tctx *t, const char *s)
{
    ctext(t, t->W / 2, t->H - 1, s, 0x2a3040, HM_KEEP_BG, 0);
}

static void draw_setup(tctx *t)
{
    hm_app *app = t->app;
    int x, y, w, h, count = (int)hm_category_count() + 1, rows = (count + 1) / 2, i, colw;
    char buf[96];
    frame(t, "  CLASSIC: CHOOSE A WORD PACK  ", &x, &y, &w, &h);
    colw = (w - 6) / 2;
    if (rows > h - 6) rows = h - 6;
    rows = (count + 1) / 2;
    for (i = 0; i < count; ++i) {
        int col = i / rows, row = i % rows, cat = i - 1, cx = x + 2 + col * (colw + 2), cy = y + 1 + row;
        bool sel = cat == app->setup_category, focus = sel && !app->setup_on_difficulty;
        uint32_t bg = sel ? (focus ? ORANGE : 0xf7c58e) : CARD;
        if (cy >= y + h - 4) break;
        snprintf(buf, sizeof(buf), " %-20.20s %3u ", hm_category_name(cat),
                 hm_words_matching(cat, (hm_difficulty)app->setup_difficulty));
        hm_cells_fill(t->g, cx, cy, colw, 1, ' ', INK, bg);
        hm_cells_put(t->g, cx, cy, 0x2022, cat >= 0 ? hm_balloon_color((unsigned)cat) : TEAL, bg, 0);
        hm_cells_text(t->g, cx + 1, cy, buf, focus ? 0xffffff : INK, bg, focus ? HM_ATTR_BOLD : 0);
        hm_app_add_hit(app, cx, cy, colw, 1, HM_HIT_CATEGORY, i);
    }
    {
        int dy = y + h - 3, dx = x + 3;
        hm_cells_text(t->g, dx, dy - 1, hm_category_blurb(app->setup_category), INK_SOFT, CARD, 0);
        for (i = 0; i < HM_DIFF_COUNT; ++i) {
            snprintf(buf, sizeof(buf), "%s (%u)", hm_difficulty_name((hm_difficulty)i), hm_balloons_for((hm_difficulty)i));
            button(t, dx, dy, buf, true, i == app->setup_difficulty, HM_HIT_DIFFICULTY, i);
            if (i == app->setup_difficulty && app->setup_on_difficulty) {
                hm_cells_put(t->g, dx - 1, dy, '>', TEAL, CARD, HM_ATTR_BOLD);
            }
            dx += tlen(buf) + 4;
        }
        /* only when it fits beside the difficulties; the footer says it too */
        if (dx - 2 < x + w - 17) button(t, x + w - 17, dy, "Enter: start", true, true, HM_HIT_ACTION, HM_ACT_CONFIRM);
    }
    footer(t, "Arrows choose  Enter start  Esc back");
}

static void draw_entry(tctx *t)
{
    hm_app *app = t->app;
    const hm_game *g = &app->game;
    int x, y, w, h;
    unsigned i;
    char buf[128], shown[HM_MAX_WORD + 1];
    const char *setter = g->setter == 0 ? "Kilix" : "Mochi", *guesser = g->setter == 0 ? "Mochi" : "Kilix";
    frame(t, "  TWO PLAYERS  ", &x, &y, &w, &h);
    snprintf(buf, sizeof(buf), "%s, type a secret word or phrase for %s.", setter, guesser);
    hm_cells_text(t->g, x + 3, y + 2, buf, INK, CARD, HM_ATTR_BOLD);
    snprintf(buf, sizeof(buf), "%s, no peeking!   Round %u   Kilix %u - Mochi %u", guesser, g->duel_round + 1u,
             g->duel_score[0], g->duel_score[1]);
    hm_cells_text(t->g, x + 3, y + 3, buf, INK_SOFT, CARD, 0);
    for (i = 0; i < app->entry_len; ++i) shown[i] = app->entry_visible || app->entry[i] == ' ' ? app->entry[i] : '*';
    shown[i] = '\0';
    hm_cells_box(t->g, x + 3, y + 5, w - 6, 3, app->entry_error[0] && app->time - app->entry_error_at < 2.5 ? RED : TEAL,
                 0xffffff, true);
    hm_cells_text(t->g, x + 5, y + 6, shown, TEAL_DARK, 0xffffff, HM_ATTR_BOLD);
    if (fmod(app->time, 1.0) < 0.6) hm_cells_put(t->g, x + 5 + (int)app->entry_len, y + 6, 0x258c, ORANGE, 0xffffff, 0);
    if (app->entry_error[0] && app->time - app->entry_error_at < 2.5)
        hm_cells_text(t->g, x + 4, y + 8, app->entry_error, RED, CARD, 0);
    else
        hm_cells_text(t->g, x + 4, y + 8, app->entry_visible ? "Tab hides the word" : "Tab shows the word", INK_SOFT, CARD, 0);
    keyboard(t, x + 2, y + 10, w - 4, h - 14 >= 5 ? 5 : 3, false);
    button(t, x + 3, y + h - 2, "Bksp: erase", true, false, HM_HIT_ACTION, HM_ACT_ERASE);
    button(t, x + 18, y + h - 2, "Tab: show/hide", true, false, HM_HIT_ACTION, HM_ACT_TOGGLE);
    button(t, x + w - 16, y + h - 2, "Enter: done", true, true, HM_HIT_ACTION, HM_ACT_CONFIRM);
    footer(t, "Letters and spaces only  Enter done  Esc menu");
}

static void draw_stats(tctx *t)
{
    hm_app *app = t->app;
    const hm_profile *p = &app->profile;
    int x, y, w, h, row, maxbar;
    unsigned i, played = 0, won = 0, maxd = 1;
    char buf[128];
    static const char *const names[HM_STATS_MODES] = {"Classic", "Sky Climb", "Daily", "Two Players"};
    frame(t, "  STATISTICS  ", &x, &y, &w, &h);
    for (i = 0; i < HM_STATS_MODES; ++i) played += p->modes[i].played, won += p->modes[i].won;
    snprintf(buf, sizeof(buf), "Played %u   Won %u%%   Streak %u   Best %u   Daily streak %u   Best altitude %u", played,
             played ? won * 100u / played : 0u, p->modes[0].streak, p->modes[0].best_streak, p->daily_streak,
             p->climb_best_altitude);
    if (tlen(buf) > w - 6) {
        /* narrow: two lines, and everything below moves down one */
        snprintf(buf, sizeof(buf), "Played %u  Won %u%%  Streak %u  Best %u", played, played ? won * 100u / played : 0u,
                 p->modes[0].streak, p->modes[0].best_streak);
        hm_cells_text(t->g, x + 3, y + 1, buf, TEAL_DARK, CARD, HM_ATTR_BOLD);
        snprintf(buf, sizeof(buf), "Daily streak %u  Best altitude %u", p->daily_streak, p->climb_best_altitude);
        ++y, --h;
    }
    hm_cells_text(t->g, x + 3, y + 1, buf, TEAL_DARK, CARD, HM_ATTR_BOLD);
    hm_cells_text(t->g, x + 3, y + 3, "Misses per solved word", INK, CARD, HM_ATTR_BOLD);
    for (i = 0; i <= HM_MAX_BALLOONS; ++i)
        if (p->distribution[i] > maxd) maxd = p->distribution[i];
    maxbar = w / 2 - 10;
    for (i = 0, row = y + 4; i < HM_MAX_BALLOONS && row < y + h - 1; ++i, ++row) {
        int len = (int)((unsigned)maxbar * p->distribution[i] / maxd), k;
        snprintf(buf, sizeof(buf), "%u", i);
        hm_cells_text(t->g, x + 3, row, buf, INK, CARD, 0);
        for (k = 0; k < (len < 1 ? 1 : len); ++k)
            hm_cells_put(t->g, x + 5 + k, row, 0x2588, p->distribution[i] ? hm_balloon_color(i) : 0xd9d0c2, CARD, 0);
        snprintf(buf, sizeof(buf), " %u", p->distribution[i]);
        hm_cells_text(t->g, x + 6 + (len < 1 ? 1 : len), row, buf, INK_SOFT, CARD, 0);
    }
    {
        int col = x + w / 2 + 2, room = x + w - 2 - col;
        bool narrow = room < 30;
        for (i = 0, row = y + 4; i < HM_STATS_MODES; ++i, ++row) {
            if (narrow) snprintf(buf, sizeof(buf), "%-11s %u/%u won", names[i], p->modes[i].won, p->modes[i].played);
            else snprintf(buf, sizeof(buf), "%-12s %4u played %4u won", names[i], p->modes[i].played, p->modes[i].won);
            hm_cells_text(t->g, col, row, buf, INK, CARD, 0);
        }
        snprintf(buf, sizeof(buf), "Letter accuracy %u%%", p->letters_guessed ? p->letters_hit * 100u / p->letters_guessed : 0u);
        if (narrow) {
            hm_cells_text(t->g, col, row + 1, buf, INK, CARD, 0);
            snprintf(buf, sizeof(buf), "Hints %u   Yarn %u", p->hints_used, p->yarn);
            hm_cells_text(t->g, col, row + 2, buf, INK, CARD, 0);
        } else {
            size_t n = strlen(buf);
            snprintf(buf + n, sizeof(buf) - n, "   Hints %u   Yarn %u", p->hints_used, p->yarn);
            hm_cells_text(t->g, col, row + 1, buf, INK, CARD, 0);
        }
    }
    footer(t, "Enter or Esc to return");
}

static void draw_scores(tctx *t)
{
    hm_app *app = t->app;
    int x, y, w, h;
    unsigned i;
    char buf[96];
    frame(t, "  SKY CLIMB HIGH SCORES  ", &x, &y, &w, &h);
    /* centre the 41-column table in the card */
    if (w > 45) x += (w - 45) / 2;
    hm_cells_text(t->g, x + 6, y + 1, "RANK  NAME       SCORE   ALTITUDE", INK_SOFT, CARD, HM_ATTR_BOLD);
    for (i = 0; i < HM_SCORE_ROWS && y + 3 + (int)i < y + h - 1; ++i) {
        const hm_score_row *r = &app->profile.scores[i];
        bool mine = (int)i == app->record_rank;
        uint32_t bg = mine ? GOLD : CARD;
        snprintf(buf, sizeof(buf), " %2u.   %-4s  %9u   %5u    ", i + 1u, r->name, r->score, r->altitude);
        hm_cells_put(t->g, x + 4, y + 3 + (int)i, 0x2022, hm_balloon_color(i), CARD, 0);
        hm_cells_text(t->g, x + 5, y + 3 + (int)i, buf, INK, bg, mine ? HM_ATTR_BOLD : 0);
    }
    footer(t, "Enter or Esc to return");
}

static void draw_initials(tctx *t)
{
    hm_app *app = t->app;
    int x, y, w, h, i;
    char buf[96];
    frame(t, "  NEW HIGH SCORE!  ", &x, &y, &w, &h);
    particles(t, true);
    snprintf(buf, sizeof(buf), "Score %u, altitude %u, rank %d", app->game.score, app->game.altitude, app->record_rank + 1);
    ctext(t, t->W / 2, y + 2, buf, INK, CARD, HM_ATTR_BOLD);
    ctext(t, t->W / 2, y + 3, "Type your initials, then press Enter", INK_SOFT, CARD, 0);
    for (i = 0; i < 3; ++i) {
        char s[4] = {' ', app->initials[i], ' ', 0};
        bool cur = i == (int)app->initials_pos;
        hm_cells_text(t->g, t->W / 2 - 6 + i * 4, y + 5, s, cur ? 0xffffff : TEAL_DARK, cur ? ORANGE : 0xffffff, HM_ATTR_BOLD);
    }
    keyboard(t, x + 2, y + 8, w - 4, h - 10 >= 5 ? 5 : 3, false);
    footer(t, "Letters type  Up/Down change  Left/Right move  Enter done");
}

static void draw_daily_done(tctx *t)
{
    hm_app *app = t->app;
    const hm_profile *p = &app->profile;
    int x, y, w, h, left = 86400 - app->seconds_into_day;
    unsigned i;
    char buf[160];
    frame(t, "  DAILY WORD  ", &x, &y, &w, &h);
    if (hm_profile_daily_done(p, app->today)) {
        ctext(t, t->W / 2, y + 2, p->daily_last_won ? "SOLVED TODAY!" : "NOT TODAY...", p->daily_last_won ? GREEN : LILAC,
              CARD, HM_ATTR_BOLD);
        ctext(t, t->W / 2, y + 4, p->daily_last_word, TEAL_DARK, CARD, HM_ATTR_BOLD);
        for (i = 0; i < p->daily_last_balloons; ++i) {
            bool kept = p->daily_last_won && i < (unsigned)(p->daily_last_balloons - p->daily_last_misses);
            hm_cells_put(t->g, t->W / 2 - (int)p->daily_last_balloons + (int)i * 2, y + 6, kept ? 0x2022 : 0x00b7,
                         kept ? hm_balloon_color(i) : 0xb0a69c, CARD, HM_ATTR_BOLD);
        }
        hm_profile_daily_summary(p, buf, sizeof(buf));
        ctext(t, t->W / 2, y + 8, buf, INK, CARD, 0);
    } else {
        ctext(t, t->W / 2, y + 3, "Today's word is waiting!", ORANGE, CARD, HM_ATTR_BOLD);
    }
    snprintf(buf, sizeof(buf), "Daily streak %u   Best %u   Played %u   Won %u", p->daily_streak, p->daily_best,
             p->daily_played, p->daily_won);
    ctext(t, t->W / 2, y + 10, buf, INK, CARD, 0);
    if (left < 0) left = 0;
    snprintf(buf, sizeof(buf), "Next word in %02d:%02d:%02d", left / 3600, (left / 60) % 60, left % 60);
    ctext(t, t->W / 2, y + 12, buf, TEAL, CARD, HM_ATTR_BOLD);
    footer(t, "Enter or Esc to return");
}

/* ---- overlays ------------------------------------------------------------- */

static void shade(tctx *t)
{
    int i, n = t->W * t->H;
    for (i = 0; i < n; ++i) {
        t->g->cell[i].fg = mix(t->g->cell[i].fg, 0x101018, 0.55f);
        t->g->cell[i].bg = mix(t->g->cell[i].bg, 0x101018, 0.55f);
    }
}

static void overlay_box(tctx *t, int w, int h, const char *title, int *x, int *y)
{
    if (w > t->W - 2) w = t->W - 2;
    if (h > t->H - 2) h = t->H - 2;
    *x = (t->W - w) / 2;
    *y = (t->H - h) / 2;
    hm_cells_box(t->g, *x, *y, w, h, TEAL, CARD, true);
    hm_cells_fill(t->g, *x + 1, *y + 1, w - 2, 1, ' ', 0xffffff, TEAL);
    ctext(t, *x + w / 2, *y + 1, title, 0xffffff, TEAL, HM_ATTR_BOLD);
}

static void overlay_rows(tctx *t, int x, int y, int w, int count, int sel, const char *(*label)(int))
{
    int i;
    for (i = 0; i < count; ++i) {
        char lab[48];
        snprintf(lab, sizeof(lab), "%s", label(i));
        upper(lab);
        if (i == sel) hm_cells_fill(t->g, x + 2, y + i, w - 4, 1, ' ', 0xffffff, ORANGE);
        ctext(t, x + w / 2, y + i, lab, i == sel ? 0xffffff : INK, i == sel ? ORANGE : CARD, HM_ATTR_BOLD);
        hm_app_add_hit(t->app, x + 2, y + i, w - 4, 1, HM_HIT_ROW, i);
    }
}

static const char *quit_label(int i)
{
    return i == 0 ? "Quit" : "Keep playing";
}

static void draw_help(tctx *t)
{
    hm_app *app = t->app;
    static const char *const titles[HM_HELP_PAGES] = {"HOW TO PLAY", "GAME MODES", "HINTS AND SCORING", "CONTROLS"};
    char title[64], line[160];
    int x, y, w = t->W - 4 < 84 ? t->W - 4 : 84, h = t->H - 2 < 26 ? t->H - 2 : 26, row;
    const char *p = hm_help_page_text(app->help_page);
    snprintf(title, sizeof(title), "%s  %d/%d", titles[app->help_page], app->help_page + 1, HM_HELP_PAGES);
    overlay_box(t, w, h, title, &x, &y);
    w = t->W - 2 < w ? t->W - 2 : w;
    {
        /* wrap the page, then show the rows that fit; Up/Down scroll the rest */
        int visible = h - 6, lines = 0, k, max = w - 8;
        const char *starts[160];
        int lens[160];
        if (visible < 1) visible = 1;
        if (max > (int)sizeof(line) - 1) max = (int)sizeof(line) - 1;
        while (*p && lines < 160) {
            int n = 0, brk = -1;
            while (p[n] && p[n] != '\n' && n < max) {
                if (p[n] == ' ') brk = n;
                ++n;
            }
            if (p[n] && p[n] != '\n' && brk > 0) n = brk;
            starts[lines] = p;
            lens[lines++] = n;
            p += n;
            while (*p == ' ') ++p;
            if (*p == '\n') ++p;
        }
        app->help_scroll_max = lines > visible ? lines - visible : 0;
        if (app->help_scroll > app->help_scroll_max) app->help_scroll = app->help_scroll_max;
        if (app->help_scroll < 0) app->help_scroll = 0;
        for (k = 0, row = y + 3; k < visible && app->help_scroll + k < lines; ++k, ++row) {
            memcpy(line, starts[app->help_scroll + k], (size_t)lens[app->help_scroll + k]);
            line[lens[app->help_scroll + k]] = '\0';
            hm_cells_text(t->g, x + 3, row, line, INK, CARD, 0);
        }
        if (app->help_scroll_max > 0) {
            int thumb = visible * visible / lines, top;
            if (thumb < 1) thumb = 1;
            top = (visible - thumb) * app->help_scroll / app->help_scroll_max;
            for (k = 0; k < visible; ++k)
                hm_cells_put(t->g, x + w - 4, y + 3 + k, k >= top && k < top + thumb ? 0x2588 : 0x2502,
                             k >= top && k < top + thumb ? TEAL : 0xd8c8a8, CARD, 0);
        }
    }
    button(t, x + 2, y + h - 2, "< Left", app->help_page > 0, false, HM_HIT_ACTION, HM_ACT_LEFT);
    button(t, x + w / 2 - 6, y + h - 2, "Esc: close", true, false, HM_HIT_ACTION, HM_ACT_BACK);
    button(t, x + w - 12, y + h - 2, "Right >", app->help_page < HM_HELP_PAGES - 1, true, HM_HIT_ACTION, HM_ACT_RIGHT);
}

static void draw_settings(tctx *t)
{
    hm_app *app = t->app;
    int x, y, w = 64, h = HM_SET_COUNT + 6, i;
    char v[64];
    overlay_box(t, w, h, "SETTINGS", &x, &y);
    if (w > t->W - 2) w = t->W - 2;
    for (i = 0; i < HM_SET_COUNT; ++i) {
        bool sel = i == app->settings_row;
        int ry = y + 3 + i;
        uint32_t bg = sel ? 0xffe7c2 : CARD;
        hm_cells_fill(t->g, x + 2, ry, w - 4, 1, ' ', INK, bg);
        if (i == HM_SET_BACK) {
            ctext(t, x + w / 2, ry, "BACK", sel ? ORANGE : INK, bg, HM_ATTR_BOLD);
            hm_app_add_hit(app, x + 2, ry, w - 4, 1, HM_HIT_ROW, i);
            break;
        }
        hm_cells_text(t->g, x + 4, ry, hm_setting_label((hm_setting_row)i), INK, bg, 0);
        hm_setting_value(app, (hm_setting_row)i, v, sizeof(v));
        if (i <= HM_SET_SFX) {
            int vol = i == HM_SET_MASTER ? app->settings.master : i == HM_SET_MUSIC ? app->settings.music : app->settings.sfx, k;
            /* half-height bars, so stacked sliders stay apart */
            for (k = 0; k < 10; ++k) hm_cells_put(t->g, x + 24 + k, ry, 0x2584, k < vol ? TEAL : 0xd6ccbd, bg, 0);
            hm_cells_text(t->g, x + 36, ry, v, INK, bg, 0);
        } else {
            hm_cells_text(t->g, x + 24, ry, v, sel ? ORANGE : TEAL_DARK, bg, HM_ATTR_BOLD);
        }
        if (sel) hm_cells_text(t->g, x + 2, ry, "<", ORANGE, bg, HM_ATTR_BOLD), hm_cells_text(t->g, x + w - 3, ry, ">", ORANGE, bg, HM_ATTR_BOLD);
        hm_app_add_hit(app, x + 2, ry, 20, 1, HM_HIT_ADJUST, i * 2);
        hm_app_add_hit(app, x + 22, ry, w - 24, 1, HM_HIT_ADJUST, i * 2 + 1);
    }
    ctext(t, x + w / 2, y + h - 2, "Up/Down choose  Left/Right change  Esc back", INK_SOFT, CARD, 0);
}

static void draw_overlay(tctx *t)
{
    hm_app *app = t->app;
    int x, y;
    shade(t);
    hm_app_clear_hits(app);
    switch (app->overlay) {
    case HM_OVERLAY_PAUSE:
        overlay_box(t, 32, HM_PAUSE_ROWS + 5, "PAUSED", &x, &y);
        overlay_rows(t, x, y + 3, t->W - 2 < 32 ? t->W - 2 : 32, HM_PAUSE_ROWS, app->pause_row, hm_pause_label);
        break;
    case HM_OVERLAY_HELP: draw_help(t); break;
    case HM_OVERLAY_SETTINGS: draw_settings(t); break;
    case HM_OVERLAY_CONFIRM_QUIT:
        overlay_box(t, 34, 8, "LEAVE THE SKY?", &x, &y);
        ctext(t, t->W / 2, y + 3, "Your progress is saved.", INK_SOFT, CARD, 0);
        overlay_rows(t, x, y + 5, t->W - 2 < 34 ? t->W - 2 : 34, 2, app->menu_row, quit_label);
        break;
    default: break;
    }
}

static void draw_toast(tctx *t)
{
    hm_app *app = t->app;
    char buf[80];
    double age = app->time - app->toast_at;
    if (!app->toast[0] || age > 2.6 || age < 0.0) return;
    snprintf(buf, sizeof(buf), "  %s  ", app->toast);
    if (hm_app_showing_play(app) && !t->narrow) ctext(t, t->px + t->pw / 2, t->py, buf, GOLD, HUD_BG, HM_ATTR_BOLD);
    else ctext(t, t->W / 2, 1, buf, GOLD, HUD_BG, HM_ATTR_BOLD);
}

void hm_tui_render(hm_app *app, hm_cells *g)
{
    tctx t;
    memset(&t, 0, sizeof(t));
    t.app = app;
    t.g = g;
    t.W = g->cols;
    t.H = g->rows;
    hm_app_clear_hits(app);
    hm_cells_clear(g, INK, 0x6fb6ef);
    if (t.W < 40 || t.H < 14) {
        hm_cells_clear(g, 0xffffff, HUD_BG);
        hm_cells_text(g, 1, t.H / 2 - 1, "Kilix Hangman", GOLD, HUD_BG, HM_ATTR_BOLD);
        hm_cells_text(g, 1, t.H / 2, "Please make the window", 0xffffff, HUD_BG, 0);
        hm_cells_text(g, 1, t.H / 2 + 1, "at least 60 x 20.", 0xffffff, HUD_BG, 0);
        return;
    }
    t.narrow = t.W < 80 || t.W < t.H * 2;
    if (t.narrow) {
        t.sx = 0;
        t.sy = 1;
        t.sw = t.W;
        t.sh = t.H * 38 / 100;
        if (t.sh < 9) t.sh = 9;
        t.px = 0;
        t.py = t.sy + t.sh;
        t.pw = t.W;
        t.ph = t.H - t.py - 1;
    } else {
        t.sx = 0;
        t.sy = 1;
        t.sw = t.W * 36 / 100;
        t.sh = t.H - 2;
        t.px = t.sw + 1;
        t.py = 2;
        t.pw = t.W - t.px - 1;
        t.ph = t.H - 3;
    }
    switch (app->screen) {
    case HM_SCREEN_TITLE: draw_title(&t); break;
    case HM_SCREEN_SETUP: draw_setup(&t); break;
    case HM_SCREEN_ENTRY: draw_entry(&t); break;
    case HM_SCREEN_STATS: draw_stats(&t); break;
    case HM_SCREEN_SCORES: draw_scores(&t); break;
    case HM_SCREEN_INITIALS: draw_initials(&t); break;
    case HM_SCREEN_DAILY_DONE: draw_daily_done(&t); break;
    default: draw_play(&t); break;
    }
    if (app->overlay != HM_OVERLAY_NONE) draw_overlay(&t);
    draw_toast(&t);
}
