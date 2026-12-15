/* App-level tests: menus and every mode's flow, pointer and keyboard
 * routing, both renderers at several window sizes (with their click
 * regions), the text edition's cell grid and terminal diffs, settings and
 * profile persistence, sound and music determinism, and the selftest. */
#include "hm_app.h"
#include "hm_audio.h"
#include "hm_input.h"
#include "hm_render.h"
#include "hm_scenes.h"
#include "hm_selftest.h"
#include "hm_session.h"
#include "hm_sfx.h"
#include "hm_text.h"
#include "hm_tui.h"
#include "hm_words.h"
#include "test_util.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/joystick.h>
#endif

#define DAY_2026_12_02 335L

static hm_app app;
static hm_art no_art;
static hm_renderer renderer;
static unsigned saves_settings, saves_profile;

static bool count_settings(void *user, const hm_settings *s)
{
    (void)user;
    (void)s;
    ++saves_settings;
    return true;
}

static bool count_profile(void *user, const hm_profile *p)
{
    (void)user;
    (void)p;
    ++saves_profile;
    return true;
}

static void fresh(uint32_t seed)
{
    hm_settings s;
    hm_profile p;
    hm_app_storage storage = {NULL, count_settings, count_profile};
    hm_settings_default(&s);
    hm_profile_default(&p);
    hm_app_init(&app, &s, &p, &storage, seed);
    hm_app_set_date(&app, hm_day_number(2026, 12, 2), 15 * 3600);
    saves_settings = saves_profile = 0;
}

static void ticks(unsigned n)
{
    unsigned i;
    for (i = 0; i < n; ++i) hm_app_tick(&app);
}

static void drain_cues(void)
{
    hm_cue_event e;
    while (hm_app_pop_cue(&app, &e)) {
    }
}

static void type(const char *s)
{
    for (; *s; ++s) hm_app_char(&app, (uint32_t)(unsigned char)*s);
}

/* Guesses every letter of the word. */
static void solve(void)
{
    unsigned i;
    for (i = 0; i < app.game.round.len && app.game.round.state == HM_ROUND_PLAYING; ++i)
        if (app.game.round.word[i] != ' ') hm_app_char(&app, (uint32_t)app.game.round.word[i]);
}

/* Guesses letters missing from the word until the round is lost. */
static void lose(void)
{
    char c;
    for (c = 'A'; c <= 'Z' && app.game.round.state == HM_ROUND_PLAYING; ++c)
        if (!(app.game.round.letters & (1u << (c - 'A')))) hm_app_char(&app, (uint32_t)c);
}

static void wait_result(void)
{
    ticks(HM_TICK_HZ * 2);
}

static const hm_hit *find_hit(hm_hit_kind kind, int value)
{
    unsigned i;
    for (i = 0; i < app.hit_count; ++i)
        if (app.hits[i].kind == kind && app.hits[i].value == value) return &app.hits[i];
    return NULL;
}

static bool click_hit(hm_hit_kind kind, int value)
{
    const hm_hit *h = find_hit(kind, value);
    if (!h) return false;
    return hm_app_click(&app, h->x + h->w / 2, h->y + h->h / 2);
}

static void render_graphics(int w, int h)
{
    sr_canvas c;
    CHECK(sr_canvas_init(&c, w, h));
    hm_render_frame(&renderer, &app, &c);
    sr_canvas_free(&c);
}

static void render_text(int cols, int rows)
{
    hm_cells g;
    CHECK(hm_cells_init(&g, cols, rows));
    hm_tui_render(&app, &g);
    hm_cells_free(&g);
}

/* ---- flows ---------------------------------------------------------------- */

static void test_title_menu(void)
{
    int i;
    fresh(1);
    CHECK_EQ_U(app.screen, HM_SCREEN_TITLE);
    for (i = 0; i < HM_TITLE_COUNT; ++i) CHECK(hm_title_label((hm_title_item)i)[0] != '\0');
    hm_app_action(&app, HM_ACT_UP);
    CHECK_EQ_U(app.title_row, HM_TITLE_QUIT);
    hm_app_action(&app, HM_ACT_DOWN);
    CHECK_EQ_U(app.title_row, HM_TITLE_CLASSIC);
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_SETUP);
    hm_app_action(&app, HM_ACT_BACK);
    CHECK_EQ_U(app.screen, HM_SCREEN_TITLE);
    /* Esc on the title asks before quitting; Esc again stays */
    hm_app_action(&app, HM_ACT_BACK);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_CONFIRM_QUIT);
    hm_app_action(&app, HM_ACT_BACK);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_NONE);
    CHECK(!hm_app_should_quit(&app));
    hm_app_action(&app, HM_ACT_QUIT);
    hm_app_action(&app, HM_ACT_CONFIRM);   /* defaults to "keep playing" */
    CHECK(!hm_app_should_quit(&app));
    CHECK_EQ_U(app.overlay, HM_OVERLAY_NONE);
    hm_app_action(&app, HM_ACT_QUIT);
    hm_app_action(&app, HM_ACT_LEFT);
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK(hm_app_should_quit(&app));
    fresh(1);
    hm_app_action(&app, HM_ACT_QUIT);
    hm_app_action(&app, HM_ACT_QUIT);       /* Ctrl+Q twice */
    CHECK(hm_app_should_quit(&app));
}

static void test_classic_flow(void)
{
    uint32_t score;
    fresh(2);
    hm_app_action(&app, HM_ACT_CONFIRM);   /* Classic */
    hm_app_action(&app, HM_ACT_DOWN);      /* first pack after Mixed Bag */
    CHECK_EQ_U(app.setup_category, 0);
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_PLAY);
    CHECK_EQ_U(app.game.mode, HM_MODE_CLASSIC);
    CHECK_EQ_U(app.game.round.category, 0);
    CHECK_EQ_U(app.settings.category, 1u);
    CHECK(saves_settings > 0);
    solve();
    CHECK_EQ_U(app.game.round.state, HM_ROUND_WON);
    CHECK(app.game.score > 0);
    CHECK_EQ_U(app.profile.modes[0].won, 1u);
    CHECK(saves_profile > 0);
    /* the result card waits a moment before taking input */
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.game.round.state, HM_ROUND_WON);
    wait_result();
    CHECK(app.result_ready);
    score = app.game.score;
    hm_app_char(&app, ' ');
    CHECK_EQ_U(app.game.round.state, HM_ROUND_PLAYING);
    CHECK_EQ_U(app.game.score, score);
    lose();
    CHECK_EQ_U(app.game.round.state, HM_ROUND_LOST);
    CHECK_EQ_U(app.game.streak, 0u);
    CHECK_EQ_U(hm_app_pose(&app), HM_POSE_UMBRELLA);
    wait_result();
    hm_app_action(&app, HM_ACT_BACK);
    CHECK_EQ_U(app.screen, HM_SCREEN_TITLE);
    CHECK_EQ_U(app.profile.modes[0].played, 2u);
}

static void test_keyboard_cursor_and_repeat(void)
{
    char c;
    fresh(3);
    app.setup_category = HM_CATEGORY_MIXED;
    hm_app_start_mode(&app, HM_MODE_CLASSIC);
    app.key_cursor = 0;
    hm_app_action(&app, HM_ACT_LEFT);
    CHECK_EQ_U(app.key_cursor, hm_keyboard_count() - 1u);
    hm_app_action(&app, HM_ACT_RIGHT);
    CHECK_EQ_U(app.key_cursor, 0);
    hm_app_action(&app, HM_ACT_DOWN);
    CHECK(hm_keyboard_letter(&app, app.key_cursor) == 'A');
    c = hm_keyboard_letter(&app, app.key_cursor);
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK(app.game.round.guessed & (1u << (c - 'A')));
    {
        unsigned misses = app.game.round.misses;
        hm_app_char(&app, (uint32_t)c);   /* repeat: no penalty */
        CHECK_EQ_U(app.game.round.misses, misses);
    }
    /* lower case types too, and digits/space don't guess */
    type("e");
    CHECK(app.game.round.guessed & (1u << ('E' - 'A')));
    {
        uint32_t before = app.game.round.guessed;
        type(" 9");
        CHECK_EQ_U(app.game.round.guessed, before);
    }
    /* ABC layout reorders the keys */
    app.settings.keyboard = HM_KEYS_ABC;
    CHECK(hm_keyboard_letter(&app, 0) == 'A');
    CHECK_EQ_U(hm_keyboard_index(&app, 'Z'), 25u);
    app.settings.keyboard = HM_KEYS_QWERTY;
    CHECK(hm_keyboard_letter(&app, 0) == 'Q');
}

static void test_hints(void)
{
    unsigned yarn, hidden;
    fresh(4);
    app.profile.yarn = 3;
    app.setup_category = HM_CATEGORY_MIXED;
    hm_app_start_mode(&app, HM_MODE_CLASSIC);
    yarn = app.game.yarn;
    hidden = hm_round_hidden_count(&app.game.round);
    type("1");
    CHECK_EQ_U(app.game.yarn, yarn - 1u);
    CHECK(hm_round_hidden_count(&app.game.round) < hidden);
    type("2");
    CHECK_EQ_U(app.game.yarn, yarn - 2u);
    CHECK(app.game.round.swept != 0);
    app.game.yarn = 0;
    drain_cues();
    type("1");
    {
        hm_cue_event e;
        bool nope = false;
        while (hm_app_pop_cue(&app, &e)) nope |= e.cue == HM_CUE_NOPE;
        CHECK(nope);
    }
}

static void test_help_scrolls_when_small(void)
{
    hm_cells g;
    fresh(12);
    hm_app_open_overlay(&app, HM_OVERLAY_HELP);
    hm_app_action(&app, HM_ACT_RIGHT); /* GAME MODES: the longest page */
    CHECK_EQ_U(app.help_page, 1u);
    CHECK(hm_cells_init(&g, 60, 20));
    hm_tui_render(&app, &g);
    CHECK(app.help_scroll_max > 0);
    hm_app_action(&app, HM_ACT_DOWN);
    CHECK_EQ_U(app.help_page, 1u); /* Down scrolls instead of turning the page */
    CHECK_EQ_U(app.help_scroll, 1u);
    hm_app_action(&app, HM_ACT_UP);
    CHECK_EQ_U(app.help_scroll, 0u);
    hm_app_action(&app, HM_ACT_UP);
    CHECK_EQ_U(app.help_page, 0u); /* at the top, Up turns back a page */
    hm_cells_free(&g);
    /* a big grid fits the page, so Down turns pages as before */
    CHECK(hm_cells_init(&g, 160, 50));
    hm_tui_render(&app, &g);
    CHECK_EQ_U(app.help_scroll_max, 0u);
    hm_app_action(&app, HM_ACT_DOWN);
    CHECK_EQ_U(app.help_page, 1u);
    hm_cells_free(&g);
}

static void test_pause_and_overlays(void)
{
    fresh(5);
    hm_app_start_mode(&app, HM_MODE_CLIMB);
    hm_app_action(&app, HM_ACT_BACK);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_PAUSE);
    /* letters do nothing while paused */
    {
        uint32_t g = app.game.round.guessed;
        type("E");
        CHECK_EQ_U(app.game.round.guessed, g);
    }
    hm_app_action(&app, HM_ACT_DOWN);
    hm_app_action(&app, HM_ACT_CONFIRM);   /* Help */
    CHECK_EQ_U(app.overlay, HM_OVERLAY_HELP);
    hm_app_action(&app, HM_ACT_RIGHT);
    CHECK_EQ_U(app.help_page, 1);
    hm_app_action(&app, HM_ACT_BACK);       /* back to pause */
    CHECK_EQ_U(app.overlay, HM_OVERLAY_PAUSE);
    hm_app_action(&app, HM_ACT_DOWN);
    hm_app_action(&app, HM_ACT_CONFIRM);   /* Settings */
    CHECK_EQ_U(app.overlay, HM_OVERLAY_SETTINGS);
    app.settings_row = HM_SET_MUSIC;
    saves_settings = 0;
    hm_app_action(&app, HM_ACT_LEFT);
    CHECK_EQ_U(app.settings.music, 5u);
    CHECK(saves_settings > 0);
    hm_app_action(&app, HM_ACT_BACK);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_PAUSE);
    hm_app_action(&app, HM_ACT_BACK);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_NONE);
    /* ? opens help over a running game, and pauses it underneath */
    hm_app_char(&app, '?');
    CHECK_EQ_U(app.overlay, HM_OVERLAY_HELP);
    hm_app_char(&app, '?');
    CHECK_EQ_U(app.overlay, HM_OVERLAY_PAUSE);
    {
        int i;
        for (i = 0; i < HM_HELP_PAGES; ++i) CHECK(strlen(hm_help_page_text(i)) > 100u);
    }
}

static void test_settings_values(void)
{
    int row;
    fresh(6);
    hm_app_open_overlay(&app, HM_OVERLAY_SETTINGS);
    for (row = 0; row < HM_SET_COUNT; ++row) {
        char v[64];
        hm_setting_value(&app, (hm_setting_row)row, v, sizeof(v));
        CHECK(hm_setting_label((hm_setting_row)row)[0] != '\0');
    }
    app.settings_row = HM_SET_MASTER;
    for (row = 0; row < 15; ++row) hm_app_action(&app, HM_ACT_RIGHT);
    CHECK_EQ_U(app.settings.master, 10u);
    for (row = 0; row < 15; ++row) hm_app_action(&app, HM_ACT_LEFT);
    CHECK_EQ_U(app.settings.master, 0u);
    app.settings_row = HM_SET_DIFFICULTY;
    hm_app_action(&app, HM_ACT_RIGHT);
    CHECK_EQ_U(app.settings.difficulty, HM_DIFF_HARD);
    app.settings_row = HM_SET_MOTION;
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.settings.reduced_motion, 1u);
    app.settings_row = HM_SET_BACK;
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_NONE);
}

static void test_daily_flow(void)
{
    char want[HM_MAX_WORD + 1];
    fresh(7);
    snprintf(want, sizeof(want), "%s", hm_word_text(hm_daily_word(app.today)));
    app.title_row = HM_TITLE_DAILY;
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_PLAY);
    CHECK(strcmp(app.game.round.word, want) == 0);
    type("Q");
    solve();
    CHECK_EQ_U(app.game.round.state, HM_ROUND_WON);
    CHECK(hm_profile_daily_done(&app.profile, app.today));
    CHECK_EQ_U(app.profile.daily_streak, 1u);
    CHECK(strcmp(app.profile.daily_last_word, want) == 0);
    wait_result();
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_DAILY_DONE);
    hm_app_action(&app, HM_ACT_BACK);
    /* one try a day */
    hm_app_start_mode(&app, HM_MODE_DAILY);
    CHECK_EQ_U(app.screen, HM_SCREEN_DAILY_DONE);
    /* tomorrow brings a new word and the streak continues */
    hm_app_set_date(&app, app.today + 1, 60);
    hm_app_open(&app, HM_SCREEN_TITLE);
    hm_app_start_mode(&app, HM_MODE_DAILY);
    CHECK_EQ_U(app.screen, HM_SCREEN_PLAY);
    CHECK(strcmp(app.game.round.word, want) != 0);
    solve();
    CHECK_EQ_U(app.profile.daily_streak, 2u);
}

static void test_duel_flow(void)
{
    fresh(8);
    app.title_row = HM_TITLE_DUEL;
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_ENTRY);
    CHECK_EQ_U(app.game.setter, 0u);
    /* too short: refused with a message */
    type("A");
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_ENTRY);
    CHECK(app.entry_error[0] != '\0');
    hm_app_action(&app, HM_ACT_ERASE);
    CHECK_EQ_U(app.entry_len, 0u);
    /* leading spaces are ignored, double spaces collapse */
    type(" paper  kite!");
    CHECK(strcmp(app.entry, "PAPER KITE") == 0);
    hm_app_action(&app, HM_ACT_TOGGLE);
    CHECK(app.entry_visible);
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_PLAY);
    CHECK(strcmp(app.game.round.word, "PAPER KITE") == 0);
    CHECK(!hm_game_hints_allowed(&app.game));
    type("1");
    CHECK_EQ_U(hm_round_hidden_count(&app.game.round), 9u);
    solve();
    CHECK_EQ_U(app.game.duel_score[1], app.game.last_points);
    wait_result();
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_ENTRY);
    CHECK_EQ_U(app.game.setter, 1u);
    CHECK_EQ_U(app.entry_len, 0u);
    /* a gamepad types with the d-pad and A: the first press only shows the cursor */
    CHECK(!app.entry_cursor);
    hm_app_action(&app, hm_input_map_pad(&app, 0));
    CHECK(app.entry_cursor);
    CHECK_EQ_U(app.entry_len, 0u);
    {
        char first = hm_keyboard_letter(&app, app.key_cursor), second;
        hm_app_action(&app, hm_input_map_pad(&app, 0));
        hm_app_action(&app, HM_ACT_RIGHT);
        second = hm_keyboard_letter(&app, app.key_cursor);
        CHECK(second != first);
        hm_app_action(&app, hm_input_map_pad(&app, 0));
        hm_app_action(&app, hm_input_map_pad(&app, 0));
        CHECK_EQ_U(app.entry_len, 3u);
        CHECK_EQ_U((unsigned)app.entry[0], (unsigned)first);
        CHECK_EQ_U((unsigned)app.entry[1], (unsigned)second);
    }
    hm_app_action(&app, hm_input_map_pad(&app, 7)); /* Start finishes the word */
    CHECK_EQ_U(app.screen, HM_SCREEN_PLAY);
}

static void test_climb_record_flow(void)
{
    unsigned guard = 0;
    fresh(9);
    app.settings.difficulty = HM_DIFF_EASY;
    hm_app_start_mode(&app, HM_MODE_CLIMB);
    solve();
    solve();
    wait_result();
    hm_app_action(&app, HM_ACT_CONFIRM);
    solve();
    CHECK_EQ_U(app.game.altitude, 2u);
    /* keep climbing a while so the score beats the bottom of the ladder */
    while (app.game.score < 400u && guard++ < 20u) {
        wait_result();
        hm_app_action(&app, HM_ACT_CONFIRM);
        solve();
    }
    wait_result();
    hm_app_action(&app, HM_ACT_CONFIRM);
    while (!app.game.run_over && guard++ < 60u) {
        lose();
        if (!app.game.run_over) {
            wait_result();
            hm_app_action(&app, HM_ACT_CONFIRM);
        }
    }
    CHECK(app.game.run_over);
    CHECK(app.new_record);
    wait_result();
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_INITIALS);
    type("zz");
    hm_app_action(&app, HM_ACT_DOWN);
    CHECK(app.initials[2] == 'B');
    hm_app_action(&app, HM_ACT_CONFIRM);
    CHECK_EQ_U(app.screen, HM_SCREEN_SCORES);
    CHECK(app.record_rank >= 0);
    CHECK(strcmp(app.profile.scores[app.record_rank].name, "ZZB") == 0);
    CHECK_EQ_U(app.profile.climb_best_altitude, app.game.altitude);
    CHECK(app.game.altitude >= 2u);
}

static void test_attract_demo(void)
{
    fresh(10);
    ticks(HM_TICK_HZ * 21);
    CHECK_EQ_U(app.screen, HM_SCREEN_DEMO);
    CHECK_EQ_U(app.game.mode, HM_MODE_DEMO);
    ticks(HM_TICK_HZ * 10);
    CHECK(app.game.round.guessed != 0);
    type("x");
    CHECK_EQ_U(app.screen, HM_SCREEN_TITLE);
    /* the demo returns to the title by itself after a few words */
    ticks(HM_TICK_HZ * 21);
    CHECK_EQ_U(app.screen, HM_SCREEN_DEMO);
    ticks(HM_TICK_HZ * 120);
    CHECK(app.screen == HM_SCREEN_TITLE || app.screen == HM_SCREEN_DEMO);
    CHECK_EQ_U(app.profile.modes[0].played, 0u);   /* demo never touches stats */
    /* an overlay holds the title (no demo behind the settings) */
    hm_app_open(&app, HM_SCREEN_TITLE);
    hm_app_open_overlay(&app, HM_OVERLAY_SETTINGS);
    ticks(HM_TICK_HZ * 30);
    CHECK_EQ_U(app.screen, HM_SCREEN_TITLE);
}

static void test_effects_and_cues(void)
{
    hm_cue_event e;
    bool pop = false, win = false, hit = false;
    unsigned i, live = 0;
    fresh(11);
    hm_app_start_mode(&app, HM_MODE_CLIMB);
    drain_cues();
    {
        char c;
        for (c = 'A'; c <= 'Z'; ++c)
            if (!(app.game.round.letters & (1u << (c - 'A')))) break;
        hm_app_char(&app, (uint32_t)c);
    }
    CHECK(app.balloons[app.game.round.misses - 1u].popped_at >= 0.0 ||
          app.balloons[hm_round_balloons_left(&app.game.round)].popped_at >= 0.0);
    solve();
    while (hm_app_pop_cue(&app, &e)) {
        pop |= e.cue == HM_CUE_POP;
        win |= e.cue == HM_CUE_WIN;
        hit |= e.cue == HM_CUE_HIT;
        CHECK(e.cue < HM_CUE_COUNT);
        CHECK(e.gain > 0.0f && e.gain <= 1.5f);
    }
    CHECK(pop && win && hit);
    for (i = 0; i < HM_PARTICLE_CAP; ++i) live += app.particles[i].active;
    CHECK(live > 20u);
    ticks(HM_TICK_HZ * 6);
    for (i = 0, live = 0; i < HM_PARTICLE_CAP; ++i) live += app.particles[i].active;
    CHECK_EQ_U(live, 0u);
    /* reduced motion keeps the screen still */
    fresh(12);
    app.settings.reduced_motion = 1;
    hm_app_start_mode(&app, HM_MODE_CLIMB);
    lose();
    CHECK(app.shake_power == 0.0f || app.time - app.shake_at > 10.0);
}

/* ---- input routing --------------------------------------------------------- */

#ifdef __linux__
/* Feed the same connection snapshots and input changes as a Linux joystick. */
static void pad_report(int fd, uint8_t type, uint8_t control, int16_t value)
{
    const struct js_event report = {0, value, type, control};
    CHECK(write(fd, &report, sizeof report) == (ssize_t)sizeof report);
}

static void test_pad_connection(void)
{
    static hm_input_router r;
    int fd[2];
    if (pipe(fd) != 0) {
        CHECK(false);
        return;
    }
    fresh(13);
    hm_input_router_init(&r, true);
    CHECK(kittyin_gamepads_set_directory(&r.pads, "/nonexistent-test-pads"));
    CHECK(kittyin_gamepads_attach_fd(&r.pads, 0, fd[0], "test controller", 8, 12));
    pad_report(fd[1], JS_EVENT_BUTTON | JS_EVENT_INIT, 0, 1);
    pad_report(fd[1], JS_EVENT_AXIS | JS_EVENT_INIT, 1, -32767);
    hm_input_step(&r, &app, 0.01, 0);
    CHECK(app.screen == HM_SCREEN_TITLE && app.title_row == 0);
    CHECK(r.repeat_action == -1);
    pad_report(fd[1], JS_EVENT_AXIS, 1, 32767);
    hm_input_step(&r, &app, 0.01, 10);
    CHECK_EQ_U(app.title_row, 1);
    CHECK(r.repeat_action == HM_ACT_DOWN);
    close(fd[1]);
    hm_input_step(&r, &app, 0.01, 20);
    hm_input_step(&r, &app, 0.5, 520);
    CHECK_EQ_U(app.title_row, 1);
    CHECK(r.repeat_action == -1);
    hm_input_router_close(&r);
}
#endif

static void test_input_router(void)
{
    hm_input_router r;
    fresh(13);
    hm_input_router_init(&r, false);
    CHECK_EQ_U(hm_input_map_key(KITTYKB_KEY_ESCAPE, 0), HM_ACT_BACK);
    CHECK_EQ_U(hm_input_map_key(KITTYKB_KEY_ENTER, 0), HM_ACT_CONFIRM);
    CHECK_EQ_U(hm_input_map_key(13, 0), HM_ACT_CONFIRM);
    CHECK_EQ_U(hm_input_map_key(127, 0), HM_ACT_ERASE);
    CHECK_EQ_U(hm_input_map_key('q', KITTYKB_MOD_CTRL), HM_ACT_QUIT);
    CHECK_EQ_U(hm_input_map_key('c', KITTYKB_MOD_CTRL), HM_ACT_COUNT);
    CHECK_EQ_U(hm_input_map_key('C', KITTYKB_MOD_CTRL), HM_ACT_COUNT);
    CHECK_EQ_U(hm_input_map_key(3, 0), HM_ACT_COUNT);
    CHECK_EQ_U(hm_input_map_key(17, 0), HM_ACT_QUIT);
    CHECK_EQ_U(hm_input_map_key(KITTYKB_KEY_F1, 0), HM_ACT_HELP);
    CHECK_EQ_U(hm_input_map_key('q', 0), HM_ACT_COUNT);   /* plain q is a guess */
    hm_input_key(&r, &app, KITTYKB_KEY_DOWN, 0, 0);
    CHECK_EQ_U(app.title_row, 1);
    hm_input_key(&r, &app, KITTYKB_KEY_ENTER, 0, 0);
    CHECK_EQ_U(app.screen, HM_SCREEN_PLAY);
    hm_input_key(&r, &app, 'k', 'k', 0);
    CHECK(app.game.round.guessed & (1u << ('K' - 'A')));
    /* a legacy terminal reports the key without text */
    hm_input_key(&r, &app, 'j', 0, 0);
    CHECK(app.game.round.guessed & (1u << ('J' - 'A')));
    /* Ctrl+letter never guesses */
    hm_input_key(&r, &app, 'w', 'w', KITTYKB_MOD_CTRL);
    CHECK(!(app.game.round.guessed & (1u << ('W' - 'A'))));
    hm_input_key(&r, &app, 'c', 'c', KITTYKB_MOD_CTRL);
    hm_input_key(&r, &app, 3u, 0, 0);
    CHECK(!(app.game.round.guessed & (1u << ('C' - 'A'))));
    CHECK(!app.quit && app.overlay == HM_OVERLAY_NONE);
    hm_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_PAUSE);
    hm_input_key(&r, &app, 'C', 'C', KITTYKB_MOD_CTRL);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_PAUSE);
    hm_input_key(&r, &app, KITTYKB_KEY_ESCAPE, 0, 0);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_NONE);
    hm_input_key(&r, &app, 'c', 'c', 0);
    CHECK(app.game.round.guessed & (1u << ('C' - 'A')));
    hm_input_key(&r, &app, 'q', 'q', KITTYKB_MOD_CTRL);
    CHECK_EQ_U(app.overlay, HM_OVERLAY_CONFIRM_QUIT);
    hm_input_click(&r, &app, 3, 0, 0);   /* right click backs out */
    CHECK_EQ_U(app.overlay, HM_OVERLAY_NONE);
    /* gamepad buttons */
    CHECK_EQ_U(hm_input_map_pad(&app, 0), HM_ACT_CONFIRM);
    CHECK_EQ_U(hm_input_map_pad(&app, 1), HM_ACT_BACK);
    CHECK_EQ_U(hm_input_map_pad(&app, 2), HM_ACT_HINT_REVEAL);
    CHECK_EQ_U(hm_input_map_pad(&app, 3), HM_ACT_HINT_SWEEP);
    app.screen = HM_SCREEN_ENTRY;
    CHECK_EQ_U(hm_input_map_pad(&app, 2), HM_ACT_ERASE);
    CHECK_EQ_U(hm_input_map_pad(&app, 0), HM_ACT_TYPE);
    CHECK_EQ_U(hm_input_map_pad(&app, 7), HM_ACT_CONFIRM);
    hm_input_router_close(&r);
}

/* ---- rendering --------------------------------------------------------------- */

static void test_graphics_clicks(void)
{
    char c;
    fresh(14);
    hm_app_start_mode(&app, HM_MODE_CLIMB);
    render_graphics(1600, 900);
    for (c = 'A'; c <= 'Z'; ++c) CHECK(find_hit(HM_HIT_KEY, c) != NULL);
    CHECK(find_hit(HM_HIT_ACTION, HM_ACT_HINT_REVEAL) != NULL);
    CHECK(click_hit(HM_HIT_KEY, 'E'));
    CHECK(app.game.round.guessed & (1u << ('E' - 'A')));
    /* every region lies inside the frame */
    {
        unsigned i;
        for (i = 0; i < app.hit_count; ++i) {
            CHECK(app.hits[i].x >= 0 && app.hits[i].y >= 0);
            CHECK(app.hits[i].x + app.hits[i].w <= 1600 && app.hits[i].y + app.hits[i].h <= 900);
        }
    }
    /* hovering a key highlights it; clicking the hint button spends yarn */
    {
        const hm_hit *h = find_hit(HM_HIT_KEY, 'T');
        CHECK(h != NULL);
        if (h) hm_app_hover(&app, h->x + 1, h->y + 1);
        CHECK_EQ_U(app.hover_kind, HM_HIT_KEY);
        CHECK_EQ_U(app.hover_value, 'T');
    }
    {
        unsigned yarn = app.game.yarn;
        render_graphics(1600, 900);
        CHECK(click_hit(HM_HIT_ACTION, HM_ACT_HINT_SWEEP));
        CHECK_EQ_U(app.game.yarn, yarn - 1u);
    }
    /* title rows are clickable */
    hm_app_open(&app, HM_SCREEN_TITLE);
    ticks(60);
    render_graphics(1600, 900);
    CHECK(click_hit(HM_HIT_ROW, HM_TITLE_STATS));
    CHECK_EQ_U(app.screen, HM_SCREEN_STATS);
    /* the setup grid: one click selects, a second starts */
    hm_app_open(&app, HM_SCREEN_SETUP);
    render_graphics(1600, 900);
    CHECK(click_hit(HM_HIT_CATEGORY, 3));
    CHECK_EQ_U(app.setup_category, 2);
    CHECK(click_hit(HM_HIT_DIFFICULTY, HM_DIFF_HARD));
    CHECK_EQ_U(app.setup_difficulty, HM_DIFF_HARD);
    render_graphics(1600, 900);
    CHECK(click_hit(HM_HIT_CATEGORY, 3));
    CHECK(click_hit(HM_HIT_CATEGORY, 3));
    CHECK_EQ_U(app.screen, HM_SCREEN_PLAY);
    CHECK_EQ_U(app.game.round.difficulty, HM_DIFF_HARD);
}

static void test_graphics_sizes(void)
{
    static const int sizes[][2] = {{1280, 720}, {720, 1280}, {800, 500}, {320, 200}, {64, 64}, {2400, 400}};
    unsigned s, k;
    for (k = 0; k < hm_scene_count(); ++k) {
        fresh(15);
        CHECK(hm_scene_prepare(&app, hm_scene_name(k)));
        for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s) {
            unsigned i;
            render_graphics(sizes[s][0], sizes[s][1]);
            for (i = 0; i < app.hit_count; ++i)
                CHECK(app.hits[i].w > 0 && app.hits[i].h > 0 && app.hits[i].x < sizes[s][0] && app.hits[i].y < sizes[s][1]);
        }
    }
    CHECK(!hm_scene_prepare(&app, "no-such-scene"));
}

static void test_text_edition(void)
{
    static const int sizes[][2] = {{100, 30}, {80, 24}, {60, 20}, {200, 60}, {50, 40}, {30, 10}, {1, 1}};
    unsigned s, k;
    for (k = 0; k < hm_scene_count(); ++k) {
        fresh(16);
        CHECK(hm_scene_prepare(&app, hm_scene_name(k)));
        for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); ++s) render_text(sizes[s][0], sizes[s][1]);
    }
    /* keys are clickable in cell coordinates */
    fresh(17);
    hm_app_start_mode(&app, HM_MODE_CLIMB);
    {
        hm_cells g;
        char c;
        CHECK(hm_cells_init(&g, 100, 30));
        hm_tui_render(&app, &g);
        for (c = 'A'; c <= 'Z'; ++c) CHECK(find_hit(HM_HIT_KEY, c) != NULL);
        CHECK(click_hit(HM_HIT_KEY, 'S'));
        CHECK(app.game.round.guessed & (1u << ('S' - 'A')));
        /* the word appears on screen once solved */
        solve();
        ticks(HM_TICK_HZ * 2);
        hm_tui_render(&app, &g);
        {
            int x, y, found = 0;
            for (y = 0; y < g.rows && !found; ++y)
                for (x = 0; x < g.cols; ++x)
                    if (hm_cells_at(&g, x, y)->ch == (uint32_t)app.game.round.word[0]) found = 1;
            CHECK(found);
        }
        /* only characters the rasterizer and terminals agree on */
        {
            int i;
            for (i = 0; i < g.cols * g.rows; ++i) CHECK(hm_cells_supported(g.cell[i].ch));
        }
        hm_cells_free(&g);
    }
}

static void test_cells_and_diff(void)
{
    hm_cells a, b;
    static char buf[1 << 20];
    size_t n, m;
    CHECK(hm_cells_init(&a, 20, 5));
    CHECK(hm_cells_init(&b, 20, 5));
    hm_cells_free(&b);
    CHECK(!hm_cells_init(&b, 0, 5) && b.cell == NULL);
    CHECK(hm_cells_init(&b, 20, 5));
    CHECK_EQ_U(hm_cells_text(&a, 2, 1, "Hi \xe2\x96\x88", 0xff0000, 0x000000, HM_ATTR_BOLD), 4u);
    CHECK_EQ_U(hm_cells_at(&a, 5, 1)->ch, 0x2588u);
    hm_cells_put(&a, 99, 99, 'x', 0, 0, 0);   /* off-grid writes are ignored */
    hm_cells_put(&a, 0, 0, 0x1f600, 0, 0, 0); /* unsupported become ? */
    CHECK_EQ_U(hm_cells_at(&a, 0, 0)->ch, '?');
    n = hm_cells_diff(NULL, &a, HM_COLOR_TRUE, buf, sizeof(buf));
    CHECK(n > 0);
    CHECK(strstr(buf, "\x1b[?2026h") == buf);
    memcpy(b.cell, a.cell, sizeof(hm_cell) * 100u);
    m = hm_cells_diff(&a, &b, HM_COLOR_TRUE, buf, sizeof(buf));
    CHECK(m > 0 && m < 32u);   /* only the sync brackets */
    hm_cells_put(&b, 10, 3, 'Z', 0x00ff00, 0, 0);
    m = hm_cells_diff(&a, &b, HM_COLOR_256, buf, sizeof(buf));
    buf[m] = '\0';
    CHECK(strstr(buf, "\x1b[4;11H") != NULL);
    CHECK(strstr(buf, "38;5;") != NULL);
    CHECK(strchr(buf, 'Z') != NULL);
    CHECK_EQ_U(hm_cells_diff(NULL, &a, HM_COLOR_TRUE, buf, 16), 0u);   /* too small: refuses */
    CHECK_EQ_U(hm_color_to_256(0x000000), 16u);
    CHECK_EQ_U(hm_color_to_256(0xffffff), 231u);
    CHECK_EQ_U(hm_color_to_256(0xff0000), 196u);
    CHECK(hm_color_to_256(0x808080) >= 232u);
    {
        sr_canvas c;
        CHECK(hm_cells_rasterize(&a, &c));
        CHECK_EQ_U(c.w, 320u);
        CHECK_EQ_U(c.h, 160u);
        sr_canvas_free(&c);
    }
    hm_cells_box(&a, 0, 0, 20, 5, 0xffffff, 0, true);
    CHECK_EQ_U(hm_cells_at(&a, 0, 0)->ch, 0x256du);
    CHECK_EQ_U(hm_cells_at(&a, 19, 4)->ch, 0x256fu);
    hm_cells_free(&a);
    hm_cells_free(&b);
}

/* ---- persistence -------------------------------------------------------------- */

static void remove_store(kilixstate_store *store)
{
    char path[1024];
    if (kilixstate_store_path(store, path, sizeof(path)) == KILIXSTATE_OK) (void)unlink(path);
    kilixstate_store_close(store);
}

static hm_session session;

static void test_forced_renderer_not_saved(void)
{
    char dir[] = "/tmp/kilix-hangman-test-XXXXXX", sub[512];
    const char *old = getenv("XDG_DATA_HOME");
    char saved[512] = "";
    hm_launch launch = {HM_RENDERER_TEXT, true};
    kilixstate_store st;
    if (old) snprintf(saved, sizeof(saved), "%s", old);
    CHECK(mkdtemp(dir) != NULL);
    setenv("XDG_DATA_HOME", dir, 1);
    setenv("KILIX_HANGMAN_MUTE", "1", 1);
    /* a one-off --text must not become the saved renderer */
    CHECK(hm_session_open(&session, &launch));
    CHECK_EQ_U(session.app.settings.renderer, HM_RENDERER_AUTO);
    hm_session_close(&session);
    CHECK(hm_session_open(&session, NULL));
    CHECK_EQ_U(session.app.settings.renderer, HM_RENDERER_AUTO);
    hm_session_close(&session);
    if (hm_persist_open(&st, NULL, "settings.kxhs", 64) == KILIXSTATE_OK) remove_store(&st);
    if (hm_persist_open(&st, NULL, "profile.kxhp", HM_PROFILE_MAX_BYTES) == KILIXSTATE_OK) remove_store(&st);
    snprintf(sub, sizeof(sub), "%s/kilix-hangman", dir);
    (void)rmdir(sub);
    CHECK(rmdir(dir) == 0);
    if (old) setenv("XDG_DATA_HOME", saved, 1);
    else unsetenv("XDG_DATA_HOME");
}

static void test_persistence(void)
{
    char dir[] = "/tmp/kilix-hangman-test-XXXXXX", sub[512];
    kilixstate_store st;
    hm_settings s, d;
    hm_profile p, q;
    CHECK(mkdtemp(dir) != NULL);
    hm_settings_default(&s);
    s.music = 2;
    s.keyboard = HM_KEYS_ABC;
    CHECK(hm_persist_open(&st, dir, "settings.kxhs", 64) == KILIXSTATE_OK);
    CHECK(!hm_persist_load_settings(&st, &d));   /* nothing saved yet */
    CHECK(hm_persist_save_settings(&st, &s));
    kilixstate_store_close(&st);
    CHECK(hm_persist_open(&st, dir, "settings.kxhs", 64) == KILIXSTATE_OK);
    CHECK(hm_persist_load_settings(&st, &d));
    CHECK_EQ_U(d.music, 2u);
    CHECK_EQ_U(d.keyboard, HM_KEYS_ABC);
    remove_store(&st);

    hm_profile_default(&p);
    p.modes[1].played = 7;
    p.daily_streak = 4;
    snprintf(p.daily_last_word, sizeof(p.daily_last_word), "LANTERN");
    (void)hm_profile_insert_score(&p, "ABC", 99999, 31, 335);
    CHECK(hm_persist_open(&st, dir, "profile.kxhp", HM_PROFILE_MAX_BYTES) == KILIXSTATE_OK);
    CHECK(hm_persist_save_profile(&st, &p));
    kilixstate_store_close(&st);
    CHECK(hm_persist_open(&st, dir, "profile.kxhp", HM_PROFILE_MAX_BYTES) == KILIXSTATE_OK);
    CHECK(hm_persist_load_profile(&st, &q));
    CHECK_EQ_U(q.modes[1].played, 7u);
    CHECK_EQ_U(q.daily_streak, 4u);
    CHECK(strcmp(q.daily_last_word, "LANTERN") == 0);
    CHECK(strcmp(q.scores[0].name, "ABC") == 0);
    CHECK_EQ_U(q.scores[0].altitude, 31u);
    remove_store(&st);
    snprintf(sub, sizeof(sub), "%s/kilix-hangman", dir);
    (void)rmdir(sub);
    CHECK(rmdir(dir) == 0);
}

static void test_local_date(void)
{
    long day;
    int secs, y, m, d;
    hm_local_date(&day, &secs);
    CHECK(secs >= 0 && secs < 86400);
    hm_day_date(day, &y, &m, &d);
    CHECK(y >= 2026 && m >= 1 && m <= 12 && d >= 1 && d <= 31);
    CHECK_EQ_U(hm_day_number(2026, 12, 2), DAY_2026_12_02);
}

/* ---- audio ----------------------------------------------------------------------- */

static void test_sfx(void)
{
    static int16_t a[HM_SFX_MAX_FRAMES], b[HM_SFX_MAX_FRAMES];
    unsigned cue;
    for (cue = 0; cue < HM_CUE_COUNT; ++cue) {
        size_t n = hm_sfx_render(cue, a, HM_SFX_MAX_FRAMES), m, i;
        int peak = 0;
        CHECK(hm_sfx_name(cue) != NULL);
        CHECK(n > 1000u);
        m = hm_sfx_render(cue, b, HM_SFX_MAX_FRAMES);
        CHECK_EQ_U(m, n);
        CHECK(memcmp(a, b, n * sizeof(int16_t)) == 0);
        for (i = 0; i < n; ++i) peak = abs(a[i]) > peak ? abs(a[i]) : peak;
        CHECK(peak > 2000 && peak < 32700);
        CHECK(abs(a[n - 1u]) < 600);   /* no click at the end */
    }
    CHECK(hm_sfx_name(HM_CUE_COUNT) == NULL);
    CHECK_EQ_U(hm_sfx_render(HM_CUE_COUNT, a, HM_SFX_MAX_FRAMES), 0u);
    CHECK_EQ_U(hm_sfx_render(HM_CUE_WIN, a, 100), 0u);
}

static void test_music(void)
{
    static float a[44100], b[44100];
    hm_music m1, m2;
    unsigned scene;
    for (scene = HM_MUSIC_TITLE; scene < HM_MUSIC_SCENES; ++scene) {
        unsigned i;
        float peak = 0.0f, energy = 0.0f;
        hm_music_init(&m1);
        hm_music_init(&m2);
        hm_music_request(&m1, (hm_music_scene)scene);
        hm_music_request(&m2, (hm_music_scene)scene);
        memset(a, 0, sizeof(a));
        memset(b, 0, sizeof(b));
        hm_music_render(&m1, a, 44100, 44100);
        hm_music_render(&m1, a, 44100, 44100);   /* past the fade-in */
        hm_music_render(&m2, b, 44100, 44100);
        hm_music_render(&m2, b, 44100, 44100);
        CHECK(memcmp(a, b, sizeof(a)) == 0);
        for (i = 0; i < 44100; ++i) {
            float v = a[i] < 0.0f ? -a[i] : a[i];
            peak = v > peak ? v : peak;
            energy += v;
        }
        CHECK(peak < 1.0f);
        CHECK(energy > 100.0f);
    }
    /* silence is silent */
    hm_music_init(&m1);
    memset(a, 0, sizeof(a));
    hm_music_render(&m1, a, 44100, 44100);
    {
        unsigned i, nonzero = 0;
        for (i = 0; i < 44100; ++i) nonzero += a[i] != 0.0f;
        CHECK_EQ_U(nonzero, 0u);
    }
}

static void test_music_scene_choice(void)
{
    fresh(18);
    CHECK_EQ_U(hm_audio_scene_for(&app), HM_MUSIC_TITLE);
    hm_app_open(&app, HM_SCREEN_STATS);
    CHECK_EQ_U(hm_audio_scene_for(&app), HM_MUSIC_MENU);
    app.settings.difficulty = HM_DIFF_HARD;
    hm_app_start_mode(&app, HM_MODE_CLIMB);
    CHECK_EQ_U(hm_audio_scene_for(&app), HM_MUSIC_PLAY);
    {
        char c;
        for (c = 'A'; c <= 'Z' && hm_round_balloons_left(&app.game.round) > 2u; ++c)
            if (!(app.game.round.letters & (1u << (c - 'A')))) hm_app_char(&app, (uint32_t)c);
    }
    CHECK_EQ_U(hm_audio_scene_for(&app), HM_MUSIC_TENSE);
}

static void test_basket_wind(void)
{
    float x0, y0, x1, y1;
    fresh(22);
    hm_app_start_mode(&app, HM_MODE_CLASSIC);
    ticks(120);
    hm_basket_position(&app, &x0, &y0);
    ticks(30);
    hm_basket_position(&app, &x1, &y1);
    CHECK(x1 != x0 && y1 != y0);
    app.settings.reduced_motion = 1;
    hm_basket_position(&app, &x0, &y0);
    ticks(30);
    hm_basket_position(&app, &x1, &y1);
    CHECK(x1 == x0 && y1 == y0);
}

static void test_selftest(void)
{
    hm_selftest_report r;
    CHECK(hm_selftest_run(40, 5, &r, stderr));
    CHECK(r.deterministic);
    CHECK_EQ_U(r.failures, 0u);
    CHECK(r.app_demo_words > 0u);
    CHECK(r.expert[HM_DIFF_EASY].won >= r.expert[HM_DIFF_EASY].played * 9u / 10u);
    CHECK(r.human[HM_DIFF_EASY].won > r.human[HM_DIFF_HARD].won / 2u);
}

int main(void)
{
    hm_words_init();
    memset(&no_art, 0, sizeof(no_art));
    hm_renderer_init(&renderer, &no_art);
    RUN(test_title_menu);
    RUN(test_classic_flow);
    RUN(test_keyboard_cursor_and_repeat);
    RUN(test_hints);
    RUN(test_pause_and_overlays);
    RUN(test_help_scrolls_when_small);
    RUN(test_settings_values);
    RUN(test_daily_flow);
    RUN(test_duel_flow);
    RUN(test_climb_record_flow);
    RUN(test_attract_demo);
    RUN(test_effects_and_cues);
#ifdef __linux__
    RUN(test_pad_connection);
#endif
    RUN(test_input_router);
    RUN(test_graphics_clicks);
    RUN(test_graphics_sizes);
    RUN(test_text_edition);
    RUN(test_cells_and_diff);
    RUN(test_persistence);
    RUN(test_forced_renderer_not_saved);
    RUN(test_local_date);
    RUN(test_sfx);
    RUN(test_music);
    RUN(test_music_scene_choice);
    RUN(test_basket_wind);
    RUN(test_selftest);
    hm_renderer_free(&renderer);
    return test_summary("test_app");
}
