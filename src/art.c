#include "hm_paths.h"
#include "hm_font.h"
#include "hm_render.h"

#include "kilix_assets.h"

#include <stdlib.h>
#include <string.h>

static const char *const paths[HM_IMG_COUNT] = {
    "assets/art/sky_meadow.png",   "assets/art/sky_sunset.png",  "assets/art/sky_night.png",
    "assets/art/title.png",        "assets/art/kilix_idle.png",  "assets/art/kilix_worried.png",
    "assets/art/kilix_cheer.png",  "assets/art/kilix_umbrella.png", "assets/art/mochi_idle.png",
    "assets/art/cloud_a.png",      "assets/art/cloud_b.png",     "assets/art/cloud_c.png",
    "assets/art/yarn.png",         "assets/art/avatar_kilix.png", "assets/art/avatar_mochi.png",
    "assets/art/icon.png",
    "assets/art/balloon_1.png",
    "assets/art/balloon_2.png",
    "assets/art/balloon_3.png",
    "assets/art/balloon_4.png",
    "assets/art/balloon_5.png",
    "assets/art/balloon_6.png",
    "assets/art/balloon_7.png",
    "assets/art/balloon_8.png",
    "assets/art/balloon_9.png",

};

const char *hm_image_path(hm_image_id id)
{
    return id < HM_IMG_COUNT ? paths[id] : NULL;
}

/* Straight-alpha RGBA8 -> premultiplied 0xAARRGGBB canvas. */
static bool load_canvas(sr_canvas *canvas, const char *relative)
{
    char path[4096];
    kilix_asset_limits limits;
    kilix_asset_image image = {0};
    uint32_t x, y;
    kilix_asset_limits_init(&limits);
    if (!hm_data_path(relative, path, sizeof(path))) return false;
    if (kilix_asset_image_load_png(&image, path, &limits) != KILIX_ASSET_OK) return false;
    if (!sr_canvas_init(canvas, (int)image.width, (int)image.height)) {
        kilix_asset_image_clear(&image);
        return false;
    }
    for (y = 0; y < image.height; ++y) {
        const uint8_t *row = image.pixels + (size_t)y * image.stride;
        for (x = 0; x < image.width; ++x) {
            uint32_t r = row[4 * x], g = row[4 * x + 1], b = row[4 * x + 2], a = row[4 * x + 3];
            r = (r * a + 127u) / 255u;
            g = (g * a + 127u) / 255u;
            b = (b * a + 127u) / 255u;
            canvas->px[(size_t)y * image.width + x] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    kilix_asset_image_clear(&image);
    return true;
}

bool hm_art_load(hm_art *art)
{
    unsigned i;
    memset(art, 0, sizeof(*art));
    for (i = 0; i < HM_IMG_COUNT; ++i) {
        if (load_canvas(&art->images[i], paths[i])) ++art->loaded;
        else ++art->missing;
    }
    return art->missing == 0u;
}

void hm_art_free(hm_art *art)
{
    unsigned i;
    for (i = 0; i < HM_IMG_COUNT; ++i) sr_canvas_free(&art->images[i]);
}

/* Premultiplied resampling: box filter when shrinking, bilinear when growing. */
bool hm_resample(sr_canvas *dst, const sr_canvas *src, int w, int h)
{
    int x, y;
    if (!src->px || w <= 0 || h <= 0 || !sr_canvas_init(dst, w, h)) return false;
    for (y = 0; y < h; ++y) {
        double sy0 = (double)y * src->h / h, sy1 = (double)(y + 1) * src->h / h;
        for (x = 0; x < w; ++x) {
            double sx0 = (double)x * src->w / w, sx1 = (double)(x + 1) * src->w / w;
            double acc[4] = {0, 0, 0, 0}, wsum = 0.0;
            uint32_t out;
            int c;
            if (sx1 - sx0 >= 1.0 || sy1 - sy0 >= 1.0) {
                int ix0 = (int)sx0, ix1 = (int)(sx1 + 0.999), iy0 = (int)sy0, iy1 = (int)(sy1 + 0.999), ix, iy;
                if (ix1 > src->w) ix1 = src->w;
                if (iy1 > src->h) iy1 = src->h;
                for (iy = iy0; iy < iy1; ++iy) {
                    double wy = (iy + 1 < sy1 ? iy + 1 : sy1) - (iy > sy0 ? iy : sy0);
                    for (ix = ix0; ix < ix1; ++ix) {
                        double wx = (ix + 1 < sx1 ? ix + 1 : sx1) - (ix > sx0 ? ix : sx0), wgt = wx * wy;
                        uint32_t p = src->px[(size_t)iy * (size_t)src->w + (size_t)ix];
                        if (wgt <= 0.0) continue;
                        acc[0] += wgt * (double)(p >> 24);
                        acc[1] += wgt * (double)((p >> 16) & 255u);
                        acc[2] += wgt * (double)((p >> 8) & 255u);
                        acc[3] += wgt * (double)(p & 255u);
                        wsum += wgt;
                    }
                }
            } else {
                double fx = (sx0 + sx1) * 0.5 - 0.5, fy = (sy0 + sy1) * 0.5 - 0.5;
                int x0 = (int)fx, y0 = (int)fy, k;
                double tx, ty;
                if (fx < 0) fx = 0, x0 = 0;
                if (fy < 0) fy = 0, y0 = 0;
                tx = fx - x0;
                ty = fy - y0;
                for (k = 0; k < 4; ++k) {
                    int xx = x0 + (k & 1), yy = y0 + (k >> 1);
                    double wgt = ((k & 1) ? tx : 1.0 - tx) * ((k >> 1) ? ty : 1.0 - ty);
                    uint32_t p;
                    if (xx >= src->w) xx = src->w - 1;
                    if (yy >= src->h) yy = src->h - 1;
                    p = src->px[(size_t)yy * (size_t)src->w + (size_t)xx];
                    acc[0] += wgt * (double)(p >> 24);
                    acc[1] += wgt * (double)((p >> 16) & 255u);
                    acc[2] += wgt * (double)((p >> 8) & 255u);
                    acc[3] += wgt * (double)(p & 255u);
                    wsum += wgt;
                }
            }
            if (wsum <= 0.0) wsum = 1.0;
            out = 0;
            for (c = 0; c < 4; ++c) {
                double v = acc[c] / wsum + 0.5;
                uint32_t b = v >= 255.0 ? 255u : (uint32_t)v;
                out |= b << (24 - 8 * c);
            }
            dst->px[(size_t)y * (size_t)w + (size_t)x] = out;
        }
    }
    return true;
}

void hm_renderer_init(hm_renderer *r, const hm_art *art)
{
    memset(r, 0, sizeof(*r));
    r->art = art;
}

void hm_renderer_free(hm_renderer *r)
{
    unsigned i;
    for (i = 0; i < HM_SCALE_CACHE; ++i) sr_canvas_free(&r->cache[i].img);
    for (i = 0; i < HM_TEXT_CACHE; ++i) sr_canvas_free(&r->text[i].img);
    memset(r->cache, 0, sizeof(r->cache));
    memset(r->text, 0, sizeof(r->text));
    hm_font_cache_clear();
}

const sr_canvas *hm_renderer_scaled(hm_renderer *r, const sr_canvas *src, int w, int h)
{
    unsigned i, victim = 0;
    if (!src || !src->px || w <= 0 || h <= 0 || w > 8192 || h > 8192) return NULL;
    ++r->clock;
    for (i = 0; i < HM_SCALE_CACHE; ++i) {
        hm_scaled *s = &r->cache[i];
        if (s->src == src && s->w == w && s->h == h && s->img.px) {
            s->used = r->clock;
            return &s->img;
        }
        if (r->cache[i].used < r->cache[victim].used) victim = i;
    }
    sr_canvas_free(&r->cache[victim].img);
    if (!hm_resample(&r->cache[victim].img, src, w, h)) return NULL;
    r->cache[victim].src = src;
    r->cache[victim].w = w;
    r->cache[victim].h = h;
    r->cache[victim].used = r->clock;
    return &r->cache[victim].img;
}
