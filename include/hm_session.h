#ifndef HM_SESSION_H
#define HM_SESSION_H

/* Everything a front end needs: app, artwork, renderer, saved settings and
 * profile, and audio. Shared by the Kitty terminal, the text terminal and
 * the GPU window. */

#include "hm_app.h"
#include "hm_audio.h"
#include "hm_render.h"
#include "kilix_state.h"

typedef struct hm_launch {
    unsigned renderer;      /* hm_renderer_choice */
    bool renderer_forced;   /* chosen on the command line */
} hm_launch;

typedef struct hm_session {
    hm_app app;
    hm_art art;
    bool art_loaded;
    hm_renderer renderer;
    sr_canvas canvas;
    kilixstate_store settings_store, profile_store;
    bool settings_ready, profile_ready;
    hm_audio audio;
    bool audio_ready;
    time_t last_clock;
} hm_session;

bool hm_session_open(hm_session *session, const hm_launch *launch);
void hm_session_close(hm_session *session);
/* Loads artwork on first use (the text edition never needs it). */
void hm_session_load_art(hm_session *session);
/* Resizes the frame canvas; false on allocation failure. */
bool hm_session_resize(hm_session *session, int width, int height);
/* Renders the current app state into session->canvas. */
void hm_session_render(hm_session *session);
/* Feeds sound cues and music state to the mixer and refreshes the calendar
 * (call once per frame). */
void hm_session_frame(hm_session *session, double seconds);

/* Local calendar day for the daily word. */
void hm_local_date(long *day, int *seconds_into_day);

/* Settings and profile storage, usable on their own (tests). */
kilixstate_result hm_persist_open(kilixstate_store *store, const char *base, const char *filename, size_t max);
bool hm_persist_load_settings(kilixstate_store *store, hm_settings *settings);
bool hm_persist_save_settings(kilixstate_store *store, const hm_settings *settings);
bool hm_persist_load_profile(kilixstate_store *store, hm_profile *profile);
bool hm_persist_save_profile(kilixstate_store *store, const hm_profile *profile);

int hm_run(const hm_launch *launch);
/* Front ends. Return 2 when unavailable here (caller falls back). */
int hm_terminal_run(hm_session *session);
int hm_text_run(hm_session *session);

#endif
