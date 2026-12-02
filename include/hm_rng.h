#ifndef HM_RNG_H
#define HM_RNG_H

/* Small deterministic generator (PCG32-style) so games, the demo and the
 * selftest replay identically everywhere. */

#include <stdint.h>

typedef struct hm_rng {
    uint64_t state;
} hm_rng;

static inline void hm_rng_seed(hm_rng *r, uint32_t seed)
{
    r->state = (uint64_t)seed * 6364136223846793005ull + 1442695040888963407ull;
}

static inline uint32_t hm_rng_next(hm_rng *r)
{
    uint64_t old = r->state;
    uint32_t xorshifted, rot;
    r->state = old * 6364136223846793005ull + 1442695040888963407ull;
    xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    rot = (uint32_t)(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

/* Uniform in [0, n); n == 0 returns 0. */
static inline unsigned hm_rng_below(hm_rng *r, unsigned n)
{
    uint32_t limit, x;
    if (n == 0u) return 0u;
    limit = (uint32_t)(0x100000000ull - (0x100000000ull % n)) - 1u;
    do {
        x = hm_rng_next(r);
    } while (x > limit && limit != 0xffffffffu);
    return x % n;
}

/* Uniform float in [0, 1). */
static inline float hm_rng_float(hm_rng *r)
{
    return (float)(hm_rng_next(r) >> 8) / 16777216.0f;
}

static inline float hm_rng_range(hm_rng *r, float lo, float hi)
{
    return lo + (hi - lo) * hm_rng_float(r);
}

#endif
