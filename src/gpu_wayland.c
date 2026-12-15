/* Native window: Wayland + EGL + GLES2. The game draws its frame in
 * software exactly as in the terminal; this backend presents it as a
 * texture on a vsynced surface and feeds keyboard (xkbcommon) and pointer
 * input through the shared router. Returns 2 whenever a window cannot be
 * opened so the caller falls back to Kitty graphics. */
#define _POSIX_C_SOURCE 200809L
#include "hm_gpu.h"
#include "hm_input.h"
#include "hm_session.h"

#include "xdg-shell-client-protocol.h"
#include "kilix_game_wayland.h"

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include <xkbcommon/xkbcommon.h>

typedef struct gpu {
    hm_session *session;
    hm_input_router router;
    struct wl_display *display;
    struct wl_registry *registry;
    kilix_game_outputs outputs;
    struct wl_compositor *compositor;
    struct xdg_wm_base *wm_base;
    struct wl_seat *seat;
    struct wl_keyboard *keyboard;
    struct wl_pointer *pointer;
    struct wl_surface *surface;
    struct xdg_surface *xdg_surface;
    struct xdg_toplevel *toplevel;
    struct wl_egl_window *egl_window;
    struct xkb_context *xkb;
    struct xkb_keymap *keymap;
    struct xkb_state *xkb_state;
    EGLDisplay egl_display;
    EGLContext egl_context;
    EGLSurface egl_surface;
    GLuint program, texture, vbo;
    GLint attr_pos, attr_uv, uni_tex;
    int width, height;          /* window size, pixels */
    int pending_w, pending_h;
    bool configured, running;
    uint8_t *rgba;
    size_t rgba_size;
    int tex_w, tex_h;
    double px, py;              /* pointer, surface coordinates */
    bool ctrl;
    uint32_t held_code, held_text;  /* client-side key repeat */
    double held_next;
    int repeat_rate, repeat_delay;
} gpu;

bool hm_gpu_built(void)
{
    return true;
}

/* ---- xdg shell ------------------------------------------------------------ */

static void wm_ping(void *data, struct xdg_wm_base *base, uint32_t serial)
{
    (void)data;
    xdg_wm_base_pong(base, serial);
}
static const struct xdg_wm_base_listener wm_listener = {wm_ping};

static void xs_configure(void *data, struct xdg_surface *s, uint32_t serial)
{
    gpu *g = data;
    xdg_surface_ack_configure(s, serial);
    g->configured = true;
}
static const struct xdg_surface_listener xs_listener = {xs_configure};

static void tl_configure(void *data, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *states)
{
    gpu *g = data;
    (void)t;
    (void)states;
    if (w > 0 && h > 0) {
        g->pending_w = w;
        g->pending_h = h;
    }
}
static void tl_close(void *data, struct xdg_toplevel *t)
{
    gpu *g = data;
    (void)t;
    g->running = false;
}
static void tl_bounds(void *data, struct xdg_toplevel *t, int32_t w, int32_t h)
{
    gpu *g = data;
    (void)t;
    g->outputs.bound_width = w;
    g->outputs.bound_height = h;
}
static void tl_caps(void *data, struct xdg_toplevel *t, struct wl_array *caps)
{
    (void)data;
    (void)t;
    (void)caps;
}
static const struct xdg_toplevel_listener tl_listener = {tl_configure, tl_close, tl_bounds, tl_caps};

/* ---- keyboard ------------------------------------------------------------- */

static uint32_t translate_keysym(xkb_keysym_t sym)
{
    switch (sym) {
    case XKB_KEY_Left: return KITTYKB_KEY_LEFT;
    case XKB_KEY_Right: return KITTYKB_KEY_RIGHT;
    case XKB_KEY_Up: return KITTYKB_KEY_UP;
    case XKB_KEY_Down: return KITTYKB_KEY_DOWN;
    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter: return KITTYKB_KEY_ENTER;
    case XKB_KEY_Escape: return KITTYKB_KEY_ESCAPE;
    case XKB_KEY_BackSpace: return KITTYKB_KEY_BACKSPACE;
    case XKB_KEY_Tab: return KITTYKB_KEY_TAB;
    case XKB_KEY_F1: return KITTYKB_KEY_F1;
    default: break;
    }
    if (sym >= XKB_KEY_A && sym <= XKB_KEY_Z) return (uint32_t)(sym - XKB_KEY_A + 'a');
    if (sym >= 0x20u && sym < 0x7fu) return (uint32_t)sym;
    return 0;
}

static void kb_keymap(void *data, struct wl_keyboard *k, uint32_t format, int32_t fd, uint32_t size)
{
    gpu *g = data;
    char *map;
    (void)k;
    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        close(fd);
        return;
    }
    map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED) return;
    if (g->xkb_state) xkb_state_unref(g->xkb_state);
    if (g->keymap) xkb_keymap_unref(g->keymap);
    g->keymap = xkb_keymap_new_from_string(g->xkb, map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    munmap(map, size);
    g->xkb_state = g->keymap ? xkb_state_new(g->keymap) : NULL;
}

static void kb_enter(void *data, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s, struct wl_array *keys)
{
    (void)data;
    (void)k;
    (void)serial;
    (void)s;
    (void)keys;
}

static void kb_leave(void *data, struct wl_keyboard *k, uint32_t serial, struct wl_surface *s)
{
    gpu *g = data;
    (void)k;
    (void)serial;
    (void)s;
    g->held_code = 0;
    if (g->session->app.screen == HM_SCREEN_PLAY && g->session->app.overlay == HM_OVERLAY_NONE)
        hm_app_open_overlay(&g->session->app, HM_OVERLAY_PAUSE);
}

static double now_seconds(void);

static void kb_key(void *data, struct wl_keyboard *k, uint32_t serial, uint32_t time, uint32_t key, uint32_t state)
{
    gpu *g = data;
    xkb_keysym_t sym;
    uint32_t code, text;
    (void)k;
    (void)serial;
    (void)time;
    if (!g->xkb_state) return;
    sym = xkb_state_key_get_one_sym(g->xkb_state, key + 8u);
    code = translate_keysym(sym);
    text = xkb_state_key_get_utf32(g->xkb_state, key + 8u);
    if (!code) return;
    if (state != WL_KEYBOARD_KEY_STATE_PRESSED) {
        if (g->held_code == code) g->held_code = 0;
        return;
    }
    hm_input_key(&g->router, &g->session->app, code, g->ctrl ? 0u : text, g->ctrl ? KITTYKB_MOD_CTRL : 0u);
    /* Arrows and Backspace repeat while held; letters never do (a held
     * letter would only repeat a guess). */
    if (g->repeat_rate > 0 && (code == KITTYKB_KEY_LEFT || code == KITTYKB_KEY_RIGHT || code == KITTYKB_KEY_UP ||
                               code == KITTYKB_KEY_DOWN || code == KITTYKB_KEY_BACKSPACE)) {
        g->held_code = code;
        g->held_text = 0;
        g->held_next = now_seconds() + (double)g->repeat_delay / 1000.0;
    } else {
        g->held_code = 0;
    }
}

static void kb_modifiers(void *data, struct wl_keyboard *k, uint32_t serial, uint32_t dep, uint32_t lat,
                         uint32_t lock, uint32_t group)
{
    gpu *g = data;
    (void)k;
    (void)serial;
    if (g->xkb_state) {
        xkb_state_update_mask(g->xkb_state, dep, lat, lock, 0, 0, group);
        g->ctrl = xkb_state_mod_name_is_active(g->xkb_state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0;
    }
}

static void kb_repeat(void *data, struct wl_keyboard *k, int32_t rate, int32_t delay)
{
    gpu *g = data;
    (void)k;
    g->repeat_rate = rate;
    g->repeat_delay = delay;
}

static const struct wl_keyboard_listener kb_listener = {kb_keymap, kb_enter, kb_leave, kb_key, kb_modifiers,
                                                        kb_repeat};

/* ---- pointer -------------------------------------------------------------- */

static void pt_enter(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *f, wl_fixed_t x, wl_fixed_t y)
{
    gpu *g = d;
    (void)p; (void)s; (void)f;
    g->px = wl_fixed_to_double(x);
    g->py = wl_fixed_to_double(y);
}
static void pt_leave(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *f)
{
    (void)d; (void)p; (void)s; (void)f;
}
static void pt_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y)
{
    gpu *g = d;
    (void)p; (void)t;
    g->px = wl_fixed_to_double(x);
    g->py = wl_fixed_to_double(y);
    hm_app_hover(&g->session->app, (int)g->px, (int)g->py);
}
static void pt_button(void *data, struct wl_pointer *p, uint32_t serial, uint32_t time, uint32_t button,
                      uint32_t state)
{
    gpu *g = data;
    unsigned b = button == BTN_LEFT ? 1u : button == BTN_MIDDLE ? 2u : button == BTN_RIGHT ? 3u : 0u;
    (void)p;
    (void)serial;
    (void)time;
    if (b && state == WL_POINTER_BUTTON_STATE_PRESSED)
        hm_input_click(&g->router, &g->session->app, b, (int)g->px, (int)g->py);
}
static void pt_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v)
{
    gpu *g = d;
    double amount = wl_fixed_to_double(v);
    (void)p; (void)t;
    if (a == WL_POINTER_AXIS_VERTICAL_SCROLL && (amount > 4.0 || amount < -4.0))
        hm_app_action(&g->session->app, amount < 0.0 ? HM_ACT_UP : HM_ACT_DOWN);
}
static void pt_frame(void *d, struct wl_pointer *p)
{
    (void)d; (void)p;
}
static void pt_axis_source(void *d, struct wl_pointer *p, uint32_t s)
{
    (void)d; (void)p; (void)s;
}
static void pt_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a)
{
    (void)d; (void)p; (void)t; (void)a;
}
static void pt_axis_discrete(void *d, struct wl_pointer *p, uint32_t a, int32_t v)
{
    (void)d; (void)p; (void)a; (void)v;
}
static const struct wl_pointer_listener pt_listener = {pt_enter, pt_leave, pt_motion, pt_button, pt_axis,
                                                       pt_frame, pt_axis_source, pt_axis_stop, pt_axis_discrete,
                                                       NULL, NULL};

/* ---- seat and registry ---------------------------------------------------- */

static void seat_caps(void *data, struct wl_seat *seat, uint32_t caps)
{
    gpu *g = data;
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !g->keyboard) {
        g->keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(g->keyboard, &kb_listener, g);
    }
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !g->pointer) {
        g->pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(g->pointer, &pt_listener, g);
    }
}
static void seat_name(void *data, struct wl_seat *seat, const char *name)
{
    (void)data;
    (void)seat;
    (void)name;
}
static const struct wl_seat_listener seat_listener = {seat_caps, seat_name};

static void reg_global(void *data, struct wl_registry *r, uint32_t name, const char *iface, uint32_t version)
{
    gpu *g = data;
    if (strcmp(iface, wl_compositor_interface.name) == 0) {
        g->compositor = wl_registry_bind(r, name, &wl_compositor_interface, version < 4u ? version : 4u);
    } else if (strcmp(iface, xdg_wm_base_interface.name) == 0) {
        uint32_t supported = (uint32_t)xdg_wm_base_interface.version;
        g->wm_base = wl_registry_bind(r, name, &xdg_wm_base_interface,
                                      version < supported ? version : supported);
        xdg_wm_base_add_listener(g->wm_base, &wm_listener, g);
    } else if (strcmp(iface, wl_output_interface.name) == 0) {
        kilix_game_output_bind(&g->outputs, r, name, version);
    } else if (strcmp(iface, wl_seat_interface.name) == 0 && !g->seat) {
        g->seat = wl_registry_bind(r, name, &wl_seat_interface, version < 5u ? version : 5u);
        wl_seat_add_listener(g->seat, &seat_listener, g);
    }
}
static void reg_remove(void *data, struct wl_registry *r, uint32_t name)
{
    gpu *g = data;
    (void)r;
    kilix_game_output_remove(&g->outputs, name);
}
static const struct wl_registry_listener reg_listener = {reg_global, reg_remove};

/* ---- GL ------------------------------------------------------------------- */

static GLuint compile(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static bool gl_setup(gpu *g)
{
    static const char *vs = "attribute vec2 pos; attribute vec2 uv; varying vec2 v_uv;\n"
                            "void main() { v_uv = uv; gl_Position = vec4(pos, 0.0, 1.0); }\n";
    static const char *fs = "precision mediump float; varying vec2 v_uv; uniform sampler2D tex;\n"
                            "void main() { gl_FragColor = vec4(texture2D(tex, v_uv).rgb, 1.0); }\n";
    static const GLfloat quad[] = {-1, -1, 0, 1, 1, -1, 1, 1, -1, 1, 0, 0, 1, 1, 1, 0};
    GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    GLint ok = 0;
    if (!v || !f) return false;
    g->program = glCreateProgram();
    glAttachShader(g->program, v);
    glAttachShader(g->program, f);
    glLinkProgram(g->program);
    glDeleteShader(v);
    glDeleteShader(f);
    glGetProgramiv(g->program, GL_LINK_STATUS, &ok);
    if (!ok) return false;
    g->attr_pos = glGetAttribLocation(g->program, "pos");
    g->attr_uv = glGetAttribLocation(g->program, "uv");
    g->uni_tex = glGetUniformLocation(g->program, "tex");
    glGenBuffers(1, &g->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glGenTextures(1, &g->texture);
    glBindTexture(GL_TEXTURE_2D, g->texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    return true;
}

static bool present(gpu *g)
{
    const sr_canvas *c = &g->session->canvas;
    size_t need = (size_t)c->w * (size_t)c->h * 4u;
    if (need > g->rgba_size) {
        uint8_t *p = realloc(g->rgba, need);
        if (!p) return false;
        g->rgba = p;
        g->rgba_size = need;
    }
    if (!sr_pack_rgba(c, g->rgba, need)) return false;
    glViewport(0, 0, g->width, g->height);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(g->program);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g->texture);
    if (g->tex_w != c->w || g->tex_h != c->h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, c->w, c->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, g->rgba);
        g->tex_w = c->w;
        g->tex_h = c->h;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, c->w, c->h, GL_RGBA, GL_UNSIGNED_BYTE, g->rgba);
    }
    glUniform1i(g->uni_tex, 0);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
    glEnableVertexAttribArray((GLuint)g->attr_pos);
    glEnableVertexAttribArray((GLuint)g->attr_uv);
    glVertexAttribPointer((GLuint)g->attr_pos, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), (void *)0);
    glVertexAttribPointer((GLuint)g->attr_uv, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat),
                          (void *)(2 * sizeof(GLfloat)));
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    return eglSwapBuffers(g->egl_display, g->egl_surface) == EGL_TRUE;
}

/* ---- lifecycle ------------------------------------------------------------ */

static void teardown(gpu *g)
{
    if (g->egl_display != EGL_NO_DISPLAY) {
        eglMakeCurrent(g->egl_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g->egl_surface != EGL_NO_SURFACE) eglDestroySurface(g->egl_display, g->egl_surface);
        if (g->egl_context != EGL_NO_CONTEXT) eglDestroyContext(g->egl_display, g->egl_context);
        eglTerminate(g->egl_display);
    }
    if (g->egl_window) wl_egl_window_destroy(g->egl_window);
    if (g->toplevel) xdg_toplevel_destroy(g->toplevel);
    if (g->xdg_surface) xdg_surface_destroy(g->xdg_surface);
    if (g->surface) wl_surface_destroy(g->surface);
    if (g->keyboard) wl_keyboard_destroy(g->keyboard);
    if (g->pointer) wl_pointer_destroy(g->pointer);
    if (g->seat) wl_seat_destroy(g->seat);
    if (g->wm_base) xdg_wm_base_destroy(g->wm_base);
    if (g->compositor) wl_compositor_destroy(g->compositor);
    kilix_game_outputs_finish(&g->outputs);
    if (g->registry) wl_registry_destroy(g->registry);
    if (g->xkb_state) xkb_state_unref(g->xkb_state);
    if (g->keymap) xkb_keymap_unref(g->keymap);
    if (g->xkb) xkb_context_unref(g->xkb);
    if (g->display) wl_display_disconnect(g->display);
    free(g->rgba);
}

static bool open_window(gpu *g)
{
    static const EGLint config_attrs[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                                          EGL_BLUE_SIZE, 8, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE};
    static const EGLint context_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLConfig config;
    EGLint count = 0;
    if (!getenv("WAYLAND_DISPLAY")) return false;
    g->display = wl_display_connect(NULL);
    if (!g->display) return false;
    g->registry = wl_display_get_registry(g->display);
    wl_registry_add_listener(g->registry, &reg_listener, g);
    if (wl_display_roundtrip(g->display) < 0) return false;
    if (!g->compositor || !g->wm_base) return false;
    g->xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    g->surface = wl_compositor_create_surface(g->compositor);
    g->xdg_surface = xdg_wm_base_get_xdg_surface(g->wm_base, g->surface);
    xdg_surface_add_listener(g->xdg_surface, &xs_listener, g);
    g->toplevel = xdg_surface_get_toplevel(g->xdg_surface);
    xdg_toplevel_add_listener(g->toplevel, &tl_listener, g);
    xdg_toplevel_set_title(g->toplevel, "Kilix Hangman");
    xdg_toplevel_set_app_id(g->toplevel, "kilix-hangman");
    xdg_toplevel_set_min_size(g->toplevel, 480, 320);
    wl_surface_commit(g->surface);
    while (!g->configured && wl_display_dispatch(g->display) >= 0) {
    }
    if (!g->configured) return false;
    g->width = g->pending_w > 0 ? g->pending_w : 1600;
    g->height = g->pending_h > 0 ? g->pending_h : 900;
    if (!g->pending_w && !g->pending_h)
        kilix_game_initial_size(&g->outputs, 480, 320, &g->width, &g->height);
    kilix_game_outputs_finish(&g->outputs);
    g->egl_display = eglGetDisplay((EGLNativeDisplayType)g->display);
    if (g->egl_display == EGL_NO_DISPLAY || !eglInitialize(g->egl_display, NULL, NULL)) return false;
    if (!eglBindAPI(EGL_OPENGL_ES_API)) return false;
    if (!eglChooseConfig(g->egl_display, config_attrs, &config, 1, &count) || count < 1) return false;
    g->egl_context = eglCreateContext(g->egl_display, config, EGL_NO_CONTEXT, context_attrs);
    if (g->egl_context == EGL_NO_CONTEXT) return false;
    g->egl_window = wl_egl_window_create(g->surface, g->width, g->height);
    if (!g->egl_window) return false;
    g->egl_surface = eglCreateWindowSurface(g->egl_display, config, (EGLNativeWindowType)g->egl_window, NULL);
    if (g->egl_surface == EGL_NO_SURFACE) return false;
    if (!eglMakeCurrent(g->egl_display, g->egl_surface, g->egl_surface, g->egl_context)) return false;
    eglSwapInterval(g->egl_display, 1);
    return gl_setup(g);
}

static double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void pump(gpu *g)
{
    struct pollfd pfd;
    while (wl_display_prepare_read(g->display) != 0) wl_display_dispatch_pending(g->display);
    wl_display_flush(g->display);
    pfd.fd = wl_display_get_fd(g->display);
    pfd.events = POLLIN;
    pfd.revents = 0;
    if (poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN)) wl_display_read_events(g->display);
    else wl_display_cancel_read(g->display);
    wl_display_dispatch_pending(g->display);
}

int hm_gpu_run(hm_session *session)
{
    static gpu g;
    double last, acc = 0.0, clock = 0.0;
    memset(&g, 0, sizeof(g));
    g.session = session;
    g.egl_display = EGL_NO_DISPLAY;
    g.egl_context = EGL_NO_CONTEXT;
    g.egl_surface = EGL_NO_SURFACE;
    hm_input_router_init(&g.router, true);
    if (!open_window(&g)) {
        hm_input_router_close(&g.router);
        teardown(&g);
        return 2;
    }
    g.running = true;
    last = now_seconds();
    while (g.running && !hm_app_should_quit(&session->app)) {
        double t = now_seconds(), frame = t - last;
        unsigned steps = 0;
        last = t;
        if (frame > 0.25) frame = 0.25;
        pump(&g);
        if (g.pending_w > 0 && (g.pending_w != g.width || g.pending_h != g.height)) {
            g.width = g.pending_w;
            g.height = g.pending_h;
            wl_egl_window_resize(g.egl_window, g.width, g.height, 0, 0);
        }
        if (g.held_code && t >= g.held_next && g.repeat_rate > 0) {
            hm_input_key(&g.router, &session->app, g.held_code, 0, 0);
            g.held_next = t + 1.0 / g.repeat_rate;
        }
        acc += frame;
        while (acc >= HM_TICK_DT && steps < 24u) {
            clock += HM_TICK_DT;
            hm_input_step(&g.router, &session->app, HM_TICK_DT, (int64_t)(clock * 1000.0));
            hm_app_tick(&session->app);
            acc -= HM_TICK_DT;
            ++steps;
        }
        if (steps == 24u) acc = 0.0;
        if (!hm_session_resize(session, g.width, g.height)) break;
        hm_session_load_art(session);
        hm_session_render(session);
        hm_session_frame(session, frame);
        if (!present(&g)) break;
    }
    hm_input_router_close(&g.router);
    teardown(&g);
    return 0;
}
