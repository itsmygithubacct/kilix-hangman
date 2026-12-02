#include "hm_audio.h"
#include "hm_app.h"
#include "hm_paths.h"
#include "hm_sfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static kilix_game_audio_cue_spec cue_specs[HM_CUE_COUNT];
static char cue_paths[HM_CUE_COUNT][48];

static void build_specs(void)
{
    unsigned i;
    for (i = 0; i < HM_CUE_COUNT; ++i) {
        snprintf(cue_paths[i], sizeof(cue_paths[i]), "assets/audio/%s.wav", hm_sfx_name(i));
        cue_specs[i].cue = i;
        cue_specs[i].variant = 0;
        cue_specs[i].relative_path = cue_paths[i];
        cue_specs[i].gain = 1.0f;
        cue_specs[i].pitch = 1.0f;
        cue_specs[i].required = false;
    }
}

/* Minimum seconds between two plays of the same cue. */
static double min_gap(unsigned cue)
{
    switch (cue) {
    case HM_CUE_KEY: case HM_CUE_MENU_MOVE: return 0.03;
    case HM_CUE_TILE: return 0.04;
    default: return 0.08;
    }
}

static bool is_ui(unsigned cue)
{
    return cue == HM_CUE_MENU_MOVE || cue == HM_CUE_MENU_SELECT || cue == HM_CUE_MENU_BACK || cue == HM_CUE_KEY;
}

static void generator(float *dst, size_t frames, void *user)
{
    hm_music_render(user, dst, frames, HM_SFX_RATE);
}

bool hm_audio_init(hm_audio *a, const hm_settings *settings)
{
    kilix_game_audio_options o;
    char root[4096], error[256];
    memset(a, 0, sizeof(*a));
    hm_music_init(&a->music);
    if (getenv("KILIX_HANGMAN_MUTE")) return false;
    build_specs();
    if (!hm_data_root(root, sizeof(root))) return false;
    kilix_game_audio_options_init(&o);
    o.cue_count = HM_CUE_COUNT;
    o.random_seed = 7u;
    o.data.local_root = root;
    o.cues = cue_specs;
    o.cue_spec_count = HM_CUE_COUNT;
    o.mixer.sample_rate = HM_SFX_RATE;
    o.mixer.max_voices = 24;
    o.mixer.output_channels = 2;
    o.start_mixer = true;
    o.require_mixer = true;
    if (!kilix_game_audio_init(&a->audio, &o, error, sizeof(error))) return false;
    a->ready = true;
    pcmmix_set_generator(&a->audio.mixer, generator, &a->music);
    hm_audio_set_volumes(a, settings);
    return true;
}

void hm_audio_shutdown(hm_audio *a)
{
    if (!a->ready) return;
    pcmmix_set_generator(&a->audio.mixer, NULL, NULL);
    kilix_game_audio_shutdown(&a->audio);
    a->ready = false;
}

void hm_audio_set_volumes(hm_audio *a, const hm_settings *s)
{
    float master = (float)s->master / 10.0f;
    if (!a->ready) return;
    kilix_game_audio_set_bus(&a->audio, KILIX_GAME_AUDIO_BUS_MASTER, master);
    kilix_game_audio_set_bus(&a->audio, KILIX_GAME_AUDIO_BUS_SFX, (float)s->sfx / 10.0f);
    kilix_game_audio_set_bus(&a->audio, KILIX_GAME_AUDIO_BUS_UI, (float)s->sfx / 10.0f);
    /* The generator mixes after the buses, so it carries master itself. */
    atomic_store(&a->music.gain_milli, (unsigned)(master * (float)s->music / 10.0f * 0.55f * 1000.0f));
}

hm_music_scene hm_audio_scene_for(const hm_app *app)
{
    const hm_game *g = &app->game;
    const hm_round *r = &g->round;
    if (app->screen == HM_SCREEN_TITLE || app->screen == HM_SCREEN_DEMO) return HM_MUSIC_TITLE;
    if (app->screen != HM_SCREEN_PLAY) return HM_MUSIC_MENU;
    if (r->state != HM_ROUND_PLAYING) return HM_MUSIC_SILENT;
    if (hm_round_balloons_left(r) <= 2u) return HM_MUSIC_TENSE;
    if (g->mode == HM_MODE_CLIMB && g->band >= 2u) return HM_MUSIC_HIGH;
    return HM_MUSIC_PLAY;
}

void hm_audio_frame(hm_audio *a, hm_app *app, double seconds)
{
    hm_cue_event e;
    unsigned played = 0;
    a->clock += seconds;
    while (hm_app_pop_cue(app, &e)) {
        if (!a->ready || e.cue >= HM_CUE_COUNT || played >= 8u) continue;
        if (a->clock - a->last_play[e.cue] < min_gap(e.cue) && a->last_play[e.cue] > 0.0) continue;
        a->last_play[e.cue] = a->clock;
        (void)kilix_game_audio_play_pan(&a->audio, e.cue, is_ui(e.cue) ? KILIX_GAME_AUDIO_BUS_UI
                                                                       : KILIX_GAME_AUDIO_BUS_SFX,
                                        e.gain, e.pitch, e.pan * 0.6f);
        ++played;
    }
    if (!a->ready) return;
    hm_music_request(&a->music, hm_audio_scene_for(app));
    atomic_store(&a->music.duck_milli, app->overlay != HM_OVERLAY_NONE ? 350u : 1000u);
    kilix_game_audio_update(&a->audio, (float)seconds);
}

void hm_audio_asset_check(unsigned *found, unsigned *total)
{
    unsigned i;
    *found = 0;
    *total = HM_CUE_COUNT;
    for (i = 0; i < HM_CUE_COUNT; ++i) {
        char rel[64], path[4096];
        FILE *f;
        snprintf(rel, sizeof(rel), "assets/audio/%s.wav", hm_sfx_name(i));
        if (!hm_data_path(rel, path, sizeof(path))) continue;
        f = fopen(path, "rb");
        if (f) {
            ++*found;
            fclose(f);
        }
    }
}
