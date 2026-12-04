#ifndef HM_FONT_H
#define HM_FONT_H

/* Geometric display font: A-Z, 0-9 and a little punctuation (lowercase is
 * drawn as uppercase). Height is the cap height in pixels. */

#include "soft_raster.h"

#include <stdbool.h>

bool hm_font_has(char c);
/* Frees the cached glyph sprites. */
void hm_font_cache_clear(void);
float hm_font_width(const char *text, float height);
/* Draws text with an optional outline; returns the width drawn. */
float hm_font_draw(sr_canvas *c, float x, float y, float height, const char *text, uint32_t rgb, float alpha,
                   uint32_t outline, float outline_px);
float hm_font_draw_center(sr_canvas *c, float cx, float y, float height, const char *text, uint32_t rgb,
                          float alpha, uint32_t outline, float outline_px);

#endif
