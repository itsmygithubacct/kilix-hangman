#include "hm_audio.h"
#include "hm_paths.h"
#include "hm_render.h"
#include "hm_scenes.h"
#include "hm_selftest.h"
#include "hm_session.h"
#include "hm_words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *out)
{
    fputs("usage: kilix-hangman [--renderer=auto|gl|scalar|text] [--text]\n"
          "       kilix-hangman --help | --version\n"
          "       kilix-hangman --selftest [WORDS [SEED]]\n"
          "       kilix-hangman --render-test OUTPUT SCENE [--size=WxH] [--edition=graphics|text]\n"
          "       kilix-hangman --list-scenes | --asset-check | --daily\n"
          "\n"
          "Kilix Hangman: a friendly balloon word game for the terminal.\n"
          "\n"
          "  No flag uses the saved renderer. Flags override it for this session.\n"
          "  --renderer=auto    GPU window when a Wayland session allows it, then Kitty\n"
          "                     graphics in this terminal, then the text edition\n"
          "  --renderer=gl      require the native Wayland/EGL/GLES window\n"
          "  --renderer=scalar  draw in the terminal with the Kitty graphics protocol\n"
          "  --renderer=text, --text\n"
          "                     the text edition: colour character cells, any terminal\n"
          "  --selftest         play WORDS robot words per difficulty (default 200), Sky\n"
          "                     Climb runs and an attract simulation; check the rules,\n"
          "                     balance and replay determinism\n"
          "  --render-test      render SCENE to OUTPUT without a terminal: .png or .ppm\n"
          "                     (either edition), .txt or .ans (text edition)\n"
          "  --list-scenes      list the render-test scenes\n"
          "  --asset-check      verify artwork and audio load from the data directory\n"
          "  --daily            print today's daily word number and date\n"
          "\n"
          "Controls: type letters to guess, or move with the arrows and press Enter.\n"
          "1 reveals a letter and 2 sweeps away wrong ones (one yarn ball each).\n"
          "Esc pauses, ? or F1 shows help, Ctrl+Q quits. Mouse and gamepads work too.\n"
          "\n"
          "Environment: KILIX_HANGMAN_DATA_DIR overrides where artwork and audio load\n"
          "from; KILIX_HANGMAN_MUTE=1 disables sound. Settings, statistics and high\n"
          "scores live in $XDG_DATA_HOME/kilix-hangman.\n",
          out);
}

static bool parse_size(const char *s, int *w, int *h)
{
    char *end;
    long a = strtol(s, &end, 10), b;
    if (*end != 'x' && *end != 'X') return false;
    b = strtol(end + 1, &end, 10);
    if (*end || a < 20 || b < 10 || a > 8192 || b > 8192) return false;
    *w = (int)a;
    *h = (int)b;
    return true;
}

static int selftest(int argc, char **argv)
{
    hm_selftest_report r;
    unsigned words = 200, d;
    uint32_t seed = 1;
    bool ok;
    if (argc > 2) words = (unsigned)strtoul(argv[2], NULL, 10);
    if (argc > 3) seed = (uint32_t)strtoul(argv[3], NULL, 10);
    if (words == 0 || words > 100000) {
        fputs("kilix-hangman: --selftest WORDS must be 1..100000\n", stderr);
        return 2;
    }
    ok = hm_selftest_run(words, seed, &r, stderr);
    printf("selftest: %u words per difficulty and solver from seed %u: %s\n", words, seed, ok ? "PASS" : "FAIL");
    printf("  word list: %u words in %u packs, %u daily words\n", hm_word_total(), hm_category_count(),
           hm_daily_pool_size());
    for (d = 0; d < HM_DIFF_COUNT; ++d)
        printf("  %-6s (%u balloons): expert wins %5.1f%% (%.2f misses), human-like wins %5.1f%% (%.2f misses)\n",
               hm_difficulty_name((hm_difficulty)d), hm_balloons_for((hm_difficulty)d),
               100.0 * r.expert[d].won / (r.expert[d].played ? r.expert[d].played : 1), r.expert[d].misses_won,
               100.0 * r.human[d].won / (r.human[d].played ? r.human[d].played : 1), r.human[d].misses_won);
    printf("  sky climb (human-like, medium): %u runs, median altitude %.1f (best %u), median score %.0f\n", r.climbs,
           r.climb_altitude_median, r.climb_altitude_max, r.climb_score_median);
    printf("  attract: %u ticks, %u demo words\n", r.app_ticks, r.app_demo_words);
    printf("  invariants: %u failures; replay determinism: %s\n", r.failures, r.deterministic ? "identical" : "DIVERGED");
    return ok ? 0 : 1;
}

static int asset_check(void)
{
    hm_art art;
    unsigned audio_found = 0, audio_total = 0;
    bool ok;
    char root[1024];
    if (!hm_data_root(root, sizeof(root))) {
        fputs("kilix-hangman: no data directory found (set KILIX_HANGMAN_DATA_DIR)\n", stderr);
        return 1;
    }
    (void)hm_art_load(&art);
    hm_audio_asset_check(&audio_found, &audio_total);
    ok = art.missing == 0 && audio_found == audio_total;
    printf("data root: %s\nartwork: %u loaded, %u missing\naudio: %u of %u cues\n%s\n", root, art.loaded,
           art.missing, audio_found, audio_total, ok ? "assets ok" : "assets INCOMPLETE");
    hm_art_free(&art);
    return ok ? 0 : 1;
}

static int daily(void)
{
    long day;
    int secs, y, m, d;
    hm_words_init();
    hm_local_date(&day, &secs);
    hm_day_date(day, &y, &m, &d);
    printf("daily word #%ld for %04d-%02d-%02d (%u words in the rotation)\n", day + 1, y, m, d, hm_daily_pool_size());
    return 0;
}

int main(int argc, char **argv)
{
    hm_launch launch;
    int i;
    memset(&launch, 0, sizeof(launch));
    launch.renderer = HM_RENDERER_AUTO;
    hm_words_init();

    if (argc >= 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        usage(stdout);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--version") == 0) {
        printf("kilix-hangman %s\n", HM_VERSION);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "--selftest") == 0) return selftest(argc, argv);
    if (argc == 2 && strcmp(argv[1], "--list-scenes") == 0) {
        unsigned k;
        for (k = 0; k < hm_scene_count(); ++k) printf("%-12s %s\n", hm_scene_name(k), hm_scene_description(k));
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--asset-check") == 0) return asset_check();
    if (argc == 2 && strcmp(argv[1], "--daily") == 0) return daily();
    if (argc >= 2 && strcmp(argv[1], "--render-test") == 0) {
        int w = 0, h = 0;
        bool text = false;
        if (argc < 4) {
            usage(stderr);
            return 2;
        }
        for (i = 4; i < argc; ++i) {
            if (strncmp(argv[i], "--size=", 7) == 0 && parse_size(argv[i] + 7, &w, &h)) continue;
            if (strcmp(argv[i], "--edition=text") == 0) text = true;
            else if (strcmp(argv[i], "--edition=graphics") == 0) text = false;
            else {
                fprintf(stderr, "kilix-hangman: bad option '%s'\n", argv[i]);
                return 2;
            }
        }
        return hm_scene_render(argv[3], argv[2], w, h, text, stderr) ? 0 : 1;
    }
    for (i = 1; i < argc; ++i) {
        const char *a = argv[i];
        launch.renderer_forced = true;
        if (strcmp(a, "--renderer=auto") == 0) launch.renderer = HM_RENDERER_AUTO;
        else if (strcmp(a, "--renderer=gl") == 0) launch.renderer = HM_RENDERER_GL;
        else if (strcmp(a, "--renderer=scalar") == 0 || strcmp(a, "--renderer=kitty") == 0)
            launch.renderer = HM_RENDERER_SCALAR;
        else if (strcmp(a, "--renderer=text") == 0 || strcmp(a, "--text") == 0) launch.renderer = HM_RENDERER_TEXT;
        else {
            fprintf(stderr, "kilix-hangman: unknown option '%s'\n\n", a);
            usage(stderr);
            return 2;
        }
    }
    return hm_run(&launch);
}
