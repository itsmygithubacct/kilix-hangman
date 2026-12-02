#ifndef HM_WORDS_H
#define HM_WORDS_H

/*
 * Word packs. Every list was written for this game; difficulty is graded
 * automatically from letter rarity and length, then split into thirds
 * inside each category so every pack has easy, medium and hard words.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HM_MAX_WORD 40

typedef enum hm_difficulty {
    HM_DIFF_EASY = 0,
    HM_DIFF_MEDIUM,
    HM_DIFF_HARD,
    HM_DIFF_COUNT
} hm_difficulty;

/* Category index HM_CATEGORY_MIXED means "any category". */
#define HM_CATEGORY_MIXED (-1)

typedef struct hm_word_ref {
    int16_t category;
    uint16_t index;
} hm_word_ref;

void hm_words_init(void);
unsigned hm_category_count(void);
const char *hm_category_name(int category);
/* A one-line description shown under the category name. */
const char *hm_category_blurb(int category);
unsigned hm_category_size(int category);
const char *hm_word_text(hm_word_ref ref);
hm_difficulty hm_word_difficulty(hm_word_ref ref);
/* Raw difficulty score (higher is harder); exposed for tests. */
double hm_word_score(const char *word);
unsigned hm_word_total(void);
/* Number of words in a category (or mixed) at a difficulty. */
unsigned hm_words_matching(int category, hm_difficulty difficulty);
/* The n-th word matching category/difficulty, in list order. */
bool hm_words_nth(int category, hm_difficulty difficulty, unsigned n, hm_word_ref *out);
/* Every word of every category, in order (n < hm_word_total()). */
hm_word_ref hm_word_at(unsigned n);

/* True when s is a valid puzzle: 2..HM_MAX_WORD chars of A-Z and single
 * spaces, at least two letters, no leading/trailing space. */
bool hm_word_valid(const char *s);
/* Number of distinct letters A-Z in s. */
unsigned hm_word_unique_letters(const char *s);

/* Daily word: days since 2026-01-01 (may be negative before it). */
long hm_day_number(int year, int month, int day);
void hm_day_date(long day_number, int *year, int *month, int *day);
/* Deterministic word for a day; every daily-pool word appears once per cycle. */
hm_word_ref hm_daily_word(long day_number);
unsigned hm_daily_pool_size(void);

#endif
