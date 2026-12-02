#ifndef HM_APP_H
#define HM_APP_H

/*
 * Platform-neutral application: screens, menus, settings, statistics,
 * attract demo, effects and the running game. Front ends (Kitty graphics,
 * the text terminal, the Wayland window, headless tests) feed actions,
 * typed letters and clicks, call hm_app_tick at HM_TICK_HZ and draw with a
 * renderer that reads this state and registers clickable regions.
 */

#include "hm_game.h"
#include "hm_profile.h"

#include <stdbool.h>
#include <stdint.h>

#define HM_TICK_HZ 60
#define HM_TICK_DT (1.0 / HM_TICK_HZ)

typedef enum hm_action {
    HM_ACT_UP = 0,
    HM_ACT_DOWN,
    HM_ACT_LEFT,
    HM_ACT_RIGHT,
    HM_ACT_CONFIRM,
    HM_ACT_BACK,      /* Esc: back / pause */
    HM_ACT_ERASE,     /* Backspace */
    HM_ACT_HINT_REVEAL,
    HM_ACT_HINT_SWEEP,
    HM_ACT_HELP,
    HM_ACT_TOGGLE,    /* Tab: show/hide the secret word while typing it */
    HM_ACT_QUIT,      /* Ctrl+Q / window close: ask to quit */
    HM_ACT_TYPE,      /* gamepad A while typing a secret word: type the highlighted key */
    HM_ACT_COUNT
} hm_action;

typedef enum hm_screen {
    HM_SCREEN_TITLE = 0,
    HM_SCREEN_DEMO,       /* attract: the robot plays */
    HM_SCREEN_SETUP,      /* Classic: pack and difficulty */
    HM_SCREEN_PLAY,
    HM_SCREEN_ENTRY,      /* Two Players: type the secret word */
    HM_SCREEN_DAILY_DONE, /* today's word already played */
    HM_SCREEN_STATS,
    HM_SCREEN_SCORES,
    HM_SCREEN_INITIALS,
    HM_SCREEN_COUNT
} hm_screen;

typedef enum hm_overlay {
    HM_OVERLAY_NONE = 0,
    HM_OVERLAY_PAUSE,
    HM_OVERLAY_HELP,
    HM_OVERLAY_SETTINGS,
    HM_OVERLAY_CONFIRM_QUIT
} hm_overlay;

/* Title menu rows. */
typedef enum hm_title_item {
    HM_TITLE_CLASSIC = 0,
    HM_TITLE_CLIMB,
    HM_TITLE_DAILY,
    HM_TITLE_DUEL,
    HM_TITLE_STATS,
    HM_TITLE_SCORES,
    HM_TITLE_SETTINGS,
    HM_TITLE_HELP,
    HM_TITLE_QUIT,
    HM_TITLE_COUNT
} hm_title_item;

typedef enum hm_setting_row {
    HM_SET_MASTER = 0,
    HM_SET_MUSIC,
    HM_SET_SFX,
    HM_SET_DIFFICULTY,
    HM_SET_KEYBOARD,
    HM_SET_MOTION,
    HM_SET_CONTRAST,
    HM_SET_RENDERER,
    HM_SET_BACK,
    HM_SET_COUNT
} hm_setting_row;

#define HM_PAUSE_ROWS 5   /* resume, help, settings, quit to title, quit game */
#define HM_HELP_PAGES 4

/* Sound cues the front ends turn into audio. */
typedef enum hm_cue {
    HM_CUE_KEY = 0,       /* typing a letter */
    HM_CUE_HIT,           /* correct letter (pitch rises with the count) */
    HM_CUE_POP,           /* a balloon pops */
    HM_CUE_REPEAT,
    HM_CUE_WIN,
    HM_CUE_LOSE,
    HM_CUE_HINT,
    HM_CUE_SWEEP,
    HM_CUE_NOPE,          /* not allowed */
    HM_CUE_BALLOON_UP,    /* balloon regained */
    HM_CUE_BAND_UP,
    HM_CUE_STREAK,
    HM_CUE_MENU_MOVE,
    HM_CUE_MENU_SELECT,
    HM_CUE_MENU_BACK,
    HM_CUE_TILE,          /* one tile flipping over */
    HM_CUE_WHOOSH,        /* screen transition */
    HM_CUE_DAILY,
    HM_CUE_RECORD,        /* new high score */
    HM_CUE_COUNT
} hm_cue;

typedef struct hm_cue_event {
    uint8_t cue;
    float gain;
    float pitch;
    float pan;
} hm_cue_event;

#define HM_CUE_CAP 32

/* Clickable regions registered by the renderer, in its own units (pixels
 * or cells); the front end passes clicks in the same units. */
typedef enum hm_hit_kind {
    HM_HIT_KEY = 1,       /* value: letter */
    HM_HIT_ROW,           /* value: menu row of the current screen/overlay */
    HM_HIT_ACTION,        /* value: hm_action */
    HM_HIT_CATEGORY,      /* value: category + 1 (0 mixed) */
    HM_HIT_DIFFICULTY,    /* value: hm_difficulty */
    HM_HIT_ADJUST         /* value: settings row * 2 + (0 left, 1 right) */
} hm_hit_kind;

typedef struct hm_hit {
    int x, y, w, h;
    uint8_t kind;
    int value;
} hm_hit;

#define HM_HIT_CAP 160

typedef enum hm_particle_kind {
    HM_PART_CONFETTI = 0,
    HM_PART_SHRED,        /* balloon rubber */
    HM_PART_SPARK,
    HM_PART_STAR
} hm_particle_kind;

/* Particles live in normalized coordinates: scene ones (0..1 of the scene
 * panel) or screen ones (0..1 of the whole frame). */
typedef struct hm_particle {
    float x, y, vx, vy;
    float life, max_life;
    float spin, angle;
    uint32_t color;
    uint8_t kind;
    bool screen;
    bool active;
} hm_particle;

#define HM_PARTICLE_CAP 320

typedef struct hm_balloon_fx {
    double popped_at;     /* < 0 while intact */
    double born_at;       /* inflate animation */
} hm_balloon_fx;

typedef struct hm_popup {
    char text[24];
    double at;
    bool active;
} hm_popup;

typedef struct hm_app_storage {
    void *user;
    bool (*save_settings)(void *user, const hm_settings *settings);
    bool (*save_profile)(void *user, const hm_profile *profile);
} hm_app_storage;

typedef struct hm_app {
    hm_game game;
    hm_settings settings;
    hm_profile profile;
    hm_app_storage storage;

    hm_screen screen;
    hm_screen previous_screen;
    hm_overlay overlay;
    hm_overlay overlay_return;
    double screen_time;        /* seconds since the screen changed */
    double transition_at;      /* fade-in start */
    int menu_row;
    int title_row;
    int pause_row;
    int settings_row;
    int help_page;
    int help_scroll;           /* lines scrolled on a help page that does not fit */
    int help_scroll_max;       /* set by the renderer each frame: 0 when the page fits */
    int setup_category;        /* -1 mixed .. count-1 */
    int setup_difficulty;
    bool setup_on_difficulty;  /* focus on the difficulty row */
    bool quit;

    /* play */
    int key_cursor;            /* index into the on-screen keyboard */
    bool entry_cursor;         /* the d-pad has been used on the secret-word screen */
    double round_started_at;
    double round_ended_at;
    double tile_at[HM_MAX_WORD];   /* reveal time per position, < 0 hidden */
    double key_at[26];             /* last press feedback */
    double shake_at;
    float shake_power;
    double flash_at;
    uint32_t flash_color;
    hm_balloon_fx balloons[HM_MAX_BALLOONS];
    double pose_until;             /* short reaction poses */
    uint8_t pose;                  /* hm_pose */
    hm_popup popup;
    char toast[64];
    double toast_at;
    bool result_ready;             /* result panel accepts input */
    bool new_record;
    int record_rank;

    /* two players */
    char entry[HM_MAX_WORD + 1];
    unsigned entry_len;
    bool entry_visible;
    double entry_error_at;
    char entry_error[48];

    /* initials */
    char initials[4];
    unsigned initials_pos;

    /* attract demo */
    hm_rng demo_rng;
    double demo_next_at;
    unsigned demo_words;

    hm_particle particles[HM_PARTICLE_CAP];
    hm_rng fx_rng;

    hm_cue_event cues[HM_CUE_CAP];
    unsigned cue_head, cue_count;

    hm_hit hits[HM_HIT_CAP];
    unsigned hit_count;
    int hover_kind, hover_value;

    /* calendar, fed by the session (tests set it directly) */
    long today;
    int seconds_into_day;

    double time;
    uint32_t seed;
    uint64_t ticks;
} hm_app;

typedef enum hm_pose {
    HM_POSE_IDLE = 0,
    HM_POSE_WORRIED,
    HM_POSE_CHEER,
    HM_POSE_UMBRELLA,
    HM_POSE_COUNT
} hm_pose;

void hm_app_init(hm_app *app, const hm_settings *settings, const hm_profile *profile,
                 const hm_app_storage *storage, uint32_t seed);
void hm_app_set_date(hm_app *app, long day, int seconds_into_day);
void hm_app_action(hm_app *app, hm_action action);
/* A typed character: letters guess or type, space types a space. */
void hm_app_char(hm_app *app, uint32_t codepoint);
/* A click (or tap) at renderer coordinates; returns true when it hit something. */
bool hm_app_click(hm_app *app, int x, int y);
/* Pointer motion for hover highlights. */
void hm_app_hover(hm_app *app, int x, int y);
void hm_app_tick(hm_app *app);
bool hm_app_should_quit(const hm_app *app);
bool hm_app_pop_cue(hm_app *app, hm_cue_event *out);

/* Renderer support */
void hm_app_clear_hits(hm_app *app);
void hm_app_add_hit(hm_app *app, int x, int y, int w, int h, hm_hit_kind kind, int value);
hm_pose hm_app_pose(const hm_app *app);
/* Whether the play view (word, keyboard, scene) is what's on screen. */
bool hm_app_showing_play(const hm_app *app);
/* Fade-in amount 0..1 for the current screen. */
float hm_app_fade(const hm_app *app);
/* Label for a title row, a settings value and the pause rows. */
const char *hm_title_label(hm_title_item item);
const char *hm_title_blurb(hm_title_item item);
const char *hm_setting_label(hm_setting_row row);
void hm_setting_value(const hm_app *app, hm_setting_row row, char *out, size_t capacity);
const char *hm_pause_label(int row);

/* Starting points used by menus, tests and render-test scenes. */
void hm_app_start_mode(hm_app *app, hm_mode mode);
void hm_app_open(hm_app *app, hm_screen screen);
void hm_app_open_overlay(hm_app *app, hm_overlay overlay);

/* Keyboard layout shared by renderers and input. */
#define HM_KEY_ROWS 3
const char *hm_keyboard_row(const hm_app *app, unsigned row);
unsigned hm_keyboard_count(void);
char hm_keyboard_letter(const hm_app *app, int index);
int hm_keyboard_index(const hm_app *app, char letter);

/* Balloon cluster geometry in scene-normalized coordinates (x 0..1 across
 * the scene panel, y 0..1 down it): centre of balloon slot i of count,
 * including the gentle sway at time t. */
void hm_balloon_position(unsigned slot, unsigned count, double t, float *x, float *y);
uint32_t hm_balloon_color(unsigned slot);
/* Basket anchor (top centre of the Kilix sprite box) and its lift. */
void hm_basket_position(const hm_app *app, float *x, float *y);

#endif
