#include "hm_input.h"

#include <string.h>

#define STICK_DELAY 0.35
#define STICK_REPEAT 0.12

hm_action hm_input_map_key(uint32_t key, uint32_t mods)
{
    if ((mods & KITTYKB_MOD_CTRL) && (key == 'q' || key == 'Q' || key == 'c' || key == 'C')) return HM_ACT_QUIT;
    switch (key) {
    case KITTYKB_KEY_UP: return HM_ACT_UP;
    case KITTYKB_KEY_DOWN: return HM_ACT_DOWN;
    case KITTYKB_KEY_LEFT: return HM_ACT_LEFT;
    case KITTYKB_KEY_RIGHT: return HM_ACT_RIGHT;
    case KITTYKB_KEY_ENTER: return HM_ACT_CONFIRM;
    case KITTYKB_KEY_ESCAPE: return HM_ACT_BACK;
    case KITTYKB_KEY_BACKSPACE: return HM_ACT_ERASE;
    case KITTYKB_KEY_TAB: return HM_ACT_TOGGLE;
    case KITTYKB_KEY_F1: return HM_ACT_HELP;
    case 13: case 10: return HM_ACT_CONFIRM;
    case 27: return HM_ACT_BACK;
    case 8: case 127: return HM_ACT_ERASE;
    case 9: return HM_ACT_TOGGLE;
    case 17: return HM_ACT_QUIT;   /* legacy Ctrl+Q */
    case 3: return HM_ACT_QUIT;    /* legacy Ctrl+C */
    default: return HM_ACT_COUNT;
    }
}

void hm_input_router_init(hm_input_router *r, bool gamepads)
{
    memset(r, 0, sizeof(*r));
    r->repeat_action = -1;
    if (gamepads) {
        kittyin_gamepads_init(&r->pads);
        r->pads_ready = true;
    }
}

void hm_input_router_close(hm_input_router *r)
{
    if (r->pads_ready) kittyin_gamepads_close(&r->pads);
    r->pads_ready = false;
}

void hm_input_key(hm_input_router *r, hm_app *app, uint32_t key, uint32_t text, uint32_t mods)
{
    hm_action a = hm_input_map_key(key, mods);
    (void)r;
    if (a < HM_ACT_COUNT) {
        hm_app_action(app, a);
        return;
    }
    if (mods & (KITTYKB_MOD_CTRL | KITTYKB_MOD_ALT)) return;
    if (!text && key >= 32 && key < 127) text = key;
    if (text >= 32 && text < 127) hm_app_char(app, text);
}

void hm_input_click(hm_input_router *r, hm_app *app, unsigned button, int x, int y)
{
    (void)r;
    if (button == 3u) {
        hm_app_action(app, HM_ACT_BACK);
        return;
    }
    if (button == 1u) (void)hm_app_click(app, x, y);
}

hm_action hm_input_map_pad(const hm_app *app, unsigned button)
{
    switch (button) {
    case 0: return app->screen == HM_SCREEN_ENTRY ? HM_ACT_TYPE : HM_ACT_CONFIRM; /* south */
    case 1: return HM_ACT_BACK;             /* east */
    case 2: return app->screen == HM_SCREEN_ENTRY ? HM_ACT_ERASE : HM_ACT_HINT_REVEAL; /* west */
    case 3: return app->screen == HM_SCREEN_ENTRY ? HM_ACT_TOGGLE : HM_ACT_HINT_SWEEP; /* north */
    case 4: return HM_ACT_LEFT;             /* shoulders page help and settings */
    case 5: return HM_ACT_RIGHT;
    case 6: return HM_ACT_HELP;             /* select / back */
    case 7: return (app->screen == HM_SCREEN_TITLE || app->screen == HM_SCREEN_ENTRY) && app->overlay == HM_OVERLAY_NONE
                       ? HM_ACT_CONFIRM /* start, or finish the secret word */
                       : HM_ACT_BACK;
    default: return HM_ACT_COUNT;
    }
}

static void pad_axis(hm_input_router *r, hm_app *app, unsigned pad, unsigned axis, int16_t value)
{
    int dir;
    hm_action a;
    if (axis >= 8u) return;
    if (axis == 2u || axis == 5u) return;   /* analog triggers */
    dir = value < -16000 ? -1 : value > 16000 ? 1 : 0;
    if (axis == 1u || axis == 7u) a = dir < 0 ? HM_ACT_UP : HM_ACT_DOWN;
    else a = dir < 0 ? HM_ACT_LEFT : HM_ACT_RIGHT;
    if (dir == 0) {
        if (r->repeat_action >= 0) {
            bool same_axis = (axis == 1u || axis == 7u) == (r->repeat_action == HM_ACT_UP || r->repeat_action == HM_ACT_DOWN);
            if (same_axis && r->repeat_pad == pad) r->repeat_action = -1;
        }
        return;
    }
    if (r->repeat_action == (int)a && r->repeat_pad == pad) return;
    r->repeat_pad = pad;
    r->repeat_action = (int)a;
    r->repeat_timer = STICK_DELAY;
    hm_app_action(app, a);
}

void hm_input_step(hm_input_router *r, hm_app *app, double seconds, int64_t now_ms)
{
    if (r->pads_ready) {
        kittyin_gamepad_event e;
        kittyin_gamepads_poll(&r->pads, now_ms);
        while (kittyin_gamepads_next(&r->pads, &e)) {
            if (e.initial || e.gamepad >= KITTYIN_GAMEPAD_CAPACITY) continue;
            if (e.kind == KITTYIN_GAMEPAD_DISCONNECTED) {
                memset(r->pad_button[e.gamepad], 0, sizeof r->pad_button[e.gamepad]);
                if (r->repeat_pad == e.gamepad) r->repeat_action = -1;
            } else if (e.kind == KITTYIN_GAMEPAD_BUTTON) {
                bool down = e.value != 0;
                if (e.control < 16u) {
                    if (r->pad_button[e.gamepad][e.control] == down) continue;
                    r->pad_button[e.gamepad][e.control] = down;
                }
                if (down) {
                    hm_action a = hm_input_map_pad(app, e.control);
                    if (a < HM_ACT_COUNT) hm_app_action(app, a);
                }
            } else if (e.kind == KITTYIN_GAMEPAD_AXIS) {
                pad_axis(r, app, e.gamepad, e.control, e.value);
            }
        }
    }
    if (r->repeat_action >= 0) {
        r->repeat_timer -= seconds;
        if (r->repeat_timer <= 0.0) {
            r->repeat_timer = STICK_REPEAT;
            hm_app_action(app, (hm_action)r->repeat_action);
        }
    }
}
