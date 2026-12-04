#include "hm_app.h"
#include "hm_solver.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define TITLE_IDLE_SECONDS 20.0
#define DEMO_WORDS 3
#define RESULT_DELAY 1.1

/* ---- small helpers ---------------------------------------------------- */

static void cue(hm_app *app, hm_cue c, float gain, float pitch, float pan)
{
    hm_cue_event *e;
    if (app->screen == HM_SCREEN_DEMO && c != HM_CUE_MENU_SELECT && c != HM_CUE_MENU_BACK) gain *= 0.35f;
    if (app->cue_count >= HM_CUE_CAP) {
        app->cue_head = (app->cue_head + 1u) % HM_CUE_CAP;
        --app->cue_count;
    }
    e = &app->cues[(app->cue_head + app->cue_count) % HM_CUE_CAP];
    e->cue = (uint8_t)c;
    e->gain = gain;
    e->pitch = pitch;
    e->pan = pan;
    ++app->cue_count;
}

bool hm_app_pop_cue(hm_app *app, hm_cue_event *out)
{
    if (app->cue_count == 0) return false;
    *out = app->cues[app->cue_head];
    app->cue_head = (app->cue_head + 1u) % HM_CUE_CAP;
    --app->cue_count;
    return true;
}

static void toast(hm_app *app, const char *text)
{
    snprintf(app->toast, sizeof(app->toast), "%s", text);
    app->toast_at = app->time;
}

static void save_settings(hm_app *app)
{
    if (app->storage.save_settings) (void)app->storage.save_settings(app->storage.user, &app->settings);
}

static void save_profile(hm_app *app)
{
    if (app->storage.save_profile) (void)app->storage.save_profile(app->storage.user, &app->profile);
}

static bool motion(const hm_app *app)
{
    return !app->settings.reduced_motion;
}

/* ---- keyboard layout -------------------------------------------------- */

static const char *const qwerty[HM_KEY_ROWS] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
static const char *const abc[HM_KEY_ROWS] = {"ABCDEFGHI", "JKLMNOPQR", "STUVWXYZ"};

const char *hm_keyboard_row(const hm_app *app, unsigned row)
{
    if (row >= HM_KEY_ROWS) return "";
    return app && app->settings.keyboard == HM_KEYS_ABC ? abc[row] : qwerty[row];
}

unsigned hm_keyboard_count(void)
{
    return 26;
}

char hm_keyboard_letter(const hm_app *app, int index)
{
    unsigned r;
    if (index < 0) return 0;
    for (r = 0; r < HM_KEY_ROWS; ++r) {
        const char *row = hm_keyboard_row(app, r);
        int n = (int)strlen(row);
        if (index < n) return row[index];
        index -= n;
    }
    return 0;
}

int hm_keyboard_index(const hm_app *app, char letter)
{
    int i;
    for (i = 0; i < 26; ++i)
        if (hm_keyboard_letter(app, i) == letter) return i;
    return 0;
}

static void key_row_col(const hm_app *app, int index, unsigned *row, int *col)
{
    unsigned r;
    for (r = 0; r < HM_KEY_ROWS; ++r) {
        int n = (int)strlen(hm_keyboard_row(app, r));
        if (index < n) {
            *row = r;
            *col = index;
            return;
        }
        index -= n;
    }
    *row = HM_KEY_ROWS - 1;
    *col = 0;
}

static int key_index_at(const hm_app *app, unsigned row, int col)
{
    unsigned r;
    int base = 0, n;
    for (r = 0; r < row; ++r) base += (int)strlen(hm_keyboard_row(app, r));
    n = (int)strlen(hm_keyboard_row(app, row));
    if (col < 0) col = 0;
    if (col >= n) col = n - 1;
    return base + col;
}

static void move_key_cursor(hm_app *app, int dx, int dy)
{
    unsigned row;
    int col, n;
    key_row_col(app, app->key_cursor, &row, &col);
    if (dy != 0) {
        /* keep the horizontal position across rows of different length */
        float frac;
        unsigned next = (unsigned)(((int)row + dy + HM_KEY_ROWS) % HM_KEY_ROWS);
        n = (int)strlen(hm_keyboard_row(app, row));
        frac = ((float)col + 0.5f) / (float)n;
        n = (int)strlen(hm_keyboard_row(app, next));
        app->key_cursor = key_index_at(app, next, (int)(frac * (float)n));
    } else {
        app->key_cursor = (app->key_cursor + dx + 26) % 26;
    }
}

/* ---- balloons and scene geometry --------------------------------------- */

static const float slot_xy[HM_MAX_BALLOONS][2] = {
    {0.50f, 0.300f}, {0.355f, 0.330f}, {0.645f, 0.330f}, {0.425f, 0.180f}, {0.575f, 0.180f},
    {0.275f, 0.215f}, {0.725f, 0.215f}, {0.355f, 0.075f}, {0.645f, 0.075f},
};

void hm_balloon_position(unsigned slot, unsigned count, double t, float *x, float *y)
{
    float sway = (float)sin(t * 1.3 + (double)slot * 1.7), bob = (float)sin(t * 1.05 + (double)slot);
    (void)count;
    if (slot >= HM_MAX_BALLOONS) slot = HM_MAX_BALLOONS - 1;
    *x = slot_xy[slot][0] + 0.012f * sway;
    *y = slot_xy[slot][1] + 0.008f * bob;
}

uint32_t hm_balloon_color(unsigned slot)
{
    static const uint32_t colors[HM_MAX_BALLOONS] = {
        0xcf4b30, 0xe99e3d, 0x34808a, 0xd9ad54, 0x507d69, 0x994e47, 0x367471, 0xde7951, 0x987c55,
    };
    return colors[slot % HM_MAX_BALLOONS];
}

static float ease_out(float t)
{
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

void hm_basket_position(const hm_app *app, float *x, float *y)
{
    float lift = 0.0f;
    const hm_round *r = &app->game.round;
    double wind = app->settings.reduced_motion ? 0.0 : sin(app->time * 1.15);
    *x = 0.5f + 0.032f * (float)wind;
    *y = 0.45f + 0.014f * (float)(wind * wind);
    if (!hm_app_showing_play(app)) return;
    if (r->state == HM_ROUND_WON && app->round_ended_at >= 0.0)
        lift = -0.12f * ease_out((float)(app->time - app->round_ended_at) / 1.2f);
    else if (r->state == HM_ROUND_LOST && app->round_ended_at >= 0.0)
        lift = 0.15f * ease_out((float)(app->time - app->round_ended_at) / 2.5f);
    else if (app->round_started_at > 0.0 && app->time - app->round_started_at < 0.8)
        lift = 0.06f * (1.0f - ease_out((float)(app->time - app->round_started_at) / 0.8f));
    *y += lift;
}

/* ---- particles -------------------------------------------------------- */

static hm_particle *new_particle(hm_app *app)
{
    unsigned i;
    for (i = 0; i < HM_PARTICLE_CAP; ++i)
        if (!app->particles[i].active) {
            memset(&app->particles[i], 0, sizeof(app->particles[i]));
            app->particles[i].active = true;
            return &app->particles[i];
        }
    return NULL;
}

static void burst_shreds(hm_app *app, float x, float y, uint32_t color)
{
    unsigned i, n = motion(app) ? 16u : 6u;
    for (i = 0; i < n; ++i) {
        hm_particle *p = new_particle(app);
        float a = hm_rng_range(&app->fx_rng, 0.0f, 6.2831853f), s = hm_rng_range(&app->fx_rng, 0.15f, 0.45f);
        if (!p) return;
        p->x = x;
        p->y = y;
        p->vx = (float)cos(a) * s * 0.7f;
        p->vy = (float)sin(a) * s - 0.1f;
        p->max_life = p->life = hm_rng_range(&app->fx_rng, 0.5f, 0.9f);
        p->spin = hm_rng_range(&app->fx_rng, -12.0f, 12.0f);
        p->color = color;
        p->kind = HM_PART_SHRED;
    }
    for (i = 0; i < 8u; ++i) {
        hm_particle *p = new_particle(app);
        float a = (float)i * 0.785398f;
        if (!p) return;
        p->x = x;
        p->y = y;
        p->vx = (float)cos(a) * 0.5f;
        p->vy = (float)sin(a) * 0.5f;
        p->max_life = p->life = 0.25f;
        p->color = 0xfff4c0;
        p->kind = HM_PART_SPARK;
    }
}

static void confetti(hm_app *app, unsigned n)
{
    unsigned i;
    if (!motion(app)) n /= 3u;
    for (i = 0; i < n; ++i) {
        hm_particle *p = new_particle(app);
        if (!p) return;
        p->screen = true;
        p->x = hm_rng_range(&app->fx_rng, 0.05f, 0.95f);
        p->y = hm_rng_range(&app->fx_rng, -0.25f, -0.02f);
        p->vx = hm_rng_range(&app->fx_rng, -0.08f, 0.08f);
        p->vy = hm_rng_range(&app->fx_rng, 0.15f, 0.35f);
        p->max_life = p->life = hm_rng_range(&app->fx_rng, 2.2f, 3.6f);
        p->spin = hm_rng_range(&app->fx_rng, -8.0f, 8.0f);
        p->angle = hm_rng_range(&app->fx_rng, 0.0f, 6.28f);
        p->color = hm_balloon_color(hm_rng_below(&app->fx_rng, HM_MAX_BALLOONS));
        p->kind = HM_PART_CONFETTI;
    }
}

static void sparkle_scene(hm_app *app, float x, float y, unsigned n, uint32_t color)
{
    unsigned i;
    for (i = 0; i < n; ++i) {
        hm_particle *p = new_particle(app);
        float a = hm_rng_range(&app->fx_rng, 0.0f, 6.2831853f), s = hm_rng_range(&app->fx_rng, 0.05f, 0.25f);
        if (!p) return;
        p->x = x;
        p->y = y;
        p->vx = (float)cos(a) * s;
        p->vy = (float)sin(a) * s;
        p->max_life = p->life = hm_rng_range(&app->fx_rng, 0.5f, 1.1f);
        p->color = color;
        p->kind = HM_PART_STAR;
    }
}

static void update_particles(hm_app *app, float dt)
{
    unsigned i;
    for (i = 0; i < HM_PARTICLE_CAP; ++i) {
        hm_particle *p = &app->particles[i];
        if (!p->active) continue;
        p->life -= dt;
        if (p->life <= 0.0f) {
            p->active = false;
            continue;
        }
        switch (p->kind) {
        case HM_PART_CONFETTI:
            p->vx += (float)sin(app->time * 2.0 + (double)i) * 0.02f * dt;
            p->vy += 0.05f * dt;
            break;
        case HM_PART_SHRED: p->vy += 0.9f * dt; break;
        case HM_PART_SPARK: break;
        default: p->vy -= 0.05f * dt; break;
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->angle += p->spin * dt;
    }
}

/* ---- screens ---------------------------------------------------------- */

bool hm_app_showing_play(const hm_app *app)
{
    return app->screen == HM_SCREEN_PLAY || app->screen == HM_SCREEN_DEMO;
}

float hm_app_fade(const hm_app *app)
{
    float t = (float)((app->time - app->transition_at) / 0.35);
    if (!motion(app)) return 1.0f;
    return t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
}

void hm_app_open(hm_app *app, hm_screen screen)
{
    if (screen != app->screen) {
        app->previous_screen = app->screen;
        app->transition_at = app->time;
    }
    app->screen = screen;
    app->screen_time = 0.0;
    app->menu_row = 0;
    app->overlay = HM_OVERLAY_NONE;
    app->entry_cursor = false;
    app->hover_kind = 0;
    if (screen == HM_SCREEN_TITLE) {
        unsigned i;
        for (i = 0; i < HM_PARTICLE_CAP; ++i)
            if (app->particles[i].screen) app->particles[i].active = false;
    }
}

void hm_app_open_overlay(hm_app *app, hm_overlay overlay)
{
    if (overlay == HM_OVERLAY_HELP || overlay == HM_OVERLAY_SETTINGS) {
        if (app->overlay != HM_OVERLAY_HELP && app->overlay != HM_OVERLAY_SETTINGS)
            app->overlay_return = app->overlay;
        if (overlay == HM_OVERLAY_HELP) app->help_page = 0, app->help_scroll = 0;
        if (overlay == HM_OVERLAY_SETTINGS) app->settings_row = 0;
    } else if (overlay == HM_OVERLAY_PAUSE) {
        app->pause_row = 0;
    } else if (overlay == HM_OVERLAY_CONFIRM_QUIT) {
        if (app->overlay != HM_OVERLAY_CONFIRM_QUIT) app->overlay_return = app->overlay;
        app->menu_row = 1; /* default to "stay" */
    }
    app->overlay = overlay;
}

static void close_overlay(hm_app *app)
{
    if (app->overlay == HM_OVERLAY_HELP || app->overlay == HM_OVERLAY_SETTINGS ||
        app->overlay == HM_OVERLAY_CONFIRM_QUIT)
        app->overlay = app->overlay_return;
    else
        app->overlay = HM_OVERLAY_NONE;
    app->overlay_return = HM_OVERLAY_NONE;
    if (app->overlay == HM_OVERLAY_CONFIRM_QUIT) app->overlay = HM_OVERLAY_NONE;
}

static void reset_round_fx(hm_app *app)
{
    unsigned i;
    const hm_round *r = &app->game.round;
    for (i = 0; i < HM_MAX_WORD; ++i)
        app->tile_at[i] = (i < r->len && r->word[i] == ' ') ? app->time : -1.0;
    for (i = 0; i < 26u; ++i) app->key_at[i] = -10.0;
    for (i = 0; i < HM_MAX_BALLOONS; ++i) {
        app->balloons[i].popped_at = -1.0;
        app->balloons[i].born_at = app->time + 0.08 * (double)i;
    }
    app->round_started_at = app->time;
    app->round_ended_at = -1.0;
    app->result_ready = false;
    app->pose_until = 0.0;
    app->popup.active = false;
    app->flash_at = -10.0;
    app->shake_at = -10.0;
    for (i = 0; i < HM_PARTICLE_CAP; ++i)
        if (app->particles[i].screen) app->particles[i].active = false;
}

static void reveal_letter_fx(hm_app *app, char letter, double delay_step, bool sparkle)
{
    const hm_round *r = &app->game.round;
    unsigned i, k = 0;
    for (i = 0; i < r->len; ++i) {
        if (r->word[i] != letter) continue;
        app->tile_at[i] = app->time + delay_step * (double)k;
        ++k;
    }
    if (sparkle) {
        float bx, by;
        hm_basket_position(app, &bx, &by);
        sparkle_scene(app, bx, by - 0.05f, 6, 0xfff1a8);
    }
}

static void record_result(hm_app *app)
{
    hm_game *g = &app->game;
    if (g->mode == HM_MODE_DEMO) return;
    hm_profile_record_round(&app->profile, g);
    if (g->mode == HM_MODE_DAILY) (void)hm_profile_record_daily(&app->profile, g);
    if (g->mode == HM_MODE_CLIMB && g->run_over) {
        app->record_rank = hm_profile_score_rank(&app->profile, g->score);
        app->new_record = app->record_rank >= 0;
    }
    save_profile(app);
}

static void handle_events(hm_app *app)
{
    hm_game *g = &app->game;
    hm_event e;
    char buf[64];
    while (hm_game_pop_event(g, &e)) {
        switch ((hm_event_kind)e.kind) {
        case HM_EV_NEW_WORD:
            reset_round_fx(app);
            cue(app, HM_CUE_WHOOSH, 0.6f, 1.0f, 0.0f);
            break;
        case HM_EV_HIT:
            app->key_at[e.letter - 'A'] = app->time;
            reveal_letter_fx(app, e.letter, 0.08, false);
            cue(app, HM_CUE_HIT, 0.9f, 1.0f + 0.07f * (float)(e.count - 1u), 0.2f);
            if (e.count >= 3) {
                snprintf(buf, sizeof(buf), "%u x %c!", e.count, e.letter);
                toast(app, buf);
            }
            break;
        case HM_EV_MISS: {
            unsigned slot = e.value < 0 ? 0u : (unsigned)e.value;
            float x, y;
            app->key_at[e.letter - 'A'] = app->time;
            if (slot < HM_MAX_BALLOONS) {
                app->balloons[slot].popped_at = app->time;
                hm_balloon_position(slot, g->round.balloons, app->time, &x, &y);
                burst_shreds(app, x, y, hm_balloon_color(slot));
            }
            if (motion(app)) {
                app->shake_at = app->time;
                app->shake_power = 1.0f;
            }
            app->pose = HM_POSE_WORRIED;
            app->pose_until = app->time + 0.8;
            cue(app, HM_CUE_POP, 1.0f, 1.0f + 0.05f * (float)(slot % 4u), -0.4f);
            break;
        }
        case HM_EV_REPEAT:
            snprintf(buf, sizeof(buf), "You already tried %c", e.letter);
            toast(app, buf);
            app->key_at[e.letter - 'A'] = app->time;
            cue(app, HM_CUE_REPEAT, 0.7f, 1.0f, 0.0f);
            break;
        case HM_EV_WIN:
            app->round_ended_at = app->time;
            app->flash_at = app->time;
            app->flash_color = 0xfff2b0;
            snprintf(app->popup.text, sizeof(app->popup.text), "+%ld", (long)e.value);
            app->popup.at = app->time;
            app->popup.active = g->mode != HM_MODE_DEMO;
            confetti(app, e.count == 0 ? 140u : 90u);
            cue(app, HM_CUE_WIN, 1.0f, 1.0f, 0.0f);
            if (e.count == 0 && g->mode != HM_MODE_DEMO) toast(app, "Perfect! Not a single balloon lost");
            record_result(app);
            break;
        case HM_EV_LOSE: {
            unsigned i;
            const hm_round *r = &g->round;
            unsigned k = 0;
            app->round_ended_at = app->time;
            for (i = 0; i < r->len; ++i)
                if (app->tile_at[i] < 0.0) app->tile_at[i] = app->time + 0.4 + 0.06 * (double)k++;
            cue(app, HM_CUE_LOSE, 1.0f, 1.0f, 0.0f);
            record_result(app);
            break;
        }
        case HM_EV_HINT_REVEAL:
            reveal_letter_fx(app, e.letter, 0.1, true);
            app->key_at[e.letter - 'A'] = app->time;
            snprintf(buf, sizeof(buf), "Kilix spots a letter: %c", e.letter);
            toast(app, buf);
            cue(app, HM_CUE_HINT, 0.9f, 1.0f, 0.0f);
            break;
        case HM_EV_HINT_SWEEP: {
            unsigned i;
            for (i = 0; i < 26u; ++i)
                if (g->round.swept & (1u << i)) app->key_at[i] = app->time;
            snprintf(buf, sizeof(buf), "Swept away %u wrong letter%s", e.count, e.count == 1 ? "" : "s");
            toast(app, buf);
            cue(app, HM_CUE_SWEEP, 0.9f, 1.0f, 0.0f);
            break;
        }
        case HM_EV_NO_YARN:
            toast(app, "No yarn balls left: solve words to earn more");
            cue(app, HM_CUE_NOPE, 0.8f, 1.0f, 0.0f);
            break;
        case HM_EV_BALLOON_GAIN:
            toast(app, "Perfect word: a balloon floats back!");
            cue(app, HM_CUE_BALLOON_UP, 0.9f, 1.0f, 0.0f);
            break;
        case HM_EV_BAND_UP:
            snprintf(buf, sizeof(buf), "Altitude up: welcome to %s!", hm_band_name((unsigned)e.value));
            toast(app, buf);
            cue(app, HM_CUE_BAND_UP, 1.0f, 1.0f, 0.0f);
            break;
        case HM_EV_STREAK:
            snprintf(buf, sizeof(buf), "Streak x%ld!", (long)e.value);
            if (g->mode != HM_MODE_DEMO) toast(app, buf);
            cue(app, HM_CUE_STREAK, 0.8f, 1.0f, 0.0f);
            break;
        case HM_EV_YARN_GAIN:
        case HM_EV_RUN_OVER:
        default:
            break;
        }
    }
}

static void start_play(hm_app *app)
{
    hm_app_open(app, HM_SCREEN_PLAY);
    hm_game_next_word(&app->game);
    handle_events(app);
}

void hm_app_start_mode(hm_app *app, hm_mode mode)
{
    uint32_t seed = app->seed ^ (uint32_t)(app->ticks * 2654435761u) ^ (uint32_t)mode * 97u;
    app->new_record = false;
    app->record_rank = -1;
    switch (mode) {
    case HM_MODE_CLASSIC:
        hm_game_start(&app->game, HM_MODE_CLASSIC, app->setup_category, (hm_difficulty)app->setup_difficulty,
                      seed, app->profile.yarn);
        app->settings.category = (uint8_t)(app->setup_category + 1);
        app->settings.difficulty = (uint8_t)app->setup_difficulty;
        save_settings(app);
        start_play(app);
        break;
    case HM_MODE_CLIMB:
        hm_game_start(&app->game, HM_MODE_CLIMB, HM_CATEGORY_MIXED, (hm_difficulty)app->settings.difficulty, seed,
                      app->profile.yarn);
        start_play(app);
        break;
    case HM_MODE_DAILY:
        if (hm_profile_daily_done(&app->profile, app->today)) {
            hm_app_open(app, HM_SCREEN_DAILY_DONE);
            return;
        }
        hm_game_start(&app->game, HM_MODE_DAILY, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, seed, app->profile.yarn);
        hm_game_set_day(&app->game, app->today);
        start_play(app);
        cue(app, HM_CUE_DAILY, 0.8f, 1.0f, 0.0f);
        break;
    case HM_MODE_DUEL:
        hm_game_start(&app->game, HM_MODE_DUEL, HM_CATEGORY_MIXED, (hm_difficulty)app->settings.difficulty, seed, 0);
        app->entry_len = 0;
        app->entry[0] = '\0';
        app->entry_visible = false;
        app->entry_error[0] = '\0';
        hm_app_open(app, HM_SCREEN_ENTRY);
        break;
    case HM_MODE_DEMO:
    default:
        hm_game_start(&app->game, HM_MODE_DEMO, HM_CATEGORY_MIXED, HM_DIFF_EASY, seed, 0);
        hm_app_open(app, HM_SCREEN_DEMO);
        app->demo_words = 0;
        hm_game_next_word(&app->game);
        handle_events(app);
        app->demo_next_at = app->time + 1.2;
        break;
    }
}

void hm_app_init(hm_app *app, const hm_settings *settings, const hm_profile *profile,
                 const hm_app_storage *storage, uint32_t seed)
{
    memset(app, 0, sizeof(*app));
    hm_words_init();
    app->settings = *settings;
    app->profile = *profile;
    if (storage) app->storage = *storage;
    app->seed = seed;
    hm_rng_seed(&app->fx_rng, seed ^ 0x5eedu);
    hm_rng_seed(&app->demo_rng, seed ^ 0xde70u);
    app->setup_category = (int)settings->category - 1;
    if (app->setup_category >= (int)hm_category_count()) app->setup_category = HM_CATEGORY_MIXED;
    app->setup_difficulty = settings->difficulty < HM_DIFF_COUNT ? settings->difficulty : HM_DIFF_MEDIUM;
    app->record_rank = -1;
    app->transition_at = -10.0;
    app->toast_at = -10.0;
    app->shake_at = app->flash_at = -10.0;
    app->round_ended_at = -1.0;
    app->key_cursor = 0;
    app->today = 0;
    hm_game_start(&app->game, HM_MODE_DEMO, HM_CATEGORY_MIXED, HM_DIFF_EASY, seed, 0);
    hm_app_open(app, HM_SCREEN_TITLE);
    app->transition_at = -10.0;
}

void hm_app_set_date(hm_app *app, long day, int seconds_into_day)
{
    app->today = day;
    app->seconds_into_day = seconds_into_day;
}

bool hm_app_should_quit(const hm_app *app)
{
    return app->quit;
}

hm_pose hm_app_pose(const hm_app *app)
{
    const hm_round *r = &app->game.round;
    if (!hm_app_showing_play(app)) return HM_POSE_IDLE;
    if (r->state == HM_ROUND_WON) return HM_POSE_CHEER;
    if (r->state == HM_ROUND_LOST) return HM_POSE_UMBRELLA;
    if (app->time < app->pose_until) return (hm_pose)app->pose;
    if (hm_round_balloons_left(r) <= 2u) return HM_POSE_WORRIED;
    return HM_POSE_IDLE;
}

/* ---- labels ----------------------------------------------------------- */

const char *hm_title_label(hm_title_item item)
{
    static const char *const labels[HM_TITLE_COUNT] = {
        "Classic", "Sky Climb", "Daily Word", "Two Players", "Statistics", "High Scores", "Settings",
        "How to Play", "Quit",
    };
    return item < HM_TITLE_COUNT ? labels[item] : "";
}

const char *hm_title_blurb(hm_title_item item)
{
    static const char *const blurbs[HM_TITLE_COUNT] = {
        "Pick a word pack and keep your streak going",
        "Balloons carry over: how high can Kilix float?",
        "One shared word every day",
        "Take turns: one sets a word, the other guesses",
        "Wins, streaks and your best letters",
        "The Sky Climb leaderboard",
        "Sound, difficulty, keyboard and display",
        "Rules, hints and controls",
        "See you soon!",
    };
    return item < HM_TITLE_COUNT ? blurbs[item] : "";
}

const char *hm_setting_label(hm_setting_row row)
{
    static const char *const labels[HM_SET_COUNT] = {
        "Master volume", "Music", "Sound effects", "Difficulty", "Keyboard", "Motion", "Tile colours",
        "Renderer", "Back",
    };
    return row < HM_SET_COUNT ? labels[row] : "";
}

void hm_setting_value(const hm_app *app, hm_setting_row row, char *out, size_t capacity)
{
    const hm_settings *s = &app->settings;
    static const char *const renderers[HM_RENDERER_COUNT] = {"Auto", "GPU window", "Kitty graphics", "Text"};
    switch (row) {
    case HM_SET_MASTER: snprintf(out, capacity, "%u", s->master); break;
    case HM_SET_MUSIC: snprintf(out, capacity, "%u", s->music); break;
    case HM_SET_SFX: snprintf(out, capacity, "%u", s->sfx); break;
    case HM_SET_DIFFICULTY:
        snprintf(out, capacity, "%s (%u balloons)", hm_difficulty_name((hm_difficulty)s->difficulty),
                 hm_balloons_for((hm_difficulty)s->difficulty));
        break;
    case HM_SET_KEYBOARD: snprintf(out, capacity, "%s", s->keyboard == HM_KEYS_ABC ? "ABC" : "QWERTY"); break;
    case HM_SET_MOTION: snprintf(out, capacity, "%s", s->reduced_motion ? "Reduced" : "Full"); break;
    case HM_SET_CONTRAST: snprintf(out, capacity, "%s", s->high_contrast ? "High contrast" : "Standard"); break;
    case HM_SET_RENDERER:
        snprintf(out, capacity, "%s (next launch)", renderers[s->renderer < HM_RENDERER_COUNT ? s->renderer : 0]);
        break;
    default: out[0] = '\0'; break;
    }
}

const char *hm_pause_label(int row)
{
    static const char *const labels[HM_PAUSE_ROWS] = {"Resume", "How to Play", "Settings", "Main Menu",
                                                      "Quit Game"};
    return row >= 0 && row < HM_PAUSE_ROWS ? labels[row] : "";
}

/* ---- settings --------------------------------------------------------- */

static void adjust_setting(hm_app *app, int row, int dir)
{
    hm_settings *s = &app->settings;
    uint8_t *vol = NULL;
    switch ((hm_setting_row)row) {
    case HM_SET_MASTER: vol = &s->master; break;
    case HM_SET_MUSIC: vol = &s->music; break;
    case HM_SET_SFX: vol = &s->sfx; break;
    case HM_SET_DIFFICULTY: s->difficulty = (uint8_t)((s->difficulty + HM_DIFF_COUNT + dir) % HM_DIFF_COUNT); break;
    case HM_SET_KEYBOARD: s->keyboard = (uint8_t)(1u - s->keyboard); break;
    case HM_SET_MOTION: s->reduced_motion = (uint8_t)(1u - s->reduced_motion); break;
    case HM_SET_CONTRAST: s->high_contrast = (uint8_t)(1u - s->high_contrast); break;
    case HM_SET_RENDERER: s->renderer = (uint8_t)((s->renderer + HM_RENDERER_COUNT + dir) % HM_RENDERER_COUNT); break;
    default: return;
    }
    if (vol) {
        int v = (int)*vol + dir;
        *vol = (uint8_t)(v < 0 ? 0 : v > 10 ? 10 : v);
    }
    app->setup_difficulty = s->difficulty;
    cue(app, HM_CUE_MENU_MOVE, 0.8f, 1.0f + 0.04f * (float)(vol ? *vol : 5), 0.0f);
    save_settings(app);
}

/* ---- actions ---------------------------------------------------------- */

static void finish_result(hm_app *app, bool to_menu)
{
    hm_game *g = &app->game;
    if (g->mode == HM_MODE_CLIMB && g->run_over && app->new_record) {
        memcpy(app->initials, "AAA", 4);
        app->initials_pos = 0;
        hm_app_open(app, HM_SCREEN_INITIALS);
        cue(app, HM_CUE_RECORD, 1.0f, 1.0f, 0.0f);
        return;
    }
    if (to_menu) {
        hm_app_open(app, HM_SCREEN_TITLE);
        cue(app, HM_CUE_MENU_BACK, 0.8f, 1.0f, 0.0f);
        return;
    }
    cue(app, HM_CUE_MENU_SELECT, 0.8f, 1.0f, 0.0f);
    switch ((hm_mode)g->mode) {
    case HM_MODE_CLIMB:
        if (g->run_over) hm_app_open(app, HM_SCREEN_SCORES);
        else start_play(app);
        break;
    case HM_MODE_DAILY: hm_app_open(app, HM_SCREEN_DAILY_DONE); break;
    case HM_MODE_DUEL:
        app->entry_len = 0;
        app->entry[0] = '\0';
        app->entry_visible = false;
        app->entry_error[0] = '\0';
        hm_app_open(app, HM_SCREEN_ENTRY);
        break;
    default: start_play(app); break;
    }
}

static void guess(hm_app *app, char letter)
{
    hm_game *g = &app->game;
    if (g->round.state != HM_ROUND_PLAYING) return;
    app->key_cursor = hm_keyboard_index(app, letter);
    cue(app, HM_CUE_KEY, 0.5f, 1.0f, 0.0f);
    (void)hm_game_guess(g, letter);
    handle_events(app);
}

static void title_select(hm_app *app, int row)
{
    cue(app, HM_CUE_MENU_SELECT, 0.9f, 1.0f, 0.0f);
    switch ((hm_title_item)row) {
    case HM_TITLE_CLASSIC:
        app->setup_on_difficulty = false;
        hm_app_open(app, HM_SCREEN_SETUP);
        break;
    case HM_TITLE_CLIMB: hm_app_start_mode(app, HM_MODE_CLIMB); break;
    case HM_TITLE_DAILY: hm_app_start_mode(app, HM_MODE_DAILY); break;
    case HM_TITLE_DUEL: hm_app_start_mode(app, HM_MODE_DUEL); break;
    case HM_TITLE_STATS: hm_app_open(app, HM_SCREEN_STATS); break;
    case HM_TITLE_SCORES:
        app->record_rank = -1;
        hm_app_open(app, HM_SCREEN_SCORES);
        break;
    case HM_TITLE_SETTINGS: hm_app_open_overlay(app, HM_OVERLAY_SETTINGS); break;
    case HM_TITLE_HELP: hm_app_open_overlay(app, HM_OVERLAY_HELP); break;
    case HM_TITLE_QUIT: hm_app_open_overlay(app, HM_OVERLAY_CONFIRM_QUIT); break;
    default: break;
    }
}

static void menu_move(hm_app *app, int *row, int count, int dir)
{
    *row = (*row + dir + count) % count;
    cue(app, HM_CUE_MENU_MOVE, 0.6f, 1.0f, 0.0f);
}

static void overlay_action(hm_app *app, hm_action a)
{
    switch (app->overlay) {
    case HM_OVERLAY_PAUSE:
        if (a == HM_ACT_UP) menu_move(app, &app->pause_row, HM_PAUSE_ROWS, -1);
        else if (a == HM_ACT_DOWN) menu_move(app, &app->pause_row, HM_PAUSE_ROWS, 1);
        else if (a == HM_ACT_BACK) {
            app->overlay = HM_OVERLAY_NONE;
            cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
        } else if (a == HM_ACT_CONFIRM) {
            cue(app, HM_CUE_MENU_SELECT, 0.8f, 1.0f, 0.0f);
            switch (app->pause_row) {
            case 0: app->overlay = HM_OVERLAY_NONE; break;
            case 1: hm_app_open_overlay(app, HM_OVERLAY_HELP); break;
            case 2: hm_app_open_overlay(app, HM_OVERLAY_SETTINGS); break;
            case 3: hm_app_open(app, HM_SCREEN_TITLE); break;
            default: hm_app_open_overlay(app, HM_OVERLAY_CONFIRM_QUIT); break;
            }
        }
        break;
    case HM_OVERLAY_HELP:
        /* Up/Down scroll a page that does not fit the window; otherwise they turn pages */
        if (a == HM_ACT_UP && app->help_scroll > 0) {
            --app->help_scroll;
        } else if (a == HM_ACT_DOWN && app->help_scroll < app->help_scroll_max) {
            ++app->help_scroll;
        } else if (a == HM_ACT_LEFT || a == HM_ACT_UP) {
            if (app->help_page > 0) --app->help_page, app->help_scroll = 0, cue(app, HM_CUE_MENU_MOVE, 0.6f, 1.0f, 0.0f);
        } else if (a == HM_ACT_RIGHT || a == HM_ACT_DOWN) {
            if (app->help_page < HM_HELP_PAGES - 1)
                ++app->help_page, app->help_scroll = 0, cue(app, HM_CUE_MENU_MOVE, 0.6f, 1.0f, 0.0f);
        } else if (a == HM_ACT_CONFIRM) {
            if (app->help_page < HM_HELP_PAGES - 1)
                ++app->help_page, app->help_scroll = 0, cue(app, HM_CUE_MENU_MOVE, 0.6f, 1.0f, 0.0f);
            else close_overlay(app), cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
        } else if (a == HM_ACT_BACK || a == HM_ACT_HELP) {
            close_overlay(app);
            cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
        }
        break;
    case HM_OVERLAY_SETTINGS:
        if (a == HM_ACT_UP) menu_move(app, &app->settings_row, HM_SET_COUNT, -1);
        else if (a == HM_ACT_DOWN) menu_move(app, &app->settings_row, HM_SET_COUNT, 1);
        else if (a == HM_ACT_LEFT) adjust_setting(app, app->settings_row, -1);
        else if (a == HM_ACT_RIGHT) adjust_setting(app, app->settings_row, 1);
        else if (a == HM_ACT_CONFIRM) {
            if (app->settings_row == HM_SET_BACK) close_overlay(app), cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
            else adjust_setting(app, app->settings_row, 1);
        } else if (a == HM_ACT_BACK) {
            close_overlay(app);
            cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
        }
        break;
    case HM_OVERLAY_CONFIRM_QUIT:
        if (a == HM_ACT_LEFT || a == HM_ACT_RIGHT || a == HM_ACT_UP || a == HM_ACT_DOWN)
            menu_move(app, &app->menu_row, 2, 1);
        else if (a == HM_ACT_CONFIRM) {
            if (app->menu_row == 0) app->quit = true;
            else close_overlay(app);
        } else if (a == HM_ACT_BACK) {
            close_overlay(app);
        } else if (a == HM_ACT_QUIT) {
            app->quit = true;
        }
        break;
    default:
        break;
    }
}

static void setup_action(hm_app *app, hm_action a)
{
    int count = (int)hm_category_count() + 1, idx = app->setup_category + 1;
    int cols = 2, rows = (count + cols - 1) / cols;
    int col = idx / rows, row = idx % rows;
    switch (a) {
    case HM_ACT_UP:
        if (app->setup_on_difficulty) {
            app->setup_on_difficulty = false;
        } else if (row > 0) {
            --idx;
        } else {
            app->setup_on_difficulty = true;
        }
        break;
    case HM_ACT_DOWN:
        if (app->setup_on_difficulty) {
            app->setup_on_difficulty = false;
            idx = col * rows;
        } else if (row < rows - 1 && idx + 1 < count) {
            ++idx;
        } else {
            app->setup_on_difficulty = true;
        }
        break;
    case HM_ACT_LEFT:
        if (app->setup_on_difficulty) app->setup_difficulty = (app->setup_difficulty + 2) % 3;
        else if (col > 0) idx -= rows;
        break;
    case HM_ACT_RIGHT:
        if (app->setup_on_difficulty) app->setup_difficulty = (app->setup_difficulty + 1) % 3;
        else if (col < cols - 1 && idx + rows < count) idx += rows;
        break;
    case HM_ACT_CONFIRM:
        cue(app, HM_CUE_MENU_SELECT, 0.9f, 1.0f, 0.0f);
        hm_app_start_mode(app, HM_MODE_CLASSIC);
        return;
    case HM_ACT_BACK:
        hm_app_open(app, HM_SCREEN_TITLE);
        cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
        return;
    default:
        return;
    }
    app->setup_category = idx - 1;
    cue(app, HM_CUE_MENU_MOVE, 0.6f, 1.0f, 0.0f);
}

static void entry_confirm(hm_app *app)
{
    while (app->entry_len > 0 && app->entry[app->entry_len - 1] == ' ') app->entry[--app->entry_len] = '\0';
    if (!hm_game_set_secret(&app->game, app->entry)) {
        snprintf(app->entry_error, sizeof(app->entry_error), "Use at least 2 letters, A to Z");
        app->entry_error_at = app->time;
        cue(app, HM_CUE_NOPE, 0.8f, 1.0f, 0.0f);
        return;
    }
    cue(app, HM_CUE_MENU_SELECT, 0.9f, 1.0f, 0.0f);
    hm_app_open(app, HM_SCREEN_PLAY);
    handle_events(app);
}

static void initials_finish(hm_app *app)
{
    hm_game *g = &app->game;
    app->record_rank =
        hm_profile_insert_score(&app->profile, app->initials, g->score, g->altitude, (int32_t)app->today);
    app->new_record = false;
    save_profile(app);
    cue(app, HM_CUE_MENU_SELECT, 0.9f, 1.0f, 0.0f);
    hm_app_open(app, HM_SCREEN_SCORES);
}

void hm_app_action(hm_app *app, hm_action a)
{
    hm_game *g = &app->game;
    if (a >= HM_ACT_COUNT) return;
    if (app->screen == HM_SCREEN_TITLE) app->screen_time = 0.0;
    if (a == HM_ACT_QUIT && app->overlay != HM_OVERLAY_CONFIRM_QUIT) {
        hm_app_open_overlay(app, HM_OVERLAY_CONFIRM_QUIT);
        return;
    }
    if (app->overlay != HM_OVERLAY_NONE) {
        overlay_action(app, a);
        return;
    }
    if (a == HM_ACT_HELP && app->screen != HM_SCREEN_ENTRY && app->screen != HM_SCREEN_INITIALS) {
        if (app->screen == HM_SCREEN_PLAY && g->round.state == HM_ROUND_PLAYING) app->overlay = HM_OVERLAY_PAUSE;
        hm_app_open_overlay(app, HM_OVERLAY_HELP);
        return;
    }
    switch (app->screen) {
    case HM_SCREEN_TITLE:
        if (a == HM_ACT_UP) menu_move(app, &app->title_row, HM_TITLE_COUNT, -1);
        else if (a == HM_ACT_DOWN) menu_move(app, &app->title_row, HM_TITLE_COUNT, 1);
        else if (a == HM_ACT_CONFIRM) title_select(app, app->title_row);
        else if (a == HM_ACT_BACK) hm_app_open_overlay(app, HM_OVERLAY_CONFIRM_QUIT);
        break;
    case HM_SCREEN_DEMO:
        hm_app_open(app, HM_SCREEN_TITLE);
        cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
        break;
    case HM_SCREEN_SETUP: setup_action(app, a); break;
    case HM_SCREEN_PLAY:
        if (g->round.state != HM_ROUND_PLAYING) {
            if (!app->result_ready) break;
            if (a == HM_ACT_CONFIRM) finish_result(app, false);
            else if (a == HM_ACT_BACK) finish_result(app, true);
            break;
        }
        switch (a) {
        case HM_ACT_LEFT: move_key_cursor(app, -1, 0); break;
        case HM_ACT_RIGHT: move_key_cursor(app, 1, 0); break;
        case HM_ACT_UP: move_key_cursor(app, 0, -1); break;
        case HM_ACT_DOWN: move_key_cursor(app, 0, 1); break;
        case HM_ACT_CONFIRM: guess(app, hm_keyboard_letter(app, app->key_cursor)); break;
        case HM_ACT_BACK:
            hm_app_open_overlay(app, HM_OVERLAY_PAUSE);
            cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
            break;
        case HM_ACT_HINT_REVEAL:
            if (!hm_game_hints_allowed(g)) {
                toast(app, "No hints in two-player games");
                cue(app, HM_CUE_NOPE, 0.8f, 1.0f, 0.0f);
            } else if (!hm_game_hint_reveal(g) && g->yarn > 0) {
                toast(app, "Almost there: find the last letter yourself!");
                cue(app, HM_CUE_NOPE, 0.8f, 1.0f, 0.0f);
            }
            handle_events(app);
            break;
        case HM_ACT_HINT_SWEEP:
            if (!hm_game_hints_allowed(g)) {
                toast(app, "No hints in two-player games");
                cue(app, HM_CUE_NOPE, 0.8f, 1.0f, 0.0f);
            } else if (!hm_game_hint_sweep(g) && g->yarn > 0) {
                toast(app, "Nothing left to sweep");
                cue(app, HM_CUE_NOPE, 0.8f, 1.0f, 0.0f);
            }
            handle_events(app);
            break;
        default: break;
        }
        break;
    case HM_SCREEN_ENTRY:
        if (a <= HM_ACT_RIGHT) {
            /* the d-pad walks the on-screen keys so a gamepad can type */
            if (app->entry_cursor) move_key_cursor(app, a == HM_ACT_LEFT ? -1 : a == HM_ACT_RIGHT ? 1 : 0,
                                                   a == HM_ACT_UP ? -1 : a == HM_ACT_DOWN ? 1 : 0);
            app->entry_cursor = true;
            cue(app, HM_CUE_MENU_MOVE, 0.4f, 1.0f, 0.0f);
        } else if (a == HM_ACT_TYPE) {
            if (app->entry_cursor) hm_app_char(app, (uint32_t)hm_keyboard_letter(app, app->key_cursor));
            app->entry_cursor = true;
        } else if (a == HM_ACT_CONFIRM) entry_confirm(app);
        else if (a == HM_ACT_ERASE && app->entry_len > 0) app->entry[--app->entry_len] = '\0', cue(app, HM_CUE_KEY, 0.4f, 0.8f, 0.0f);
        else if (a == HM_ACT_TOGGLE) app->entry_visible = !app->entry_visible;
        else if (a == HM_ACT_BACK) hm_app_open(app, HM_SCREEN_TITLE), cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
        break;
    case HM_SCREEN_INITIALS:
        if (a == HM_ACT_CONFIRM) initials_finish(app);
        else if (a == HM_ACT_ERASE || a == HM_ACT_LEFT) {
            if (app->initials_pos > 0) --app->initials_pos;
            cue(app, HM_CUE_MENU_MOVE, 0.5f, 1.0f, 0.0f);
        } else if (a == HM_ACT_RIGHT) {
            if (app->initials_pos < 2) ++app->initials_pos;
            cue(app, HM_CUE_MENU_MOVE, 0.5f, 1.0f, 0.0f);
        } else if (a == HM_ACT_UP || a == HM_ACT_DOWN) {
            char *c = &app->initials[app->initials_pos];
            int v = *c == ' ' ? 0 : *c - 'A';
            v = (v + (a == HM_ACT_UP ? 25 : 1)) % 26;
            *c = (char)('A' + v);
            cue(app, HM_CUE_MENU_MOVE, 0.5f, 1.0f + 0.02f * (float)v, 0.0f);
        } else if (a == HM_ACT_BACK) {
            initials_finish(app);
        }
        break;
    case HM_SCREEN_STATS:
    case HM_SCREEN_SCORES:
    case HM_SCREEN_DAILY_DONE:
        if (a == HM_ACT_BACK || a == HM_ACT_CONFIRM) {
            hm_app_open(app, HM_SCREEN_TITLE);
            cue(app, HM_CUE_MENU_BACK, 0.7f, 1.0f, 0.0f);
        }
        break;
    default:
        break;
    }
}

void hm_app_char(hm_app *app, uint32_t ch)
{
    char c;
    if (ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';
    if (app->screen == HM_SCREEN_TITLE) app->screen_time = 0.0;
    if (app->overlay != HM_OVERLAY_NONE) {
        if (ch == '?' && app->overlay == HM_OVERLAY_HELP) hm_app_action(app, HM_ACT_BACK);
        return;
    }
    if (app->screen == HM_SCREEN_DEMO) {
        hm_app_action(app, HM_ACT_BACK);
        return;
    }
    if (ch == '?') {
        hm_app_action(app, HM_ACT_HELP);
        return;
    }
    if (app->screen == HM_SCREEN_PLAY) {
        if (ch >= 'A' && ch <= 'Z') guess(app, (char)ch);
        else if (ch == '1') hm_app_action(app, HM_ACT_HINT_REVEAL);
        else if (ch == '2') hm_app_action(app, HM_ACT_HINT_SWEEP);
        else if (ch == ' ' && app->game.round.state != HM_ROUND_PLAYING) hm_app_action(app, HM_ACT_CONFIRM);
        return;
    }
    if (app->screen == HM_SCREEN_ENTRY) {
        if (ch >= 'A' && ch <= 'Z' && app->entry_len < HM_MAX_WORD - 1u) {
            app->entry[app->entry_len++] = (char)ch;
            app->entry[app->entry_len] = '\0';
            cue(app, HM_CUE_KEY, 0.5f, 1.0f + 0.01f * (float)app->entry_len, 0.0f);
        } else if (ch == ' ' && app->entry_len > 0 && app->entry[app->entry_len - 1] != ' ' &&
                   app->entry_len < HM_MAX_WORD - 1u) {
            app->entry[app->entry_len++] = ' ';
            app->entry[app->entry_len] = '\0';
        }
        return;
    }
    if (app->screen == HM_SCREEN_INITIALS) {
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) {
            c = (char)ch;
            app->initials[app->initials_pos] = c;
            if (app->initials_pos < 2) ++app->initials_pos;
            cue(app, HM_CUE_KEY, 0.5f, 1.0f, 0.0f);
        }
        return;
    }
    if (app->screen == HM_SCREEN_SETUP && ch == ' ') hm_app_action(app, HM_ACT_CONFIRM);
}

/* ---- pointer ---------------------------------------------------------- */

void hm_app_clear_hits(hm_app *app)
{
    app->hit_count = 0;
}

void hm_app_add_hit(hm_app *app, int x, int y, int w, int h, hm_hit_kind kind, int value)
{
    hm_hit *hit;
    if (app->hit_count >= HM_HIT_CAP || w <= 0 || h <= 0) return;
    hit = &app->hits[app->hit_count++];
    hit->x = x;
    hit->y = y;
    hit->w = w;
    hit->h = h;
    hit->kind = (uint8_t)kind;
    hit->value = value;
}

static const hm_hit *hit_at(const hm_app *app, int x, int y)
{
    unsigned i = app->hit_count;
    while (i-- > 0) {
        const hm_hit *h = &app->hits[i];
        if (x >= h->x && y >= h->y && x < h->x + h->w && y < h->y + h->h) return h;
    }
    return NULL;
}

static int *current_row(hm_app *app)
{
    switch (app->overlay) {
    case HM_OVERLAY_PAUSE: return &app->pause_row;
    case HM_OVERLAY_SETTINGS: return &app->settings_row;
    case HM_OVERLAY_CONFIRM_QUIT: return &app->menu_row;
    case HM_OVERLAY_HELP: return &app->help_page;
    default: break;
    }
    if (app->screen == HM_SCREEN_TITLE) return &app->title_row;
    return &app->menu_row;
}

void hm_app_hover(hm_app *app, int x, int y)
{
    const hm_hit *h = hit_at(app, x, y);
    app->hover_kind = h ? h->kind : 0;
    app->hover_value = h ? h->value : 0;
    if (h && h->kind == HM_HIT_ROW && app->overlay != HM_OVERLAY_HELP) {
        int *row = current_row(app);
        if (*row != h->value) {
            *row = h->value;
            cue(app, HM_CUE_MENU_MOVE, 0.4f, 1.0f, 0.0f);
        }
    }
}

bool hm_app_click(hm_app *app, int x, int y)
{
    const hm_hit *found = hit_at(app, x, y);
    hm_hit h;
    if (!found) {
        if (app->screen == HM_SCREEN_DEMO) hm_app_action(app, HM_ACT_BACK);
        return false;
    }
    h = *found;
    switch ((hm_hit_kind)h.kind) {
    case HM_HIT_KEY:
        if (app->screen == HM_SCREEN_PLAY) app->key_cursor = hm_keyboard_index(app, (char)h.value);
        hm_app_char(app, (uint32_t)h.value);
        break;
    case HM_HIT_ROW:
        *current_row(app) = h.value;
        hm_app_action(app, HM_ACT_CONFIRM);
        break;
    case HM_HIT_ACTION: hm_app_action(app, (hm_action)h.value); break;
    case HM_HIT_CATEGORY:
        if (app->setup_category == h.value - 1 && !app->setup_on_difficulty) {
            hm_app_action(app, HM_ACT_CONFIRM);
        } else {
            app->setup_category = h.value - 1;
            app->setup_on_difficulty = false;
            cue(app, HM_CUE_MENU_MOVE, 0.6f, 1.0f, 0.0f);
        }
        break;
    case HM_HIT_DIFFICULTY:
        app->setup_difficulty = h.value;
        app->setup_on_difficulty = true;
        cue(app, HM_CUE_MENU_MOVE, 0.6f, 1.0f, 0.0f);
        break;
    case HM_HIT_ADJUST:
        app->settings_row = h.value / 2;
        adjust_setting(app, h.value / 2, (h.value & 1) ? 1 : -1);
        break;
    default: break;
    }
    return true;
}

/* ---- tick ------------------------------------------------------------- */

static void demo_tick(hm_app *app)
{
    hm_game *g = &app->game;
    if (app->time < app->demo_next_at) return;
    if (g->round.state == HM_ROUND_PLAYING) {
        char c = hm_solver_pick(&g->round, HM_SOLVER_DEMO, &app->demo_rng);
        (void)hm_game_guess(g, c);
        handle_events(app);
        app->demo_next_at = app->time + 0.55 + 0.5 * (double)hm_rng_float(&app->demo_rng);
        if (g->round.state != HM_ROUND_PLAYING) app->demo_next_at = app->time + 3.2;
        return;
    }
    if (++app->demo_words >= DEMO_WORDS) {
        hm_app_open(app, HM_SCREEN_TITLE);
        return;
    }
    hm_game_next_word(g);
    handle_events(app);
    app->demo_next_at = app->time + 1.2;
}

void hm_app_tick(hm_app *app)
{
    const double dt = HM_TICK_DT;
    app->time += dt;
    app->screen_time += dt;
    ++app->ticks;
    update_particles(app, (float)dt);
    if (app->screen == HM_SCREEN_TITLE && app->overlay == HM_OVERLAY_NONE && app->screen_time > TITLE_IDLE_SECONDS)
        hm_app_start_mode(app, HM_MODE_DEMO);
    if (app->screen == HM_SCREEN_DEMO) demo_tick(app);
    if (app->screen == HM_SCREEN_PLAY && app->game.round.state != HM_ROUND_PLAYING && !app->result_ready &&
        app->round_ended_at >= 0.0 && app->time - app->round_ended_at > RESULT_DELAY)
        app->result_ready = true;
    /* the tile flip sound follows the staggered reveals */
    if (hm_app_showing_play(app)) {
        unsigned i;
        for (i = 0; i < app->game.round.len; ++i) {
            double t = app->tile_at[i];
            if (t > 0.0 && t <= app->time && t > app->time - dt && app->game.round.word[i] != ' ')
                cue(app, HM_CUE_TILE, 0.35f, 1.0f + 0.03f * (float)(i % 8u), -0.3f + 0.6f * (float)i / 20.0f);
        }
    }
    handle_events(app);
}
