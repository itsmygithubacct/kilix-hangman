#include "hm_fastdraw.h"

#include <math.h>

static int snap(float v)
{
    return (int)floorf(v + 0.5f);
}

static void fill_px(sr_canvas *c, int x0, int y0, int x1, int y1, uint32_t rgb, float alpha)
{
    int x, y;
    uint32_t a, ia, src_rb, src_g;
    if (x0 < c->clip_x0) x0 = c->clip_x0;
    if (y0 < c->clip_y0) y0 = c->clip_y0;
    if (x1 > c->clip_x1) x1 = c->clip_x1;
    if (y1 > c->clip_y1) y1 = c->clip_y1;
    if (x0 >= x1 || y0 >= y1 || alpha <= 0.0f) return;
    if (alpha >= 0.998f) {
        uint32_t v = 0xff000000u | (rgb & 0xffffffu);
        for (y = y0; y < y1; ++y) {
            uint32_t *p = c->px + (size_t)y * (size_t)c->w;
            for (x = x0; x < x1; ++x) p[x] = v;
        }
        return;
    }
    a = (uint32_t)(alpha * 256.0f + 0.5f);
    ia = 256u - a;
    src_rb = (rgb & 0xff00ffu) * a;
    src_g = (rgb & 0x00ff00u) * a;
    for (y = y0; y < y1; ++y) {
        uint32_t *p = c->px + (size_t)y * (size_t)c->w;
        for (x = x0; x < x1; ++x) {
            uint32_t d = p[x];
            uint32_t rb = (((d & 0xff00ffu) * ia + src_rb) >> 8) & 0xff00ffu;
            uint32_t g = (((d & 0x00ff00u) * ia + src_g) >> 8) & 0x00ff00u;
            p[x] = 0xff000000u | rb | g;
        }
    }
}

void hm_fill(sr_canvas *c, float x, float y, float w, float h, uint32_t rgb, float alpha)
{
    fill_px(c, snap(x), snap(y), snap(x + w), snap(y + h), rgb, alpha);
}

void hm_round_rect(sr_canvas *c, float x, float y, float w, float h, float r, uint32_t rgb, float alpha)
{
    int x0 = snap(x), y0 = snap(y), x1 = snap(x + w), y1 = snap(y + h), ri;
    int cx0 = c->clip_x0, cy0 = c->clip_y0, cx1 = c->clip_x1, cy1 = c->clip_y1, k;
    if (x1 <= x0 || y1 <= y0 || alpha <= 0.0f) return;
    if (r > 0.5f * (float)(x1 - x0)) r = 0.5f * (float)(x1 - x0);
    if (r > 0.5f * (float)(y1 - y0)) r = 0.5f * (float)(y1 - y0);
    ri = (int)ceilf(r);
    if (ri < 1) {
        fill_px(c, x0, y0, x1, y1, rgb, alpha);
        return;
    }
    fill_px(c, x0, y0 + ri, x1, y1 - ri, rgb, alpha);
    fill_px(c, x0 + ri, y0, x1 - ri, y0 + ri, rgb, alpha);
    fill_px(c, x0 + ri, y1 - ri, x1 - ri, y1, rgb, alpha);
    for (k = 0; k < 4; ++k) {
        int qx = (k & 1) ? x1 - ri : x0, qy = (k & 2) ? y1 - ri : y0;
        int ax = qx > cx0 ? qx : cx0, ay = qy > cy0 ? qy : cy0;
        int bx = qx + ri < cx1 ? qx + ri : cx1, by = qy + ri < cy1 ? qy + ri : cy1;
        float ccx = (k & 1) ? (float)x1 - r : (float)x0 + r, ccy = (k & 2) ? (float)y1 - r : (float)y0 + r;
        if (ax >= bx || ay >= by) continue;
        sr_canvas_set_clip(c, ax, ay, bx - ax, by - ay);
        sr_fill_circle(c, ccx, ccy, r, rgb, alpha);
    }
    c->clip_x0 = cx0;
    c->clip_y0 = cy0;
    c->clip_x1 = cx1;
    c->clip_y1 = cy1;
}
