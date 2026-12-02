#ifndef HM_PNG_H
#define HM_PNG_H

#include "soft_raster.h"

#include <stdbool.h>

/* Writes an 8-bit RGB PNG (stored deflate blocks: simple and exact). */
bool hm_png_write(const sr_canvas *canvas, const char *path);

#endif
