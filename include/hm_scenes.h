#ifndef HM_SCENES_H
#define HM_SCENES_H

#include "hm_app.h"

#include <stdbool.h>
#include <stdio.h>

unsigned hm_scene_count(void);
const char *hm_scene_name(unsigned index);
const char *hm_scene_description(unsigned index);
/* Puts a fresh app into the named scene's state (deterministic). */
bool hm_scene_prepare(hm_app *app, const char *name);
/* Renders a scene to .png/.ppm (or .txt/.ans for the text edition). w/h of
 * 0 pick the scene's default (pixels, or columns/rows for text). */
bool hm_scene_render(const char *name, const char *output, int w, int h, bool text_edition, FILE *err);

#endif
