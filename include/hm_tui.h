#ifndef HM_TUI_H
#define HM_TUI_H

/*
 * Text edition: the app drawn into a grid of character cells (Unicode
 * block and box characters, 24-bit or 256-colour ANSI). The same grid can
 * be diffed onto a real terminal, dumped as text/ANSI, or rasterized to an
 * image for render tests.
 */

#include "hm_app.h"
#include "soft_raster.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum { HM_ATTR_BOLD = 1, HM_ATTR_DIM = 2, HM_ATTR_UNDERLINE = 4 };

typedef struct hm_cell {
    uint32_t ch;      /* Unicode codepoint (only characters hm_cells_supported accepts) */
    uint32_t fg, bg;  /* 0xRRGGBB */
    uint8_t attr;
} hm_cell;

typedef struct hm_cells {
    int cols, rows;
    hm_cell *cell;
} hm_cells;

bool hm_cells_init(hm_cells *g, int cols, int rows);
void hm_cells_free(hm_cells *g);
void hm_cells_clear(hm_cells *g, uint32_t fg, uint32_t bg);
hm_cell *hm_cells_at(hm_cells *g, int x, int y);
void hm_cells_put(hm_cells *g, int x, int y, uint32_t ch, uint32_t fg, uint32_t bg, uint8_t attr);
/* Writes UTF-8 text; returns columns written. bg 0xFFFFFFFF keeps the cell's background. */
int hm_cells_text(hm_cells *g, int x, int y, const char *utf8, uint32_t fg, uint32_t bg, uint8_t attr);
void hm_cells_fill(hm_cells *g, int x, int y, int w, int h, uint32_t ch, uint32_t fg, uint32_t bg);
void hm_cells_box(hm_cells *g, int x, int y, int w, int h, uint32_t fg, uint32_t bg, bool rounded);
bool hm_cells_supported(uint32_t ch);
#define HM_KEEP_BG 0xffffffffu

/* Plain UTF-8 text (color false) or SGR-coloured ANSI (color true). */
bool hm_cells_write_ansi(const hm_cells *g, FILE *out, bool color);
/* Rasterizes the grid with 8x16 glyphs scaled 2x (16x32 px cells). */
bool hm_cells_rasterize(const hm_cells *g, sr_canvas *out);

typedef enum hm_color_mode { HM_COLOR_TRUE = 0, HM_COLOR_256 } hm_color_mode;

/* Appends the escapes that turn screen `prev` into `next` (full redraw when
 * prev is NULL or a different size) into buf; returns bytes written or 0
 * when the buffer is too small. */
size_t hm_cells_diff(const hm_cells *prev, const hm_cells *next, hm_color_mode mode, char *buf, size_t cap);
/* Nearest xterm 256-colour index for an RGB colour. */
unsigned hm_color_to_256(uint32_t rgb);

/* Draws the whole app (registers click regions in cell units). */
void hm_tui_render(hm_app *app, hm_cells *g);
/* Smallest grid the text edition lays out properly. */
#define HM_TUI_MIN_COLS 60
#define HM_TUI_MIN_ROWS 20

#endif
