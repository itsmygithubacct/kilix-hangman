#ifndef HM_SOLVER_H
#define HM_SOLVER_H

/*
 * Letter-choosing AI. HM_SOLVER_EXPERT knows the whole word list and picks
 * the letter found in the most remaining candidates; HM_SOLVER_CASUAL only
 * knows English letter frequencies, much like a person guessing cold. The
 * attract demo blends in a little randomness so it misses now and then.
 * HM_SOLVER_HUMAN stands in for a player when checking balance: it reasons
 * from the revealed pattern but only knows part of the list, and opens with
 * common letters as people do.
 */

#include "hm_game.h"

typedef enum hm_solver_skill {
    HM_SOLVER_EXPERT = 0,
    HM_SOLVER_CASUAL,
    HM_SOLVER_DEMO,
    HM_SOLVER_HUMAN   /* patterns over a partial vocabulary, some cold guesses */
} hm_solver_skill;

/* Number of list words consistent with what the round shows so far. */
unsigned hm_solver_candidates(const hm_round *round);
/* The next letter to guess (A-Z), or 0 when the round is over. */
char hm_solver_pick(const hm_round *round, hm_solver_skill skill, hm_rng *rng);

#endif
