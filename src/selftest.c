#include "hm_selftest.h"
#include "hm_app.h"
#include "hm_solver.h"
#include "hm_words.h"

#include <stdlib.h>
#include <string.h>

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static double median(double *v, unsigned n)
{
    if (n == 0) return 0.0;
    qsort(v, n, sizeof(double), cmp_double);
    return n % 2u ? v[n / 2u] : 0.5 * (v[n / 2u - 1u] + v[n / 2u]);
}

/* Rules that must hold after every guess. */
static bool round_valid(const hm_round *r, FILE *log, uint32_t seed)
{
    unsigned i, hidden = 0;
    uint32_t wrong = r->guessed & ~r->letters;
    unsigned wrong_count = 0;
    for (i = 0; i < 26; ++i)
        if (wrong & (1u << i)) ++wrong_count;
    if (r->misses != wrong_count || r->misses > r->balloons) {
        if (log) fprintf(log, "selftest: seed %u: miss count %u disagrees with guesses (%u)\n", seed, r->misses, wrong_count);
        return false;
    }
    for (i = 0; i < r->len; ++i) {
        char c = r->word[i];
        if (c == ' ') continue;
        if (!(r->guessed & (1u << (c - 'A')))) ++hidden;
    }
    if (hidden != hm_round_hidden_count(r)) {
        if (log) fprintf(log, "selftest: seed %u: hidden count mismatch\n", seed);
        return false;
    }
    if (r->state == HM_ROUND_WON && hidden != 0) return false;
    if (r->state == HM_ROUND_LOST && r->misses != r->balloons) return false;
    if (r->state == HM_ROUND_PLAYING && (hidden == 0 || r->misses >= r->balloons)) return false;
    return true;
}

/* Plays the current round to the end; false on a broken invariant. */
static bool play_round(hm_game *g, hm_solver_skill skill, hm_rng *rng, FILE *log, uint32_t seed)
{
    unsigned guesses = 0;
    hm_event e;
    while (g->round.state == HM_ROUND_PLAYING) {
        char c = hm_solver_pick(&g->round, skill, rng);
        uint32_t before = g->score;
        if (!c || ++guesses > 26u) {
            if (log) fprintf(log, "selftest: seed %u: solver stalled on %s\n", seed, g->round.word);
            return false;
        }
        if (hm_game_guess(g, c) == HM_GUESS_REPEAT) {
            if (log) fprintf(log, "selftest: seed %u: solver repeated %c\n", seed, c);
            return false;
        }
        if (g->score < before || !round_valid(&g->round, log, seed)) return false;
    }
    while (hm_game_pop_event(g, &e)) {
    }
    return true;
}

static bool classic_words(unsigned words, uint32_t seed, hm_difficulty d, hm_solver_skill skill,
                          hm_selftest_skill *out, FILE *log)
{
    static hm_game g;
    hm_rng rng;
    unsigned i, miss_total = 0;
    hm_rng_seed(&rng, seed ^ 0x51u);
    hm_game_start(&g, HM_MODE_CLASSIC, HM_CATEGORY_MIXED, d, seed, 0);
    memset(out, 0, sizeof(*out));
    for (i = 0; i < words; ++i) {
        hm_game_next_word(&g);
        if (!hm_word_valid(g.round.word)) return false;
        if (!play_round(&g, skill, &rng, log, seed + i)) return false;
        ++out->played;
        if (g.round.state == HM_ROUND_WON) {
            ++out->won;
            miss_total += g.round.misses;
        }
    }
    out->misses_won = out->won ? (double)miss_total / out->won : 0.0;
    return g.played == words;
}

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    const unsigned char *b = p;
    size_t i;
    for (i = 0; i < n; ++i) {
        h ^= b[i];
        h *= 1099511628211ull;
    }
    return h;
}

/* The whole app in attract mode: title, demo words, back to title. */
static bool simulate_app(uint32_t seed, unsigned ticks, uint64_t *hash, unsigned *demo_words)
{
    static hm_app app;
    hm_settings s;
    hm_profile p;
    unsigned t;
    uint64_t h = 1469598103934665603ull;
    hm_settings_default(&s);
    hm_profile_default(&p);
    hm_app_init(&app, &s, &p, NULL, seed);
    hm_app_set_date(&app, hm_day_number(2026, 12, 2), 55500);
    *demo_words = 0;
    for (t = 0; t < ticks; ++t) {
        hm_cue_event c;
        unsigned before = app.game.played;
        bool demo = app.screen == HM_SCREEN_DEMO;
        hm_app_tick(&app);
        while (hm_app_pop_cue(&app, &c)) h = fnv(h, &c.cue, sizeof(c.cue));
        if (demo && app.game.played > before) ++*demo_words;
        if (app.screen >= HM_SCREEN_COUNT || app.game.score > 10000000u) return false;
        if (app.screen == HM_SCREEN_DEMO && !round_valid(&app.game.round, NULL, seed)) return false;
    }
    h = fnv(h, &app.game.score, sizeof(app.game.score));
    h = fnv(h, app.game.round.word, sizeof(app.game.round.word));
    h = fnv(h, &app.game.round.guessed, sizeof(app.game.round.guessed));
    h = fnv(h, &app.screen, sizeof(app.screen));
    h = fnv(h, &app.ticks, sizeof(app.ticks));
    *hash = h;
    return true;
}

bool hm_selftest_run(unsigned words, uint32_t seed, hm_selftest_report *r, FILE *log)
{
    static hm_game g;
    double alt[64], score[64];
    unsigned d, i;
    uint64_t h1 = 0, h2 = 0;
    unsigned demo2 = 0;
    bool ok = true;
    memset(r, 0, sizeof(*r));
    hm_words_init();
    if (words == 0) words = 1;
    r->words = words;
    for (d = 0; d < HM_DIFF_COUNT; ++d) {
        if (!classic_words(words, seed + d * 101u, (hm_difficulty)d, HM_SOLVER_EXPERT, &r->expert[d], log)) ++r->failures;
        if (!classic_words(words, seed + d * 211u, (hm_difficulty)d, HM_SOLVER_CASUAL, &r->casual[d], log)) ++r->failures;
    }
    r->climbs = words / 10u < 8u ? 8u : words / 10u > 64u ? 64u : words / 10u;
    for (i = 0; i < r->climbs; ++i) {
        hm_rng rng;
        unsigned guard = 0;
        hm_rng_seed(&rng, seed * 31u + i);
        hm_game_start(&g, HM_MODE_CLIMB, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, seed + i * 7919u, 3);
        while (!g.run_over && guard++ < 400u) {
            hm_game_next_word(&g);
            if (!play_round(&g, HM_SOLVER_CASUAL, &rng, log, seed + i)) {
                ++r->failures;
                break;
            }
        }
        if (!g.run_over) {
            if (log) fprintf(log, "selftest: climb %u never ended\n", i);
            ++r->failures;
        }
        alt[i] = (double)g.altitude;
        score[i] = (double)g.score;
        if (g.altitude > r->climb_altitude_max) r->climb_altitude_max = g.altitude;
    }
    r->climb_altitude_median = median(alt, r->climbs);
    r->climb_score_median = median(score, r->climbs);
    r->app_ticks = HM_TICK_HZ * 60u * 4u;
    if (!simulate_app(seed, r->app_ticks, &h1, &r->app_demo_words)) {
        if (log) fprintf(log, "selftest: attract simulation broke an invariant\n");
        ++r->failures;
    }
    if (simulate_app(seed, r->app_ticks, &h2, &demo2)) r->deterministic = h1 == h2 && demo2 == r->app_demo_words;
    if (!r->deterministic && log) fprintf(log, "selftest: attract replay diverged\n");
    if (r->app_demo_words == 0) {
        if (log) fprintf(log, "selftest: the attract demo never played a word\n");
        ++r->failures;
    }
    ok = r->failures == 0 && r->deterministic;
    return ok;
}
