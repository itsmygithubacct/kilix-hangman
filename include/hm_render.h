#ifndef HM_RENDER_H
#define HM_RENDER_H

/* Graphics edition: draws the app into a soft-raster canvas (Kitty graphics
 * terminal and GPU window share it) and registers clickable regions. */

#include "hm_app.h"
#include "soft_raster.h"

typedef enum hm_image_id {
    HM_IMG_SKY_MEADOW = 0,
    HM_IMG_SKY_SUNSET,
    HM_IMG_SKY_NIGHT,
    HM_IMG_TITLE,
    HM_IMG_KILIX_IDLE,
    HM_IMG_KILIX_WORRIED,
    HM_IMG_KILIX_CHEER,
    HM_IMG_KILIX_UMBRELLA,
    HM_IMG_MOCHI_IDLE,
    HM_IMG_CLOUD_A,
    HM_IMG_CLOUD_B,
    HM_IMG_CLOUD_C,
    HM_IMG_YARN,
    HM_IMG_AVATAR_KILIX,
    HM_IMG_AVATAR_MOCHI,
    HM_IMG_ICON,
    HM_IMG_BALLOON_FIRST,
    HM_IMG_COUNT = HM_IMG_BALLOON_FIRST + HM_MAX_BALLOONS
} hm_image_id;

typedef struct hm_art {
    sr_canvas images[HM_IMG_COUNT];
    unsigned loaded, missing;
} hm_art;

const char *hm_image_path(hm_image_id id);
bool hm_art_load(hm_art *art);
void hm_art_free(hm_art *art);

#define HM_SCALE_CACHE 24

typedef struct hm_scaled {
    const sr_canvas *src;
    int w, h;
    uint64_t used;
    sr_canvas img;
} hm_scaled;

#define HM_TEXT_CACHE 160
/* Smallest frame the graphics layout supports. */
#define HM_MIN_WIDTH 400
#define HM_MIN_HEIGHT 260

typedef struct hm_text_sprite {
    uint64_t key;
    uint64_t used;
    sr_canvas img;
} hm_text_sprite;

typedef struct hm_renderer {
    const hm_art *art;
    hm_scaled cache[HM_SCALE_CACHE];
    hm_text_sprite text[HM_TEXT_CACHE];
    uint64_t clock;
} hm_renderer;

void hm_renderer_init(hm_renderer *r, const hm_art *art);
void hm_renderer_free(hm_renderer *r);
void hm_render_frame(hm_renderer *r, hm_app *app, sr_canvas *canvas);
/* A copy of src resampled to w x h (area average down, bilinear up); cached. */
const sr_canvas *hm_renderer_scaled(hm_renderer *r, const sr_canvas *src, int w, int h);
/* High-quality resample into a fresh canvas (used by the cache and tests). */
bool hm_resample(sr_canvas *dst, const sr_canvas *src, int w, int h);

#endif
