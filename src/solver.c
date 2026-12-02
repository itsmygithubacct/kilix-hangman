#include "hm_solver.h"

#include <string.h>

static const char english_order[] = "ETAOINSRHLDCUMFPGWYBVKXJQZ";

static bool consistent(const hm_round *r, const char *w)
{
    unsigned i;
    uint32_t excluded = (r->guessed & ~r->letters) | r->swept;
    if (strlen(w) != r->len) return false;
    for (i = 0; i < r->len; ++i) {
        char shown = hm_round_revealed(r, i) ? r->word[i] : 0, c = w[i];
        if ((r->word[i] == ' ') != (c == ' ')) return false;
        if (c == ' ') continue;
        if (excluded & (1u << (c - 'A'))) return false;
        if (shown) {
            if (c != shown) return false;
        } else if (r->guessed & (1u << (c - 'A'))) {
            /* a guessed letter would already be showing here */
            return false;
        }
    }
    return true;
}

unsigned hm_solver_candidates(const hm_round *r)
{
    unsigned n = hm_word_total(), i, count = 0;
    for (i = 0; i < n; ++i)
        if (consistent(r, hm_word_text(hm_word_at(i)))) ++count;
    return count;
}

static bool open_letter(const hm_round *r, char c)
{
    return !((r->guessed | r->swept) & (1u << (c - 'A')));
}

static char casual_pick(const hm_round *r, unsigned skip)
{
    unsigned i;
    for (i = 0; english_order[i]; ++i) {
        if (!open_letter(r, english_order[i])) continue;
        if (skip == 0) return english_order[i];
        --skip;
    }
    for (i = 0; english_order[i]; ++i)
        if (open_letter(r, english_order[i])) return english_order[i];
    return 0;
}

char hm_solver_pick(const hm_round *r, hm_solver_skill skill, hm_rng *rng)
{
    unsigned counts[26] = {0}, n, i, best = 0, second = 0, matches = 0;
    char pick = 0, runner = 0;
    if (r->state != HM_ROUND_PLAYING) return 0;
    if (skill == HM_SOLVER_CASUAL) return casual_pick(r, 0);
    n = hm_word_total();
    for (i = 0; i < n; ++i) {
        const char *w = hm_word_text(hm_word_at(i));
        uint32_t seen = 0;
        unsigned k;
        /* a person knows only part of the list: a fixed ~45% of it */
        if (skill == HM_SOLVER_HUMAN && ((i * 2654435761u) >> 9) % 100u >= 75u) continue;
        if (!consistent(r, w)) continue;
        ++matches;
        for (k = 0; w[k]; ++k) {
            char c = w[k];
            if (c < 'A' || c > 'Z') continue;
            if (seen & (1u << (c - 'A'))) continue;
            seen |= 1u << (c - 'A');
            if (open_letter(r, c)) ++counts[c - 'A'];
        }
    }
    if (matches == 0) return casual_pick(r, 0);
    /* rank by candidate count, ties broken by English frequency */
    for (i = 0; english_order[i]; ++i) {
        char c = english_order[i];
        unsigned v = counts[c - 'A'];
        if (!open_letter(r, c) || v == 0) continue;
        if (v > best) {
            second = best;
            runner = pick;
            best = v;
            pick = c;
        } else if (v > second) {
            second = v;
            runner = c;
        }
    }
    if (!pick) return casual_pick(r, 0);
    if (skill == HM_SOLVER_HUMAN && rng) {
        unsigned roll = hm_rng_below(rng, 100u);
        if (r->guesses < 3u && roll < 40u) return casual_pick(r, hm_rng_below(rng, 4u));
        if (roll < 25u && runner) return runner;
        return pick;
    }
    if (skill == HM_SOLVER_DEMO && rng) {
        unsigned roll = hm_rng_below(rng, 100u);
        /* early on, sometimes guess like a person instead */
        if (r->guesses < 4u && roll < 35u) return casual_pick(r, hm_rng_below(rng, 3u));
        if (roll < 20u && runner) return runner;
    }
    return pick;
}
