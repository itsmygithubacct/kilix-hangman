#ifndef HM_GAME_H
#define HM_GAME_H

/*
 * Rules: one word (a round) and the mode around it (Classic, Sky Climb,
 * Daily, Two Players, and the attract demo). Pure and deterministic: no
 * I/O, no clocks. Presentation reads the round and drains the event queue.
 */

#include "hm_rng.h"
#include "hm_words.h"

#include <stdbool.h>
#include <stdint.h>

#define HM_MAX_BALLOONS 9
#define HM_YARN_MAX 99
#define HM_EVENT_CAP 32
#define HM_RECENT_CAP 48

typedef enum hm_round_state {
    HM_ROUND_PLAYING = 0,
    HM_ROUND_WON,
    HM_ROUND_LOST
} hm_round_state;

typedef enum hm_guess_result {
    HM_GUESS_INVALID = 0,   /* not a letter */
    HM_GUESS_REPEAT,        /* already guessed or swept */
    HM_GUESS_HIT,
    HM_GUESS_MISS,
    HM_GUESS_OVER           /* round already finished */
} hm_guess_result;

typedef struct hm_round {
    char word[HM_MAX_WORD + 1];   /* A-Z and spaces */
    uint8_t len;
    uint32_t letters;             /* letters present (bit 0 = A) */
    uint32_t guessed;             /* letters guessed, hits and misses */
    uint32_t swept;               /* absent letters removed by a hint */
    uint32_t hinted;              /* letters revealed by a hint */
    char miss_order[27];          /* missed letters in guess order */
    uint8_t misses;
    uint8_t balloons;             /* balloons at the start of the word */
    uint8_t state;                /* hm_round_state */
    uint8_t hints;
    uint8_t guesses;              /* letters guessed (hits + misses) */
    int16_t category;             /* HM_CATEGORY_MIXED for a typed word */
    uint8_t difficulty;           /* hm_difficulty */
} hm_round;

void hm_round_init(hm_round *r, const char *word, uint8_t balloons, int category, hm_difficulty d);
hm_guess_result hm_round_guess(hm_round *r, char letter);
bool hm_round_revealed(const hm_round *r, unsigned pos);
unsigned hm_round_balloons_left(const hm_round *r);
unsigned hm_round_hidden_count(const hm_round *r);
/* Letter a reveal hint would show: the hidden letter covering the most
 * positions, earliest first on ties; 0 when none is hidden. */
char hm_round_hint_letter(const hm_round *r);
/* Marks up to n absent, unguessed letters as swept (common letters first,
 * the way a player would guess them). Returns how many were swept. */
unsigned hm_round_sweep(hm_round *r, unsigned n);
/* Positions holding letter, as a bitmask over the first 32 positions. */
uint64_t hm_round_positions(const hm_round *r, char letter);

typedef enum hm_mode {
    HM_MODE_CLASSIC = 0,
    HM_MODE_CLIMB,
    HM_MODE_DAILY,
    HM_MODE_DUEL,
    HM_MODE_DEMO,
    HM_MODE_COUNT
} hm_mode;

typedef enum hm_event_kind {
    HM_EV_NEW_WORD = 1,
    HM_EV_HIT,          /* letter, count = positions revealed */
    HM_EV_MISS,         /* letter, value = balloon slot popped */
    HM_EV_REPEAT,
    HM_EV_WIN,          /* value = points */
    HM_EV_LOSE,
    HM_EV_HINT_REVEAL,  /* letter, count */
    HM_EV_HINT_SWEEP,   /* count = letters swept */
    HM_EV_NO_YARN,
    HM_EV_BALLOON_GAIN, /* value = new balloon count */
    HM_EV_BAND_UP,      /* value = new band */
    HM_EV_STREAK,       /* value = streak length (milestones) */
    HM_EV_YARN_GAIN,    /* value = amount */
    HM_EV_RUN_OVER
} hm_event_kind;

typedef struct hm_event {
    uint8_t kind;
    char letter;
    uint8_t count;
    int32_t value;
} hm_event;

/* Sky Climb altitude bands. */
#define HM_BAND_COUNT 3
const char *hm_band_name(unsigned band);
unsigned hm_band_for_altitude(unsigned words_solved);

typedef struct hm_game {
    uint8_t mode;               /* hm_mode */
    uint8_t difficulty;         /* chosen difficulty (classic/duel/climb start) */
    int16_t category;           /* chosen pack or HM_CATEGORY_MIXED */
    hm_round round;
    hm_word_ref word_ref;       /* source of the current word (category -1 if typed) */
    hm_rng rng;

    uint32_t score;             /* run score */
    uint32_t last_points;
    uint16_t streak;            /* consecutive solved words this run */
    uint16_t best_streak;
    uint16_t solved, played;
    uint16_t yarn;              /* hint currency */
    uint16_t yarn_spent;

    /* Sky Climb */
    uint8_t climb_balloons;
    uint8_t band;
    uint16_t altitude;          /* words solved on this climb */

    /* Daily */
    long day;

    /* Two players */
    uint8_t setter;             /* player who chose the current word */
    uint32_t duel_score[2];
    uint16_t duel_wins[2];
    uint16_t duel_round;
    bool awaiting_secret;

    bool run_over;
    bool round_scored;

    uint16_t recent[HM_RECENT_CAP];
    unsigned recent_count;

    hm_event events[HM_EVENT_CAP];
    unsigned event_head, event_count;
} hm_game;

uint8_t hm_balloons_for(hm_difficulty d);
void hm_game_start(hm_game *g, hm_mode mode, int category, hm_difficulty d, uint32_t seed, uint16_t yarn);
/* Picks and starts the next word (not for Two Players: use set_secret). */
void hm_game_next_word(hm_game *g);
/* Two Players: the setter's word. False if invalid. */
bool hm_game_set_secret(hm_game *g, const char *word);
/* Daily mode: chooses the day (call before next_word). */
void hm_game_set_day(hm_game *g, long day);
hm_guess_result hm_game_guess(hm_game *g, char letter);
/* Hints cost one yarn ball each; false when unavailable. */
bool hm_game_hint_reveal(hm_game *g);
bool hm_game_hint_sweep(hm_game *g);
bool hm_game_hints_allowed(const hm_game *g);
/* Points for the current (won) round in this game's context. */
uint32_t hm_game_round_points(const hm_game *g);
bool hm_game_pop_event(hm_game *g, hm_event *out);
const char *hm_mode_name(hm_mode mode);
const char *hm_difficulty_name(hm_difficulty d);

#endif
