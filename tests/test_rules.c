/* Rules tests: word packs, rounds, modes, scoring, hints, the solver and
 * the saved profile. */
#include "hm_game.h"
#include "hm_profile.h"
#include "hm_solver.h"
#include "hm_words.h"
#include "hm_wordlists.h"
#include "test_util.h"

#include <stdint.h>
#include <string.h>

static void drain(hm_game *g)
{
    hm_event e;
    while (hm_game_pop_event(g, &e)) {
    }
}

static unsigned count_events(hm_game *g, hm_event_kind kind)
{
    hm_event e;
    unsigned n = 0;
    while (hm_game_pop_event(g, &e))
        if (e.kind == kind) ++n;
    return n;
}

static void solve(hm_game *g)
{
    unsigned i;
    for (i = 0; i < g->round.len && g->round.state == HM_ROUND_PLAYING; ++i)
        if (g->round.word[i] != ' ') (void)hm_game_guess(g, g->round.word[i]);
}

static char absent_letter(const hm_round *r, unsigned skip)
{
    char c;
    for (c = 'A'; c <= 'Z'; ++c) {
        if ((r->letters | r->guessed | r->swept) & (1u << (c - 'A'))) continue;
        if (skip-- == 0) return c;
    }
    return 0;
}

static void test_word_lists_are_clean(void)
{
    unsigned c, i, j, n = 0;
    hm_words_init();
    CHECK(hm_category_count() >= 15);
    for (c = 0; c < hm_pack_count; ++c) {
        CHECK(hm_packs[c].count >= 40);
        for (i = 0; i < hm_packs[c].count; ++i) {
            const char *w = hm_packs[c].words[i];
            CHECK(hm_word_valid(w));
            if (!hm_word_valid(w)) fprintf(stderr, "    bad word '%s'\n", w);
            ++n;
        }
    }
    CHECK_EQ_U(hm_word_total(), n);
    CHECK(n >= 800);
    /* no duplicates anywhere */
    for (i = 0; i < n; ++i)
        for (j = i + 1; j < n; ++j) {
            const char *a = hm_word_text(hm_word_at(i)), *b = hm_word_text(hm_word_at(j));
            if (strcmp(a, b) == 0) {
                CHECK(strcmp(a, b) != 0); /* no duplicate words */
                fprintf(stderr, "    duplicate '%s'\n", a);
            }
        }
}

static void test_word_validation(void)
{
    CHECK(hm_word_valid("CAT"));
    CHECK(hm_word_valid("UP IN THE AIR"));
    CHECK(!hm_word_valid("A"));
    CHECK(!hm_word_valid(""));
    CHECK(!hm_word_valid(" CAT"));
    CHECK(!hm_word_valid("CAT "));
    CHECK(!hm_word_valid("CA  T"));
    CHECK(!hm_word_valid("cat"));
    CHECK(!hm_word_valid("C4T"));
    CHECK(!hm_word_valid("ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOP"));
    CHECK_EQ_U(hm_word_unique_letters("BALLOON"), 5);
}

static void test_difficulty_grading(void)
{
    unsigned c, d;
    /* rare letters and short words grade harder */
    CHECK(hm_word_score("JAZZ") > hm_word_score("STRAWBERRY"));
    CHECK(hm_word_score("FJORD") > hm_word_score("TEMPERATURE"));
    for (c = 0; c < hm_category_count(); ++c)
        for (d = 0; d < HM_DIFF_COUNT; ++d) CHECK(hm_words_matching((int)c, (hm_difficulty)d) >= 10);
    CHECK_EQ_U(hm_words_matching(HM_CATEGORY_MIXED, HM_DIFF_EASY) +
                   hm_words_matching(HM_CATEGORY_MIXED, HM_DIFF_MEDIUM) +
                   hm_words_matching(HM_CATEGORY_MIXED, HM_DIFF_HARD),
               hm_word_total());
}

static void test_round_basics(void)
{
    hm_round r;
    hm_round_init(&r, "KITTEN", 6, 1, HM_DIFF_EASY);
    CHECK_EQ_U(r.len, 6);
    CHECK_EQ_U(hm_round_hidden_count(&r), 6);
    CHECK_EQ_U(hm_round_guess(&r, 't'), HM_GUESS_HIT);
    CHECK(hm_round_revealed(&r, 2) && hm_round_revealed(&r, 3) && !hm_round_revealed(&r, 0));
    CHECK_EQ_U(hm_round_guess(&r, 'T'), HM_GUESS_REPEAT);
    CHECK_EQ_U(hm_round_guess(&r, '7'), HM_GUESS_INVALID);
    CHECK_EQ_U(hm_round_guess(&r, 'Z'), HM_GUESS_MISS);
    CHECK_EQ_U(hm_round_balloons_left(&r), 5);
    CHECK(strcmp(r.miss_order, "Z") == 0);
    CHECK_EQ_U(hm_round_guess(&r, 'K'), HM_GUESS_HIT);
    CHECK_EQ_U(hm_round_guess(&r, 'I'), HM_GUESS_HIT);
    CHECK_EQ_U(hm_round_guess(&r, 'E'), HM_GUESS_HIT);
    CHECK_EQ_U(r.state, HM_ROUND_PLAYING);
    CHECK_EQ_U(hm_round_guess(&r, 'N'), HM_GUESS_HIT);
    CHECK_EQ_U(r.state, HM_ROUND_WON);
    CHECK_EQ_U(hm_round_guess(&r, 'Q'), HM_GUESS_OVER);
}

static void test_round_loss_reveals_word(void)
{
    hm_round r;
    const char *wrong = "QXZJV";
    unsigned i;
    hm_round_init(&r, "BALLOON", 5, 0, HM_DIFF_HARD);
    for (i = 0; i < 5; ++i) CHECK_EQ_U(hm_round_guess(&r, wrong[i]), HM_GUESS_MISS);
    CHECK_EQ_U(r.state, HM_ROUND_LOST);
    CHECK_EQ_U(hm_round_balloons_left(&r), 0);
    for (i = 0; i < r.len; ++i) CHECK(hm_round_revealed(&r, i));
}

static void test_phrase_spaces_are_free(void)
{
    hm_round r;
    hm_round_init(&r, "UP IN THE AIR", 6, 16, HM_DIFF_MEDIUM);
    CHECK(hm_round_revealed(&r, 2));
    CHECK_EQ_U(hm_round_hidden_count(&r), 10);
    CHECK_EQ_U(hm_round_guess(&r, ' '), HM_GUESS_INVALID);
}

static void test_hint_letter_and_sweep(void)
{
    hm_round r;
    unsigned n;
    hm_round_init(&r, "BANANA", 6, 2, HM_DIFF_EASY);
    CHECK(hm_round_hint_letter(&r) == 'A'); /* covers 3 positions */
    (void)hm_round_guess(&r, 'A');
    CHECK(hm_round_hint_letter(&r) == 'N');
    n = hm_round_sweep(&r, 3);
    CHECK_EQ_U(n, 3);
    /* swept letters are common absent ones, and count as unavailable */
    CHECK(r.swept & (1u << ('E' - 'A')));
    CHECK(r.swept & (1u << ('O' - 'A')));
    CHECK_EQ_U(hm_round_guess(&r, 'E'), HM_GUESS_REPEAT);
    CHECK_EQ_U(r.misses, 0);
}

static void test_classic_streak_and_score(void)
{
    hm_game g;
    uint32_t first;
    hm_game_start(&g, HM_MODE_CLASSIC, 0, HM_DIFF_MEDIUM, 42, 3);
    hm_game_next_word(&g);
    CHECK_EQ_U(g.round.balloons, 6);
    CHECK_EQ_U(g.round.category, 0);
    solve(&g);
    CHECK_EQ_U(g.round.state, HM_ROUND_WON);
    CHECK_EQ_U(g.streak, 1);
    first = g.last_points;
    CHECK(first > 0);
    CHECK_EQ_U(g.score, first);
    CHECK_EQ_U(g.yarn, 5); /* perfect solve: +2 */
    CHECK_EQ_U(count_events(&g, HM_EV_WIN), 1);
    hm_game_next_word(&g);
    while (g.round.state == HM_ROUND_PLAYING) (void)hm_game_guess(&g, absent_letter(&g.round, 0));
    CHECK_EQ_U(g.round.state, HM_ROUND_LOST);
    CHECK_EQ_U(g.streak, 0);
    CHECK_EQ_U(g.best_streak, 1);
    CHECK_EQ_U(g.score, first);
    CHECK(!g.run_over);
}

static void test_points_reward_balloons_streak_and_penalise_hints(void)
{
    hm_game g;
    uint32_t base, with_streak, with_miss, with_hint;
    hm_game_start(&g, HM_MODE_CLASSIC, 0, HM_DIFF_EASY, 1, 9);
    hm_round_init(&g.round, "OTTER", 8, 0, HM_DIFF_EASY);
    g.round.state = HM_ROUND_WON;
    base = hm_game_round_points(&g);
    g.streak = 4;
    with_streak = hm_game_round_points(&g);
    CHECK(with_streak > base);
    g.streak = 0;
    g.round.misses = 1;
    with_miss = hm_game_round_points(&g);
    CHECK(with_miss < base);
    g.round.misses = 0;
    g.round.hints = 1;
    with_hint = hm_game_round_points(&g);
    CHECK(with_hint < base);
    g.round.hints = 0;
    g.round.difficulty = HM_DIFF_HARD;
    CHECK(hm_game_round_points(&g) == base * 2u);
}

static void test_hints_cost_yarn(void)
{
    hm_game g;
    unsigned hidden;
    hm_game_start(&g, HM_MODE_CLASSIC, 3, HM_DIFF_EASY, 7, 1);
    hm_game_next_word(&g);
    hidden = hm_round_hidden_count(&g.round);
    CHECK(hm_game_hint_reveal(&g));
    CHECK_EQ_U(g.yarn, 0);
    CHECK(hm_round_hidden_count(&g.round) < hidden);
    CHECK_EQ_U(g.round.hints, 1);
    drain(&g);
    CHECK(!hm_game_hint_sweep(&g));
    CHECK_EQ_U(count_events(&g, HM_EV_NO_YARN), 1);
}

static void test_reveal_never_finishes_word(void)
{
    hm_game g;
    hm_game_start(&g, HM_MODE_CLASSIC, 0, HM_DIFF_EASY, 7, 50);
    hm_game_next_word(&g);
    while (hm_game_hint_reveal(&g)) {
    }
    CHECK_EQ_U(g.round.state, HM_ROUND_PLAYING);
    CHECK(hm_round_hidden_count(&g.round) >= 1);
}

static void test_climb_balloons_carry_and_bands(void)
{
    hm_game g;
    unsigned words = 0;
    hm_game_start(&g, HM_MODE_CLIMB, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 9, 0);
    CHECK_EQ_U(g.climb_balloons, 7);
    hm_game_next_word(&g);
    CHECK_EQ_U(g.round.balloons, 7);
    CHECK_EQ_U(g.round.difficulty, HM_DIFF_EASY);
    (void)hm_game_guess(&g, absent_letter(&g.round, 0));
    (void)hm_game_guess(&g, absent_letter(&g.round, 0));
    CHECK_EQ_U(g.climb_balloons, 5);
    solve(&g);
    CHECK_EQ_U(g.altitude, 1);
    CHECK_EQ_U(g.climb_balloons, 5); /* two misses: no balloon back */
    hm_game_next_word(&g);
    CHECK_EQ_U(g.round.balloons, 5);
    (void)hm_game_guess(&g, absent_letter(&g.round, 0));
    solve(&g);
    CHECK_EQ_U(g.climb_balloons, 5); /* one miss: one back */
    hm_game_next_word(&g);
    solve(&g);
    CHECK_EQ_U(g.climb_balloons, 6); /* perfect: one back */
    drain(&g);
    while (g.band == 0 && words < 10) {
        hm_game_next_word(&g);
        solve(&g);
        ++words;
    }
    CHECK_EQ_U(g.band, 1);
    CHECK_EQ_U(g.altitude, 4);
    CHECK_EQ_U(g.climb_balloons, 9); /* one back for the clean solve, two for the band */
    hm_game_next_word(&g);
    CHECK_EQ_U(g.round.difficulty, HM_DIFF_MEDIUM);
    while (g.round.state == HM_ROUND_PLAYING) (void)hm_game_guess(&g, absent_letter(&g.round, 0));
    CHECK(g.run_over);
    CHECK_EQ_U(count_events(&g, HM_EV_RUN_OVER), 1);
    hm_game_next_word(&g); /* ignored once over */
    CHECK_EQ_U(g.round.state, HM_ROUND_LOST);
}

static void test_daily_is_deterministic_and_cycles(void)
{
    unsigned pool = hm_daily_pool_size(), i;
    hm_word_ref a = hm_daily_word(100), b = hm_daily_word(100), c = hm_daily_word(101);
    static uint8_t seen[4096];
    int y, m, d;
    CHECK(pool >= 200);
    CHECK(a.category == b.category && a.index == b.index);
    CHECK(strcmp(hm_word_text(a), hm_word_text(c)) != 0 || a.category != c.category);
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < pool; ++i) {
        hm_word_ref r = hm_daily_word((long)i);
        unsigned flat = 0;
        int k;
        for (k = 0; k < r.category; ++k) flat += hm_category_size(k);
        flat += r.index;
        CHECK(!seen[flat]);
        seen[flat] = 1;
        CHECK(strchr(hm_word_text(r), ' ') == NULL);
    }
    CHECK_EQ_U(hm_day_number(2026, 1, 1), 0);
    CHECK_EQ_U(hm_day_number(2026, 12, 2), 335);
    hm_day_date(335, &y, &m, &d);
    CHECK(y == 2026 && m == 12 && d == 2);
    hm_day_date(-1, &y, &m, &d);
    CHECK(y == 2025 && m == 12 && d == 31);
    CHECK(hm_day_number(2028, 3, 1) - hm_day_number(2028, 2, 28) == 2);
}

static void test_daily_mode_and_profile(void)
{
    hm_game g;
    hm_profile p;
    char line[128];
    hm_profile_default(&p);
    hm_game_start(&g, HM_MODE_DAILY, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 5, p.yarn);
    hm_game_set_day(&g, 200);
    hm_game_next_word(&g);
    CHECK(strcmp(g.round.word, hm_word_text(hm_daily_word(200))) == 0);
    CHECK(!hm_profile_daily_done(&p, 200));
    (void)hm_game_guess(&g, absent_letter(&g.round, 0));
    solve(&g);
    CHECK(g.run_over);
    hm_profile_record_round(&p, &g);
    CHECK(hm_profile_record_daily(&p, &g));
    CHECK(!hm_profile_record_daily(&p, &g));
    CHECK(hm_profile_daily_done(&p, 200));
    CHECK_EQ_U(p.daily_streak, 1);
    CHECK_EQ_U(p.daily_last_misses, 1);
    hm_profile_daily_summary(&p, line, sizeof(line));
    CHECK(strstr(line, "solved") != NULL);
    CHECK(strstr(line, "1 miss,") == NULL && strstr(line, "1 miss") != NULL);
    /* next day continues the streak, a gap resets it */
    hm_game_start(&g, HM_MODE_DAILY, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 5, p.yarn);
    hm_game_set_day(&g, 201);
    hm_game_next_word(&g);
    solve(&g);
    CHECK(hm_profile_record_daily(&p, &g));
    CHECK_EQ_U(p.daily_streak, 2);
    hm_game_start(&g, HM_MODE_DAILY, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 5, p.yarn);
    hm_game_set_day(&g, 205);
    hm_game_next_word(&g);
    solve(&g);
    CHECK(hm_profile_record_daily(&p, &g));
    CHECK_EQ_U(p.daily_streak, 1);
    CHECK_EQ_U(p.daily_best, 2);
}

static void test_duel_swaps_roles(void)
{
    hm_game g;
    uint32_t before;
    hm_game_start(&g, HM_MODE_DUEL, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 3, 9);
    CHECK(g.awaiting_secret);
    CHECK(!hm_game_set_secret(&g, "no"));
    CHECK(hm_game_set_secret(&g, "PURR"));
    CHECK(!g.awaiting_secret);
    CHECK(!hm_game_hint_reveal(&g)); /* no hints in two-player games */
    solve(&g);
    CHECK(g.duel_score[1] > 0);
    CHECK_EQ_U(g.duel_wins[1], 1);
    CHECK_EQ_U(g.setter, 1);
    CHECK(g.awaiting_secret);
    CHECK(hm_game_set_secret(&g, "WHISKERS"));
    before = g.duel_score[1];
    while (g.round.state == HM_ROUND_PLAYING) (void)hm_game_guess(&g, absent_letter(&g.round, 0));
    CHECK_EQ_U(g.duel_wins[1], 2); /* setter keeps the point */
    CHECK_EQ_U(g.duel_score[1], before + 100u);
    CHECK_EQ_U(g.setter, 0);
    CHECK_EQ_U(g.duel_round, 2);
}

static void test_events_report_hits_and_pops(void)
{
    hm_game g;
    hm_event e;
    bool hit = false, miss = false;
    hm_game_start(&g, HM_MODE_DUEL, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 3, 0);
    CHECK(hm_game_set_secret(&g, "BANANA"));
    (void)hm_game_guess(&g, 'A');
    (void)hm_game_guess(&g, 'Q');
    while (hm_game_pop_event(&g, &e)) {
        if (e.kind == HM_EV_HIT) hit = e.letter == 'A' && e.count == 3;
        if (e.kind == HM_EV_MISS) miss = e.letter == 'Q' && e.value == 5;
    }
    CHECK(hit && miss);
}

static void test_no_quick_repeats(void)
{
    hm_game g;
    unsigned i, j, n = 30;
    char words[30][HM_MAX_WORD + 1];
    hm_game_start(&g, HM_MODE_CLASSIC, 6, HM_DIFF_MEDIUM, 11, 0);
    for (i = 0; i < n; ++i) {
        hm_game_next_word(&g);
        strcpy(words[i], g.round.word);
        solve(&g);
    }
    for (i = 0; i < n; ++i)
        for (j = i + 1; j < n && j < i + 8; ++j) CHECK(strcmp(words[i], words[j]) != 0);
}

static void test_solver_wins_and_is_consistent(void)
{
    hm_game g;
    hm_rng rng;
    unsigned w, wins = 0;
    hm_rng_seed(&rng, 3);
    for (w = 0; w < 60; ++w) {
        hm_game_start(&g, HM_MODE_CLASSIC, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 100 + w, 0);
        hm_game_next_word(&g);
        CHECK(hm_solver_candidates(&g.round) >= 1);
        while (g.round.state == HM_ROUND_PLAYING) {
            char c = hm_solver_pick(&g.round, HM_SOLVER_EXPERT, &rng);
            CHECK(c >= 'A' && c <= 'Z');
            CHECK(hm_game_guess(&g, c) != HM_GUESS_REPEAT);
        }
        if (g.round.state == HM_ROUND_WON) ++wins;
    }
    CHECK(wins >= 54);
}

static void test_casual_solver_never_repeats(void)
{
    hm_round r;
    unsigned i;
    hm_round_init(&r, "QUIZ", 9, 0, HM_DIFF_HARD);
    for (i = 0; i < 9 && r.state == HM_ROUND_PLAYING; ++i) {
        char c = hm_solver_pick(&r, HM_SOLVER_CASUAL, NULL);
        CHECK(hm_round_guess(&r, c) != HM_GUESS_REPEAT);
    }
}

static void test_settings_codec(void)
{
    hm_settings s, t;
    uint8_t buf[HM_SETTINGS_MAX_BYTES];
    size_t n = 0;
    hm_settings_default(&s);
    s.master = 3;
    s.keyboard = HM_KEYS_ABC;
    s.renderer = HM_RENDERER_TEXT;
    s.category = 5;
    CHECK(hm_settings_encode(&s, buf, sizeof(buf), &n));
    CHECK(hm_settings_decode(buf, n, &t));
    CHECK(memcmp(&s, &t, sizeof(s)) == 0);
    CHECK(!hm_settings_decode(buf, n - 1, &t));
    buf[2] = 11;
    CHECK(!hm_settings_decode(buf, n, &t));
    buf[0] = 0;
    CHECK(!hm_settings_decode(buf, n, &t));
}

static void test_profile_codec_and_scores(void)
{
    static hm_profile p, q;
    static uint8_t buf[HM_PROFILE_MAX_BYTES];
    size_t n = 0;
    int rank;
    hm_profile_default(&p);
    CHECK_EQ_U(p.yarn, HM_STARTING_YARN);
    rank = hm_profile_insert_score(&p, "ace", 5000, 12, 7);
    CHECK_EQ_U(rank, 1);
    CHECK(strcmp(p.scores[1].name, "ACE") == 0);
    CHECK_EQ_U(p.scores[7].score, 600);
    CHECK(hm_profile_score_rank(&p, 1) == -1);
    CHECK_EQ_U(hm_profile_insert_score(&p, "Z", 99999, 30, 7), 0);
    CHECK(strcmp(p.scores[0].name, "Z  ") == 0);
    p.modes[1].played = 12;
    p.distribution[3] = 4;
    strcpy(p.daily_last_word, "MEADOW");
    p.daily_last_day = 44;
    CHECK(hm_profile_encode(&p, buf, sizeof(buf), &n));
    CHECK(n < HM_PROFILE_MAX_BYTES);
    CHECK(hm_profile_decode(buf, n, &q));
    CHECK(memcmp(&p, &q, sizeof(p)) == 0);
    CHECK(!hm_profile_decode(buf, n - 1, &q));
    /* corrupt order is rejected */
    {
        hm_profile bad = p;
        bad.scores[3].score = 999999;
        CHECK(hm_profile_encode(&bad, buf, sizeof(buf), &n));
        CHECK(!hm_profile_decode(buf, n, &q));
    }
}

static void test_profile_records_rounds(void)
{
    hm_game g;
    static hm_profile p;
    hm_profile_default(&p);
    hm_game_start(&g, HM_MODE_CLASSIC, 2, HM_DIFF_EASY, 77, p.yarn);
    hm_game_next_word(&g);
    (void)hm_game_guess(&g, absent_letter(&g.round, 0));
    solve(&g);
    hm_profile_record_round(&p, &g);
    CHECK_EQ_U(p.modes[0].played, 1);
    CHECK_EQ_U(p.modes[0].won, 1);
    CHECK_EQ_U(p.modes[0].streak, 1);
    CHECK_EQ_U(p.distribution[1], 1);
    CHECK_EQ_U(p.category_wins[2], 1);
    CHECK_EQ_U(p.yarn, g.yarn);
    CHECK(p.letters_guessed >= p.letters_hit);
    /* demo games never count */
    hm_game_start(&g, HM_MODE_DEMO, HM_CATEGORY_MIXED, HM_DIFF_EASY, 1, 0);
    hm_game_next_word(&g);
    solve(&g);
    hm_profile_record_round(&p, &g);
    CHECK_EQ_U(p.modes[0].played, 1);
}

static void test_determinism(void)
{
    hm_game a, b;
    unsigned i;
    hm_game_start(&a, HM_MODE_CLIMB, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 1234, 3);
    hm_game_start(&b, HM_MODE_CLIMB, HM_CATEGORY_MIXED, HM_DIFF_MEDIUM, 1234, 3);
    for (i = 0; i < 6; ++i) {
        hm_game_next_word(&a);
        hm_game_next_word(&b);
        CHECK(strcmp(a.round.word, b.round.word) == 0);
        solve(&a);
        solve(&b);
    }
    CHECK_EQ_U(a.score, b.score);
}

int main(void)
{
    hm_words_init();
    RUN(test_word_lists_are_clean);
    RUN(test_word_validation);
    RUN(test_difficulty_grading);
    RUN(test_round_basics);
    RUN(test_round_loss_reveals_word);
    RUN(test_phrase_spaces_are_free);
    RUN(test_hint_letter_and_sweep);
    RUN(test_classic_streak_and_score);
    RUN(test_points_reward_balloons_streak_and_penalise_hints);
    RUN(test_hints_cost_yarn);
    RUN(test_reveal_never_finishes_word);
    RUN(test_climb_balloons_carry_and_bands);
    RUN(test_daily_is_deterministic_and_cycles);
    RUN(test_daily_mode_and_profile);
    RUN(test_duel_swaps_roles);
    RUN(test_events_report_hits_and_pops);
    RUN(test_no_quick_repeats);
    RUN(test_solver_wins_and_is_consistent);
    RUN(test_casual_solver_never_repeats);
    RUN(test_settings_codec);
    RUN(test_profile_codec_and_scores);
    RUN(test_profile_records_rounds);
    RUN(test_determinism);
    return test_summary("rules");
}
