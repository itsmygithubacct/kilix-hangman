#ifndef HM_SELFTEST_H
#define HM_SELFTEST_H

#include "hm_game.h"

#include <stdbool.h>
#include <stdio.h>

typedef struct hm_selftest_skill {
    unsigned played, won;
    double misses_won;       /* mean misses on solved words */
} hm_selftest_skill;

typedef struct hm_selftest_report {
    unsigned words;                              /* per difficulty and skill */
    hm_selftest_skill expert[HM_DIFF_COUNT];
    hm_selftest_skill casual[HM_DIFF_COUNT];
    unsigned climbs;
    double climb_altitude_median, climb_score_median;
    unsigned climb_altitude_max;
    unsigned app_ticks;                          /* attract simulation length */
    unsigned app_demo_words;
    unsigned failures;
    bool deterministic;
} hm_selftest_report;

/* Plays `words` words per difficulty with the expert and casual solvers,
 * several Sky Climb runs, and a long attract-mode simulation through the
 * full app, checking rule invariants throughout and replay determinism. */
bool hm_selftest_run(unsigned words, uint32_t seed, hm_selftest_report *report, FILE *log);

#endif
