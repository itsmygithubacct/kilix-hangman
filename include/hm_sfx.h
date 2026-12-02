#ifndef HM_SFX_H
#define HM_SFX_H

/* Procedural sound design. Every cue is rendered from a small recipe of
 * tones, sweeps and filtered noise with libm-free maths, so tools/gen_audio
 * reproduces the shipped WAVs bit for bit. */

#include "hm_app.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HM_SFX_RATE 44100u
#define HM_SFX_MAX_FRAMES (HM_SFX_RATE * 4u)

const char *hm_sfx_name(unsigned cue);
/* Renders cue into out (mono s16); returns frames written, 0 on error. */
size_t hm_sfx_render(unsigned cue, int16_t *out, size_t capacity);
/* Writes a mono 16-bit PCM WAV. */
bool hm_wav_write(const char *path, const int16_t *frames, size_t count, unsigned rate);

/* sin(2*pi*phase), deterministic; shared with the music generator. */
double hm_sin01(double phase);

#endif
