/* Graphics edition renderer: every screen of the app drawn with
 * soft-raster primitives, the painted art and the rounded display font. */
#include "hm_fastdraw.h"
#include "hm_font.h"
#include "hm_render.h"
#include "hm_text.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define F(x) ((float)(x))

/* palette */
#define INK 0x2b2340u
#define INK_SOFT 0x5c5470u
#define CREAM 0xfff8ecu
#define CARD 0xfffaf1u
#define TEAL 0x1f9e9au
#define TEAL_DARK 0x146f6cu
#define ORANGE 0xf28c28u
#define GOLD 0xffc83du
#define RED 0xe0574fu
#define GREEN 0x43b06au
#define LILAC 0x8a6fd1u
#define SHADOW 0x1a1530u
#define WHITE 0xffffffu

typedef struct layout {
    int W, H;
    float u;
    bool portrait;
    float hud_h;
    float sx, sy, sw, sh;    /* scene panel */
    float cx0, cw;           /* balloon cluster box (x) */
    float px, py, pw, ph;    /* word panel */
    float ts;                /* body text scale (1 = 8x16 px) */
} layout;

typedef struct ctx {
    hm_renderer *r;
    hm_app *app;
    sr_canvas *c;
    layout L;
    float ox, oy;            /* scene shake offset */
    float tiles_bottom;      /* lowest edge of the word tiles */
} ctx;

/* ---- primitives -------------------------------------------------------- */

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static float ease_out(float t)
{
    t = clampf(t, 0.0f, 1.0f);
    return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

static float ease_back(float t)
{
    const float c1 = 1.70158f, c3 = c1 + 1.0f;
    t = clampf(t, 0.0f, 1.0f);
    return 1.0f + c3 * (t - 1.0f) * (t - 1.0f) * (t - 1.0f) + c1 * (t - 1.0f) * (t - 1.0f);
}

static void panel(sr_canvas *c, float x, float y, float w, float h, float r, uint32_t color, float alpha,
                  float shadow)
{
    if (shadow > 0.0f) {
        /* only the strip below the panel shows, so only that is drawn */
        int cx0 = c->clip_x0, cy0 = c->clip_y0, cx1 = c->clip_x1, cy1 = c->clip_y1;
        int band = (int)(y + h - r - 1.0f);
        sr_canvas_set_clip(c, cx0, band > cy0 ? band : cy0, cx1 - cx0, cy1 - (band > cy0 ? band : cy0));
        hm_round_rect(c, x + shadow * 0.3f, y + shadow, w, h, r, SHADOW, 0.22f * alpha);
        hm_round_rect(c, x, y + shadow * 0.5f, w, h, r, SHADOW, 0.18f * alpha);
        c->clip_x0 = cx0;
        c->clip_y0 = cy0;
        c->clip_x1 = cx1;
        c->clip_y1 = cy1;
    }
    hm_round_rect(c, x, y, w, h, r, color, alpha);
}

/* Body text uses the SDK's 8x16 bitmap face. Integer scales draw directly;
 * fractional scales draw the face at a larger integer scale, area-average
 * it down to the exact size and cache the sprite, so text stays crisp and
 * proportionate at every window size. */
static hm_renderer *g_text_r;

static int text_w(const char *s, float scale)
{
    return (int)(F(sr_text_width_in(SR_FONT_FIXED_8X16, s, 1)) * scale + 0.5f);
}

static uint64_t text_key(const char *s, float scale)
{
    uint64_t h = 1469598103934665603ull ^ (uint64_t)(scale * 64.0f + 0.5f);
    for (; *s; ++s) {
        h ^= (unsigned char)*s;
        h *= 1099511628211ull;
    }
    return h;
}

static const sr_canvas *text_sprite(const char *s, float scale)
{
    hm_renderer *r = g_text_r;
    uint64_t key = text_key(s, scale);
    unsigned i, victim = 0;
    int hi, w, h;
    sr_canvas big;
    hm_text_sprite *slot;
    if (!r) return NULL;
    ++r->clock;
    for (i = 0; i < HM_TEXT_CACHE; ++i) {
        if (r->text[i].key == key && r->text[i].img.px) {
            r->text[i].used = r->clock;
            return &r->text[i].img;
        }
        if (r->text[i].used < r->text[victim].used) victim = i;
    }
    hi = (int)ceilf(scale) + 1;
    if (hi < 3) hi = 3;
    w = sr_text_width_in(SR_FONT_FIXED_8X16, s, hi);
    h = SR_FONT_H * hi;
    if (w <= 0 || w > 16384) return NULL;
    if (!sr_canvas_init(&big, w, h)) return NULL;
    sr_text_in(SR_FONT_FIXED_8X16, &big, 0, 0, s, 0xffffff, 1.0f, hi);
    slot = &r->text[victim];
    sr_canvas_free(&slot->img);
    slot->key = 0;
    if (!hm_resample(&slot->img, &big, (int)(F(w) * scale / F(hi) + 0.5f), (int)(F(h) * scale / F(hi) + 0.5f))) {
        sr_canvas_free(&big);
        return NULL;
    }
    sr_canvas_free(&big);
    slot->key = key;
    slot->used = r->clock;
    return &slot->img;
}

static void text(sr_canvas *c, float x, float y, const char *s, uint32_t color, float alpha, float scale)
{
    float rs = floorf(scale + 0.5f);
    const sr_canvas *img;
    if (!s[0]) return;
    /* below 0.6 the face stops being legible: draw it at 1 instead */
    if (fabsf(scale - rs) < 0.04f || scale < 0.6f) {
        sr_text_in(SR_FONT_FIXED_8X16, c, x, y, s, color, alpha, (int)(rs < 1.0f ? 1.0f : rs));
        return;
    }
    img = text_sprite(s, scale);
    if (img) sr_blit_tint(c, img, (int)floorf(x + 0.5f), (int)floorf(y + 0.5f), color, alpha);
    else sr_text_in(SR_FONT_FIXED_8X16, c, x, y, s, color, alpha, (int)rs);
}

static void text_center(sr_canvas *c, float cx, float y, const char *s, uint32_t color, float alpha, float scale)
{
    text(c, cx - F(text_w(s, scale)) * 0.5f, y, s, color, alpha, scale);
}

/* Draws word-wrapped text inside width; returns the height used. */
static float text_wrap(sr_canvas *c, float x, float y, float width, const char *s, uint32_t color, float alpha,
                       float scale, bool center)
{
    char line[256];
    const char *p = s;
    float lh = 18.0f * scale, used = 0.0f;
    int max_chars = (int)(width / (8.0f * scale));
    if (max_chars < 8) max_chars = 8;
    if (max_chars > 250) max_chars = 250;
    while (*p) {
        int n = 0, last_space = -1;
        while (p[n] && p[n] != '\n' && n < max_chars) {
            if (p[n] == ' ') last_space = n;
            ++n;
        }
        if (p[n] && p[n] != '\n' && last_space > 0) n = last_space;
        memcpy(line, p, (size_t)n);
        line[n] = '\0';
        if (center) text_center(c, x + width * 0.5f, y + used, line, color, alpha, scale);
        else text(c, x, y + used, line, color, alpha, scale);
        used += lh;
        p += n;
        while (*p == ' ') ++p;
        if (*p == '\n') ++p;
    }
    return used;
}

/* Lines text_wrap() would use for s at this width and scale. */
static int wrap_lines(float width, const char *s, float scale)
{
    const char *p = s;
    int lines = 0, max_chars = (int)(width / (8.0f * scale));
    if (max_chars < 8) max_chars = 8;
    if (max_chars > 250) max_chars = 250;
    while (*p) {
        int n = 0, last_space = -1;
        while (p[n] && p[n] != '\n' && n < max_chars) {
            if (p[n] == ' ') last_space = n;
            ++n;
        }
        if (p[n] && p[n] != '\n' && last_space > 0) n = last_space;
        ++lines;
        p += n;
        while (*p == ' ') ++p;
        if (*p == '\n') ++p;
    }
    return lines;
}

static void blit_image(ctx *x, hm_image_id id, float dx, float dy, float w, float h, float alpha)
{
    const sr_canvas *src = &x->r->art->images[id];
    const sr_canvas *img;
    if (!src->px || w < 1.0f || h < 1.0f) return;
    img = hm_renderer_scaled(x->r, src, (int)(w + 0.5f), (int)(h + 0.5f));
    if (!img) return;
    /* backgrounds are opaque: a straight copy is several times faster */
    if (alpha >= 0.999f && id < HM_IMG_TITLE) sr_blit(x->c, img, (int)floorf(dx + 0.5f), (int)floorf(dy + 0.5f));
    else sr_blit_alpha(x->c, img, (int)floorf(dx + 0.5f), (int)floorf(dy + 0.5f), alpha);
}

static bool have(ctx *x, hm_image_id id)
{
    return x->r->art->images[id].px != NULL;
}

/* Fills the frame with an image scaled to cover it. */
static void cover(ctx *x, hm_image_id id, float focus_x)
{
    const sr_canvas *src = &x->r->art->images[id];
    float W = F(x->L.W), H = F(x->L.H), s, w, h;
    if (!src->px) {
        int y;
        for (y = 0; y < x->L.H; ++y)
            sr_fill_rect(x->c, 0, F(y), W, 1.0f, sr_mix(0x8fc8f0, 0xe6f4ff, F(y) / H), 1.0f);
        return;
    }
    s = W / F(src->w);
    if (F(src->h) * s < H) s = H / F(src->h);
    w = F(src->w) * s;
    h = F(src->h) * s;
    blit_image(x, id, (W - w) * focus_x, (H - h) * 0.5f, w, h, 1.0f);
}

static void dim(ctx *x, uint32_t color, float alpha)
{
    hm_fill(x->c, 0, 0, F(x->L.W), F(x->L.H), color, alpha);
}

static void yarn_icon(ctx *x, float cx, float cy, float r)
{
    if (have(x, HM_IMG_YARN)) {
        blit_image(x, HM_IMG_YARN, cx - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);
        return;
    }
    sr_fill_circle(x->c, cx, cy, r * 0.8f, TEAL, 1.0f);
    sr_ring(x->c, cx, cy, r * 0.5f, r * 0.12f, TEAL_DARK, 1.0f);
}

/* ---- layout ------------------------------------------------------------ */

static void compute_layout(layout *L, int W, int H)
{
    L->W = W;
    L->H = H;
    L->portrait = (float)W < (float)H * 1.12f;
    if (L->portrait) L->u = fminf(F(W) / 900.0f, F(H) / 1500.0f);
    else L->u = fminf(F(W) / 1600.0f, F(H) / 900.0f);
    L->u = clampf(L->u, 0.3f, 4.0f);
    L->ts = L->u * 1.45f;
    if (L->ts < 1.0f) L->ts = 1.0f;
    L->hud_h = 58.0f * L->u;
    if (L->portrait) {
        L->sx = 0;
        L->sy = L->hud_h;
        L->sw = F(W);
        L->sh = (F(H) - L->hud_h) * 0.40f;
        L->px = 16.0f * L->u;
        L->py = L->sy + L->sh;
        L->pw = F(W) - 32.0f * L->u;
        L->ph = F(H) - L->py - 12.0f * L->u;
    } else {
        L->sx = 0;
        L->sy = L->hud_h;
        L->sw = F(W) * 0.40f;
        L->sh = F(H) - L->hud_h;
        L->px = F(W) * 0.41f;
        L->py = L->hud_h + 14.0f * L->u;
        L->pw = F(W) - L->px - 22.0f * L->u;
        L->ph = F(H) - L->py - 18.0f * L->u;
    }
    L->cw = fminf(L->sw * 0.95f, L->sh * 1.0f);
    L->cx0 = L->sx + (L->sw - L->cw) * 0.5f;
}

static void scene_point(const ctx *x, float nx, float ny, float *px, float *py)
{
    *px = x->L.cx0 + nx * x->L.cw + x->ox;
    *py = x->L.sy + ny * x->L.sh + x->oy;
}

/* ---- backgrounds and ambience ------------------------------------------ */

static hm_image_id play_background(const hm_app *app)
{
    const hm_game *g = &app->game;
    switch ((hm_mode)g->mode) {
    case HM_MODE_CLIMB: return (hm_image_id)(HM_IMG_SKY_MEADOW + (g->band < 3 ? g->band : 2));
    case HM_MODE_DAILY: return HM_IMG_SKY_SUNSET;
    case HM_MODE_DEMO: return (hm_image_id)(HM_IMG_SKY_MEADOW + (g->played + 2u) % 3u);
    default: return HM_IMG_SKY_MEADOW;
    }
}

static void clouds(ctx *x, float alpha)
{
    static const struct { hm_image_id id; float y, speed, scale, phase; } k[4] = {
        {HM_IMG_CLOUD_A, 0.10f, 0.010f, 0.30f, 0.1f},
        {HM_IMG_CLOUD_B, 0.26f, 0.016f, 0.22f, 0.6f},
        {HM_IMG_CLOUD_C, 0.05f, 0.007f, 0.26f, 0.35f},
        {HM_IMG_CLOUD_B, 0.40f, 0.022f, 0.16f, 0.85f},
    };
    unsigned i;
    float W = F(x->L.W), H = F(x->L.H);
    for (i = 0; i < 4; ++i) {
        float w = W * k[i].scale, h = w * 0.5f, t, cx;
        if (!have(x, k[i].id)) continue;
        t = (float)fmod(x->app->time * (double)k[i].speed + (double)k[i].phase, 1.0);
        cx = -w + t * (W + w * 2.0f);
        blit_image(x, k[i].id, cx - w * 0.5f, H * k[i].y, w, h, alpha * 0.9f);
    }
}

static void draw_balloon(sr_canvas *c, float cx, float cy, float r, uint32_t color, float alpha)
{
    float ry = r * 1.18f;
    sr_fill_ellipse(c, cx, cy, r, ry, sr_scale_rgb(color, 0.72f), alpha);
    sr_fill_ellipse(c, cx - r * 0.06f, cy - ry * 0.06f, r * 0.92f, ry * 0.9f, color, alpha);
    sr_fill_ellipse(c, cx - r * 0.33f, cy - ry * 0.4f, r * 0.24f, ry * 0.3f, WHITE, alpha * 0.55f);
    sr_fill_circle(c, cx - r * 0.42f, cy - ry * 0.5f, r * 0.08f, WHITE, alpha * 0.8f);
    sr_fill_triangle(c, cx, cy + ry * 0.92f, cx - r * 0.16f, cy + ry * 1.12f, cx + r * 0.16f, cy + ry * 1.12f,
                     sr_scale_rgb(color, 0.75f), alpha);
}

/* Rising balloons behind menus. */
static void ambient_balloons(ctx *x, float alpha)
{
    unsigned i;
    float W = F(x->L.W), H = F(x->L.H);
    for (i = 0; i < 7; ++i) {
        float speed = 0.035f + 0.012f * F(i % 3u), t, bx, by, r = (14.0f + 6.0f * F(i % 4u)) * x->L.u;
        t = (float)fmod(x->app->time * (double)speed + (double)i * 0.37, 1.0);
        bx = W * (0.08f + 0.86f * (float)fmod((double)i * 0.618, 1.0)) + (float)sin(x->app->time + (double)i) * 10.0f * x->L.u;
        by = H * (1.15f - t * 1.35f);
        sr_line(x->c, bx, by + r * 1.3f, bx + (float)sin(x->app->time * 2.0 + (double)i) * 4.0f, by + r * 3.5f,
                1.2f * x->L.u, 0x6b6157, alpha * 0.5f, 0, 0);
        draw_balloon(x->c, bx, by, r, hm_balloon_color(i), alpha * 0.85f);
    }
}

static void particles(ctx *x, bool screen_space)
{
    unsigned i;
    hm_app *app = x->app;
    for (i = 0; i < HM_PARTICLE_CAP; ++i) {
        const hm_particle *p = &app->particles[i];
        float px, py, a, s;
        if (!p->active || p->screen != screen_space) continue;
        if (screen_space) {
            px = p->x * F(x->L.W);
            py = p->y * F(x->L.H);
        } else {
            scene_point(x, p->x, p->y, &px, &py);
        }
        a = clampf(p->life / (p->max_life * 0.4f), 0.0f, 1.0f);
        switch (p->kind) {
        case HM_PART_CONFETTI: {
            float w = 9.0f * x->L.u, h = 4.5f * x->L.u * fabsf(cosf(p->angle)) + 1.0f;
            sr_fill_rect(x->c, px - w * 0.5f, py - h * 0.5f, w, h, p->color, a);
            break;
        }
        case HM_PART_SHRED:
            s = 6.0f * x->L.u;
            sr_fill_triangle(x->c, px + cosf(p->angle) * s, py + sinf(p->angle) * s, px - s * 0.6f, py + s * 0.4f,
                             px + s * 0.3f, py - s * 0.7f, p->color, a);
            break;
        case HM_PART_SPARK:
            sr_line(x->c, px, py, px - p->vx * 40.0f * x->L.u, py - p->vy * 40.0f * x->L.u, 3.0f * x->L.u, p->color,
                    a, 0, 0);
            break;
        default:
            s = 5.0f * x->L.u * a;
            sr_line(x->c, px - s, py, px + s, py, 2.0f * x->L.u, p->color, a, 0, 0);
            sr_line(x->c, px, py - s, px, py + s, 2.0f * x->L.u, p->color, a, 0, 0);
            break;
        }
    }
}

/* ---- scene: balloons, strings, Kilix ----------------------------------- */

static const float anchors[4][2] = {{0.195f, 0.494f}, {0.266f, 0.459f}, {0.727f, 0.459f}, {0.805f, 0.492f}};

static void draw_scene(ctx *x)
{
    hm_app *app = x->app;
    const hm_round *r = &app->game.round;
    float bx, by, S, left, top, R;
    unsigned i, count = r->balloons, order[HM_MAX_BALLOONS], n = 0;
    hm_pose pose = hm_app_pose(app);
    hm_image_id sprite = (hm_image_id)((int)HM_IMG_KILIX_IDLE + (int)pose);
    double t = app->time;
    bool mochi = app->game.mode == HM_MODE_DUEL && app->game.setter == 0 && have(x, HM_IMG_MOCHI_IDLE) &&
                 pose != HM_POSE_UMBRELLA;
    if (mochi) sprite = HM_IMG_MOCHI_IDLE;
    hm_basket_position(app, &bx, &by);
    S = fminf(x->L.cw * 0.62f, x->L.sh * 0.46f);
    scene_point(x, bx, by, &left, &top);
    left -= S * 0.5f;
    R = x->L.cw * 0.072f;
    if (count > HM_MAX_BALLOONS) count = HM_MAX_BALLOONS;
    /* draw back to front: higher balloons first */
    for (i = 0; i < count; ++i) order[n++] = i;
    for (i = 1; i < n; ++i) {
        unsigned k = i;
        while (k > 0) {
            float ya, yb, xa;
            hm_balloon_position(order[k - 1], count, t, &xa, &ya);
            hm_balloon_position(order[k], count, t, &xa, &yb);
            if (ya <= yb) break;
            {
                unsigned tmp = order[k];
                order[k] = order[k - 1];
                order[k - 1] = tmp;
            }
            --k;
        }
    }
    /* strings */
    for (i = 0; i < n; ++i) {
        unsigned s = order[i];
        const hm_balloon_fx *fx = &app->balloons[s];
        float nx, ny, px, py, ax, ay, grow;
        int a;
        if (fx->popped_at >= 0.0) continue;
        grow = ease_back((float)(t - fx->born_at) / 0.45f);
        if (grow <= 0.02f) continue;
        hm_balloon_position(s, count, t, &nx, &ny);
        scene_point(x, nx, ny, &px, &py);
        a = nx < 0.5f ? (nx < 0.4f ? 0 : 1) : (nx > 0.6f ? 3 : 2);
        ax = left + anchors[a][0] * S;
        ay = top + anchors[a][1] * S;
        {
            float xs[9], ys[9];
            int k;
            for (k = 0; k < 9; ++k) {
                float tt = F(k) / 8.0f, sag = sinf(tt * 3.14159f) * R * 0.25f;
                xs[k] = px + (ax - px) * tt + sag;
                ys[k] = py + R * 1.25f * grow + (ay - py - R * 1.25f * grow) * tt;
            }
            sr_polyline(x->c, xs, ys, 9, fmaxf(1.0f, 1.6f * x->L.u), 0x5a4a3c, 0.75f, 0, 0, 0.0f, SR_CAP_ROUND);
        }
    }
    /* Kilix */
    if (have(x, sprite)) {
        blit_image(x, sprite, left, top, S, S, 1.0f);
    } else {
        hm_round_rect(x->c, left + S * 0.2f, top + S * 0.55f, S * 0.6f, S * 0.4f, S * 0.08f, 0xb07a3a, 1.0f);
        sr_fill_circle(x->c, left + S * 0.5f, top + S * 0.4f, S * 0.2f, ORANGE, 1.0f);
    }
    /* balloons */
    for (i = 0; i < n; ++i) {
        unsigned s = order[i];
        const hm_balloon_fx *fx = &app->balloons[s];
        float nx, ny, px, py, grow;
        hm_balloon_position(s, count, t, &nx, &ny);
        scene_point(x, nx, ny, &px, &py);
        if (fx->popped_at >= 0.0) {
            float p = (float)(t - fx->popped_at) / 0.18f;
            if (p < 1.0f) {
                draw_balloon(x->c, px, py, R * (1.0f + 0.35f * p), hm_balloon_color(s), 1.0f - p);
                sr_ring(x->c, px, py, R * (1.0f + 1.2f * p), 3.0f * x->L.u, WHITE, 1.0f - p);
            }
            continue;
        }
        grow = ease_back((float)(t - fx->born_at) / 0.45f);
        if (grow <= 0.02f) continue;
        draw_balloon(x->c, px, py, R * grow, hm_balloon_color(s), 1.0f);
    }
}

/* ---- HUD --------------------------------------------------------------- */

static void hud(ctx *x)
{
    hm_app *app = x->app;
    const hm_game *g = &app->game;
    const layout *L = &x->L;
    char left[96], mid[64], right[48];
    float h = L->hud_h, th = 20.0f * L->u, ty = (h - th) * 0.5f;
    sr_fill_rect(x->c, 0, 0, F(L->W), h, 0x231d36, 0.72f);
    sr_fill_rect(x->c, 0, h - 2.0f * L->u, F(L->W), 2.0f * L->u, GOLD, 0.5f);
    switch ((hm_mode)g->mode) {
    case HM_MODE_CLIMB:
        snprintf(left, sizeof(left), "SKY CLIMB  %s", hm_band_name(g->band));
        snprintf(mid, sizeof(mid), "ALTITUDE %u", g->altitude);
        break;
    case HM_MODE_DAILY: {
        int y, m, d;
        hm_day_date(g->day, &y, &m, &d);
        snprintf(left, sizeof(left), "DAILY WORD  %04d-%02d-%02d", y, m, d);
        snprintf(mid, sizeof(mid), "STREAK %u", app->profile.daily_streak);
        break;
    }
    case HM_MODE_DUEL:
        snprintf(left, sizeof(left), "TWO PLAYERS  ROUND %u", g->duel_round);
        snprintf(mid, sizeof(mid), "KILIX %u  MOCHI %u", g->duel_score[0], g->duel_score[1]);
        break;
    case HM_MODE_DEMO:
        snprintf(left, sizeof(left), "DEMO  %s", hm_category_name(g->round.category));
        snprintf(mid, sizeof(mid), "PRESS ANY KEY");
        break;
    default:
        snprintf(left, sizeof(left), "CLASSIC  %s", hm_category_name(g->category));
        snprintf(mid, sizeof(mid), "STREAK %u", g->streak);
        break;
    }
    hm_font_draw(x->c, 20.0f * L->u, ty, th, left, CREAM, 1.0f, SHADOW, 1.5f * L->u);
    if (!L->portrait) hm_font_draw_center(x->c, F(L->W) * 0.62f, ty, th, mid, GOLD, 1.0f, SHADOW, 1.5f * L->u);
    if (g->mode == HM_MODE_DUEL || g->mode == HM_MODE_DEMO) right[0] = '\0';
    else snprintf(right, sizeof(right), "%u", g->score);
    {
        float rx = F(L->W) - 20.0f * L->u, wv;
        char yc[16];
        if (g->mode != HM_MODE_DUEL && g->mode != HM_MODE_DEMO) {
            snprintf(yc, sizeof(yc), "%u", g->yarn);
            wv = hm_font_width(yc, th);
            hm_font_draw(x->c, rx - wv, ty, th, yc, CREAM, 1.0f, SHADOW, 1.5f * L->u);
            rx -= wv + 6.0f * L->u;
            yarn_icon(x, rx - th * 0.7f, h * 0.5f, th * 0.75f);
            rx -= th * 1.6f + 18.0f * L->u;
            wv = hm_font_width(right, th);
            hm_font_draw(x->c, rx - wv, ty, th, right, WHITE, 1.0f, SHADOW, 1.5f * L->u);
            rx -= wv + 10.0f * L->u;
            text(x->c, rx - F(text_w("SCORE", L->ts)), (h - F(16 * L->ts)) * 0.5f, "SCORE", 0xc8bfe0, 1.0f, L->ts);
        }
    }
}

/* ---- word tiles -------------------------------------------------------- */

typedef struct tile_line {
    unsigned start, len;
} tile_line;

static unsigned wrap_word(const char *w, unsigned len, unsigned max_cols, tile_line *lines, unsigned cap)
{
    unsigned n = 0, i = 0;
    while (i < len && n < cap) {
        unsigned start = i, end = i, last_break = 0;
        bool found = false;
        while (end < len && end - start < max_cols) {
            ++end;
            if (end == len || w[end] == ' ') {
                last_break = end;
                found = true;
            }
        }
        if (end < len && found) end = last_break;
        lines[n].start = start;
        lines[n].len = end - start;
        ++n;
        i = end;
        while (i < len && w[i] == ' ') ++i;
    }
    return n;
}

/* Lays out tiles inside a box; returns tile size and fills lines. */
static float tile_layout(const char *w, unsigned len, float box_w, float box_h, float max_tile, tile_line *lines,
                         unsigned *count)
{
    float t = max_tile;
    unsigned tries;
    for (tries = 0; tries < 40; ++tries) {
        unsigned cols = (unsigned)(box_w / (t * 1.14f));
        unsigned n;
        if (cols < 1) cols = 1;
        n = wrap_word(w, len, cols, lines, 8);
        if (n <= 4 && F(n) * t * 1.45f <= box_h) {
            unsigned i;
            bool fits = true;
            for (i = 0; i < n; ++i)
                if (lines[i].len > cols) fits = false;
            if (fits) {
                *count = n;
                return t;
            }
        }
        t *= 0.92f;
    }
    *count = wrap_word(w, len, 40, lines, 8);
    return t;
}

static void draw_tiles(ctx *x, float bx, float by, float bw, float bh)
{
    hm_app *app = x->app;
    const hm_round *r = &app->game.round;
    tile_line lines[8];
    unsigned nlines = 0, li;
    float t = tile_layout(r->word, r->len, bw, bh, 86.0f * x->L.u, lines, &nlines);
    float gap = t * 0.14f, th = t * 1.22f, total_h = F(nlines) * th + F(nlines - 1u) * gap * 1.6f;
    float y = by + (bh - total_h) * 0.5f;
    x->tiles_bottom = y + total_h;
    bool high = app->settings.high_contrast != 0;
    bool won = r->state == HM_ROUND_WON;
    for (li = 0; li < nlines; ++li) {
        float lw = F(lines[li].len) * (t + gap) - gap, xx = bx + (bw - lw) * 0.5f;
        unsigned k;
        for (k = 0; k < lines[li].len; ++k) {
            unsigned pos = lines[li].start + k;
            char ch = r->word[pos];
            double at = app->tile_at[pos];
            float tx = xx + F(k) * (t + gap), ty = y, p, sy, bounce = 0.0f;
            bool shown;
            char s[2] = {ch, 0};
            uint32_t face, letter;
            if (ch == ' ') continue;
            /* intro drop */
            p = ease_out((float)(app->time - app->round_started_at - 0.03 * (double)pos) / 0.35f);
            ty -= (1.0f - p) * t * 0.6f;
            if (won && app->round_ended_at >= 0.0 && !app->settings.reduced_motion) {
                float wt = (float)(app->time - app->round_ended_at) - 0.05f * F(pos);
                if (wt > 0.0f && wt < 0.6f) bounce = sinf(wt / 0.6f * 3.14159f) * t * 0.28f;
            }
            ty -= bounce;
            shown = at >= 0.0 && app->time >= at;
            sy = 1.0f;
            if (shown && app->time - at < 0.28) {
                float f = (float)(app->time - at) / 0.28f;
                sy = fabsf(cosf(f * 3.14159f));
                shown = f >= 0.5f;
            }
            if (!shown) {
                face = high ? 0x3b3553 : 0xf1e7d4;
                hm_round_rect(x->c, tx, ty + th * 0.08f, t, th, t * 0.16f, SHADOW, 0.25f * p);
                hm_round_rect(x->c, tx, ty + th * (1.0f - sy) * 0.5f, t, th * sy, t * 0.16f, face, p);
                hm_round_rect(x->c, tx + t * 0.22f, ty + th * 0.74f, t * 0.56f, t * 0.08f, t * 0.04f,
                                   high ? 0xbfb6dd : 0xc9b79a, p * sy);
                continue;
            }
            if (r->state == HM_ROUND_LOST && !(r->guessed & (1u << (ch - 'A')))) {
                face = high ? 0xffd9d2 : 0xffe9e2;
                letter = RED;
            } else if (r->hinted & (1u << (ch - 'A'))) {
                face = high ? 0xe9dcff : 0xf3ecff;
                letter = LILAC;
            } else {
                face = WHITE;
                letter = high ? 0x0d4f4c : TEAL_DARK;
            }
            if (won) face = sr_mix(face, 0xfff3c4, 0.6f);
            hm_round_rect(x->c, tx, ty + th * 0.08f, t, th, t * 0.16f, SHADOW, 0.25f);
            hm_round_rect(x->c, tx, ty + th * (1.0f - sy) * 0.5f, t, th * sy, t * 0.16f, face, 1.0f);
            sr_stroke_round_rect(x->c, tx, ty + th * (1.0f - sy) * 0.5f, t, th * sy, t * 0.16f,
                                 fmaxf(1.0f, t * 0.035f), sr_scale_rgb(letter, 1.0f), 0.35f);
            if (sy > 0.3f) {
                float lh = t * 0.56f * sy;
                hm_font_draw_center(x->c, tx + t * 0.5f, ty + (th - lh) * 0.5f, lh, s, letter, 1.0f, 0, 0);
            }
            /* sparkle right after the flip */
            if (app->time - at < 0.6 && !app->settings.reduced_motion) {
                float f = (float)(app->time - at) / 0.6f;
                sr_ring(x->c, tx + t * 0.5f, ty + th * 0.5f, t * (0.5f + 0.5f * f), t * 0.06f, GOLD, 0.7f * (1.0f - f));
            }
        }
        y += th + gap * 1.6f;
    }
}

/* ---- keyboard ---------------------------------------------------------- */

static void draw_keyboard(ctx *x, float bx, float by, float bw, float bh, bool interactive, bool play_states)
{
    hm_app *app = x->app;
    const hm_round *r = &app->game.round;
    float k = fminf(bw / 10.7f, bh / 3.35f), gap = k * 0.1f, kw = k - gap, kh = (bh - gap * 2.0f) / 3.0f;
    unsigned row;
    int index = 0;
    bool high = app->settings.high_contrast != 0;
    if (kh > kw * 1.05f) kh = kw * 1.05f;
    for (row = 0; row < HM_KEY_ROWS; ++row) {
        const char *keys = hm_keyboard_row(app, row);
        unsigned n = (unsigned)strlen(keys), i;
        float rw = F(n) * k - gap, rx = bx + (bw - rw) * 0.5f, ry = by + F(row) * (kh + gap);
        for (i = 0; i < n; ++i, ++index) {
            char ch = keys[i], s[2] = {ch, 0};
            uint32_t bit = 1u << (ch - 'A'), face = 0xf5ecdb, ink = INK;
            float kx = rx + F(i) * k, ky = ry, press = 0.0f, a = 1.0f;
            bool hit = false, miss = false, swept = false, cursor, hover;
            double since = app->time - app->key_at[ch - 'A'];
            if (play_states) {
                hit = (r->guessed & r->letters & bit) != 0u;
                miss = (r->guessed & ~r->letters & bit) != 0u;
                swept = (r->swept & bit) != 0u;
            }
            cursor = interactive && index == app->key_cursor &&
                     ((play_states && r->state == HM_ROUND_PLAYING) ||
                      (app->screen == HM_SCREEN_ENTRY && app->entry_cursor));
            hover = interactive && app->hover_kind == HM_HIT_KEY && app->hover_value == ch;
            if (hit) face = high ? 0x1f8a4d : GREEN, ink = WHITE;
            else if (miss) face = high ? 0x8c7f7a : 0xd8ccc4, ink = high ? 0xffd2cc : 0xa0524b, a = 0.9f;
            else if (swept) face = high ? 0x6f6a75 : 0xb8b2ad, ink = 0x7d7772, a = 0.7f;
            else if (hover) face = 0xfffbf2;
            if (since < 0.18) press = 1.0f - (float)since / 0.18f;
            kx += kw * 0.04f * press;
            ky += kh * 0.06f * press;
            hm_round_rect(x->c, kx, ky + kh * 0.07f, kw * (1.0f - 0.08f * press), kh * (1.0f - 0.08f * press),
                               k * 0.14f, SHADOW, 0.28f * a);
            hm_round_rect(x->c, kx, ky, kw * (1.0f - 0.08f * press), kh * (1.0f - 0.08f * press), k * 0.14f, face,
                               a);
            if (cursor) {
                float pulse = 0.6f + 0.4f * (float)sin(app->time * 6.0);
                sr_stroke_round_rect(x->c, kx - 2.0f * x->L.u, ky - 2.0f * x->L.u, kw + 4.0f * x->L.u,
                                     kh + 4.0f * x->L.u, k * 0.16f, 3.0f * x->L.u, ORANGE, pulse);
            }
            hm_font_draw_center(x->c, kx + kw * 0.5f, ky + kh * 0.24f, kh * 0.48f, s, ink, a, 0, 0);
            if (miss) sr_line(x->c, kx + kw * 0.22f, ky + kh * 0.78f, kx + kw * 0.78f, ky + kh * 0.22f,
                              fmaxf(1.5f, kh * 0.06f), RED, 0.75f, 0, 0);
            if (interactive) hm_app_add_hit(app, (int)kx, (int)ky, (int)kw, (int)kh, HM_HIT_KEY, ch);
        }
    }
}

static void button(ctx *x, float bx, float by, float bw, float bh, const char *label, const char *key, bool active,
                   bool enabled, hm_hit_kind kind, int value)
{
    hm_app *app = x->app;
    bool hover = app->hover_kind == (int)kind && app->hover_value == value;
    uint32_t face = !enabled ? 0xcfc6bb : active ? ORANGE : hover ? 0xfff2dc : 0xf7ead3;
    uint32_t ink = !enabled ? 0x8f877e : active ? WHITE : INK;
    float th = bh * 0.42f, kw = 0.0f, avail;
    if (key && key[0]) kw = hm_font_width(key, th * 0.8f) + bh * 0.35f;
    avail = bw - bh * 0.5f - (kw > 0.0f ? kw + bh * 0.2f : 0.0f);
    if (hm_font_width(label, th) > avail && avail > 0.0f) th *= avail / hm_font_width(label, th);
    hm_round_rect(x->c, bx, by + bh * 0.08f, bw, bh, bh * 0.3f, SHADOW, 0.25f);
    hm_round_rect(x->c, bx, by, bw, bh, bh * 0.3f, face, 1.0f);
    if (key && key[0]) {
        float kth = bh * 0.42f * 0.8f;
        hm_round_rect(x->c, bx + bh * 0.2f, by + bh * 0.2f, kw, bh * 0.6f, bh * 0.15f,
                           active ? 0xc96d17 : 0xe6d5b8, 1.0f);
        hm_font_draw_center(x->c, bx + bh * 0.2f + kw * 0.5f, by + (bh - kth) * 0.5f, kth, key,
                            active ? WHITE : INK_SOFT, 1.0f, 0, 0);
        hm_font_draw_center(x->c, bx + bh * 0.2f + kw + (bw - bh * 0.2f - kw) * 0.5f, by + (bh - th) * 0.5f, th,
                            label, ink, 1.0f, 0, 0);
    } else {
        hm_font_draw_center(x->c, bx + bw * 0.5f, by + (bh - th) * 0.5f, th, label, ink, 1.0f, 0, 0);
    }
    if (enabled) hm_app_add_hit(app, (int)bx, (int)by, (int)bw, (int)bh, kind, value);
}

/* ---- play view ---------------------------------------------------------- */

static void result_card(ctx *x)
{
    hm_app *app = x->app;
    const hm_game *g = &app->game;
    const hm_round *r = &g->round;
    const layout *L = &x->L;
    float p = ease_out((float)(app->time - app->round_ended_at - 1.0) / 0.35f);
    float cw = fminf(L->pw * 0.9f, 640.0f * L->u), ch = 236.0f * L->u, cx = L->px + (L->pw - cw) * 0.5f;
    float cy = fminf(x->tiles_bottom + 24.0f * L->u, L->py + L->ph - ch - 16.0f * L->u) + (1.0f - p) * 40.0f * L->u, y;
    char head[48], line1[96], line2[96];
    bool won = r->state == HM_ROUND_WON;
    if (p <= 0.0f || g->mode == HM_MODE_DEMO) return;
    line2[0] = '\0';
    if (won) {
        snprintf(head, sizeof(head), "%s", r->misses == 0 ? "PERFECT!" : r->misses >= r->balloons - 1u ? "PHEW, SOLVED!" : "SOLVED!");
        snprintf(line1, sizeof(line1), "+%u points   %u balloon%s left", g->last_points, hm_round_balloons_left(r),
                 hm_round_balloons_left(r) == 1 ? "" : "s");
    } else {
        snprintf(head, sizeof(head), "SOFT LANDING");
        snprintf(line1, sizeof(line1), "The word was %s", r->word);
    }
    switch ((hm_mode)g->mode) {
    case HM_MODE_CLIMB:
        if (g->run_over) {
            snprintf(head, sizeof(head), "CLIMB OVER");
            snprintf(line2, sizeof(line2), "Altitude %u  -  Score %u%s", g->altitude, g->score,
                     app->new_record ? "  -  NEW RECORD!" : "");
        } else {
            snprintf(line2, sizeof(line2), "Altitude %u  -  %u balloons carry on", g->altitude, g->climb_balloons);
        }
        break;
    case HM_MODE_DAILY:
        snprintf(line2, sizeof(line2), "Daily streak %u  -  come back tomorrow!", app->profile.daily_streak);
        break;
    case HM_MODE_DUEL:
        snprintf(line2, sizeof(line2), "Kilix %u  -  Mochi %u   Next: %s sets the word", g->duel_score[0],
                 g->duel_score[1], g->setter == 0 ? "Kilix" : "Mochi");
        break;
    default:
        snprintf(line2, sizeof(line2), "Streak %u  -  Best %u  -  Score %u", g->streak, g->best_streak, g->score);
        break;
    }
    panel(x->c, cx, cy, cw, ch, 22.0f * L->u, WHITE, p, 16.0f * L->u);
    sr_stroke_round_rect(x->c, cx, cy, cw, ch, 22.0f * L->u, 3.0f * L->u, won ? TEAL : 0x8a77b8, p);
    hm_round_rect(x->c, cx, cy, cw, 70.0f * L->u, 22.0f * L->u, won ? TEAL : 0x8a77b8, p);
    sr_fill_rect(x->c, cx, cy + 46.0f * L->u, cw, 24.0f * L->u, won ? TEAL : 0x8a77b8, p);
    hm_font_draw_center(x->c, cx + cw * 0.5f, cy + 18.0f * L->u, 34.0f * L->u, head, WHITE, p, SHADOW, 2.0f * L->u);
    y = cy + 88.0f * L->u;
    text_center(x->c, cx + cw * 0.5f, y, line1, INK, p, L->ts);
    y += 28.0f * L->u;
    if (line2[0]) text_center(x->c, cx + cw * 0.5f, y, line2, INK_SOFT, p, L->ts);
    {
        float bw = (cw - 72.0f * L->u) * 0.5f, bh = 54.0f * L->u, by = cy + ch - bh - 20.0f * L->u;
        const char *next = g->mode == HM_MODE_CLIMB && g->run_over ? "SCORES"
                         : g->mode == HM_MODE_DAILY ? "SUMMARY"
                         : g->mode == HM_MODE_DUEL ? "NEXT ROUND" : "NEXT WORD";
        if (app->new_record && g->run_over) next = "SIGN IN";
        button(x, cx + 24.0f * L->u, by, bw, bh, next, "ENTER", true, app->result_ready, HM_HIT_ACTION,
               HM_ACT_CONFIRM);
        button(x, cx + cw - 24.0f * L->u - bw, by, bw, bh, "MENU", "ESC", false, app->result_ready, HM_HIT_ACTION,
               HM_ACT_BACK);
    }
}

static void draw_play(ctx *x)
{
    hm_app *app = x->app;
    const hm_game *g = &app->game;
    const hm_round *r = &g->round;
    const layout *L = &x->L;
    float shake = 0.0f, y, kb_h, hint_h;
    char label[96];
    if (app->time - app->shake_at < 0.35) {
        float f = 1.0f - (float)(app->time - app->shake_at) / 0.35f;
        shake = f * f * 10.0f * L->u * app->shake_power;
        x->ox = sinf((float)app->time * 70.0f) * shake;
        x->oy = cosf((float)app->time * 53.0f) * shake * 0.5f;
    }
    cover(x, play_background(app), 0.0f);
    clouds(x, 0.8f);
    draw_scene(x);
    particles(x, false);
    x->ox = x->oy = 0.0f;
    if (app->time - app->flash_at < 0.5 && !app->settings.reduced_motion)
        dim(x, app->flash_color, 0.35f * (1.0f - (float)(app->time - app->flash_at) / 0.5f));
    hud(x);

    /* word panel */
    panel(x->c, L->px, L->py, L->pw, L->ph, 26.0f * L->u, CARD, 0.92f, 12.0f * L->u);
    y = L->py + 18.0f * L->u;
    if (r->category >= 0) snprintf(label, sizeof(label), "%s", hm_category_name(r->category));
    else snprintf(label, sizeof(label), "%s", g->mode == HM_MODE_DUEL ? (g->setter == 0 ? "Kilix's secret word" : "Mochi's secret word") : "Mixed");
    {
        float chip_w = F(text_w(label, L->ts)) + 36.0f * L->u, chip_h = F(16 * L->ts) + 14.0f * L->u;
        char diff[48];
        hm_round_rect(x->c, L->px + 22.0f * L->u, y, chip_w, chip_h, chip_h * 0.5f, TEAL, 1.0f);
        text(x->c, L->px + 22.0f * L->u + 18.0f * L->u, y + 7.0f * L->u, label, WHITE, 1.0f, L->ts);
        unsigned letters = 0, words = 1, k;
        for (k = 0; k < r->len; ++k) {
            if (r->word[k] == ' ') ++words;
            else ++letters;
        }
        if (words > 1)
            snprintf(diff, sizeof(diff), "%s  -  %u words, %u letters", hm_difficulty_name((hm_difficulty)r->difficulty),
                     words, letters);
        else
            snprintf(diff, sizeof(diff), "%s  -  %u letters", hm_difficulty_name((hm_difficulty)r->difficulty), letters);
        text(x->c, L->px + 22.0f * L->u + chip_w + 14.0f * L->u, y + 7.0f * L->u, diff, INK_SOFT, 1.0f, L->ts);
        y += chip_h + 8.0f * L->u;
    }
    kb_h = fminf(L->ph * 0.33f, (L->pw / 10.7f) * 3.3f);
    hint_h = 56.0f * L->u;
    {
        float tiles_h = L->ph - (y - L->py) - kb_h - hint_h - 92.0f * L->u;
        draw_tiles(x, L->px + 24.0f * L->u, y, L->pw - 48.0f * L->u, tiles_h);
        y += tiles_h + 6.0f * L->u;
    }
    /* missed letters */
    {
        float mx = L->px + 24.0f * L->u, mh = 30.0f * L->u;
        unsigned i;
        text(x->c, mx, y + (mh - F(16 * L->ts)) * 0.5f, "MISSED", INK_SOFT, 1.0f, L->ts);
        mx += F(text_w("MISSED ", L->ts)) + 8.0f * L->u;
        for (i = 0; i < r->misses; ++i) {
            char s[2] = {r->miss_order[i], 0};
            float age = (float)(app->time - app->key_at[r->miss_order[i] - 'A']);
            float pop = age < 0.3f ? 1.0f + 0.4f * (1.0f - age / 0.3f) : 1.0f;
            hm_round_rect(x->c, mx, y, mh, mh, mh * 0.25f, 0xf6d7d2, 1.0f);
            hm_font_draw_center(x->c, mx + mh * 0.5f, y + mh * (0.5f - 0.27f * pop), mh * 0.54f * pop, s, RED, 1.0f, 0, 0);
            mx += mh + 6.0f * L->u;
        }
        if (r->misses == 0) text(x->c, mx, y + (mh - F(16 * L->ts)) * 0.5f, "none yet", 0xa79fb5, 1.0f, L->ts);
        {
            unsigned left = hm_round_balloons_left(r);
            char b[32];
            float bw2, bx2;
            snprintf(b, sizeof(b), "%u BALLOON%s LEFT", left, left == 1 ? "" : "S");
            bw2 = hm_font_width(b, mh * 0.5f) + mh * 1.2f;
            bx2 = L->px + L->pw - 24.0f * L->u - bw2;
            if (bx2 > mx + 10.0f * L->u && r->state == HM_ROUND_PLAYING) {
                uint32_t col = left <= 1 ? RED : left == 2 ? ORANGE : TEAL;
                float pulse = left <= 1 && !app->settings.reduced_motion ? 0.75f + 0.25f * sinf((float)app->time * 8.0f) : 1.0f;
                hm_round_rect(x->c, bx2, y, bw2, mh, mh * 0.5f, col, pulse);
                hm_font_draw_center(x->c, bx2 + bw2 * 0.5f, y + mh * 0.25f, mh * 0.5f, b, WHITE, 1.0f, 0, 0);
            }
        }
        y += mh + 16.0f * L->u;
    }
    draw_keyboard(x, L->px + 18.0f * L->u, y, L->pw - 36.0f * L->u, kb_h, app->screen == HM_SCREEN_PLAY, true);
    y += kb_h + 12.0f * L->u;
    {
        bool hints = hm_game_hints_allowed(g) && app->screen == HM_SCREEN_PLAY;
        float bw = fminf((L->pw - 72.0f * L->u) / 2.0f, 300.0f * L->u), bh = fminf(hint_h - 8.0f * L->u, 48.0f * L->u);
        float bx = L->px + (L->pw - bw * 2.0f - 20.0f * L->u) * 0.5f;
        if (g->mode == HM_MODE_DUEL) {
            text_center(x->c, L->px + L->pw * 0.5f, y + 14.0f * L->u, "No hints in two-player games: good luck!",
                        INK_SOFT, 1.0f, L->ts);
        } else if (g->mode != HM_MODE_DEMO) {
            button(x, bx, y, bw, bh, "REVEAL", "1", false, hints && g->yarn > 0, HM_HIT_ACTION, HM_ACT_HINT_REVEAL);
            button(x, bx + bw + 20.0f * L->u, y, bw, bh, "SWEEP", "2", false, hints && g->yarn > 0, HM_HIT_ACTION,
                   HM_ACT_HINT_SWEEP);
        }
    }
    particles(x, true);
    /* points popup */
    if (app->popup.active && app->time - app->popup.at < 1.6) {
        float f = (float)(app->time - app->popup.at) / 1.6f;
        hm_font_draw_center(x->c, L->px + L->pw * 0.5f, L->py + L->ph * 0.3f - f * 80.0f * L->u, 46.0f * L->u,
                            app->popup.text, GOLD, 1.0f - f * f, SHADOW, 3.0f * L->u);
    }
    if (app->screen == HM_SCREEN_DEMO) {
        float bh = 44.0f * L->u, bw = 520.0f * L->u, bx = (F(L->W) - bw) * 0.5f, by = F(L->H) - bh - 16.0f * L->u;
        float pulse = 0.75f + 0.25f * (float)sin(app->time * 3.0);
        hm_round_rect(x->c, bx, by, bw, bh, bh * 0.5f, SHADOW, 0.75f);
        hm_font_draw_center(x->c, bx + bw * 0.5f, by + bh * 0.28f, bh * 0.44f, "DEMO - PRESS ANY KEY", GOLD, pulse, 0, 0);
    }
    if (app->screen == HM_SCREEN_PLAY && r->state != HM_ROUND_PLAYING) result_card(x);
}

/* ---- title -------------------------------------------------------------- */

static void logo(ctx *x, float cx, float y, float size)
{
    const layout *L = &x->L;
    float bob = (float)sin(x->app->time * 1.4) * 4.0f * L->u;
    hm_font_draw_center(x->c, cx, y + bob, size, "KILIX", ORANGE, 1.0f, 0x5a2a10, size * 0.09f);
    hm_font_draw_center(x->c, cx, y + size * 1.25f - bob * 0.5f, size * 0.62f, "HANGMAN", WHITE, 1.0f, TEAL_DARK,
                        size * 0.08f);
    text_center(x->c, cx, y + size * 2.15f, "a balloon word game", 0x2a4a6a, 1.0f, L->ts);
}

static void footer(ctx *x, const char *s)
{
    const layout *L = &x->L;
    float w = F(text_w(s, L->ts)) + 36.0f * L->u, h = 16.0f * L->ts + 12.0f * L->u;
    float y = F(L->H) - h - 6.0f * L->u;
    hm_round_rect(x->c, (F(L->W) - w) * 0.5f, y, w, h, h * 0.5f, 0x1b1630, 0.55f);
    text_center(x->c, F(L->W) * 0.5f, y + 6.0f * L->u, s, WHITE, 0.95f, L->ts);
}

static void draw_title(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    float cardw, cardh, cardx, cardy, rowh, y;
    int i;
    cover(x, HM_IMG_TITLE, 0.0f);
    clouds(x, 0.5f);
    ambient_balloons(x, 0.55f);
    if (L->portrait) {
        cardw = F(L->W) * 0.86f;
        cardx = (F(L->W) - cardw) * 0.5f;
        logo(x, F(L->W) * 0.5f, 30.0f * L->u, 90.0f * L->u);
        cardy = F(L->H) * 0.42f;
    } else {
        cardw = 520.0f * L->u;
        cardx = F(L->W) * 0.74f - cardw * 0.5f;
        logo(x, cardx + cardw * 0.5f, 40.0f * L->u, 96.0f * L->u);
        cardy = 290.0f * L->u;
    }
    rowh = 50.0f * L->u;
    cardh = rowh * F(HM_TITLE_COUNT) + 110.0f * L->u;
    if (cardy + cardh > F(L->H) - 40.0f * L->u) {
        rowh = (F(L->H) - 40.0f * L->u - cardy - 110.0f * L->u) / F(HM_TITLE_COUNT);
        cardh = rowh * F(HM_TITLE_COUNT) + 110.0f * L->u;
    }
    panel(x->c, cardx, cardy, cardw, cardh, 24.0f * L->u, CARD, 0.9f, 12.0f * L->u);
    y = cardy + 18.0f * L->u;
    for (i = 0; i < HM_TITLE_COUNT; ++i) {
        bool sel = i == app->title_row;
        float th = rowh * 0.46f;
        char label[32];
        size_t k;
        snprintf(label, sizeof(label), "%s", hm_title_label((hm_title_item)i));
        for (k = 0; label[k]; ++k)
            if (label[k] >= 'a' && label[k] <= 'z') label[k] = (char)(label[k] - 32);
        if (sel) {
            float pulse = 0.9f + 0.1f * (float)sin(app->time * 4.0);
            hm_round_rect(x->c, cardx + 16.0f * L->u, y, cardw - 32.0f * L->u, rowh - 6.0f * L->u,
                               (rowh - 6.0f * L->u) * 0.5f, ORANGE, pulse);
            draw_balloon(x->c, cardx + 44.0f * L->u, y + rowh * 0.42f + (float)sin(app->time * 3.0) * 2.0f * L->u,
                         rowh * 0.2f, hm_balloon_color((unsigned)i), 1.0f);
        }
        hm_font_draw(x->c, cardx + 72.0f * L->u, y + (rowh - 6.0f * L->u - th) * 0.5f, th, label,
                     sel ? WHITE : INK, 1.0f, 0, 0);
        if (i == HM_TITLE_DAILY) {
            bool done = hm_profile_daily_done(&app->profile, app->today);
            const char *tag = done ? "DONE" : "NEW";
            float tw = hm_font_width(tag, th * 0.6f) + 18.0f * L->u;
            float tx = cardx + cardw - 32.0f * L->u - tw;
            hm_round_rect(x->c, tx, y + rowh * 0.18f, tw, rowh * 0.5f, rowh * 0.25f, done ? GREEN : RED, 1.0f);
            hm_font_draw_center(x->c, tx + tw * 0.5f, y + rowh * 0.18f + (rowh * 0.5f - th * 0.6f) * 0.5f,
                                th * 0.6f, tag, WHITE, 1.0f, 0, 0);
        }
        hm_app_add_hit(app, (int)(cardx + 16.0f * L->u), (int)y, (int)(cardw - 32.0f * L->u), (int)rowh, HM_HIT_ROW, i);
        y += rowh;
    }
    y += 10.0f * L->u;
    text_wrap(x->c, cardx + 24.0f * L->u, y, cardw - 48.0f * L->u, hm_title_blurb((hm_title_item)app->title_row),
              INK_SOFT, 1.0f, L->ts, true);
    footer(x, "Up/Down choose   Enter select   ? help   Esc quit");
}

/* ---- menu screens ------------------------------------------------------- */

/* Background, title and card for menu screens. want is the content height
 * in layout units (0 fills the window); the card is centred. */
static void screen_frame(ctx *x, const char *title, float want, float *cx, float *cy, float *cw, float *ch)
{
    const layout *L = &x->L;
    float top = 90.0f * L->u, avail = F(L->H) - top - 30.0f * L->u;
    cover(x, HM_IMG_SKY_MEADOW, 0.3f);
    clouds(x, 0.6f);
    dim(x, 0x1b1630, 0.25f);
    *cw = fminf(F(L->W) - 40.0f * L->u, 1180.0f * L->u);
    *ch = want > 0.0f ? fminf(avail, want * L->u) : avail;
    *cx = (F(L->W) - *cw) * 0.5f;
    *cy = top + (avail - *ch) * 0.4f;
    hm_font_draw_center(x->c, F(L->W) * 0.5f, *cy - 64.0f * L->u, 42.0f * L->u, title, WHITE, 1.0f, TEAL_DARK,
                        3.5f * L->u);
    panel(x->c, *cx, *cy, *cw, *ch, 24.0f * L->u, CARD, 0.94f, 12.0f * L->u);
}

static void draw_setup(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    float cx, cy, cw, ch, gx, gy, colw, rowh;
    int count = (int)hm_category_count() + 1, rows = (count + 1) / 2, i;
    screen_frame(x, "CLASSIC", 620.0f, &cx, &cy, &cw, &ch);
    gx = cx + 24.0f * L->u;
    gy = cy + 22.0f * L->u;
    colw = (cw - 60.0f * L->u) / 2.0f;
    rowh = fminf(50.0f * L->u, (ch - 150.0f * L->u) / F(rows));
    for (i = 0; i < count; ++i) {
        int col = i / rows, row = i % rows, cat = i - 1;
        float bx = gx + F(col) * (colw + 12.0f * L->u), by = gy + F(row) * rowh;
        bool sel = cat == app->setup_category, focus = sel && !app->setup_on_difficulty;
        bool hover = app->hover_kind == HM_HIT_CATEGORY && app->hover_value == i;
        char n[16];
        uint32_t face = sel ? (focus ? ORANGE : 0xf7c58e) : hover ? 0xfff2dc : 0xf6eddc;
        hm_round_rect(x->c, bx, by, colw, rowh - 6.0f * L->u, 12.0f * L->u, face, 1.0f);
        if (cat >= 0) draw_balloon(x->c, bx + 22.0f * L->u, by + (rowh - 6.0f * L->u) * 0.45f, rowh * 0.17f,
                                   hm_balloon_color((unsigned)cat), 1.0f);
        else yarn_icon(x, bx + 22.0f * L->u, by + (rowh - 6.0f * L->u) * 0.5f, rowh * 0.26f);
        text(x->c, bx + 44.0f * L->u, by + (rowh - 6.0f * L->u - F(16 * L->ts)) * 0.5f, hm_category_name(cat),
             focus ? WHITE : INK, 1.0f, L->ts);
        snprintf(n, sizeof(n), "%u", hm_words_matching(cat, (hm_difficulty)app->setup_difficulty));
        text(x->c, bx + colw - F(text_w(n, L->ts)) - 14.0f * L->u, by + (rowh - 6.0f * L->u - F(16 * L->ts)) * 0.5f,
             n, focus ? WHITE : INK_SOFT, 1.0f, L->ts);
        hm_app_add_hit(app, (int)bx, (int)by, (int)colw, (int)(rowh - 6.0f * L->u), HM_HIT_CATEGORY, i);
    }
    {
        float y = gy + F(rows) * rowh + 10.0f * L->u, bw = (cw - 120.0f * L->u) / 4.0f, bh = 52.0f * L->u;
        float bx = cx + 24.0f * L->u;
        char blurb[128];
        snprintf(blurb, sizeof(blurb), "%s  -  %s", hm_category_name(app->setup_category),
                 hm_category_blurb(app->setup_category));
        text(x->c, bx, y, blurb, INK_SOFT, 1.0f, L->ts);
        y += 30.0f * L->u;
        for (i = 0; i < HM_DIFF_COUNT; ++i) {
            char lab[32];
            bool sel = i == app->setup_difficulty;
            snprintf(lab, sizeof(lab), "%s %u", hm_difficulty_name((hm_difficulty)i), hm_balloons_for((hm_difficulty)i));
            button(x, bx + F(i) * (bw + 12.0f * L->u), y, bw, bh, lab, NULL, sel, true, HM_HIT_DIFFICULTY, i);
            if (sel && app->setup_on_difficulty)
                sr_stroke_round_rect(x->c, bx + F(i) * (bw + 12.0f * L->u) - 3.0f * L->u, y - 3.0f * L->u,
                                     bw + 6.0f * L->u, bh + 6.0f * L->u, bh * 0.32f, 3.0f * L->u, TEAL, 1.0f);
        }
        button(x, cx + cw - 24.0f * L->u - bw, y, bw, bh, "START", "ENTER", true, true, HM_HIT_ACTION, HM_ACT_CONFIRM);
    }
    footer(x, "Arrows choose   Enter start   Esc back   (numbers show words at this difficulty)");
}

static void draw_entry(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    const hm_game *g = &app->game;
    float cx, cy, cw, ch, y, av = 110.0f * L->u;
    char line[128], shown[HM_MAX_WORD + 1];
    const char *setter = g->setter == 0 ? "Kilix" : "Mochi", *guesser = g->setter == 0 ? "Mochi" : "Kilix";
    unsigned i;
    screen_frame(x, "TWO PLAYERS", 0.0f, &cx, &cy, &cw, &ch);
    blit_image(x, g->setter == 0 ? HM_IMG_AVATAR_KILIX : HM_IMG_AVATAR_MOCHI, cx + 30.0f * L->u, cy + 24.0f * L->u,
               av, av, 1.0f);
    y = cy + 34.0f * L->u;
    snprintf(line, sizeof(line), "%s, type a secret word or phrase for %s.", setter, guesser);
    hm_font_draw(x->c, cx + av + 56.0f * L->u, y, 24.0f * L->u, setter, ORANGE, 1.0f, 0, 0);
    text(x->c, cx + av + 56.0f * L->u, y + 40.0f * L->u, line, INK, 1.0f, L->ts);
    snprintf(line, sizeof(line), "%s, no peeking! Round %u   Kilix %u  -  Mochi %u", guesser, g->duel_round + 1u,
             g->duel_score[0], g->duel_score[1]);
    text(x->c, cx + av + 56.0f * L->u, y + 70.0f * L->u, line, INK_SOFT, 1.0f, L->ts);
    y = cy + av + 60.0f * L->u;
    for (i = 0; i < app->entry_len; ++i) shown[i] = app->entry_visible || app->entry[i] == ' ' ? app->entry[i] : '*';
    shown[i] = '\0';
    {
        float bh = 80.0f * L->u, bx = cx + 40.0f * L->u, bw = cw - 80.0f * L->u, th = 44.0f * L->u;
        float tw = hm_font_width(shown, th), caret;
        bool err = app->entry_error[0] && app->time - app->entry_error_at < 2.5;
        float shake = err && app->time - app->entry_error_at < 0.3 ? sinf((float)app->time * 80.0f) * 8.0f * L->u : 0.0f;
        while (tw > bw - 40.0f * L->u && th > 12.0f) th *= 0.9f, tw = hm_font_width(shown, th);
        hm_round_rect(x->c, bx + shake, y, bw, bh, 18.0f * L->u, WHITE, 1.0f);
        sr_stroke_round_rect(x->c, bx + shake, y, bw, bh, 18.0f * L->u, 3.0f * L->u, err ? RED : TEAL, 1.0f);
        hm_font_draw(x->c, bx + 20.0f * L->u + shake, y + (bh - th) * 0.5f, th, shown, TEAL_DARK, 1.0f, 0, 0);
        caret = bx + 24.0f * L->u + tw + shake;
        if (fmod(app->time, 1.0) < 0.6) sr_fill_rect(x->c, caret, y + bh * 0.2f, 4.0f * L->u, bh * 0.6f, ORANGE, 1.0f);
        y += bh + 14.0f * L->u;
        if (err) text(x->c, bx, y, app->entry_error, RED, 1.0f, L->ts);
        else text(x->c, bx, y, app->entry_visible ? "Tab hides the word" : "Tab shows the word", INK_SOFT, 1.0f, L->ts);
        y += 34.0f * L->u;
    }
    draw_keyboard(x, cx + 60.0f * L->u, y, cw - 120.0f * L->u, fminf(ch - (y - cy) - 100.0f * L->u, 200.0f * L->u),
                  true, false);
    {
        float bw = 240.0f * L->u, bh = 52.0f * L->u, by = cy + ch - bh - 20.0f * L->u;
        button(x, cx + 40.0f * L->u, by, bw, bh, "ERASE", "BKSP", false, true, HM_HIT_ACTION, HM_ACT_ERASE);
        button(x, cx + 40.0f * L->u + bw + 16.0f * L->u, by, bw, bh, "SHOW/HIDE", "TAB", false, true, HM_HIT_ACTION,
               HM_ACT_TOGGLE);
        button(x, cx + cw - 40.0f * L->u - bw, by, bw, bh, "DONE", "ENTER", true, true, HM_HIT_ACTION, HM_ACT_CONFIRM);
    }
    footer(x, "Letters and spaces only   Enter done   Esc menu");
}

static void stat_box(ctx *x, float bx, float by, float bw, float bh, const char *value, const char *label)
{
    const layout *L = &x->L;
    hm_round_rect(x->c, bx, by, bw, bh, 14.0f * L->u, 0xf6eddc, 1.0f);
    hm_font_draw_center(x->c, bx + bw * 0.5f, by + bh * 0.16f, bh * 0.36f, value, TEAL_DARK, 1.0f, 0, 0);
    {
        /* long labels in narrow boxes shrink rather than run into their neighbours */
        float ls = fminf(L->ts, (bw - 10.0f * L->u) / (8.0f * F(strlen(label))));
        text_center(x->c, bx + bw * 0.5f, by + bh * 0.66f, label, INK_SOFT, 1.0f, fmaxf(ls, 0.6f));
    }
}

static void draw_stats(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    const hm_profile *p = &app->profile;
    float cx, cy, cw, ch, bw, bh = 96.0f * L->u, y;
    char v[32];
    uint32_t played = 0, won = 0, maxd = 1;
    unsigned i;
    screen_frame(x, "STATISTICS", 500.0f, &cx, &cy, &cw, &ch);
    for (i = 0; i < HM_STATS_MODES; ++i) played += p->modes[i].played, won += p->modes[i].won;
    bw = (cw - 48.0f * L->u - 5.0f * 12.0f * L->u) / 6.0f;
    y = cy + 24.0f * L->u;
    snprintf(v, sizeof(v), "%u", played);
    stat_box(x, cx + 24.0f * L->u, y, bw, bh, v, "Played");
    snprintf(v, sizeof(v), "%u%%", played ? (unsigned)(won * 100u / played) : 0u);
    stat_box(x, cx + 24.0f * L->u + (bw + 12.0f * L->u), y, bw, bh, v, "Won");
    snprintf(v, sizeof(v), "%u", p->modes[0].streak);
    stat_box(x, cx + 24.0f * L->u + 2.0f * (bw + 12.0f * L->u), y, bw, bh, v, "Streak");
    snprintf(v, sizeof(v), "%u", p->modes[0].best_streak);
    stat_box(x, cx + 24.0f * L->u + 3.0f * (bw + 12.0f * L->u), y, bw, bh, v, "Best streak");
    snprintf(v, sizeof(v), "%u", p->daily_streak);
    stat_box(x, cx + 24.0f * L->u + 4.0f * (bw + 12.0f * L->u), y, bw, bh, v, "Daily streak");
    snprintf(v, sizeof(v), "%u", p->climb_best_altitude);
    stat_box(x, cx + 24.0f * L->u + 5.0f * (bw + 12.0f * L->u), y, bw, bh, v, "Best altitude");
    y += bh + 26.0f * L->u;
    hm_font_draw(x->c, cx + 24.0f * L->u, y, 22.0f * L->u, "MISSES PER SOLVED WORD", INK, 1.0f, 0, 0);
    y += 40.0f * L->u;
    for (i = 0; i <= HM_MAX_BALLOONS; ++i)
        if (p->distribution[i] > maxd) maxd = p->distribution[i];
    {
        float half = (cw - 72.0f * L->u) * 0.55f, rh = fminf(30.0f * L->u, (ch - (y - cy) - 30.0f * L->u) / 10.0f);
        float bs = fmaxf(0.6f, fminf(L->ts, (rh - 2.0f) / 16.0f)); /* bar labels fit their rows */
        for (i = 0; i < HM_MAX_BALLOONS; ++i) {
            float w = fmaxf(28.0f * L->u, half * F(p->distribution[i]) / F(maxd));
            snprintf(v, sizeof(v), "%u", i);
            text(x->c, cx + 30.0f * L->u, y + F(i) * rh + (rh - 16.0f * bs) * 0.5f, v, INK, 1.0f, bs);
            hm_round_rect(x->c, cx + 60.0f * L->u, y + F(i) * rh + 3.0f * L->u, w, rh - 6.0f * L->u,
                               6.0f * L->u, p->distribution[i] ? hm_balloon_color(i) : 0xd9d0c2, 1.0f);
            snprintf(v, sizeof(v), "%u", p->distribution[i]);
            text(x->c, cx + 60.0f * L->u + w - F(text_w(v, bs)) - 8.0f * L->u,
                 y + F(i) * rh + (rh - 16.0f * bs) * 0.5f, v, WHITE, 1.0f, bs);
        }
        {
            float rx = cx + 60.0f * L->u + half + 40.0f * L->u, ry = y;
            float avail = cx + cw - 24.0f * L->u - rx, rs, step;
            static const char *const names[HM_STATS_MODES] = {"Classic", "Sky Climb", "Daily", "Two Players"};
            char line[HM_STATS_MODES + 3][96];
            unsigned best = 0, bestc = 0, n = 0, longest = 1;
            /* the long form needs about 32 columns; narrow windows get a compact one */
            bool compact = avail < 32.0f * 8.0f * L->ts;
            for (i = 0; i < HM_STATS_MODES; ++i) {
                if (compact) snprintf(line[n++], sizeof(line[0]), "%-11s %u/%u won", names[i], p->modes[i].won,
                                      p->modes[i].played);
                else snprintf(line[n++], sizeof(line[0]), "%-12s %4u played  %4u won", names[i], p->modes[i].played,
                              p->modes[i].won);
            }
            snprintf(line[n++], sizeof(line[0]), "%s  %u%%", compact ? "Accuracy" : "Letter accuracy",
                     p->letters_guessed ? (unsigned)(p->letters_hit * 100u / p->letters_guessed) : 0u);
            snprintf(line[n++], sizeof(line[0]), compact ? "Hints %u  Yarn %u" : "Hints used  %u    Yarn balls  %u",
                     p->hints_used, p->yarn);
            for (i = 0; i < hm_category_count() && i < HM_STATS_CATEGORIES; ++i)
                if (p->category_wins[i] > best) best = p->category_wins[i], bestc = i;
            if (best) snprintf(line[n++], sizeof(line[0]), "%s  %s", compact ? "Top pack" : "Favourite pack",
                               hm_category_name((int)bestc));
            else snprintf(line[n++], sizeof(line[0]), "%s  -", compact ? "Top pack" : "Favourite pack");
            for (i = 0; i < n; ++i)
                if (strlen(line[i]) > longest) longest = (unsigned)strlen(line[i]);
            rs = fmaxf(0.6f, fminf(L->ts, avail / (8.0f * F(longest))));
            step = fmaxf(26.0f * L->u, 18.0f * rs);
            for (i = 0; i < n; ++i) {
                if (i == HM_STATS_MODES) ry += 10.0f * L->u;
                text(x->c, rx, ry, line[i], INK, 1.0f, rs);
                ry += step;
            }
        }
    }
    footer(x, "Enter or Esc to return");
}

static void draw_scores(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    float cx, cy, cw, ch, rh, y;
    unsigned i;
    screen_frame(x, "SKY CLIMB HIGH SCORES", 560.0f, &cx, &cy, &cw, &ch);
    rh = fminf(56.0f * L->u, (ch - 90.0f * L->u) / F(HM_SCORE_ROWS + 1));
    y = cy + 30.0f * L->u;
    text(x->c, cx + 80.0f * L->u, y, "RANK   NAME", INK_SOFT, 1.0f, L->ts);
    text(x->c, cx + cw * 0.52f, y, "SCORE", INK_SOFT, 1.0f, L->ts);
    text(x->c, cx + cw * 0.75f, y, "ALTITUDE", INK_SOFT, 1.0f, L->ts);
    y += rh * 0.8f;
    for (i = 0; i < HM_SCORE_ROWS; ++i) {
        const hm_score_row *row = &app->profile.scores[i];
        char v[32];
        bool mine = (int)i == app->record_rank;
        float th = rh * 0.44f;
        if (mine) {
            float pulse = 0.85f + 0.15f * (float)sin(app->time * 5.0);
            hm_round_rect(x->c, cx + 40.0f * L->u, y, cw - 80.0f * L->u, rh - 6.0f * L->u, 14.0f * L->u, GOLD, pulse);
        }
        draw_balloon(x->c, cx + 60.0f * L->u, y + rh * 0.42f, rh * 0.16f, hm_balloon_color(i), 1.0f);
        snprintf(v, sizeof(v), "%u", i + 1u);
        hm_font_draw(x->c, cx + 90.0f * L->u, y + (rh - 6.0f * L->u - th) * 0.5f, th, v, INK_SOFT, 1.0f, 0, 0);
        hm_font_draw(x->c, cx + 150.0f * L->u, y + (rh - 6.0f * L->u - th) * 0.5f, th, row->name, INK, 1.0f, 0, 0);
        snprintf(v, sizeof(v), "%u", row->score);
        hm_font_draw(x->c, cx + cw * 0.52f, y + (rh - 6.0f * L->u - th) * 0.5f, th, v, TEAL_DARK, 1.0f, 0, 0);
        snprintf(v, sizeof(v), "%u", row->altitude);
        hm_font_draw(x->c, cx + cw * 0.75f, y + (rh - 6.0f * L->u - th) * 0.5f, th, v, INK, 1.0f, 0, 0);
        y += rh;
    }
    footer(x, "Enter or Esc to return");
}

static void draw_initials(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    float cx, cy, cw, ch, bs = 110.0f * L->u, y;
    char line[96];
    unsigned i;
    screen_frame(x, "NEW HIGH SCORE!", 560.0f, &cx, &cy, &cw, &ch);
    particles(x, true);
    y = cy + 30.0f * L->u;
    snprintf(line, sizeof(line), "Score %u  -  altitude %u  -  rank %d", app->game.score, app->game.altitude,
             app->record_rank + 1);
    text_center(x->c, cx + cw * 0.5f, y, line, INK, 1.0f, L->ts);
    text_center(x->c, cx + cw * 0.5f, y + 30.0f * L->u, "Type your initials, then press Enter", INK_SOFT, 1.0f, L->ts);
    y += 80.0f * L->u;
    for (i = 0; i < 3; ++i) {
        float bx = cx + cw * 0.5f - bs * 1.65f + F(i) * bs * 1.1f;
        char s[2] = {app->initials[i], 0};
        bool cur = i == app->initials_pos;
        hm_round_rect(x->c, bx, y, bs, bs * 1.2f, 18.0f * L->u, cur ? 0xfff0c8 : WHITE, 1.0f);
        sr_stroke_round_rect(x->c, bx, y, bs, bs * 1.2f, 18.0f * L->u, 4.0f * L->u, cur ? ORANGE : 0xd7c9b2, 1.0f);
        hm_font_draw_center(x->c, bx + bs * 0.5f, y + bs * 0.25f, bs * 0.65f, s, TEAL_DARK, 1.0f, 0, 0);
    }
    y += bs * 1.2f + 30.0f * L->u;
    draw_keyboard(x, cx + 60.0f * L->u, y, cw - 120.0f * L->u, fminf(ch - (y - cy) - 30.0f * L->u, 200.0f * L->u),
                  true, false);
    footer(x, "Letters type   Up/Down change   Left/Right move   Enter done");
}

static void draw_daily_done(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    const hm_profile *p = &app->profile;
    float cx, cy, cw, ch, y, r = 22.0f * L->u;
    char line[160];
    int left = 86400 - app->seconds_into_day;
    unsigned i;
    screen_frame(x, "DAILY WORD", 500.0f, &cx, &cy, &cw, &ch);
    {
        /* Kilix beside the result: cheering, or floating down under the umbrella */
        hm_image_id pose = !hm_profile_daily_done(p, app->today) ? HM_IMG_KILIX_IDLE
                           : p->daily_last_won                  ? HM_IMG_KILIX_CHEER
                                                                : HM_IMG_KILIX_UMBRELLA;
        float s = fminf(ch * 0.55f, cw * 0.2f), bob = 6.0f * L->u * (float)sin(app->time * 1.6);
        if (cw > 760.0f * L->u) blit_image(x, pose, cx + 24.0f * L->u, cy + ch - s - 20.0f * L->u + bob, s, s, 1.0f);
    }
    y = cy + 34.0f * L->u;
    if (hm_profile_daily_done(p, app->today)) {
        hm_font_draw_center(x->c, cx + cw * 0.5f, y, 34.0f * L->u, p->daily_last_won ? "SOLVED TODAY!" : "NOT TODAY...",
                            p->daily_last_won ? GREEN : LILAC, 1.0f, 0, 0);
        y += 60.0f * L->u;
        {
            float th = fminf(48.0f * L->u, (cw - 80.0f * L->u) / (F(strlen(p->daily_last_word)) * 6.0f / 7.0f));
            hm_font_draw_center(x->c, cx + cw * 0.5f, y, th, p->daily_last_word, TEAL_DARK, 1.0f, 0, 0);
            y += th + 30.0f * L->u;
        }
        for (i = 0; i < p->daily_last_balloons; ++i) {
            float bx = cx + cw * 0.5f + (F(i) - F(p->daily_last_balloons - 1u) * 0.5f) * r * 2.6f;
            bool kept = p->daily_last_won && i < (unsigned)(p->daily_last_balloons - p->daily_last_misses);
            if (kept) draw_balloon(x->c, bx, y + r, r, hm_balloon_color(i), 1.0f);
            else sr_ring(x->c, bx, y + r, r * 0.8f, 3.0f * L->u, 0xc9b9b0, 1.0f);
        }
        y += r * 3.4f;
        hm_profile_daily_summary(p, line, sizeof(line));
        text_center(x->c, cx + cw * 0.5f, y, line, INK, 1.0f, L->ts);
        y += 30.0f * L->u;
        if (p->daily_last_misses_text[0]) {
            snprintf(line, sizeof(line), "Missed letters: %s", p->daily_last_misses_text);
            text_center(x->c, cx + cw * 0.5f, y, line, INK_SOFT, 1.0f, L->ts);
        }
    } else {
        hm_font_draw_center(x->c, cx + cw * 0.5f, y, 34.0f * L->u, "TODAY'S WORD IS WAITING", ORANGE, 1.0f, 0, 0);
        y += 60.0f * L->u;
    }
    y += 50.0f * L->u;
    snprintf(line, sizeof(line), "Daily streak %u   Best %u   Played %u   Won %u", p->daily_streak, p->daily_best,
             p->daily_played, p->daily_won);
    text_center(x->c, cx + cw * 0.5f, y, line, INK, 1.0f, L->ts);
    y += 40.0f * L->u;
    if (left < 0) left = 0;
    snprintf(line, sizeof(line), "NEXT WORD IN %02d:%02d:%02d", left / 3600, (left / 60) % 60, left % 60);
    hm_font_draw_center(x->c, cx + cw * 0.5f, y, 28.0f * L->u, line, TEAL, 1.0f, 0, 0);
    footer(x, "Enter or Esc to return");
}

/* ---- overlays ---------------------------------------------------------- */

static void overlay_card(ctx *x, float w, float h, const char *title, float *cx, float *cy)
{
    const layout *L = &x->L;
    dim(x, 0x120e20, 0.55f);
    w = fminf(w, F(L->W) - 30.0f * L->u);
    h = fminf(h, F(L->H) - 30.0f * L->u);
    *cx = (F(L->W) - w) * 0.5f;
    *cy = (F(L->H) - h) * 0.5f;
    panel(x->c, *cx, *cy, w, h, 24.0f * L->u, CARD, 1.0f, 14.0f * L->u);
    hm_round_rect(x->c, *cx, *cy, w, 68.0f * L->u, 24.0f * L->u, TEAL, 1.0f);
    sr_fill_rect(x->c, *cx, *cy + 44.0f * L->u, w, 24.0f * L->u, TEAL, 1.0f);
    hm_font_draw_center(x->c, *cx + w * 0.5f, *cy + 20.0f * L->u, 30.0f * L->u, title, WHITE, 1.0f, TEAL_DARK, 2.0f * L->u);
}

static void menu_rows(ctx *x, float cx, float y, float w, float rowh, int count, int sel, const char *(*label)(int))
{
    int i;
    const layout *L = &x->L;
    for (i = 0; i < count; ++i) {
        float th = rowh * 0.44f;
        char lab[40];
        size_t k;
        snprintf(lab, sizeof(lab), "%s", label(i));
        for (k = 0; lab[k]; ++k)
            if (lab[k] >= 'a' && lab[k] <= 'z') lab[k] = (char)(lab[k] - 32);
        if (i == sel)
            hm_round_rect(x->c, cx + 20.0f * L->u, y, w - 40.0f * L->u, rowh - 8.0f * L->u,
                               (rowh - 8.0f * L->u) * 0.5f, ORANGE, 1.0f);
        hm_font_draw_center(x->c, cx + w * 0.5f, y + (rowh - 8.0f * L->u - th) * 0.5f, th, lab, i == sel ? WHITE : INK,
                            1.0f, 0, 0);
        hm_app_add_hit(x->app, (int)(cx + 20.0f * L->u), (int)y, (int)(w - 40.0f * L->u), (int)rowh, HM_HIT_ROW, i);
        y += rowh;
    }
}

static const char *pause_label(int i)
{
    return hm_pause_label(i);
}

static const char *quit_label(int i)
{
    return i == 0 ? "Quit" : "Keep playing";
}

static void draw_help(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    float cx, cy, w = 980.0f * L->u, h = 640.0f * L->u, y;
    static const char *const titles[HM_HELP_PAGES] = {"HOW TO PLAY", "GAME MODES", "HINTS AND SCORING", "CONTROLS"};
    char t[48];
    snprintf(t, sizeof(t), "%s  %d/%d", titles[app->help_page], app->help_page + 1, HM_HELP_PAGES);
    overlay_card(x, w, h, t, &cx, &cy);
    w = fminf(w, F(L->W) - 30.0f * L->u);
    h = fminf(h, F(L->H) - 30.0f * L->u);
    y = cy + 96.0f * L->u;
    {
        /* shrink the text to fit, within reason, then scroll what still does not */
        const char *page = hm_help_page_text(app->help_page);
        float tw = w - 90.0f * L->u, avail = cy + h - 50.0f * L->u - 22.0f * L->u - 14.0f * L->u - y;
        float s = L->ts, floor_s = fmaxf(1.0f, L->ts * 0.72f), lh;
        int lines = wrap_lines(tw, page, s), visible;
        int cx0 = x->c->clip_x0, cy0 = x->c->clip_y0, cx1 = x->c->clip_x1, cy1 = x->c->clip_y1;
        while (F(lines) * 18.0f * s > avail && s > floor_s) {
            s = fmaxf(floor_s, s - 0.05f);
            lines = wrap_lines(tw, page, s);
        }
        lh = 18.0f * s;
        visible = (int)(avail / lh);
        if (visible < 1) visible = 1;
        app->help_scroll_max = lines > visible ? lines - visible : 0;
        if (app->help_scroll > app->help_scroll_max) app->help_scroll = app->help_scroll_max;
        if (app->help_scroll < 0) app->help_scroll = 0;
        sr_canvas_set_clip(x->c, (int)cx, (int)y, (int)w, (int)(F(visible) * lh));
        text_wrap(x->c, cx + 40.0f * L->u, y - F(app->help_scroll) * lh, tw, page, INK, 1.0f, s, false);
        x->c->clip_x0 = cx0;
        x->c->clip_y0 = cy0;
        x->c->clip_x1 = cx1;
        x->c->clip_y1 = cy1;
        if (app->help_scroll_max > 0) {
            float track = F(visible) * lh, bx = cx + w - 30.0f * L->u;
            float thumb = fmaxf(24.0f * L->u, track * F(visible) / F(lines));
            float ty = y + (track - thumb) * F(app->help_scroll) / F(app->help_scroll_max);
            hm_round_rect(x->c, bx, y, 8.0f * L->u, track, 4.0f * L->u, 0xe6dccb, 1.0f);
            hm_round_rect(x->c, bx, ty, 8.0f * L->u, thumb, 4.0f * L->u, TEAL, 1.0f);
        }
    }
    {
        float bw = 200.0f * L->u, bh = 50.0f * L->u, by = cy + h - bh - 22.0f * L->u;
        button(x, cx + 30.0f * L->u, by, bw, bh, "BACK", "LEFT", false, app->help_page > 0, HM_HIT_ACTION, HM_ACT_LEFT);
        button(x, cx + w * 0.5f - bw * 0.5f, by, bw, bh, "CLOSE", "ESC", false, true, HM_HIT_ACTION, HM_ACT_BACK);
        button(x, cx + w - 30.0f * L->u - bw, by, bw, bh, "NEXT", "RIGHT", true, app->help_page < HM_HELP_PAGES - 1,
               HM_HIT_ACTION, HM_ACT_RIGHT);
    }
}

static void draw_settings(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    float cx, cy, w = 860.0f * L->u, h = 640.0f * L->u, y, rowh;
    int i;
    overlay_card(x, w, h, "SETTINGS", &cx, &cy);
    w = fminf(w, F(L->W) - 30.0f * L->u);
    h = fminf(h, F(L->H) - 30.0f * L->u);
    rowh = fminf(54.0f * L->u, (h - 120.0f * L->u) / F(HM_SET_COUNT));
    y = cy + 88.0f * L->u;
    for (i = 0; i < HM_SET_COUNT; ++i) {
        bool sel = i == app->settings_row;
        char v[64];
        float ty = y + (rowh - 8.0f * L->u - F(16 * L->ts)) * 0.5f;
        if (sel) hm_round_rect(x->c, cx + 20.0f * L->u, y, w - 40.0f * L->u, rowh - 8.0f * L->u, 14.0f * L->u,
                                    0xffe7c2, 1.0f);
        if (i == HM_SET_BACK) {
            hm_font_draw_center(x->c, cx + w * 0.5f, y + (rowh - 8.0f * L->u - rowh * 0.4f) * 0.5f, rowh * 0.4f, "BACK",
                                sel ? ORANGE : INK, 1.0f, 0, 0);
            hm_app_add_hit(app, (int)(cx + 20.0f * L->u), (int)y, (int)(w - 40.0f * L->u), (int)rowh, HM_HIT_ROW, i);
            break;
        }
        text(x->c, cx + 44.0f * L->u, ty, hm_setting_label((hm_setting_row)i), INK, 1.0f, L->ts);
        hm_setting_value(app, (hm_setting_row)i, v, sizeof(v));
        if (i <= HM_SET_SFX) {
            float bx = cx + w * 0.45f, bw = w * 0.34f;
            int vol = i == HM_SET_MASTER ? app->settings.master : i == HM_SET_MUSIC ? app->settings.music : app->settings.sfx;
            hm_round_rect(x->c, bx, y + rowh * 0.32f, bw, rowh * 0.2f, rowh * 0.1f, 0xe3d6c0, 1.0f);
            hm_round_rect(x->c, bx, y + rowh * 0.32f, bw * F(vol) / 10.0f, rowh * 0.2f, rowh * 0.1f, TEAL, 1.0f);
            sr_fill_circle(x->c, bx + bw * F(vol) / 10.0f, y + rowh * 0.42f, rowh * 0.18f, sel ? ORANGE : TEAL_DARK, 1.0f);
            text(x->c, bx + bw + 24.0f * L->u, ty, v, INK, 1.0f, L->ts);
        } else {
            text(x->c, cx + w * 0.45f, ty, v, sel ? ORANGE : TEAL_DARK, 1.0f, L->ts);
        }
        hm_app_add_hit(app, (int)(cx + 20.0f * L->u), (int)y, (int)(w * 0.42f), (int)rowh, HM_HIT_ADJUST, i * 2);
        hm_app_add_hit(app, (int)(cx + w * 0.42f), (int)y, (int)(w * 0.56f), (int)rowh, HM_HIT_ADJUST, i * 2 + 1);
        y += rowh;
    }
    text_center(x->c, cx + w * 0.5f, cy + h - 30.0f * L->u, "Up/Down choose   Left/Right change   Esc back", INK_SOFT,
                1.0f, L->ts);
}

static void draw_overlay(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    float cx, cy;
    switch (app->overlay) {
    case HM_OVERLAY_PAUSE:
        overlay_card(x, 520.0f * L->u, 120.0f * L->u + 60.0f * L->u * HM_PAUSE_ROWS, "PAUSED", &cx, &cy);
        menu_rows(x, cx, cy + 90.0f * L->u, fminf(520.0f * L->u, F(L->W) - 30.0f * L->u), 60.0f * L->u, HM_PAUSE_ROWS,
                  app->pause_row, pause_label);
        break;
    case HM_OVERLAY_HELP: draw_help(x); break;
    case HM_OVERLAY_SETTINGS: draw_settings(x); break;
    case HM_OVERLAY_CONFIRM_QUIT:
        overlay_card(x, 480.0f * L->u, 290.0f * L->u, "LEAVE THE SKY?", &cx, &cy);
        text_center(x->c, F(L->W) * 0.5f, cy + 92.0f * L->u, "Your progress is saved.", INK_SOFT, 1.0f, L->ts);
        menu_rows(x, cx, cy + 130.0f * L->u, fminf(480.0f * L->u, F(L->W) - 30.0f * L->u), 60.0f * L->u, 2,
                  app->menu_row, quit_label);
        break;
    default: break;
    }
}

static void draw_toast(ctx *x)
{
    hm_app *app = x->app;
    const layout *L = &x->L;
    float age = (float)(app->time - app->toast_at), a, w, h = F(16 * L->ts) + 20.0f * L->u, y;
    if (!app->toast[0] || age > 2.6f || age < 0.0f) return;
    a = clampf(age / 0.15f, 0.0f, 1.0f) * clampf((2.6f - age) / 0.4f, 0.0f, 1.0f);
    w = F(text_w(app->toast, L->ts)) + 44.0f * L->u;
    y = L->hud_h + 14.0f * L->u - (1.0f - ease_out(age / 0.25f)) * 20.0f * L->u;
    if (!L->portrait && hm_app_showing_play(app)) {
        float cx = L->px + L->pw * 0.5f;
        y = L->py - h * 0.5f;
        hm_round_rect(x->c, cx - w * 0.5f, y, w, h, h * 0.5f, 0x2b2340, 0.88f * a);
        text_center(x->c, cx, y + 10.0f * L->u, app->toast, GOLD, a, L->ts);
        return;
    }
    hm_round_rect(x->c, (F(L->W) - w) * 0.5f, y, w, h, h * 0.5f, 0x2b2340, 0.88f * a);
    text_center(x->c, F(L->W) * 0.5f, y + 10.0f * L->u, app->toast, GOLD, a, L->ts);
}

/* Below this the layout cannot fit the keyboard; ask for more room. */
static void too_small(ctx *x)
{
    const layout *L = &x->L;
    float W = F(L->W), H = F(L->H), th = fminf(W / 14.0f, H / 5.0f);
    int y;
    for (y = 0; y < L->H; ++y) sr_fill_rect(x->c, 0, F(y), W, 1.0f, sr_mix(0x6fb6ef, 0xd8eeff, F(y) / H), 1.0f);
    draw_balloon(x->c, W * 0.5f, H * 0.28f, fminf(W, H) * 0.12f, hm_balloon_color(0), 1.0f);
    hm_font_draw_center(x->c, W * 0.5f, H * 0.52f, th, "TOO SMALL", INK, 1.0f, 0, 0);
    hm_font_draw_center(x->c, W * 0.5f, H * 0.52f + th * 1.6f, th * 0.55f, "PLEASE ENLARGE", INK_SOFT, 1.0f, 0, 0);
}

/* Keeps click regions inside the frame (extreme aspect ratios). */
static void clip_hits(hm_app *app, int w, int h)
{
    unsigned i, n = 0;
    for (i = 0; i < app->hit_count; ++i) {
        hm_hit t = app->hits[i];
        int x1 = t.x + t.w, y1 = t.y + t.h;
        if (t.x < 0) t.x = 0;
        if (t.y < 0) t.y = 0;
        if (x1 > w) x1 = w;
        if (y1 > h) y1 = h;
        t.w = x1 - t.x;
        t.h = y1 - t.y;
        if (t.w > 0 && t.h > 0) app->hits[n++] = t;
    }
    app->hit_count = n;
}

void hm_render_frame(hm_renderer *r, hm_app *app, sr_canvas *canvas)
{
    g_text_r = r;
    ctx x;
    memset(&x, 0, sizeof(x));
    x.r = r;
    x.app = app;
    x.c = canvas;
    compute_layout(&x.L, canvas->w, canvas->h);
    hm_app_clear_hits(app);
    sr_canvas_reset_clip(canvas);
    if (canvas->w < HM_MIN_WIDTH || canvas->h < HM_MIN_HEIGHT) {
        too_small(&x);
        return;
    }
    switch (app->screen) {
    case HM_SCREEN_TITLE: draw_title(&x); break;
    case HM_SCREEN_SETUP: draw_setup(&x); break;
    case HM_SCREEN_ENTRY: draw_entry(&x); break;
    case HM_SCREEN_STATS: draw_stats(&x); break;
    case HM_SCREEN_SCORES: draw_scores(&x); break;
    case HM_SCREEN_INITIALS: draw_initials(&x); break;
    case HM_SCREEN_DAILY_DONE: draw_daily_done(&x); break;
    case HM_SCREEN_PLAY:
    case HM_SCREEN_DEMO:
    default: draw_play(&x); break;
    }
    if (app->overlay != HM_OVERLAY_NONE) {
        /* overlays own the pointer: drop the hits beneath them */
        hm_app_clear_hits(app);
        draw_overlay(&x);
    }
    draw_toast(&x);
    {
        float f = hm_app_fade(app);
        if (f < 1.0f) dim(&x, 0x0e0b18, 0.75f * (1.0f - f));
    }
    clip_hits(app, canvas->w, canvas->h);
}
