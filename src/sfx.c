#include "hm_sfx.h"

#include <stdio.h>
#include <string.h>

static const char *const names[HM_CUE_COUNT] = {
    "key", "hit", "pop", "repeat", "win", "lose", "hint", "sweep", "nope", "balloon-up", "band-up",
    "streak", "menu-move", "menu-select", "menu-back", "tile", "whoosh", "daily", "record",
};

const char *hm_sfx_name(unsigned cue)
{
    return cue < HM_CUE_COUNT ? names[cue] : NULL;
}

/* sin(2 pi x) from a range-reduced odd polynomial: no libm, so results are
 * identical everywhere IEEE doubles are. */
double hm_sin01(double x)
{
    double t, t2;
    x -= (double)(long long)x;
    if (x < 0.0) x += 1.0;
    /* fold to [-0.25, 0.25] */
    if (x > 0.75) x -= 1.0;
    else if (x > 0.25) x = 0.5 - x;
    t = x * 6.283185307179586;
    t2 = t * t;
    return t * (1.0 + t2 * (-1.0 / 6.0 + t2 * (1.0 / 120.0 + t2 * (-1.0 / 5040.0 + t2 * (1.0 / 362880.0 +
               t2 * (-1.0 / 39916800.0 + t2 * (1.0 / 6227020800.0)))))));
}

typedef enum wave { W_SINE = 0, W_TRI, W_SQUARE, W_SAW, W_NOISE } wave;

/* One layer: wave from f0 to f1 (exponential glide) with attack and
 * exponential decay; noise layers use f0 as a lowpass cutoff. */
typedef struct layer {
    uint8_t wave;
    float start, length;     /* seconds */
    float f0, f1;            /* Hz */
    float gain;
    float attack, decay;     /* seconds; decay is the e-fold time */
} layer;

typedef struct recipe {
    float length;
    layer layers[10];
} recipe;

#define L(w, s, len, a, b, g, at, de) {w, s, len, a, b, g, at, de}

static const float pow2_12[49] = {
    0.25000f, 0.26487f, 0.28062f, 0.29730f, 0.31498f, 0.33371f, 0.35355f, 0.37458f, 0.39685f,
    0.42045f, 0.44545f, 0.47194f, 0.50000f, 0.52973f, 0.56123f, 0.59460f, 0.62996f, 0.66742f,
    0.70711f, 0.74915f, 0.79370f, 0.84090f, 0.89090f, 0.94387f, 1.00000f, 1.05946f, 1.12246f,
    1.18921f, 1.25992f, 1.33484f, 1.41421f, 1.49831f, 1.58740f, 1.68179f, 1.78180f, 1.88775f,
    2.00000f, 2.11893f, 2.24492f, 2.37841f, 2.51984f, 2.66968f, 2.82843f, 2.99661f, 3.17480f,
    3.36359f, 3.56359f, 3.77550f, 4.00000f,
};

static float note(int semitones_from_a4)
{
    float f = 440.0f;
    while (semitones_from_a4 > 24) { f *= 2.0f; semitones_from_a4 -= 12; }
    while (semitones_from_a4 < -24) { f *= 0.5f; semitones_from_a4 += 12; }
    return f * pow2_12[semitones_from_a4 + 24];
}

static void jingle(recipe *r, const int *notes, int count, float step, float start, uint8_t w, float gain)
{
    int i, n = 0;
    for (i = 0; i < 10; ++i)
        if (r->layers[i].gain > 0.0f) n = i + 1;
    for (i = 0; i < count && n < 10; ++i, ++n) {
        float f = note(notes[i]);
        r->layers[n] = (layer)L(w, start + step * (float)i, step * 1.6f, f, f, gain, 0.004f, step * 0.9f);
    }
}
static void build(unsigned cue, recipe *r)
{
    memset(r, 0, sizeof(*r));
    switch (cue) {
    case HM_CUE_KEY:
        r->length = 0.09f;
        r->layers[0] = (layer)L(W_NOISE, 0, 0.03f, 3200, 3200, 0.35f, 0.0005f, 0.008f);
        r->layers[1] = (layer)L(W_TRI, 0, 0.07f, 980, 760, 0.3f, 0.001f, 0.018f);
        break;
    case HM_CUE_HIT: {
        static const int n[3] = {19, 26, 31};
        r->length = 0.6f;
        jingle(r, n, 3, 0.045f, 0.0f, W_TRI, 0.34f);
        r->layers[3] = (layer)L(W_SINE, 0, 0.55f, note(31), note(31), 0.16f, 0.002f, 0.18f);
        r->layers[4] = (layer)L(W_NOISE, 0, 0.05f, 8000, 8000, 0.08f, 0.001f, 0.015f);
        break;
    }
    case HM_CUE_POP:
        r->length = 0.42f;
        r->layers[0] = (layer)L(W_NOISE, 0, 0.06f, 7000, 7000, 0.85f, 0.0003f, 0.012f);
        r->layers[1] = (layer)L(W_SINE, 0, 0.2f, 190, 55, 0.55f, 0.001f, 0.05f);
        r->layers[2] = (layer)L(W_SQUARE, 0.01f, 0.12f, 420, 140, 0.12f, 0.001f, 0.03f);
        r->layers[3] = (layer)L(W_NOISE, 0.03f, 0.35f, 1400, 1400, 0.18f, 0.01f, 0.09f);
        break;
    case HM_CUE_REPEAT:
        r->length = 0.3f;
        r->layers[0] = (layer)L(W_SINE, 0, 0.1f, 330, 300, 0.4f, 0.002f, 0.04f);
        r->layers[1] = (layer)L(W_SINE, 0.11f, 0.12f, 330, 280, 0.35f, 0.002f, 0.05f);
        break;
    case HM_CUE_WIN: {
        static const int n[6] = {3, 7, 10, 15, 19, 22};
        r->length = 1.5f;
        jingle(r, n, 6, 0.085f, 0.0f, W_TRI, 0.32f);
        r->layers[6] = (layer)L(W_SINE, 0.5f, 0.95f, note(27), note(27), 0.22f, 0.01f, 0.35f);
        r->layers[7] = (layer)L(W_SINE, 0.5f, 0.95f, note(31), note(31), 0.16f, 0.01f, 0.35f);
        r->layers[8] = (layer)L(W_NOISE, 0.48f, 0.6f, 9000, 9000, 0.1f, 0.02f, 0.15f);
        break;
    }
    case HM_CUE_LOSE:
        r->length = 1.3f;
        r->layers[0] = (layer)L(W_SINE, 0, 0.95f, 920, 240, 0.42f, 0.02f, 0.6f);
        r->layers[1] = (layer)L(W_TRI, 0, 0.95f, 1840, 480, 0.08f, 0.02f, 0.5f);
        r->layers[2] = (layer)L(W_SINE, 0.98f, 0.3f, 180, 140, 0.4f, 0.004f, 0.08f);
        r->layers[3] = (layer)L(W_TRI, 1.0f, 0.28f, 360, 300, 0.15f, 0.004f, 0.06f);
        break;
    case HM_CUE_HINT: {
        static const int n[5] = {22, 26, 29, 34, 38};
        r->length = 0.8f;
        jingle(r, n, 5, 0.05f, 0.0f, W_SINE, 0.28f);
        r->layers[5] = (layer)L(W_NOISE, 0, 0.5f, 9500, 9500, 0.12f, 0.02f, 0.15f);
        break;
    }
    case HM_CUE_SWEEP:
        r->length = 0.55f;
        r->layers[0] = (layer)L(W_NOISE, 0, 0.5f, 900, 900, 0.35f, 0.12f, 0.12f);
        r->layers[1] = (layer)L(W_NOISE, 0.05f, 0.45f, 4500, 4500, 0.2f, 0.12f, 0.1f);
        r->layers[2] = (layer)L(W_TRI, 0.1f, 0.4f, 1400, 500, 0.18f, 0.01f, 0.12f);
        break;
    case HM_CUE_NOPE:
        r->length = 0.3f;
        r->layers[0] = (layer)L(W_SQUARE, 0, 0.11f, 165, 160, 0.22f, 0.002f, 0.06f);
        r->layers[1] = (layer)L(W_SQUARE, 0.13f, 0.14f, 140, 135, 0.22f, 0.002f, 0.07f);
        break;
    case HM_CUE_BALLOON_UP:
        r->length = 0.8f;
        r->layers[0] = (layer)L(W_SINE, 0, 0.55f, 210, 760, 0.38f, 0.02f, 0.4f);
        r->layers[1] = (layer)L(W_NOISE, 0, 0.5f, 700, 700, 0.12f, 0.05f, 0.2f);
        r->layers[2] = (layer)L(W_TRI, 0.5f, 0.25f, note(22), note(22), 0.25f, 0.003f, 0.09f);
        break;
    case HM_CUE_BAND_UP: {
        static const int n[4] = {-2, 3, 7, 10};
        r->length = 1.3f;
        jingle(r, n, 4, 0.12f, 0.0f, W_TRI, 0.33f);
        r->layers[4] = (layer)L(W_SINE, 0.36f, 0.9f, note(15), note(15), 0.25f, 0.01f, 0.35f);
        r->layers[5] = (layer)L(W_SINE, 0.36f, 0.9f, note(19), note(19), 0.18f, 0.01f, 0.35f);
        break;
    }
    case HM_CUE_STREAK: {
        static const int n[3] = {15, 19, 22};
        r->length = 0.5f;
        jingle(r, n, 3, 0.07f, 0.0f, W_SQUARE, 0.12f);
        r->layers[3] = (layer)L(W_TRI, 0.21f, 0.28f, note(27), note(27), 0.25f, 0.003f, 0.1f);
        break;
    }
    case HM_CUE_MENU_MOVE:
        r->length = 0.06f;
        r->layers[0] = (layer)L(W_TRI, 0, 0.05f, 1250, 1180, 0.22f, 0.0005f, 0.015f);
        break;
    case HM_CUE_MENU_SELECT:
        r->length = 0.22f;
        r->layers[0] = (layer)L(W_TRI, 0, 0.08f, note(15), note(15), 0.28f, 0.001f, 0.03f);
        r->layers[1] = (layer)L(W_TRI, 0.07f, 0.14f, note(22), note(22), 0.28f, 0.001f, 0.05f);
        break;
    case HM_CUE_MENU_BACK:
        r->length = 0.2f;
        r->layers[0] = (layer)L(W_TRI, 0, 0.08f, note(22), note(22), 0.24f, 0.001f, 0.03f);
        r->layers[1] = (layer)L(W_TRI, 0.07f, 0.12f, note(15), note(15), 0.24f, 0.001f, 0.04f);
        break;
    case HM_CUE_TILE:
        r->length = 0.12f;
        r->layers[0] = (layer)L(W_TRI, 0, 0.1f, 640, 430, 0.3f, 0.0008f, 0.025f);
        r->layers[1] = (layer)L(W_NOISE, 0, 0.03f, 2400, 2400, 0.18f, 0.0005f, 0.008f);
        break;
    case HM_CUE_WHOOSH:
        r->length = 0.45f;
        r->layers[0] = (layer)L(W_NOISE, 0, 0.42f, 1600, 1600, 0.3f, 0.18f, 0.08f);
        r->layers[1] = (layer)L(W_SINE, 0.05f, 0.35f, 300, 520, 0.12f, 0.1f, 0.1f);
        break;
    case HM_CUE_DAILY:
        r->length = 1.4f;
        r->layers[0] = (layer)L(W_SINE, 0, 1.3f, note(15), note(15), 0.32f, 0.003f, 0.45f);
        r->layers[1] = (layer)L(W_SINE, 0, 1.3f, note(15) * 2.76f, note(15) * 2.76f, 0.1f, 0.003f, 0.25f);
        r->layers[2] = (layer)L(W_SINE, 0.18f, 1.1f, note(22), note(22), 0.26f, 0.003f, 0.4f);
        r->layers[3] = (layer)L(W_SINE, 0.18f, 1.1f, note(22) * 2.76f, note(22) * 2.76f, 0.08f, 0.003f, 0.22f);
        break;
    case HM_CUE_RECORD: {
        static const int n[8] = {3, 7, 10, 15, 10, 15, 19, 27};
        r->length = 1.8f;
        jingle(r, n, 8, 0.1f, 0.0f, W_TRI, 0.3f);
        r->layers[8] = (layer)L(W_SINE, 0.8f, 0.95f, note(15), note(15), 0.25f, 0.01f, 0.4f);
        r->layers[9] = (layer)L(W_NOISE, 0.75f, 0.9f, 9000, 9000, 0.12f, 0.02f, 0.2f);
        break;
    }
    default:
        r->length = 0.05f;
        break;
    }
}

static double expo(double x)
{
    /* e^x for x <= 0 via squaring of a short series: deterministic. */
    double r = 1.0, term = 1.0, y;
    int k, sq = 0;
    if (x < -40.0) return 0.0;
    y = x;
    while (y < -0.5) { y *= 0.5; ++sq; }
    for (k = 1; k < 12; ++k) {
        term *= y / k;
        r += term;
    }
    while (sq-- > 0) r *= r;
    return r;
}

size_t hm_sfx_render(unsigned cue, int16_t *out, size_t capacity)
{
    recipe r;
    size_t frames, i;
    unsigned li;
    double mixbuf_peak = 0.0;
    static double mix[HM_SFX_MAX_FRAMES];
    if (cue >= HM_CUE_COUNT || !out) return 0;
    build(cue, &r);
    frames = (size_t)(r.length * (float)HM_SFX_RATE);
    if (frames == 0 || frames > capacity || frames > HM_SFX_MAX_FRAMES) return 0;
    memset(mix, 0, frames * sizeof(double));
    for (li = 0; li < 10; ++li) {
        const layer *L = &r.layers[li];
        size_t s0 = (size_t)(L->start * (float)HM_SFX_RATE), n = (size_t)(L->length * (float)HM_SFX_RATE);
        double phase = 0.0, lp = 0.0, ratio, f;
        uint32_t noise = 0x12345u + cue * 7919u + li * 104729u;
        if (L->gain <= 0.0f || n == 0) continue;
        ratio = L->f0 > 0.0f ? (double)L->f1 / (double)L->f0 : 1.0;
        for (i = 0; i < n && s0 + i < frames; ++i) {
            double t = (double)i / HM_SFX_RATE, u = (double)i / (double)n, env, v;
            /* exponential glide approximated by repeated ratio power */
            f = (double)L->f0 * (1.0 + (ratio - 1.0) * u * (0.6 + 0.4 * u));
            phase += f / HM_SFX_RATE;
            phase -= (double)(long long)phase;
            switch (L->wave) {
            case W_SINE: v = hm_sin01(phase); break;
            case W_TRI: v = phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase; break;
            case W_SQUARE: v = phase < 0.5 ? 0.7 : -0.7; break;
            case W_SAW: v = 2.0 * phase - 1.0; break;
            default: {
                double a;
                noise ^= noise << 13;
                noise ^= noise >> 17;
                noise ^= noise << 5;
                v = (double)(noise >> 8) / 8388608.0 - 1.0;
                a = (double)L->f0 / (double)HM_SFX_RATE * 6.283185307179586;
                if (a > 1.0) a = 1.0;
                lp += (v - lp) * a;
                v = lp * 1.6;
                break;
            }
            }
            env = t < L->attack ? t / L->attack : expo(-(t - L->attack) / L->decay);
            if (u > 0.9) env *= (1.0 - u) * 10.0;   /* de-click tail */
            mix[s0 + i] += v * env * L->gain;
        }
    }
    for (i = 0; i < frames; ++i) {
        double a = mix[i] < 0 ? -mix[i] : mix[i];
        if (a > mixbuf_peak) mixbuf_peak = a;
    }
    for (i = 0; i < frames; ++i) {
        double v = mix[i];
        if (mixbuf_peak > 0.95) v *= 0.95 / mixbuf_peak;
        if (i + 64 > frames) v *= (double)(frames - i) / 64.0;
        out[i] = (int16_t)(v * 32767.0);
    }
    return frames;
}

static void le16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void le32(uint8_t *p, uint32_t v) { le16(p, v & 0xffffu); le16(p + 2, v >> 16); }

bool hm_wav_write(const char *path, const int16_t *frames, size_t count, unsigned rate)
{
    uint8_t h[44];
    size_t i;
    FILE *f;
    bool ok;
    uint32_t bytes = (uint32_t)(count * 2u);
    memcpy(h, "RIFF", 4);
    le32(h + 4, 36u + bytes);
    memcpy(h + 8, "WAVEfmt ", 8);
    le32(h + 16, 16);
    le16(h + 20, 1);
    le16(h + 22, 1);
    le32(h + 24, rate);
    le32(h + 28, rate * 2u);
    le16(h + 32, 2);
    le16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    le32(h + 40, bytes);
    f = fopen(path, "wb");
    if (!f) return false;
    ok = fwrite(h, 1, 44, f) == 44;
    for (i = 0; ok && i < count; ++i) {
        uint8_t s[2];
        le16(s, (unsigned)(uint16_t)frames[i]);
        ok = fwrite(s, 1, 2, f) == 2;
    }
    if (fclose(f) != 0) ok = false;
    return ok;
}
