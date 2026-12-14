#ifndef HM_INPUT_H
#define HM_INPUT_H

/* Keyboard, mouse and gamepad routing shared by every front end. Keys use
 * kitty keyboard codes (the GPU window translates its keysyms); every game
 * action is a discrete press, so there is no held-key bookkeeping. */

#include "hm_app.h"
#include "kitty_input_posix.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct hm_input_router {
    kittyin_gamepads pads;
    bool pads_ready;
    bool pad_button[KITTYIN_GAMEPAD_CAPACITY][16];
    unsigned repeat_pad;
    double repeat_timer;      /* stick auto-repeat */
    int repeat_action;        /* -1 none */
} hm_input_router;

void hm_input_router_init(hm_input_router *r, bool gamepads);
void hm_input_router_close(hm_input_router *r);
/* A key press or repeat. text is the typed codepoint (0 when none). */
void hm_input_key(hm_input_router *r, hm_app *app, uint32_t key, uint32_t text, uint32_t mods);
/* button 1 left, 3 right; coordinates in renderer units. */
void hm_input_click(hm_input_router *r, hm_app *app, unsigned button, int x, int y);
/* Polls gamepads and advances stick repeat; call every tick. */
void hm_input_step(hm_input_router *r, hm_app *app, double seconds, int64_t now_ms);
/* The action a non-text key drives, or HM_ACT_COUNT. */
hm_action hm_input_map_key(uint32_t key, uint32_t mods);
/* Gamepad button to action for the current screen (or HM_ACT_COUNT). */
hm_action hm_input_map_pad(const hm_app *app, unsigned button);

#endif
