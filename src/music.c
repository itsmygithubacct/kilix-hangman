#include "hm_audio.h"
#include "hm_sfx.h"

#include <string.h>

/* A light four-chord loop per scene, 16 steps per bar: a plucked bass, a
 * soft arpeggio, a music-box motif, a warm pad and brushed percussion.
 * Chords are semitone offsets from the scene root (major keys). */

typedef struct scene_def {
    double bpm;
    int root;                 /* semitones from A2 */
    int chords[4];
    uint8_t minor[4];
    double bass, arp, lead, drums, pad;
    uint16_t kick, hat;
    const int8_t *motif;      /* 16 steps, -128 rest, else semitones over the root */
} scene_def;

#define R (-128)
static const int8_t motif_title[16] = {19, R, 16, R, 12, R, 16, 19, 21, R, 19, R, 16, R, R, R};
static const int8_t motif_high[16] = {24, R, 23, R, 19, R, R, 16, 19, R, 21, 19, 16, R, R, R};
static const int8_t motif_menu[16] = {16, R, R, 19, R, R, 21, R, 19, R, 16, R, 14, R, R, R};
static const int8_t motif_rest[16] = {R, R, R, R, R, R, R, R, R, R, R, R, R, R, R, R};

static const scene_def scenes[HM_MUSIC_SCENES] = {
    {100, 0, {0, 0, 0, 0}, {0, 0, 0, 0}, 0, 0, 0, 0, 0, 0, 0, motif_rest},
    /* title: C major, I vi IV V, music box */
    {96, 3, {0, 9, 5, 7}, {0, 1, 0, 0}, 0.16, 0.07, 0.11, 0.04, 0.07, 0x0101, 0x4444, motif_title},
    /* play: calm, thinking music */
    {92, 3, {0, 5, 9, 7}, {0, 0, 1, 0}, 0.15, 0.08, 0.0, 0.035, 0.06, 0x0101, 0x4444, motif_rest},
    /* tense: two balloons left */
    {116, 0, {0, 3, 5, 3}, {1, 0, 1, 0}, 0.2, 0.1, 0.0, 0.07, 0.04, 0x0909, 0x5555, motif_rest},
    /* high: dreamy, for the upper sky */
    {84, 5, {0, 4, 9, 7}, {0, 1, 1, 0}, 0.12, 0.06, 0.09, 0.02, 0.1, 0x0001, 0x0404, motif_high},
    /* menus */
    {100, 3, {0, 5, 0, 7}, {0, 0, 0, 0}, 0.13, 0.06, 0.07, 0.03, 0.06, 0x0101, 0x0404, motif_menu},
};

static double freq(int semis_from_a2)
{
    double f = 110.0;
    static const double r[12] = {1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
                                 1.2599210498948732, 1.3348398541700344, 1.4142135623730951,
                                 1.4983070768766815, 1.5874010519681994, 1.6817928305074290,
                                 1.7817974362806785, 1.8877486253633868};
    while (semis_from_a2 < 0) { semis_from_a2 += 12; f *= 0.5; }
    while (semis_from_a2 >= 12) { semis_from_a2 -= 12; f *= 2.0; }
    return f * r[semis_from_a2];
}

void hm_music_init(hm_music *m)
{
    memset(m, 0, sizeof(*m));
    atomic_store(&m->requested, HM_MUSIC_SILENT);
    atomic_store(&m->gain_milli, 600u);
    atomic_store(&m->duck_milli, 1000u);
    m->noise = 0x2545f491u;
}

void hm_music_request(hm_music *m, hm_music_scene scene)
{
    atomic_store_explicit(&m->requested, (unsigned)scene, memory_order_relaxed);
}

static double osc_tri(double p) { return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p; }
static double wrap(double p) { return p - (double)(long long)p; }

static double noise(hm_music *m)
{
    m->noise ^= m->noise << 13;
    m->noise ^= m->noise >> 17;
    m->noise ^= m->noise << 5;
    return (double)(m->noise >> 8) / 8388608.0 - 1.0;
}

void hm_music_render(hm_music *m, float *dst, size_t frames, unsigned rate)
{
    unsigned want = atomic_load_explicit(&m->requested, memory_order_relaxed);
    double target = (double)atomic_load_explicit(&m->gain_milli, memory_order_relaxed) / 1000.0 *
                    (double)atomic_load_explicit(&m->duck_milli, memory_order_relaxed) / 1000.0;
    size_t i;
    if (want >= HM_MUSIC_SCENES) want = HM_MUSIC_SILENT;
    for (i = 0; i < frames; ++i) {
        const scene_def *s;
        double spb, step_len, pos, step_pos, v = 0.0;
        int step, bar, bar_step, chord, third;
        if (want != m->scene) {
            m->fade -= 1.0 / (0.6 * rate);
            if (m->fade <= 0.0) {
                m->fade = 0.0;
                m->scene = want;
                m->sample = 0.0;
            }
        } else if (m->fade < 1.0) {
            m->fade += 1.0 / (0.8 * rate);
            if (m->fade > 1.0) m->fade = 1.0;
        }
        m->gain += (target - m->gain) * (8.0 / rate);
        s = &scenes[m->scene];
        if (m->scene == HM_MUSIC_SILENT || m->fade <= 0.0) {
            m->sample += 1.0;
            continue;
        }
        spb = 60.0 / s->bpm * rate;
        step_len = spb / 4.0;
        pos = m->sample / step_len;
        step = (int)pos;
        step_pos = (pos - step) * step_len / rate;
        bar = (step / 16) % 4;
        bar_step = step % 16;
        chord = s->root + s->chords[bar];
        third = s->minor[bar] ? 3 : 4;
        if (s->bass > 0.0 && (bar_step % 4 == 0 || bar_step % 4 == 3)) {
            int b = chord + (bar_step % 8 == 3 ? 7 : 0) - 12;
            double env = 1.0 - step_pos * 2.0;
            if (env < 0.0) env = 0.0;
            m->phase[0] = wrap(m->phase[0] + freq(b) / rate);
            v += s->bass * (hm_sin01(m->phase[0]) * 0.8 + osc_tri(m->phase[0]) * 0.2) * env;
        }
        if (s->arp > 0.0 && (bar_step & 1) == 0) {
            static const int pat[8] = {0, 1, 2, 3, 2, 1, 2, 1};
            int idx = pat[(bar_step / 2) % 8];
            int semis = idx == 0 ? 0 : idx == 1 ? third : idx == 2 ? 7 : 12;
            double env = 1.0 - step_pos * 3.5;
            if (env < 0.0) env = 0.0;
            m->phase[1] = wrap(m->phase[1] + freq(chord + semis + 12) / rate);
            v += s->arp * osc_tri(m->phase[1]) * env;
        }
        if (s->pad > 0.0) {
            m->phase[3] = wrap(m->phase[3] + freq(chord + 12) / rate);
            m->phase[4] = wrap(m->phase[4] + freq(chord + 12 + third) / rate);
            m->phase[5] = wrap(m->phase[5] + freq(chord + 19) / rate);
            v += s->pad * (hm_sin01(m->phase[3]) + hm_sin01(m->phase[4]) + hm_sin01(m->phase[5])) / 3.0;
        }
        if (s->lead > 0.0) {
            int n = s->motif[bar_step];
            if (n != R && (bar & 1) == 0) {
                double env = 1.0 - step_pos * 1.6, p;
                if (env < 0.0) env = 0.0;
                m->phase[2] = wrap(m->phase[2] + freq(s->root + n + 12) / rate);
                p = m->phase[2];
                /* music box: sine with a little bell partial */
                v += s->lead * (hm_sin01(p) + 0.25 * hm_sin01(wrap(p * 4.0))) * env * env;
            }
        }
        if (s->drums > 0.0) {
            if ((s->kick >> bar_step) & 1u) {
                double t = step_pos, f = 110.0 - 60.0 * (t * 12.0 > 1.0 ? 1.0 : t * 12.0), env = 1.0 - t * 7.0;
                if (env > 0.0) v += s->drums * 1.4 * hm_sin01(f * t) * env;
            }
            if ((s->hat >> bar_step) & 1u) {
                double env = 1.0 - step_pos * 22.0, n = noise(m);
                m->lp += (n - m->lp) * 0.5;
                if (env > 0.0) v += s->drums * 0.45 * (n - m->lp) * env;
            }
        }
        dst[i] += (float)(v * m->gain * m->fade);
        m->sample += 1.0;
        if (m->sample > spb * 4.0 * 64.0) m->sample -= spb * 4.0 * 64.0;
    }
}
