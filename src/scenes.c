/* Headless render-test scenes: each puts the app in a known state and
 * renders it with the graphics or text edition. */
#include "hm_scenes.h"
#include "hm_png.h"
#include "hm_render.h"
#include "hm_tui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*scene_setup)(hm_app *app);

typedef struct scene {
    const char *name;
    const char *description;
    scene_setup setup;
    int w, h;          /* graphics default size */
    int cols, rows;    /* text default size */
} scene;

static void ticks(hm_app *app, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; ++i) hm_app_tick(app);
}

static void guess(hm_app *app, const char *letters)
{
    for (; *letters; ++letters) {
        hm_app_char(app, (uint32_t)*letters);
        ticks(app, 12);
    }
}

/* Guess every letter of the word except the last hidden one. */
static void nearly_solve(hm_app *app, unsigned leave)
{
    const hm_round *r = &app->game.round;
    unsigned i;
    for (i = 0; i < r->len && hm_round_hidden_count(r) > leave; ++i) {
        char c = r->word[i];
        if (c >= 'A' && c <= 'Z' && !(r->guessed & (1u << (c - 'A')))) {
            hm_app_char(app, (uint32_t)c);
            ticks(app, 6);
        }
    }
}

static char wrong_letter(const hm_app *app, unsigned skip)
{
    static const char order[] = "ZQXJVKWYBFGPMHUDCLSNTOIRAE";
    const hm_round *r = &app->game.round;
    unsigned i;
    for (i = 0; order[i]; ++i) {
        uint32_t b = 1u << (order[i] - 'A');
        if ((r->letters | r->guessed | r->swept) & b) continue;
        if (skip-- == 0) return order[i];
    }
    return 'Z';
}

static void misses(hm_app *app, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; ++i) {
        char s[2] = {wrong_letter(app, 0), 0};
        guess(app, s);
    }
}

static void s_title(hm_app *app)
{
    app->title_row = HM_TITLE_CLIMB;
    ticks(app, 90);
}

static void s_demo(hm_app *app)
{
    hm_app_start_mode(app, HM_MODE_DEMO);
    ticks(app, 60 * 5);
}

static void s_setup(hm_app *app)
{
    hm_app_action(app, HM_ACT_CONFIRM);
    app->setup_category = 0;
    ticks(app, 30);
}

static void classic(hm_app *app, int category)
{
    app->setup_category = category;
    app->setup_difficulty = HM_DIFF_MEDIUM;
    hm_app_start_mode(app, HM_MODE_CLASSIC);
    ticks(app, 40);
}

static void s_play(hm_app *app)
{
    classic(app, 0);
    guess(app, "E");
    misses(app, 2);
    guess(app, "A");
    ticks(app, 50);
}

static void s_hint(hm_app *app)
{
    classic(app, 6);
    guess(app, "A");
    misses(app, 1);
    hm_app_action(app, HM_ACT_HINT_SWEEP);
    ticks(app, 20);
    hm_app_action(app, HM_ACT_HINT_REVEAL);
    ticks(app, 30);
}

static void s_win(hm_app *app)
{
    classic(app, 1);
    app->game.streak = 4;
    misses(app, 1);
    nearly_solve(app, 1);
    nearly_solve(app, 0);
    ticks(app, 50);
}

static void s_result(hm_app *app)
{
    s_win(app);
    ticks(app, 90);
}

static void s_lose(hm_app *app)
{
    classic(app, 3);
    guess(app, "E");
    misses(app, 6);
    ticks(app, 150);
}

static void s_climb(hm_app *app)
{
    unsigned w;
    hm_app_start_mode(app, HM_MODE_CLIMB);
    for (w = 0; w < 5; ++w) {
        nearly_solve(app, 0);
        ticks(app, 80);
        hm_app_action(app, HM_ACT_CONFIRM);
        ticks(app, 20);
    }
    guess(app, "E");
    misses(app, 1);
    ticks(app, 40);
}

static void s_night(hm_app *app)
{
    unsigned w;
    hm_app_start_mode(app, HM_MODE_CLIMB);
    for (w = 0; w < 10; ++w) {
        nearly_solve(app, 0);
        ticks(app, 80);
        hm_app_action(app, HM_ACT_CONFIRM);
        ticks(app, 20);
    }
    misses(app, 2);
    guess(app, "A");
    ticks(app, 40);
}

static void s_daily(hm_app *app)
{
    hm_app_start_mode(app, HM_MODE_DAILY);
    ticks(app, 30);
    guess(app, "R");
    misses(app, 1);
    guess(app, "S");
    ticks(app, 40);
}

static void s_daily_done(hm_app *app)
{
    hm_app_start_mode(app, HM_MODE_DAILY);
    misses(app, 2);
    nearly_solve(app, 0);
    ticks(app, 90);
    hm_app_action(app, HM_ACT_CONFIRM);
    ticks(app, 40);
}

static void s_entry(hm_app *app)
{
    const char *w = "HOT AIR";
    hm_app_start_mode(app, HM_MODE_DUEL);
    for (; *w; ++w) hm_app_char(app, (uint32_t)*w);
    ticks(app, 30);
}

static void s_duel(hm_app *app)
{
    const char *w = "HEAD IN THE CLOUDS";
    hm_app_start_mode(app, HM_MODE_DUEL);
    for (; *w; ++w) hm_app_char(app, (uint32_t)*w);
    hm_app_action(app, HM_ACT_CONFIRM);
    ticks(app, 30);
    guess(app, "EOH");
    misses(app, 2);
    ticks(app, 40);
}

static void s_pause(hm_app *app)
{
    s_play(app);
    hm_app_action(app, HM_ACT_BACK);
    app->pause_row = 2;
    ticks(app, 10);
}

static void s_help(hm_app *app)
{
    ticks(app, 90);
    hm_app_open_overlay(app, HM_OVERLAY_HELP);
    app->help_page = 1;
    ticks(app, 30);
}

static void s_quit(hm_app *app)
{
    hm_app_open_overlay(app, HM_OVERLAY_CONFIRM_QUIT);
    ticks(app, 30);
}

static void s_pop(hm_app *app)
{
    classic(app, 0);
    hm_app_char(app, (uint32_t)wrong_letter(app, 0));
    ticks(app, 4);
}

static void s_settings(hm_app *app)
{
    ticks(app, 90);
    hm_app_open_overlay(app, HM_OVERLAY_SETTINGS);
    app->settings_row = HM_SET_DIFFICULTY;
    ticks(app, 30);
}

static void s_stats(hm_app *app)
{
    hm_profile *p = &app->profile;
    p->modes[0].played = 48;
    p->modes[0].won = 39;
    p->modes[0].streak = 6;
    p->modes[0].best_streak = 14;
    p->modes[1].played = 31;
    p->modes[1].won = 25;
    p->modes[2].played = 12;
    p->modes[2].won = 11;
    p->modes[3].played = 8;
    p->modes[3].won = 5;
    p->distribution[0] = 21;
    p->distribution[1] = 25;
    p->distribution[2] = 17;
    p->distribution[3] = 9;
    p->distribution[4] = 4;
    p->distribution[5] = 2;
    p->letters_guessed = 640;
    p->letters_hit = 455;
    p->hints_used = 17;
    p->daily_streak = 5;
    p->climb_best_altitude = 12;
    p->category_wins[1] = 14;
    p->category_wins[6] = 9;
    hm_app_open(app, HM_SCREEN_STATS);
    ticks(app, 30);
}

static void s_scores(hm_app *app)
{
    (void)hm_profile_insert_score(&app->profile, "ACE", 3900, 10, 300);
    app->record_rank = 2;
    hm_app_open(app, HM_SCREEN_SCORES);
    ticks(app, 30);
}

static void s_initials(hm_app *app)
{
    app->game.score = 5200;
    app->game.altitude = 12;
    app->record_rank = 1;
    memcpy(app->initials, "KAA", 4);
    app->initials_pos = 1;
    hm_app_open(app, HM_SCREEN_INITIALS);
    ticks(app, 30);
}

static const scene scenes[] = {
    {"title", "title screen and main menu", s_title, 1600, 900, 100, 30},
    {"demo", "attract mode: the robot plays", s_demo, 1600, 900, 100, 30},
    {"setup", "Classic: choose a word pack and difficulty", s_setup, 1600, 900, 100, 30},
    {"play", "a Classic word in progress", s_play, 1600, 900, 100, 30},
    {"hint", "after a sweep and a reveal hint", s_hint, 1600, 900, 100, 30},
    {"win", "a word just solved", s_win, 1600, 900, 100, 30},
    {"result", "the result card after a solve", s_result, 1600, 900, 100, 30},
    {"lose", "the last balloon popped", s_lose, 1600, 900, 100, 30},
    {"climb", "Sky Climb at the Cloudline", s_climb, 1600, 900, 100, 30},
    {"night", "Sky Climb in the Starlight band", s_night, 1600, 900, 100, 30},
    {"daily", "the daily word in progress", s_daily, 1600, 900, 100, 30},
    {"daily-done", "daily summary and countdown", s_daily_done, 1600, 900, 100, 30},
    {"entry", "Two Players: typing the secret word", s_entry, 1600, 900, 100, 30},
    {"duel", "Two Players: guessing a phrase", s_duel, 1600, 900, 100, 30},
    {"pause", "pause menu over a game", s_pause, 1600, 900, 100, 30},
    {"help", "help overlay", s_help, 1600, 900, 100, 30},
    {"quit", "quit confirmation", s_quit, 1600, 900, 100, 30},
    {"pop", "burst just after a miss", s_pop, 1600, 900, 80, 24},
    {"settings", "settings overlay", s_settings, 1600, 900, 100, 30},
    {"stats", "statistics", s_stats, 1600, 900, 100, 30},
    {"scores", "Sky Climb high scores", s_scores, 1600, 900, 100, 30},
    {"initials", "entering initials for a record", s_initials, 1600, 900, 100, 30},
    {"portrait", "a tall window", s_play, 720, 1280, 50, 40},
    {"small", "a small window", s_play, 800, 500, 64, 22},
};

#define SCENE_COUNT (sizeof(scenes) / sizeof(scenes[0]))

unsigned hm_scene_count(void)
{
    return SCENE_COUNT;
}

const char *hm_scene_name(unsigned i)
{
    return i < SCENE_COUNT ? scenes[i].name : NULL;
}

const char *hm_scene_description(unsigned i)
{
    return i < SCENE_COUNT ? scenes[i].description : NULL;
}

static bool ends_with(const char *s, const char *suffix)
{
    size_t a = strlen(s), b = strlen(suffix);
    return a >= b && strcmp(s + a - b, suffix) == 0;
}

bool hm_scene_prepare(hm_app *app, const char *name)
{
    unsigned i;
    hm_settings settings;
    hm_profile profile;
    for (i = 0; i < SCENE_COUNT; ++i)
        if (strcmp(scenes[i].name, name) == 0) break;
    if (i == SCENE_COUNT) return false;
    hm_settings_default(&settings);
    hm_profile_default(&profile);
    hm_app_init(app, &settings, &profile, NULL, 20261202u);
    hm_app_set_date(app, hm_day_number(2026, 12, 2), 15 * 3600 + 25 * 60);
    scenes[i].setup(app);
    return true;
}

bool hm_scene_render(const char *name, const char *output, int w, int h, bool text_edition, FILE *err)
{
    static hm_app app;
    unsigned i;
    bool ok = false;
    for (i = 0; i < SCENE_COUNT; ++i)
        if (strcmp(scenes[i].name, name) == 0) break;
    if (i == SCENE_COUNT || !hm_scene_prepare(&app, name)) {
        if (err) fprintf(err, "kilix-hangman: unknown scene '%s' (see --list-scenes)\n", name);
        return false;
    }
    if (text_edition) {
        hm_cells cells;
        int cols = w > 0 ? w : scenes[i].cols, rows = h > 0 ? h : scenes[i].rows;
        if (!hm_cells_init(&cells, cols, rows)) return false;
        hm_tui_render(&app, &cells);
        if (ends_with(output, ".txt") || ends_with(output, ".ans")) {
            FILE *f = fopen(output, "wb");
            if (f) {
                ok = hm_cells_write_ansi(&cells, f, ends_with(output, ".ans"));
                if (fclose(f) != 0) ok = false;
            }
        } else {
            sr_canvas canvas;
            if (hm_cells_rasterize(&cells, &canvas)) {
                ok = ends_with(output, ".ppm") ? sr_write_ppm(&canvas, output) : hm_png_write(&canvas, output);
                sr_canvas_free(&canvas);
            }
        }
        hm_cells_free(&cells);
    } else {
        hm_art art;
        hm_renderer renderer;
        sr_canvas canvas;
        (void)hm_art_load(&art);
        hm_renderer_init(&renderer, &art);
        if (sr_canvas_init(&canvas, w > 0 ? w : scenes[i].w, h > 0 ? h : scenes[i].h)) {
            hm_render_frame(&renderer, &app, &canvas);
            ok = ends_with(output, ".ppm") ? sr_write_ppm(&canvas, output) : hm_png_write(&canvas, output);
            sr_canvas_free(&canvas);
        }
        hm_renderer_free(&renderer);
        hm_art_free(&art);
    }
    if (!ok && err) fprintf(err, "kilix-hangman: could not write '%s'\n", output);
    return ok;
}
