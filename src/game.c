#include "hm_game.h"

#include <string.h>

static uint32_t bit(char c)
{
    return 1u << (unsigned)(c - 'A');
}

void hm_round_init(hm_round *r, const char *word, uint8_t balloons, int category, hm_difficulty d)
{
    size_t i;
    memset(r, 0, sizeof(*r));
    for (i = 0; word[i] && i < HM_MAX_WORD; ++i) {
        r->word[i] = word[i];
        if (word[i] >= 'A' && word[i] <= 'Z') r->letters |= bit(word[i]);
    }
    r->word[i] = '\0';
    r->len = (uint8_t)i;
    r->balloons = balloons > HM_MAX_BALLOONS ? HM_MAX_BALLOONS : balloons;
    if (r->balloons == 0) r->balloons = 1;
    r->category = (int16_t)category;
    r->difficulty = (uint8_t)d;
    r->state = HM_ROUND_PLAYING;
}

bool hm_round_revealed(const hm_round *r, unsigned pos)
{
    char c;
    if (pos >= r->len) return false;
    c = r->word[pos];
    if (c < 'A' || c > 'Z') return true;
    return (r->guessed & bit(c)) != 0u || r->state == HM_ROUND_LOST;
}

unsigned hm_round_balloons_left(const hm_round *r)
{
    return r->misses >= r->balloons ? 0u : (unsigned)(r->balloons - r->misses);
}

unsigned hm_round_hidden_count(const hm_round *r)
{
    unsigned i, n = 0;
    for (i = 0; i < r->len; ++i) {
        char c = r->word[i];
        if (c >= 'A' && c <= 'Z' && !(r->guessed & bit(c))) ++n;
    }
    return n;
}

uint64_t hm_round_positions(const hm_round *r, char letter)
{
    uint64_t m = 0;
    unsigned i;
    for (i = 0; i < r->len && i < 64u; ++i)
        if (r->word[i] == letter) m |= (uint64_t)1 << i;
    return m;
}

hm_guess_result hm_round_guess(hm_round *r, char letter)
{
    if (letter >= 'a' && letter <= 'z') letter = (char)(letter - 'a' + 'A');
    if (letter < 'A' || letter > 'Z') return HM_GUESS_INVALID;
    if (r->state != HM_ROUND_PLAYING) return HM_GUESS_OVER;
    if ((r->guessed | r->swept) & bit(letter)) return HM_GUESS_REPEAT;
    r->guessed |= bit(letter);
    ++r->guesses;
    if (r->letters & bit(letter)) {
        if ((r->guessed & r->letters) == r->letters) r->state = HM_ROUND_WON;
        return HM_GUESS_HIT;
    }
    r->miss_order[r->misses] = letter;
    ++r->misses;
    r->miss_order[r->misses] = '\0';
    if (r->misses >= r->balloons) r->state = HM_ROUND_LOST;
    return HM_GUESS_MISS;
}

char hm_round_hint_letter(const hm_round *r)
{
    unsigned counts[26] = {0}, i, best = 0;
    char pick = 0;
    for (i = 0; i < r->len; ++i) {
        char c = r->word[i];
        if (c >= 'A' && c <= 'Z' && !(r->guessed & bit(c))) ++counts[c - 'A'];
    }
    /* earliest position breaks ties */
    for (i = 0; i < r->len; ++i) {
        char c = r->word[i];
        if (c < 'A' || c > 'Z' || (r->guessed & bit(c))) continue;
        if (counts[c - 'A'] > best) {
            best = counts[c - 'A'];
            pick = c;
        }
    }
    return pick;
}

/* Guessing order of a typical player. */
static const char common_order[] = "EAORITNSLCUDPMHGBFYWKVXZJQ";

unsigned hm_round_sweep(hm_round *r, unsigned n)
{
    unsigned i, done = 0;
    if (r->state != HM_ROUND_PLAYING) return 0;
    for (i = 0; common_order[i] && done < n; ++i) {
        char c = common_order[i];
        if ((r->letters | r->guessed | r->swept) & bit(c)) continue;
        r->swept |= bit(c);
        ++done;
    }
    return done;
}

/* ---- modes ---------------------------------------------------------- */

static const char *const band_names[HM_BAND_COUNT] = {"Meadow", "Cloudline", "Starlight"};

const char *hm_band_name(unsigned band)
{
    return band < HM_BAND_COUNT ? band_names[band] : band_names[HM_BAND_COUNT - 1];
}

unsigned hm_band_for_altitude(unsigned words_solved)
{
    if (words_solved < 4u) return 0;
    if (words_solved < 9u) return 1;
    return 2;
}

const char *hm_mode_name(hm_mode mode)
{
    static const char *const names[HM_MODE_COUNT] = {"Classic", "Sky Climb", "Daily Word", "Two Players",
                                                     "Demo"};
    return mode < HM_MODE_COUNT ? names[mode] : "?";
}

const char *hm_difficulty_name(hm_difficulty d)
{
    static const char *const names[HM_DIFF_COUNT] = {"Easy", "Medium", "Hard"};
    return d < HM_DIFF_COUNT ? names[d] : "?";
}

uint8_t hm_balloons_for(hm_difficulty d)
{
    switch (d) {
    case HM_DIFF_EASY: return 8;
    case HM_DIFF_HARD: return 5;
    default: return 6;
    }
}

static void push(hm_game *g, hm_event_kind kind, char letter, unsigned count, int32_t value)
{
    hm_event *e;
    if (g->event_count >= HM_EVENT_CAP) {
        g->event_head = (g->event_head + 1u) % HM_EVENT_CAP;
        --g->event_count;
    }
    e = &g->events[(g->event_head + g->event_count) % HM_EVENT_CAP];
    e->kind = (uint8_t)kind;
    e->letter = letter;
    e->count = (uint8_t)(count > 255u ? 255u : count);
    e->value = value;
    ++g->event_count;
}

bool hm_game_pop_event(hm_game *g, hm_event *out)
{
    if (g->event_count == 0) return false;
    *out = g->events[g->event_head];
    g->event_head = (g->event_head + 1u) % HM_EVENT_CAP;
    --g->event_count;
    return true;
}

void hm_game_start(hm_game *g, hm_mode mode, int category, hm_difficulty d, uint32_t seed, uint16_t yarn)
{
    memset(g, 0, sizeof(*g));
    g->mode = (uint8_t)mode;
    g->category = (int16_t)category;
    g->difficulty = (uint8_t)(d < HM_DIFF_COUNT ? d : HM_DIFF_MEDIUM);
    hm_rng_seed(&g->rng, seed);
    g->yarn = yarn > HM_YARN_MAX ? HM_YARN_MAX : yarn;
    g->climb_balloons = (uint8_t)(hm_balloons_for((hm_difficulty)g->difficulty) + 1u);
    if (mode == HM_MODE_DUEL) g->awaiting_secret = true;
    g->round.state = HM_ROUND_WON; /* no word yet */
    g->round_scored = true;
}

void hm_game_set_day(hm_game *g, long day)
{
    g->day = day;
}

/* Whether flat was among the last `window` words played. */
static bool recently_used(const hm_game *g, uint16_t flat, unsigned window)
{
    unsigned i;
    if (window > HM_RECENT_CAP) window = HM_RECENT_CAP;
    for (i = 1; i <= window && i <= g->recent_count; ++i)
        if (g->recent[(g->recent_count - i) % HM_RECENT_CAP] == flat) return true;
    return false;
}

static uint16_t flat_index(hm_word_ref ref)
{
    unsigned n = 0;
    int c;
    for (c = 0; c < ref.category; ++c) n += hm_category_size(c);
    return (uint16_t)(n + ref.index);
}

static void remember(hm_game *g, hm_word_ref ref)
{
    g->recent[g->recent_count % HM_RECENT_CAP] = flat_index(ref);
    ++g->recent_count;
}

static hm_word_ref pick_word(hm_game *g, int category, hm_difficulty d)
{
    unsigned n = hm_words_matching(category, d), tries;
    hm_word_ref ref = {0, 0};
    if (n == 0) {
        d = HM_DIFF_MEDIUM;
        n = hm_words_matching(category, d);
    }
    for (tries = 0; tries < 32u; ++tries) {
        (void)hm_words_nth(category, d, hm_rng_below(&g->rng, n), &ref);
        if (!recently_used(g, flat_index(ref), n / 2u)) break;
    }
    return ref;
}

static void begin_round(hm_game *g, const char *word, uint8_t balloons, int category, hm_difficulty d)
{
    hm_round_init(&g->round, word, balloons, category, d);
    g->round_scored = false;
    g->last_points = 0;
    ++g->played;
    push(g, HM_EV_NEW_WORD, 0, g->round.len, (int32_t)g->round.balloons);
}

void hm_game_next_word(hm_game *g)
{
    hm_word_ref ref;
    hm_difficulty d = (hm_difficulty)g->difficulty;
    uint8_t balloons = hm_balloons_for(d);
    if (g->run_over || g->mode == HM_MODE_DUEL) return;
    switch ((hm_mode)g->mode) {
    case HM_MODE_CLIMB:
        d = (hm_difficulty)g->band;
        ref = pick_word(g, HM_CATEGORY_MIXED, d);
        balloons = g->climb_balloons;
        break;
    case HM_MODE_DAILY:
        ref = hm_daily_word(g->day);
        d = HM_DIFF_MEDIUM;
        balloons = hm_balloons_for(HM_DIFF_MEDIUM);
        break;
    case HM_MODE_DEMO:
        d = (hm_difficulty)hm_rng_below(&g->rng, 2u);
        ref = pick_word(g, HM_CATEGORY_MIXED, d);
        balloons = hm_balloons_for(d);
        break;
    default:
        ref = pick_word(g, g->category, d);
        break;
    }
    remember(g, ref);
    g->word_ref = ref;
    begin_round(g, hm_word_text(ref), balloons, ref.category, hm_word_difficulty(ref));
    g->round.difficulty = (uint8_t)d;
}

bool hm_game_set_secret(hm_game *g, const char *word)
{
    if (g->mode != HM_MODE_DUEL || !hm_word_valid(word)) return false;
    g->awaiting_secret = false;
    g->word_ref.category = HM_CATEGORY_MIXED;
    g->word_ref.index = 0;
    ++g->duel_round;
    begin_round(g, word, hm_balloons_for((hm_difficulty)g->difficulty), HM_CATEGORY_MIXED,
                (hm_difficulty)g->difficulty);
    return true;
}

bool hm_game_hints_allowed(const hm_game *g)
{
    return g->mode != HM_MODE_DUEL && g->round.state == HM_ROUND_PLAYING;
}

uint32_t hm_game_round_points(const hm_game *g)
{
    const hm_round *r = &g->round;
    unsigned unique = hm_word_unique_letters(r->word), letters = 0, i;
    unsigned mult_pct, streak_pct, hint_pct;
    uint32_t base;
    for (i = 0; i < r->len; ++i)
        if (r->word[i] != ' ') ++letters;
    base = 10u * unique + 2u * letters + 20u * hm_round_balloons_left(r) + (r->misses == 0 ? 50u : 0u);
    mult_pct = r->difficulty == HM_DIFF_EASY ? 100u : r->difficulty == HM_DIFF_MEDIUM ? 150u : 200u;
    streak_pct = 100u + 10u * (g->streak > 10 ? 10u : g->streak);
    hint_pct = r->hints >= 3 ? 25u : 100u - 25u * r->hints;
    return base * mult_pct / 100u * streak_pct / 100u * hint_pct / 100u;
}

static void add_yarn(hm_game *g, unsigned n)
{
    unsigned y = g->yarn + n;
    if (n == 0 || g->mode == HM_MODE_DUEL || g->mode == HM_MODE_DEMO) return;
    g->yarn = (uint16_t)(y > HM_YARN_MAX ? HM_YARN_MAX : y);
    push(g, HM_EV_YARN_GAIN, 0, 0, (int32_t)n);
}

static void finish_round(hm_game *g)
{
    hm_round *r = &g->round;
    if (g->round_scored) return;
    g->round_scored = true;
    if (r->state == HM_ROUND_WON) {
        uint32_t pts = hm_game_round_points(g);
        g->last_points = pts;
        ++g->solved;
        ++g->streak;
        if (g->streak > g->best_streak) g->best_streak = g->streak;
        if (g->mode == HM_MODE_DUEL) {
            unsigned guesser = 1u - g->setter;
            g->duel_score[guesser] += pts;
            ++g->duel_wins[guesser];
        } else {
            g->score += pts;
        }
        push(g, HM_EV_WIN, 0, r->misses, (int32_t)pts);
        if (g->streak == 3 || g->streak == 5 || (g->streak % 10u) == 0u)
            push(g, HM_EV_STREAK, 0, 0, g->streak);
        switch ((hm_mode)g->mode) {
        case HM_MODE_CLIMB: {
            unsigned band;
            ++g->altitude;
            /* a clean solve (at most one miss) wins a balloon back */
            if (r->misses <= 1u && g->climb_balloons < HM_MAX_BALLOONS) {
                ++g->climb_balloons;
                push(g, HM_EV_BALLOON_GAIN, 0, 0, g->climb_balloons);
            }
            band = hm_band_for_altitude(g->altitude);
            if (band != g->band) {
                unsigned gift = 0;
                g->band = (uint8_t)band;
                /* a new band refills two more */
                while (gift < 2u && g->climb_balloons < HM_MAX_BALLOONS) ++g->climb_balloons, ++gift;
                push(g, HM_EV_BAND_UP, 0, 0, (int32_t)band);
                if (gift) push(g, HM_EV_BALLOON_GAIN, 0, 0, g->climb_balloons);
                add_yarn(g, 2);
            } else {
                add_yarn(g, r->misses == 0 ? 1u : (g->altitude % 2u == 0u ? 1u : 0u));
            }
            break;
        }
        case HM_MODE_DAILY:
            add_yarn(g, 2);
            g->run_over = true;
            push(g, HM_EV_RUN_OVER, 0, 0, 1);
            break;
        case HM_MODE_CLASSIC:
            add_yarn(g, r->misses == 0 ? 2u : 1u);
            break;
        default:
            break;
        }
        if (g->mode == HM_MODE_DUEL) g->setter = (uint8_t)(1u - g->setter), g->awaiting_secret = true;
    } else if (r->state == HM_ROUND_LOST) {
        g->last_points = 0;
        g->streak = 0;
        push(g, HM_EV_LOSE, 0, r->misses, 0);
        if (g->mode == HM_MODE_DUEL) {
            g->duel_score[g->setter] += 100u;
            ++g->duel_wins[g->setter];
            g->setter = (uint8_t)(1u - g->setter);
            g->awaiting_secret = true;
        }
        if (g->mode == HM_MODE_CLIMB || g->mode == HM_MODE_DAILY) {
            g->run_over = true;
            push(g, HM_EV_RUN_OVER, 0, 0, 0);
        }
    }
}

hm_guess_result hm_game_guess(hm_game *g, char letter)
{
    hm_guess_result res;
    unsigned before_left = hm_round_balloons_left(&g->round);
    if (letter >= 'a' && letter <= 'z') letter = (char)(letter - 'a' + 'A');
    res = hm_round_guess(&g->round, letter);
    switch (res) {
    case HM_GUESS_HIT: {
        uint64_t m = hm_round_positions(&g->round, letter);
        unsigned n = 0;
        while (m) {
            n += (unsigned)(m & 1u);
            m >>= 1;
        }
        push(g, HM_EV_HIT, letter, n, 0);
        break;
    }
    case HM_GUESS_MISS:
        if (g->mode == HM_MODE_CLIMB && g->climb_balloons > 0) --g->climb_balloons;
        push(g, HM_EV_MISS, letter, 0, (int32_t)(before_left - 1u));
        break;
    case HM_GUESS_REPEAT:
        push(g, HM_EV_REPEAT, letter, 0, 0);
        break;
    default:
        break;
    }
    if (g->round.state != HM_ROUND_PLAYING) finish_round(g);
    return res;
}

static bool spend(hm_game *g)
{
    if (!hm_game_hints_allowed(g)) return false;
    if (g->mode == HM_MODE_DEMO) return true;
    if (g->yarn == 0) {
        push(g, HM_EV_NO_YARN, 0, 0, 0);
        return false;
    }
    --g->yarn;
    ++g->yarn_spent;
    return true;
}

bool hm_game_hint_reveal(hm_game *g)
{
    hm_round *r = &g->round;
    char c;
    uint64_t m;
    unsigned n = 0;
    if (!hm_game_hints_allowed(g)) return false;
    c = hm_round_hint_letter(r);
    /* Never reveal the last hidden letter: the player should finish it. */
    if (!c || hm_round_hidden_count(r) <= 1u) return false;
    m = hm_round_positions(r, c);
    while (m) {
        n += (unsigned)(m & 1u);
        m >>= 1;
    }
    if (n >= hm_round_hidden_count(r)) return false;
    if (!spend(g)) return false;
    r->guessed |= bit(c);
    r->hinted |= bit(c);
    ++r->hints;
    push(g, HM_EV_HINT_REVEAL, c, n, 0);
    return true;
}

bool hm_game_hint_sweep(hm_game *g)
{
    hm_round *r = &g->round;
    unsigned avail = 0, i;
    if (!hm_game_hints_allowed(g)) return false;
    for (i = 0; i < 26u; ++i) {
        uint32_t b = 1u << i;
        if (!((r->letters | r->guessed | r->swept) & b)) ++avail;
    }
    if (avail == 0) return false;
    if (!spend(g)) return false;
    ++r->hints;
    push(g, HM_EV_HINT_SWEEP, 0, hm_round_sweep(r, 3), 0);
    return true;
}
