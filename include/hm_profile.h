#ifndef HM_PROFILE_H
#define HM_PROFILE_H

/*
 * Saved progress: settings, statistics, streaks, the daily-word record, the
 * Sky Climb high-score table and the yarn-ball purse. Versioned,
 * little-endian codecs over kilix-state; files live in
 * $XDG_DATA_HOME/kilix-hangman.
 */

#include "hm_game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HM_SCORE_ROWS 8
#define HM_PROFILE_MAX_BYTES 2048
#define HM_SETTINGS_MAX_BYTES 64
#define HM_STARTING_YARN 3

typedef enum hm_renderer_choice {
    HM_RENDERER_AUTO = 0,
    HM_RENDERER_GL,
    HM_RENDERER_SCALAR,
    HM_RENDERER_TEXT,
    HM_RENDERER_COUNT
} hm_renderer_choice;

typedef enum hm_layout_choice { HM_KEYS_QWERTY = 0, HM_KEYS_ABC, HM_KEYS_COUNT } hm_layout_choice;

typedef struct hm_settings {
    uint8_t master;          /* 0..10 */
    uint8_t music;           /* 0..10 */
    uint8_t sfx;             /* 0..10 */
    uint8_t difficulty;      /* hm_difficulty for Classic/Climb/Duel */
    uint8_t keyboard;        /* hm_layout_choice */
    uint8_t renderer;        /* hm_renderer_choice, used at next launch */
    uint8_t reduced_motion;  /* 1: no shake, gentler effects */
    uint8_t high_contrast;   /* 1: bolder tile colours */
    uint8_t category;        /* last Classic pack + 1 (0 = mixed) */
} hm_settings;

void hm_settings_default(hm_settings *s);
bool hm_settings_encode(const hm_settings *s, uint8_t *out, size_t capacity, size_t *size);
bool hm_settings_decode(const uint8_t *in, size_t size, hm_settings *s);

typedef struct hm_mode_stats {
    uint32_t played;
    uint32_t won;
    uint32_t points;
    uint16_t streak;
    uint16_t best_streak;
} hm_mode_stats;

typedef struct hm_score_row {
    char name[4];            /* three letters A-Z, NUL */
    uint32_t score;
    uint16_t altitude;       /* words solved */
    int32_t day;             /* hm_day_number when set */
} hm_score_row;

#define HM_STATS_MODES 4     /* classic, climb, daily, duel */
#define HM_STATS_CATEGORIES 24

typedef struct hm_profile {
    hm_mode_stats modes[HM_STATS_MODES];
    uint32_t distribution[HM_MAX_BALLOONS + 1];   /* wins by misses */
    uint32_t letters_guessed;
    uint32_t letters_hit;
    uint32_t hints_used;
    uint16_t yarn;
    uint16_t category_wins[HM_STATS_CATEGORIES];

    int32_t daily_last_day;   /* INT32_MIN: never */
    uint8_t daily_last_won;
    uint8_t daily_last_misses;
    uint8_t daily_last_hints;
    uint8_t daily_last_balloons;
    char daily_last_word[HM_MAX_WORD + 1];
    char daily_last_misses_text[27];
    uint16_t daily_streak;
    uint16_t daily_best;
    uint32_t daily_played;
    uint32_t daily_won;

    uint16_t climb_best_altitude;
    hm_score_row scores[HM_SCORE_ROWS];
} hm_profile;

void hm_profile_default(hm_profile *p);
bool hm_profile_encode(const hm_profile *p, uint8_t *out, size_t capacity, size_t *size);
bool hm_profile_decode(const uint8_t *in, size_t size, hm_profile *p);

/* Folds a finished round into the statistics. */
void hm_profile_record_round(hm_profile *p, const hm_game *g);
/* Records the daily result for g->day (once per day; later calls ignored). */
bool hm_profile_record_daily(hm_profile *p, const hm_game *g);
/* Whether the daily word for day has been played. */
bool hm_profile_daily_done(const hm_profile *p, long day);
/* Rank a score would take (0-based), or -1 if it misses the table. */
int hm_profile_score_rank(const hm_profile *p, uint32_t score);
/* Inserts a score row, returning its rank or -1. */
int hm_profile_insert_score(hm_profile *p, const char *name, uint32_t score, uint16_t altitude, int32_t day);
/* Share-style one-line summary of the last daily result into out. */
void hm_profile_daily_summary(const hm_profile *p, char *out, size_t capacity);

#endif
