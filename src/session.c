#include "hm_session.h"
#include "hm_gpu.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SETTINGS_FILE "settings.kxhs"
#define PROFILE_FILE "profile.kxhp"
#define SETTINGS_MAX 64

kilixstate_result hm_persist_open(kilixstate_store *store, const char *base, const char *filename, size_t max)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = "kilix-hangman";
    options.filename = filename;
    options.base_directory = base;
    options.max_payload = max;
    options.format = KILIXSTATE_FORMAT_CRC32;
    return kilixstate_store_init(store, &options);
}

bool hm_persist_load_settings(kilixstate_store *store, hm_settings *settings)
{
    uint8_t bytes[SETTINGS_MAX];
    size_t size = 0;
    if (kilixstate_load(store, bytes, sizeof(bytes), &size) != KILIXSTATE_OK) return false;
    return hm_settings_decode(bytes, size, settings);
}

bool hm_persist_save_settings(kilixstate_store *store, const hm_settings *settings)
{
    uint8_t bytes[SETTINGS_MAX];
    size_t size = 0;
    return hm_settings_encode(settings, bytes, sizeof(bytes), &size) &&
           kilixstate_save(store, bytes, size) == KILIXSTATE_OK;
}

bool hm_persist_load_profile(kilixstate_store *store, hm_profile *profile)
{
    uint8_t bytes[HM_PROFILE_MAX_BYTES];
    size_t size = 0;
    if (kilixstate_load(store, bytes, sizeof(bytes), &size) != KILIXSTATE_OK) return false;
    return hm_profile_decode(bytes, size, profile);
}

bool hm_persist_save_profile(kilixstate_store *store, const hm_profile *profile)
{
    uint8_t bytes[HM_PROFILE_MAX_BYTES];
    size_t size = 0;
    return hm_profile_encode(profile, bytes, sizeof(bytes), &size) &&
           kilixstate_save(store, bytes, size) == KILIXSTATE_OK;
}

static bool save_settings_cb(void *user, const hm_settings *settings)
{
    hm_session *s = user;
    if (s->audio_ready) hm_audio_set_volumes(&s->audio, settings);
    return s->settings_ready && hm_persist_save_settings(&s->settings_store, settings);
}

static bool save_profile_cb(void *user, const hm_profile *profile)
{
    hm_session *s = user;
    return s->profile_ready && hm_persist_save_profile(&s->profile_store, profile);
}

void hm_local_date(long *day, int *seconds_into_day)
{
    time_t now = time(NULL);
    struct tm tm;
    if (!localtime_r(&now, &tm)) {
        *day = 0;
        *seconds_into_day = 0;
        return;
    }
    *day = hm_day_number(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    *seconds_into_day = tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec;
}

bool hm_session_open(hm_session *s, const hm_launch *launch)
{
    hm_settings settings;
    hm_profile profile;
    hm_app_storage storage;
    long day;
    int secs;
    uint32_t seed = (uint32_t)time(NULL) ^ ((uint32_t)getpid() * 2654435761u) ^ 0x9e3779b9u;
    memset(s, 0, sizeof(*s));
    hm_settings_default(&settings);
    hm_profile_default(&profile);
    s->settings_ready = hm_persist_open(&s->settings_store, NULL, SETTINGS_FILE, SETTINGS_MAX) == KILIXSTATE_OK;
    s->profile_ready = hm_persist_open(&s->profile_store, NULL, PROFILE_FILE, HM_PROFILE_MAX_BYTES) == KILIXSTATE_OK;
    if (s->settings_ready) (void)hm_persist_load_settings(&s->settings_store, &settings);
    if (s->profile_ready) (void)hm_persist_load_profile(&s->profile_store, &profile);
    storage.user = s;
    storage.save_settings = save_settings_cb;
    storage.save_profile = save_profile_cb;
    /* a renderer forced on the command line applies to this run only (hm_run) */
    (void)launch;
    hm_app_init(&s->app, &settings, &profile, &storage, seed);
    hm_local_date(&day, &secs);
    hm_app_set_date(&s->app, day, secs);
    s->last_clock = time(NULL);
    s->audio_ready = hm_audio_init(&s->audio, &s->app.settings);
    return true;
}

void hm_session_load_art(hm_session *s)
{
    if (s->art_loaded) return;
    (void)hm_art_load(&s->art);
    hm_renderer_init(&s->renderer, &s->art);
    s->art_loaded = true;
}

void hm_session_close(hm_session *s)
{
    if (s->settings_ready) {
        (void)hm_persist_save_settings(&s->settings_store, &s->app.settings);
        kilixstate_store_close(&s->settings_store);
    }
    if (s->profile_ready) {
        (void)hm_persist_save_profile(&s->profile_store, &s->app.profile);
        kilixstate_store_close(&s->profile_store);
    }
    if (s->audio_ready) hm_audio_shutdown(&s->audio);
    sr_canvas_free(&s->canvas);
    if (s->art_loaded) {
        hm_renderer_free(&s->renderer);
        hm_art_free(&s->art);
    }
}

bool hm_session_resize(hm_session *s, int width, int height)
{
    if (width < 64) width = 64;
    if (height < 64) height = 64;
    if (s->canvas.px && s->canvas.w == width && s->canvas.h == height) return true;
    sr_canvas_free(&s->canvas);
    return sr_canvas_init(&s->canvas, width, height);
}

void hm_session_render(hm_session *s)
{
    hm_session_load_art(s);
    if (s->canvas.px) hm_render_frame(&s->renderer, &s->app, &s->canvas);
}

void hm_session_frame(hm_session *s, double seconds)
{
    time_t now = time(NULL);
    if (now != s->last_clock) {
        long day;
        int secs;
        s->last_clock = now;
        hm_local_date(&day, &secs);
        hm_app_set_date(&s->app, day, secs);
    }
    if (s->audio_ready) {
        hm_audio_frame(&s->audio, &s->app, seconds);
    } else {
        hm_cue_event e;
        while (hm_app_pop_cue(&s->app, &e)) {
        }
    }
}

int hm_run(const hm_launch *launch)
{
    static hm_session session;
    unsigned renderer;
    bool strict = launch && launch->renderer_forced; /* a saved preference falls back instead */
    int rc = 2;
    if (!hm_session_open(&session, launch)) return 1;
    renderer = launch && launch->renderer_forced ? launch->renderer : session.app.settings.renderer;
    if (renderer == HM_RENDERER_AUTO || renderer == HM_RENDERER_GL) {
        rc = hm_gpu_run(&session);
        if (rc == 2 && renderer == HM_RENDERER_GL && strict) {
            fputs("kilix-hangman: the GPU window is unavailable here (needs a Wayland session with EGL"
                  " and GLES2); try --renderer=scalar or --text\n", stderr);
            hm_session_close(&session);
            return 1;
        }
    }
    if (rc == 2 && renderer != HM_RENDERER_TEXT) {
        rc = hm_terminal_run(&session);
        if (rc == 2 && renderer == HM_RENDERER_SCALAR && strict) {
            fputs("kilix-hangman: this terminal did not accept Kitty graphics; try --text\n", stderr);
            hm_session_close(&session);
            return 1;
        }
    }
    if (rc == 2) rc = hm_text_run(&session);
    if (rc == 2) rc = 1;
    hm_session_close(&session);
    return rc;
}
