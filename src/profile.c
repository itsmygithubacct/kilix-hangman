#include "hm_profile.h"

#include "kilix_state_codec.h"

#include <stdio.h>
#include <string.h>

#define SETTINGS_MAGIC 0x53u /* 'S' */
#define SETTINGS_VERSION 1u
#define PROFILE_MAGIC 0x50u  /* 'P' */
#define PROFILE_VERSION 1u

void hm_settings_default(hm_settings *s)
{
    memset(s, 0, sizeof(*s));
    s->master = 8;
    s->music = 6;
    s->sfx = 8;
    s->difficulty = HM_DIFF_MEDIUM;
    s->keyboard = HM_KEYS_QWERTY;
    s->renderer = HM_RENDERER_AUTO;
}

bool hm_settings_encode(const hm_settings *s, uint8_t *out, size_t capacity, size_t *size)
{
    kilixstate_writer w;
    kilixstate_writer_init(&w, out, capacity);
    kilixstate_write_u8(&w, SETTINGS_MAGIC);
    kilixstate_write_u8(&w, SETTINGS_VERSION);
    kilixstate_write_u8(&w, s->master);
    kilixstate_write_u8(&w, s->music);
    kilixstate_write_u8(&w, s->sfx);
    kilixstate_write_u8(&w, s->difficulty);
    kilixstate_write_u8(&w, s->keyboard);
    kilixstate_write_u8(&w, s->renderer);
    kilixstate_write_u8(&w, s->reduced_motion);
    kilixstate_write_u8(&w, s->high_contrast);
    kilixstate_write_u8(&w, s->category);
    if (kilixstate_writer_result(&w) != KILIXSTATE_CODEC_OK) return false;
    *size = kilixstate_writer_size(&w);
    return true;
}

bool hm_settings_decode(const uint8_t *in, size_t size, hm_settings *out)
{
    kilixstate_reader r;
    uint8_t magic = 0, version = 0;
    hm_settings s;
    kilixstate_reader_init(&r, in, size);
    if (!kilixstate_read_u8(&r, &magic) || !kilixstate_read_u8(&r, &version)) return false;
    if (magic != SETTINGS_MAGIC || version != SETTINGS_VERSION) return false;
    memset(&s, 0, sizeof(s));
    kilixstate_read_u8(&r, &s.master);
    kilixstate_read_u8(&r, &s.music);
    kilixstate_read_u8(&r, &s.sfx);
    kilixstate_read_u8(&r, &s.difficulty);
    kilixstate_read_u8(&r, &s.keyboard);
    kilixstate_read_u8(&r, &s.renderer);
    kilixstate_read_u8(&r, &s.reduced_motion);
    kilixstate_read_u8(&r, &s.high_contrast);
    kilixstate_read_u8(&r, &s.category);
    if (!kilixstate_reader_require_finished(&r)) return false;
    if (s.master > 10 || s.music > 10 || s.sfx > 10 || s.difficulty >= HM_DIFF_COUNT ||
        s.keyboard >= HM_KEYS_COUNT || s.renderer >= HM_RENDERER_COUNT || s.reduced_motion > 1 ||
        s.high_contrast > 1 || s.category > HM_STATS_CATEGORIES)
        return false;
    *out = s;
    return true;
}

void hm_profile_default(hm_profile *p)
{
    static const struct { const char *name; uint32_t score; uint16_t alt; } ladder[HM_SCORE_ROWS] = {
        {"KLX", 6000, 14}, {"TAB", 4500, 11}, {"PUR", 3200, 9}, {"MEW", 2400, 7},
        {"YRN", 1600, 5}, {"SKY", 1000, 4}, {"BOP", 600, 3}, {"POP", 300, 2},
    };
    unsigned i;
    memset(p, 0, sizeof(*p));
    p->yarn = HM_STARTING_YARN;
    p->daily_last_day = INT32_MIN;
    for (i = 0; i < HM_SCORE_ROWS; ++i) {
        memcpy(p->scores[i].name, ladder[i].name, 4);
        p->scores[i].score = ladder[i].score;
        p->scores[i].altitude = ladder[i].alt;
        p->scores[i].day = INT32_MIN;
    }
}

static void write_text(kilixstate_writer *w, const char *s, size_t field)
{
    char buf[64];
    size_t n = strlen(s);
    memset(buf, 0, sizeof(buf));
    if (field > sizeof(buf)) field = sizeof(buf);
    if (n > field - 1u) n = field - 1u;
    memcpy(buf, s, n);
    kilixstate_write_bytes(w, buf, field);
}

static bool read_text(kilixstate_reader *r, char *s, size_t field)
{
    if (!kilixstate_read_bytes(r, s, field)) return false;
    s[field - 1u] = '\0';
    return true;
}

bool hm_profile_encode(const hm_profile *p, uint8_t *out, size_t capacity, size_t *size)
{
    kilixstate_writer w;
    unsigned i;
    kilixstate_writer_init(&w, out, capacity);
    kilixstate_write_u8(&w, PROFILE_MAGIC);
    kilixstate_write_u8(&w, PROFILE_VERSION);
    for (i = 0; i < HM_STATS_MODES; ++i) {
        kilixstate_write_u32(&w, p->modes[i].played);
        kilixstate_write_u32(&w, p->modes[i].won);
        kilixstate_write_u32(&w, p->modes[i].points);
        kilixstate_write_u16(&w, p->modes[i].streak);
        kilixstate_write_u16(&w, p->modes[i].best_streak);
    }
    for (i = 0; i <= HM_MAX_BALLOONS; ++i) kilixstate_write_u32(&w, p->distribution[i]);
    kilixstate_write_u32(&w, p->letters_guessed);
    kilixstate_write_u32(&w, p->letters_hit);
    kilixstate_write_u32(&w, p->hints_used);
    kilixstate_write_u16(&w, p->yarn);
    for (i = 0; i < HM_STATS_CATEGORIES; ++i) kilixstate_write_u16(&w, p->category_wins[i]);
    kilixstate_write_i32(&w, p->daily_last_day);
    kilixstate_write_u8(&w, p->daily_last_won);
    kilixstate_write_u8(&w, p->daily_last_misses);
    kilixstate_write_u8(&w, p->daily_last_hints);
    kilixstate_write_u8(&w, p->daily_last_balloons);
    write_text(&w, p->daily_last_word, sizeof(p->daily_last_word));
    write_text(&w, p->daily_last_misses_text, sizeof(p->daily_last_misses_text));
    kilixstate_write_u16(&w, p->daily_streak);
    kilixstate_write_u16(&w, p->daily_best);
    kilixstate_write_u32(&w, p->daily_played);
    kilixstate_write_u32(&w, p->daily_won);
    kilixstate_write_u16(&w, p->climb_best_altitude);
    for (i = 0; i < HM_SCORE_ROWS; ++i) {
        write_text(&w, p->scores[i].name, 4);
        kilixstate_write_u32(&w, p->scores[i].score);
        kilixstate_write_u16(&w, p->scores[i].altitude);
        kilixstate_write_i32(&w, p->scores[i].day);
    }
    if (kilixstate_writer_result(&w) != KILIXSTATE_CODEC_OK) return false;
    *size = kilixstate_writer_size(&w);
    return true;
}

static bool valid_name(const char *n)
{
    unsigned i;
    for (i = 0; i < 3; ++i)
        if (!((n[i] >= 'A' && n[i] <= 'Z') || (n[i] >= '0' && n[i] <= '9') || n[i] == ' ')) return false;
    return n[3] == '\0';
}

bool hm_profile_decode(const uint8_t *in, size_t size, hm_profile *out)
{
    static hm_profile p;
    kilixstate_reader r;
    uint8_t magic = 0, version = 0;
    unsigned i;
    kilixstate_reader_init(&r, in, size);
    if (!kilixstate_read_u8(&r, &magic) || !kilixstate_read_u8(&r, &version)) return false;
    if (magic != PROFILE_MAGIC || version != PROFILE_VERSION) return false;
    memset(&p, 0, sizeof(p));
    for (i = 0; i < HM_STATS_MODES; ++i) {
        kilixstate_read_u32(&r, &p.modes[i].played);
        kilixstate_read_u32(&r, &p.modes[i].won);
        kilixstate_read_u32(&r, &p.modes[i].points);
        kilixstate_read_u16(&r, &p.modes[i].streak);
        kilixstate_read_u16(&r, &p.modes[i].best_streak);
    }
    for (i = 0; i <= HM_MAX_BALLOONS; ++i) kilixstate_read_u32(&r, &p.distribution[i]);
    kilixstate_read_u32(&r, &p.letters_guessed);
    kilixstate_read_u32(&r, &p.letters_hit);
    kilixstate_read_u32(&r, &p.hints_used);
    kilixstate_read_u16(&r, &p.yarn);
    for (i = 0; i < HM_STATS_CATEGORIES; ++i) kilixstate_read_u16(&r, &p.category_wins[i]);
    kilixstate_read_i32(&r, &p.daily_last_day);
    kilixstate_read_u8(&r, &p.daily_last_won);
    kilixstate_read_u8(&r, &p.daily_last_misses);
    kilixstate_read_u8(&r, &p.daily_last_hints);
    kilixstate_read_u8(&r, &p.daily_last_balloons);
    read_text(&r, p.daily_last_word, sizeof(p.daily_last_word));
    read_text(&r, p.daily_last_misses_text, sizeof(p.daily_last_misses_text));
    kilixstate_read_u16(&r, &p.daily_streak);
    kilixstate_read_u16(&r, &p.daily_best);
    kilixstate_read_u32(&r, &p.daily_played);
    kilixstate_read_u32(&r, &p.daily_won);
    kilixstate_read_u16(&r, &p.climb_best_altitude);
    for (i = 0; i < HM_SCORE_ROWS; ++i) {
        read_text(&r, p.scores[i].name, 4);
        kilixstate_read_u32(&r, &p.scores[i].score);
        kilixstate_read_u16(&r, &p.scores[i].altitude);
        kilixstate_read_i32(&r, &p.scores[i].day);
    }
    if (!kilixstate_reader_require_finished(&r)) return false;
    if (p.yarn > HM_YARN_MAX || p.daily_last_won > 1 || p.daily_last_misses > HM_MAX_BALLOONS) return false;
    for (i = 0; i < HM_SCORE_ROWS; ++i) {
        if (!valid_name(p.scores[i].name)) return false;
        if (i > 0 && p.scores[i].score > p.scores[i - 1].score) return false;
    }
    if (p.daily_last_word[0] && !hm_word_valid(p.daily_last_word)) return false;
    *out = p;
    return true;
}

static unsigned stats_slot(hm_mode mode)
{
    switch (mode) {
    case HM_MODE_CLIMB: return 1;
    case HM_MODE_DAILY: return 2;
    case HM_MODE_DUEL: return 3;
    default: return 0;
    }
}

void hm_profile_record_round(hm_profile *p, const hm_game *g)
{
    const hm_round *r = &g->round;
    hm_mode_stats *m;
    unsigned hits = 0, i;
    if (g->mode == HM_MODE_DEMO || r->state == HM_ROUND_PLAYING) return;
    m = &p->modes[stats_slot((hm_mode)g->mode)];
    ++m->played;
    for (i = 0; i < 26u; ++i)
        if ((r->guessed & ~r->hinted & r->letters) & (1u << i)) ++hits;
    p->letters_guessed += (uint32_t)r->guesses;
    p->letters_hit += hits;
    p->hints_used += r->hints;
    if (r->state == HM_ROUND_WON) {
        ++m->won;
        m->points += g->last_points;
        ++m->streak;
        if (m->streak > m->best_streak) m->best_streak = m->streak;
        if (r->misses <= HM_MAX_BALLOONS) ++p->distribution[r->misses];
        if (r->category >= 0 && r->category < HM_STATS_CATEGORIES) ++p->category_wins[r->category];
    } else {
        m->streak = 0;
    }
    if (g->mode == HM_MODE_CLIMB && g->altitude > p->climb_best_altitude) p->climb_best_altitude = g->altitude;
    if (g->mode != HM_MODE_DUEL) p->yarn = g->yarn;
}

bool hm_profile_daily_done(const hm_profile *p, long day)
{
    return p->daily_last_day == (int32_t)day;
}

bool hm_profile_record_daily(hm_profile *p, const hm_game *g)
{
    const hm_round *r = &g->round;
    bool won = r->state == HM_ROUND_WON;
    if (g->mode != HM_MODE_DAILY || r->state == HM_ROUND_PLAYING || hm_profile_daily_done(p, g->day)) return false;
    if (won) p->daily_streak = p->daily_last_day == (int32_t)(g->day - 1) && p->daily_last_won ?
                                   (uint16_t)(p->daily_streak + 1u) : 1u;
    else p->daily_streak = 0;
    if (p->daily_streak > p->daily_best) p->daily_best = p->daily_streak;
    p->daily_last_day = (int32_t)g->day;
    p->daily_last_won = won ? 1u : 0u;
    p->daily_last_misses = r->misses;
    p->daily_last_hints = r->hints;
    p->daily_last_balloons = r->balloons;
    snprintf(p->daily_last_word, sizeof(p->daily_last_word), "%s", r->word);
    snprintf(p->daily_last_misses_text, sizeof(p->daily_last_misses_text), "%s", r->miss_order);
    ++p->daily_played;
    if (won) ++p->daily_won;
    return true;
}

int hm_profile_score_rank(const hm_profile *p, uint32_t score)
{
    int i;
    if (score == 0) return -1;
    for (i = 0; i < HM_SCORE_ROWS; ++i)
        if (score > p->scores[i].score) return i;
    return -1;
}

int hm_profile_insert_score(hm_profile *p, const char *name, uint32_t score, uint16_t altitude, int32_t day)
{
    int rank = hm_profile_score_rank(p, score), i;
    hm_score_row *row;
    if (rank < 0) return -1;
    for (i = HM_SCORE_ROWS - 1; i > rank; --i) p->scores[i] = p->scores[i - 1];
    row = &p->scores[rank];
    memset(row, 0, sizeof(*row));
    for (i = 0; i < 3; ++i) {
        char c = name && name[i] ? name[i] : ' ';
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) c = ' ';
        row->name[i] = c;
        if (name && !name[i]) name = NULL;
    }
    row->score = score;
    row->altitude = altitude;
    row->day = day;
    return rank;
}

void hm_profile_daily_summary(const hm_profile *p, char *out, size_t capacity)
{
    char balloons[HM_MAX_BALLOONS + 1];
    unsigned i, left;
    int y, m, d;
    if (capacity == 0) return;
    if (p->daily_last_day == INT32_MIN) {
        snprintf(out, capacity, "No daily word played yet");
        return;
    }
    left = p->daily_last_won ? (unsigned)(p->daily_last_balloons - p->daily_last_misses) : 0u;
    for (i = 0; i < p->daily_last_balloons && i < HM_MAX_BALLOONS; ++i) balloons[i] = i < left ? 'o' : 'x';
    balloons[i] = '\0';
    hm_day_date(p->daily_last_day, &y, &m, &d);
    snprintf(out, capacity, "Kilix Hangman daily %04d-%02d-%02d: %s %s, %u miss%s%s", y, m, d,
             p->daily_last_won ? "solved" : "missed", balloons, p->daily_last_misses,
             p->daily_last_misses == 1 ? "" : "es", p->daily_last_hints ? ", with hints" : "");
}
