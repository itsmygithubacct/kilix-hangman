/* Text edition front end: raw-mode ANSI terminal with truecolor or
 * 256-colour output, kitty/legacy keyboard parsing, SGR mouse, gamepads,
 * graceful resize and a clean restore on every exit path. */
#include "hm_input.h"
#include "hm_session.h"
#include "hm_tui.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop;
static volatile sig_atomic_t g_resized;
static kittyin_terminal *g_term;

static void on_signal(int sig)
{
    if (sig == SIGWINCH) {
        g_resized = 1;
        return;
    }
    g_stop = 1;
}

/* The input side leaves the tty non-blocking, so a big frame (a full
 * redraw after a resize) can fill the pty: wait for room instead of
 * dropping the rest. Returns false if the frame could not be written. */
static bool write_all(const char *p, size_t n)
{
    int stalls = 0;
    while (n > 0) {
        ssize_t w = write(STDOUT_FILENO, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            if ((errno == EAGAIN || errno == EWOULDBLOCK) && stalls < 50) {
                struct pollfd pfd = {STDOUT_FILENO, POLLOUT, 0};
                ++stalls;
                (void)poll(&pfd, 1, 100);
                continue;
            }
            return false;
        }
        stalls = 0;
        p += w;
        n -= (size_t)w;
    }
    return true;
}

static void puts_out(const char *s)
{
    (void)write_all(s, strlen(s));
}

static void term_size(int *cols, int *rows)
{
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        *cols = ws.ws_col;
        *rows = ws.ws_row;
    } else {
        *cols = 80;
        *rows = 24;
    }
    if (*cols > 400) *cols = 400;
    if (*rows > 200) *rows = 200;
}

static double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static hm_color_mode detect_color(void)
{
    const char *c = getenv("COLORTERM"), *t = getenv("TERM");
    if (c && (strstr(c, "truecolor") || strstr(c, "24bit"))) return HM_COLOR_TRUE;
    if (t && (strstr(t, "kitty") || strstr(t, "ghostty") || strstr(t, "wezterm") || strstr(t, "direct")))
        return HM_COLOR_TRUE;
    return HM_COLOR_256;
}

int hm_text_run(hm_session *session)
{
    static kittyin_terminal term;
    kittyin_terminal_options options;
    hm_input_router router;
    hm_cells screen[2];
    hm_app *app = &session->app;
    hm_color_mode color = detect_color();
    struct sigaction sa;
    char *buf;
    size_t cap;
    int cur = 0, cols, rows;
    bool have_prev = false;
    double last, acc = 0.0, start;
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fputs("kilix-hangman: needs an interactive terminal. Try --render-test for a screenshot\n"
              "or --selftest for a headless check.\n", stderr);
        return 1;
    }
    memset(screen, 0, sizeof(screen));
    kittyin_terminal_options_init(&options);
    options.mouse_tracking = KITTYIN_MOUSE_TRACKING_MOTION;
    options.pixel_mouse = false;
    options.focus_events = true;
    kittyin_terminal_init(&term);
    if (kittyin_terminal_start(&term, STDIN_FILENO, STDOUT_FILENO, &options) != 0) {
        fputs("kilix-hangman: could not put the terminal into raw mode\n", stderr);
        return 1;
    }
    g_term = &term;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    sigaction(SIGWINCH, &sa, NULL);
    puts_out("\x1b[?1049h\x1b[?25l\x1b[2J");
    hm_input_router_init(&router, true);
    term_size(&cols, &rows);
    cap = (size_t)400 * 200 * 64 + 4096;
    buf = malloc(cap);
    if (!buf || !hm_cells_init(&screen[0], cols, rows) || !hm_cells_init(&screen[1], cols, rows)) {
        g_stop = 1;
    }
    start = last = now_seconds();
    while (!g_stop && !hm_app_should_quit(app)) {
        struct pollfd pfd = {STDIN_FILENO, POLLIN, 0};
        kittyin_event e;
        double now, frame;
        size_t n;
        int steps = 0;
        if (poll(&pfd, 1, 16) > 0 || kittyin_input_has_pending_escape(&term.input)) {
            if (kittyin_terminal_read(&term) < 0 && errno != EAGAIN && errno != EINTR) break;
        }
        while (kittyin_input_next(&term.input, &e)) {
            if (e.kind == KITTYIN_EVENT_KEY) {
                const kittykb_event *k = &e.data.key;
                if (k->action == KITTYKB_ACTION_RELEASE) continue;
                if (k->key == 3u || ((k->modifiers & KITTYKB_MOD_CTRL) &&
                                     (k->key == 'c' || k->key == 'C'))) {
                    hm_app_action(app, HM_ACT_QUIT);
                    continue;
                }
                hm_input_key(&router, app, k->key, k->text_length ? k->text[0] : 0u, k->modifiers);
            } else if (e.kind == KITTYIN_EVENT_MOUSE) {
                const kittyin_mouse_event *m = &e.data.mouse;
                if (m->action == KITTYIN_MOUSE_PRESS) hm_input_click(&router, app, m->button, m->x, m->y);
                else if (m->action == KITTYIN_MOUSE_MOVE) hm_app_hover(app, m->x, m->y);
                else if (m->action == KITTYIN_MOUSE_WHEEL && m->wheel_y)
                    hm_app_action(app, m->wheel_y < 0 ? HM_ACT_UP : HM_ACT_DOWN);
            } else if (e.kind == KITTYIN_EVENT_FOCUS && !e.data.focus.focused) {
                if (app->screen == HM_SCREEN_PLAY && app->overlay == HM_OVERLAY_NONE)
                    hm_app_open_overlay(app, HM_OVERLAY_PAUSE);
            }
        }
        now = now_seconds();
        frame = now - last;
        last = now;
        if (frame > 0.25) frame = 0.25;
        acc += frame;
        while (acc >= HM_TICK_DT && steps < 16) {
            hm_input_step(&router, app, HM_TICK_DT, (int64_t)((now - start) * 1000.0));
            hm_app_tick(app);
            acc -= HM_TICK_DT;
            ++steps;
        }
        hm_session_frame(session, frame);
        if (g_resized) {
            int c, r;
            g_resized = 0;
            term_size(&c, &r);
            if (c != cols || r != rows) {
                cols = c;
                rows = r;
                hm_cells_free(&screen[0]);
                hm_cells_free(&screen[1]);
                if (!hm_cells_init(&screen[0], cols, rows) || !hm_cells_init(&screen[1], cols, rows)) break;
                have_prev = false;
            }
        }
        hm_tui_render(app, &screen[cur]);
        n = hm_cells_diff(have_prev ? &screen[cur ^ 1] : NULL, &screen[cur], color, buf, cap);
        /* anything short of the whole frame means a full redraw next time */
        have_prev = n != 0 && write_all(buf, n);
        cur ^= 1;
    }
    puts_out("\x1b[0m\x1b[2J\x1b[?25h\x1b[?1049l");
    hm_input_router_close(&router);
    kittyin_terminal_stop(&term);
    g_term = NULL;
    hm_cells_free(&screen[0]);
    hm_cells_free(&screen[1]);
    free(buf);
    signal(SIGWINCH, SIG_DFL);
    return 0;
}
