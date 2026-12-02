#include "hm_words.h"
#include "hm_rng.h"
#include "hm_wordlists.h"

#include <stdlib.h>
#include <string.h>

#define MAX_WORDS 2048

static uint8_t grades[MAX_WORDS];
static unsigned offsets[64];
static unsigned total;
static uint16_t daily_pool[MAX_WORDS];
static unsigned daily_count;
static int ready;

/* Approximate English letter frequency, percent x 100. */
static const unsigned freq[26] = {
    817, 149, 278, 425, 1270, 223, 202, 609, 697, 15, 77, 403, 241,
    675, 751, 193, 10, 599, 633, 906, 276, 98, 236, 15, 197, 7,
};

double hm_word_score(const char *word)
{
    unsigned seen = 0, letters = 0, unique = 0;
    double rarity = 0.0;
    const char *p;
    for (p = word; *p; ++p) {
        if (*p < 'A' || *p > 'Z') continue;
        ++letters;
        if (!(seen & (1u << (*p - 'A')))) {
            seen |= 1u << (*p - 'A');
            ++unique;
            /* 0 for E, close to 1 for Z/Q/J/X. */
            rarity += 1.0 - (double)freq[*p - 'A'] / 1270.0;
        }
    }
    if (unique == 0) return 0.0;
    /* Rare letters make a word hard; short words give few footholds; many
     * distinct letters mean most guesses land somewhere. */
    return 10.0 * rarity / (double)unique + (letters < 8 ? (double)(8 - letters) * 0.9 : 0.0) -
           (unique > 7 ? (double)(unique - 7) * 0.5 : 0.0) + (double)unique * 0.15;
}

typedef struct sort_item {
    double score;
    unsigned index;
} sort_item;

static int by_score(const void *a, const void *b)
{
    const sort_item *x = a, *y = b;
    if (x->score < y->score) return -1;
    if (x->score > y->score) return 1;
    return x->index < y->index ? -1 : x->index > y->index ? 1 : 0;
}

static bool has_space(const char *w)
{
    return strchr(w, ' ') != NULL;
}

void hm_words_init(void)
{
    static sort_item items[MAX_WORDS];
    unsigned c, i;
    if (ready) return;
    total = 0;
    for (c = 0; c < hm_pack_count && c < 63u; ++c) {
        unsigned n = (unsigned)hm_packs[c].count;
        offsets[c] = total;
        for (i = 0; i < n; ++i) {
            items[i].score = hm_word_score(hm_packs[c].words[i]);
            items[i].index = i;
        }
        qsort(items, n, sizeof(items[0]), by_score);
        for (i = 0; i < n; ++i) {
            unsigned g = i * 3u / n;
            grades[total + items[i].index] = (uint8_t)(g > 2u ? 2u : g);
        }
        total += n;
    }
    offsets[c] = total;
    daily_count = 0;
    for (c = 0; c < hm_pack_count; ++c) {
        for (i = 0; i < hm_packs[c].count; ++i) {
            const char *w = hm_packs[c].words[i];
            size_t len = strlen(w);
            if (has_space(w) || len < 5 || len > 11) continue;
            if (grades[offsets[c] + i] == HM_DIFF_HARD) continue;
            daily_pool[daily_count++] = (uint16_t)(offsets[c] + i);
        }
    }
    ready = 1;
}

unsigned hm_category_count(void)
{
    return hm_pack_count;
}

const char *hm_category_name(int category)
{
    if (category == HM_CATEGORY_MIXED) return "Mixed Bag";
    if (category < 0 || (unsigned)category >= hm_pack_count) return "?";
    return hm_packs[category].name;
}

const char *hm_category_blurb(int category)
{
    if (category == HM_CATEGORY_MIXED) return "A little of everything";
    if (category < 0 || (unsigned)category >= hm_pack_count) return "";
    return hm_packs[category].blurb;
}

unsigned hm_category_size(int category)
{
    if (category == HM_CATEGORY_MIXED) {
        hm_words_init();
        return total;
    }
    if (category < 0 || (unsigned)category >= hm_pack_count) return 0;
    return (unsigned)hm_packs[category].count;
}

const char *hm_word_text(hm_word_ref ref)
{
    if (ref.category < 0 || (unsigned)ref.category >= hm_pack_count) return "";
    if (ref.index >= hm_packs[ref.category].count) return "";
    return hm_packs[ref.category].words[ref.index];
}

hm_difficulty hm_word_difficulty(hm_word_ref ref)
{
    hm_words_init();
    if (ref.category < 0 || (unsigned)ref.category >= hm_pack_count) return HM_DIFF_MEDIUM;
    if (ref.index >= hm_packs[ref.category].count) return HM_DIFF_MEDIUM;
    return (hm_difficulty)grades[offsets[ref.category] + ref.index];
}

unsigned hm_word_total(void)
{
    hm_words_init();
    return total;
}

hm_word_ref hm_word_at(unsigned n)
{
    hm_word_ref r = {0, 0};
    unsigned c;
    hm_words_init();
    for (c = 0; c < hm_pack_count; ++c) {
        if (n < offsets[c + 1]) {
            r.category = (int16_t)c;
            r.index = (uint16_t)(n - offsets[c]);
            return r;
        }
    }
    return r;
}

static bool match(int category, hm_difficulty difficulty, unsigned c, unsigned i)
{
    if (category != HM_CATEGORY_MIXED && (unsigned)category != c) return false;
    return grades[offsets[c] + i] == (uint8_t)difficulty;
}

unsigned hm_words_matching(int category, hm_difficulty difficulty)
{
    unsigned c, i, n = 0;
    hm_words_init();
    for (c = 0; c < hm_pack_count; ++c)
        for (i = 0; i < hm_packs[c].count; ++i)
            if (match(category, difficulty, c, i)) ++n;
    return n;
}

bool hm_words_nth(int category, hm_difficulty difficulty, unsigned n, hm_word_ref *out)
{
    unsigned c, i;
    hm_words_init();
    for (c = 0; c < hm_pack_count; ++c)
        for (i = 0; i < hm_packs[c].count; ++i)
            if (match(category, difficulty, c, i)) {
                if (n == 0) {
                    out->category = (int16_t)c;
                    out->index = (uint16_t)i;
                    return true;
                }
                --n;
            }
    return false;
}

bool hm_word_valid(const char *s)
{
    size_t n = 0;
    unsigned letters = 0;
    char prev = ' ';
    if (!s) return false;
    for (; s[n]; ++n) {
        char ch = s[n];
        if (n >= HM_MAX_WORD) return false;
        if (ch == ' ') {
            if (prev == ' ') return false;
        } else if (ch >= 'A' && ch <= 'Z') {
            ++letters;
        } else {
            return false;
        }
        prev = ch;
    }
    return n >= 2 && letters >= 2 && prev != ' ';
}

unsigned hm_word_unique_letters(const char *s)
{
    uint32_t mask = 0;
    unsigned n = 0;
    for (; s && *s; ++s)
        if (*s >= 'A' && *s <= 'Z') mask |= 1u << (*s - 'A');
    while (mask) {
        n += mask & 1u;
        mask >>= 1;
    }
    return n;
}

/* Days from 1970-01-01 for a proleptic Gregorian date (H. Hinnant's
 * public-domain civil-date algorithm). */
static long days_from_civil(long y, long m, long d)
{
    long era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

long hm_day_number(int year, int month, int day)
{
    return days_from_civil(year, month, day) - days_from_civil(2026, 1, 1);
}

void hm_day_date(long day_number, int *year, int *month, int *day)
{
    long z = day_number + days_from_civil(2026, 1, 1) + 719468, era, doe, yoe, y, doy, mp, d, m;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    *year = (int)(y + (m <= 2));
    *month = (int)m;
    *day = (int)d;
}

unsigned hm_daily_pool_size(void)
{
    hm_words_init();
    return daily_count;
}

hm_word_ref hm_daily_word(long day_number)
{
    static uint16_t perm[MAX_WORDS];
    long cycle, pos;
    unsigned i;
    hm_rng rng;
    hm_word_ref r = {0, 0};
    hm_words_init();
    if (daily_count == 0) return r;
    cycle = day_number >= 0 ? day_number / (long)daily_count : -((-day_number - 1) / (long)daily_count) - 1;
    pos = day_number - cycle * (long)daily_count;
    memcpy(perm, daily_pool, daily_count * sizeof(perm[0]));
    hm_rng_seed(&rng, 0x4b494c49u ^ ((uint32_t)cycle * 2654435761u));
    for (i = daily_count - 1u; i > 0; --i) {
        unsigned j = hm_rng_below(&rng, i + 1u);
        uint16_t t = perm[i];
        perm[i] = perm[j];
        perm[j] = t;
    }
    return hm_word_at(perm[pos]);
}
