#ifndef HM_AUDIO_H
#define HM_AUDIO_H

/* Sound for the front ends: cue WAVs through kilix_game_audio, plus a live
 * procedural soundtrack generated on the mixer thread. */

#include "hm_app.h"
#include "kilix_game_audio.h"

#include <stdatomic.h>

typedef enum hm_music_scene {
    HM_MUSIC_SILENT = 0,
    HM_MUSIC_TITLE,
    HM_MUSIC_PLAY,
    HM_MUSIC_TENSE,
    HM_MUSIC_HIGH,
    HM_MUSIC_MENU,
    HM_MUSIC_SCENES
} hm_music_scene;

/* Generator state; touched only by the mixer thread except the atomics. */
typedef struct hm_music {
    _Atomic unsigned requested;
    _Atomic unsigned gain_milli;
    _Atomic unsigned duck_milli;
    unsigned scene;
    double gain, sample;
    double phase[6];
    double lp;
    uint32_t noise;
    double fade;
} hm_music;

void hm_music_init(hm_music *music);
void hm_music_request(hm_music *music, hm_music_scene scene);
/* Adds frames mono samples to dst. Deterministic. */
void hm_music_render(hm_music *music, float *dst, size_t frames, unsigned rate);

typedef struct hm_audio {
    kilix_game_audio audio;
    hm_music music;
    bool ready;
    double last_play[HM_CUE_COUNT];
    double clock;
} hm_audio;

bool hm_audio_init(hm_audio *audio, const hm_settings *settings);
void hm_audio_shutdown(hm_audio *audio);
void hm_audio_set_volumes(hm_audio *audio, const hm_settings *settings);
/* Drains the app's cue queue, picks the soundtrack and advances fades. */
void hm_audio_frame(hm_audio *audio, hm_app *app, double seconds);
void hm_audio_asset_check(unsigned *found, unsigned *total);
hm_music_scene hm_audio_scene_for(const hm_app *app);

#endif
