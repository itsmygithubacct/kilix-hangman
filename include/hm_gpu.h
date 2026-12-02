#ifndef HM_GPU_H
#define HM_GPU_H

#include <stdbool.h>

struct hm_session;

/* Whether this build has the native Wayland/EGL/GLES window. */
bool hm_gpu_built(void);
/* Runs the session in a GPU window. Returns 2 when no window can be opened
 * (no Wayland session, no EGL); the caller then falls back. */
int hm_gpu_run(struct hm_session *session);

#endif
