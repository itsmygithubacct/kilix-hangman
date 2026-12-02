#ifndef HM_FASTDRAW_H
#define HM_FASTDRAW_H

/* Fast paths for the large flat shapes a UI frame is mostly made of. The
 * soft rasterizer anti-aliases every pixel of a shape; these snap shapes to
 * whole pixels, blend interiors with integer maths and leave only the
 * rounded corners to the rasterizer. They draw on opaque frames. */

#include "soft_raster.h"

#include <stdint.h>

/* Rectangle snapped to pixels, blended at alpha (clipped). */
void hm_fill(sr_canvas *c, float x, float y, float w, float h, uint32_t rgb, float alpha);
/* Rounded rectangle: flat bands plus four anti-aliased corner discs. */
void hm_round_rect(sr_canvas *c, float x, float y, float w, float h, float r, uint32_t rgb, float alpha);

#endif
