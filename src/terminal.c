/* Graphics edition in the terminal: frames go out over the Kitty graphics
 * protocol through kilix-game-kit's host loop. */
#include "hm_input.h"
#include "hm_session.h"

#include "kilix_game_runtime.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct term_state {
    hm_session *session;
    hm_input_router router;
    uint8_t *rgba;
    size_t rgba_size;
    double clock;
    bool started;
} term_state;

static bool term_start(kilix_game_host *host, void *user)
{
    term_state *t = user;
    kittyts_session *ts = kilix_game_host_terminal(host);
    hm_input_router_init(&t->router, true);
    t->started = true;
    hm_session_load_art(t->session);
    return hm_session_resize(t->session, kittyts_width(ts), kittyts_height(ts));
}

static void term_event(kilix_game_host *host, void *user, const kittyin_event *e)
{
    term_state *t = user;
    hm_app *app = &t->session->app;
    kittyts_session *ts = kilix_game_host_terminal(host);
    if (e->kind == KITTYIN_EVENT_KEY) {
        const kittykb_event *k = &e->data.key;
        if (k->action == KITTYKB_ACTION_RELEASE) return;
        if (kittyts_is_interrupt(k)) return;
        if (k->action == KITTYKB_ACTION_REPEAT &&
            (k->key == KITTYKB_KEY_ESCAPE || k->key == 27u)) return;
        if (k->key == 17u ||
            ((k->modifiers & KITTYKB_MOD_CTRL) &&
             (kittykb_event_matches_key(k, 'q') || kittykb_event_matches_key(k, 'Q')))) {
            /* A held shortcut must not confirm its own quit prompt. */
            if (k->action == KITTYKB_ACTION_PRESS) hm_app_action(app, HM_ACT_QUIT);
            return;
        }
        hm_input_key(&t->router, app, k->key, k->text_length ? k->text[0] : 0u, k->modifiers);
    } else if (e->kind == KITTYIN_EVENT_MOUSE) {
        const kittyin_mouse_event *m = &e->data.mouse;
        int x = m->x, y = m->y;
        if (m->pixel_coordinates) {
            x -= kittyts_origin_x(ts);
            y -= kittyts_origin_y(ts);
        } else {
            x = x * kittyts_cell_width(ts) + kittyts_cell_width(ts) / 2 - kittyts_origin_x(ts);
            y = y * kittyts_cell_height(ts) + kittyts_cell_height(ts) / 2 - kittyts_origin_y(ts);
        }
        if (m->action == KITTYIN_MOUSE_PRESS) hm_input_click(&t->router, app, m->button, x, y);
        else if (m->action == KITTYIN_MOUSE_MOVE) hm_app_hover(app, x, y);
        else if (m->action == KITTYIN_MOUSE_WHEEL && m->wheel_y)
            hm_app_action(app, m->wheel_y < 0 ? HM_ACT_UP : HM_ACT_DOWN);
    } else if (e->kind == KITTYIN_EVENT_FOCUS && !e->data.focus.focused) {
        if (app->screen == HM_SCREEN_PLAY && app->overlay == HM_OVERLAY_NONE) hm_app_open_overlay(app, HM_OVERLAY_PAUSE);
    }
}

static bool term_step(kilix_game_host *host, void *user, double seconds)
{
    term_state *t = user;
    t->clock += seconds;
    hm_input_step(&t->router, &t->session->app, seconds, (int64_t)(t->clock * 1000.0));
    hm_app_tick(&t->session->app);
    if (hm_app_should_quit(&t->session->app)) kilix_game_host_request_stop(host);
    return true;
}

static bool term_render(kilix_game_host *host, void *user, double alpha)
{
    term_state *t = user;
    kittyts_session *ts = kilix_game_host_terminal(host);
    int w = 0, h = 0;
    size_t need;
    (void)alpha;
    if (kittyts_check_resize(ts, &w, &h)) {
        if (!hm_session_resize(t->session, w, h)) return false;
    }
    hm_session_render(t->session);
    hm_session_frame(t->session, 1.0 / 60.0);
    need = (size_t)t->session->canvas.w * (size_t)t->session->canvas.h * 4u;
    if (need > t->rgba_size) {
        uint8_t *p = realloc(t->rgba, need);
        if (!p) return false;
        t->rgba = p;
        t->rgba_size = need;
    }
    if (!sr_pack_rgba(&t->session->canvas, t->rgba, need)) return false;
    return kittyts_present(ts, t->rgba, t->session->canvas.w, t->session->canvas.h);
}

static void term_stop(kilix_game_host *host, void *user)
{
    term_state *t = user;
    (void)host;
    hm_input_router_close(&t->router);
    free(t->rgba);
    t->rgba = NULL;
}

int hm_terminal_run(hm_session *session)
{
    static term_state state;
    kilix_game_host host;
    kilix_game_host_options options;
    kilix_game_host_callbacks callbacks = {term_start, term_event, term_step, term_render, term_stop};
    int rc;
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) return 2;
    memset(&state, 0, sizeof(state));
    state.session = session;
    kilix_game_host_options_init(&options);
    options.clock.step_ns = INT64_C(1000000000) / HM_TICK_HZ;
    options.clock.max_steps_per_frame = 24;
    options.terminal.framebuffer.min_width = 64;
    options.terminal.framebuffer.min_height = 64;
    options.terminal.framebuffer.max_width = 4096;
    options.terminal.framebuffer.max_height = 2400;
    options.terminal.mouse_tracking = KITTYIN_MOUSE_TRACKING_MOTION;
    options.terminal.pixel_mouse = true;
    options.terminal.focus_events = true;
    /* A terminal that is still opening its tab can answer the graphics
     * probe late: wait longer, then start once more, so a late reply
     * still counts instead of ending the game before it starts. */
    options.terminal.framebuffer.probe_timeout_ms = 3000;
    rc = kilix_game_host_run(&host, &options, &callbacks, &state);
    if (rc != EXIT_SUCCESS && host.terminal_errno == ENOTSUP &&
        host.suspension_count == 0)
        rc = kilix_game_host_run(&host, &options, &callbacks, &state);
    if (rc != 0 && !state.started) return 2;
    return rc;
}
