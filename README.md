# Kilix Hangman

A friendly word-guessing game for the terminal. Kilix the cat floats in a
wicker basket under a bunch of balloons. Every wrong letter pops one. Solve the
word before the last balloon goes, or Kilix opens an umbrella and drifts
back toward the alpine lake.

![A Classic word in progress](docs/screenshots/play.jpg)

| Title and attract demo | Sky Climb at the Cloudline | Starlight, high up |
| --- | --- | --- |
| ![Title](docs/screenshots/title.jpg) | ![Sky Climb](docs/screenshots/climb.jpg) | ![Starlight band](docs/screenshots/night.jpg) |

| Two players: guessing a phrase | Daily word summary | Text edition (any terminal) |
| --- | --- | --- |
| ![Two players](docs/screenshots/duel.jpg) | ![Daily word](docs/screenshots/daily-done.jpg) | ![Text edition](docs/screenshots/text-edition.jpg) |

## Features

- **Four ways to play.**
  - **Classic:** pick one of 17 word packs, or the Mixed Bag, and a difficulty, then build a streak.
  - **Sky Climb:** balloons carry over from word to word. The words get harder as Kilix rises through the Meadow, the Cloudline and the Starlight. Clean solves win balloons back.
  - **Daily Word:** everyone gets the same word each day, with one try. Keep your daily streak going; the summary line shows how you did without giving the word away.
  - **Two Players:** take turns typing a secret word or phrase for each other, Kilix against Mochi.
- **Words.**
  - 933 hand-picked words and phrases in 17 themed packs, from Animals and Space to Myths & Legends and everyday Sayings.
  - Each pack is graded into easy, medium and hard.
- **Hints.**
  - Yarn balls are hint tokens you earn by solving words.
  - **Reveal** shows the most useful hidden letter.
  - **Sweep** clears three common letters that are not in the word.
- **Progress.**
  - streaks, scores with difficulty and streak multipliers, and a Sky Climb high-score table with initials
  - a statistics screen with a misses histogram and per-mode records
- **Presentation.**
  - original alpine travel-print artwork, engraved balloons and a wind-swayed wicker basket
  - a split illustrated title screen, hand-lettered capitals and a playable word board that stacks in portrait windows
  - a pixel-art pilot and mountain skyline in the text edition
  - 19 synthesized sound effects and a calm procedural soundtrack that grows tense when you are down to two balloons
  - reduced-motion and high-contrast tile settings
- **Fits any window.** Landscape and portrait layouts adapt live when you resize, and a friendly notice appears if the window gets too small.
- **Input.** Keyboard, mouse and gamepad, everywhere.
- **Two editions in one binary.**
  - **Graphics:** a native Wayland/EGL window, or Kitty graphics inside the terminal (kitty, Ghostty, WezTerm, Konsole and other terminals with the Kitty graphics protocol).
  - **Text:** colour character cells that work in any terminal with 256 colours or truecolor; comfortable at 80x24 and playable at 60x20.

## Build and run

Play in [Kilix](https://github.com/itsmygithubacct/kilix) or another terminal with Kitty graphics support.

```sh
git clone --recursive https://github.com/itsmygithubacct/kilix-hangman.git
cd kilix-hangman
make
./bin/kilix-hangman          # saved renderer preference
./bin/kilix-hangman --text   # the text edition
```

If you cloned without `--recursive`, run `git submodule update --init --recursive`.

### Requirements

You need a C11 compiler, `make`, `pkg-config`, zlib and pthreads on Linux.

You also need one of these to play in:
- a terminal with the Kitty graphics protocol, for the graphics edition in the terminal
- any terminal with 256 colours, for the text edition
- a Wayland session, for the native window

The native window is optional. To build it you also need:
- `wayland-client`, `wayland-egl` and `wayland-protocols`
- `wayland-scanner`
- `xkbcommon`
- EGL and GLES2

When those are present, `make` builds the window automatically. Use
`make ENABLE_GPU=0` for a terminal-only build, or `ENABLE_GPU=1` to require the
window.

Sound needs one of `pacat`, `pw-play`, `aplay` or `play` on the `PATH`. Without
them the game runs silently. Set `KILIX_HANGMAN_MUTE=1` to turn sound off.

### Command line

```
kilix-hangman [--renderer=auto|gl|scalar|text] [--text]
kilix-hangman --selftest [WORDS [SEED]]
kilix-hangman --render-test OUTPUT SCENE [--size=WxH] [--edition=graphics|text]
kilix-hangman --list-scenes | --asset-check | --daily | --help | --version
```

With no renderer flag, Hangman uses the preference saved in Settings and falls back if that renderer is unavailable. Use `--renderer=` or `--text` to override the preference for one launch.

- `--renderer=auto` tries these in order and uses the first that works:
  1. the native window
  2. Kitty graphics in the terminal
  3. the text edition
- `--render-test` writes any scene from `--list-scenes` without a terminal. Output can be PNG or PPM in either edition, or `.txt`/`.ans` for the text edition. The screenshots above were made this way.
- `--selftest` checks the rules, balance and replay determinism headless. It plays robot words at every difficulty with an expert solver and a human-like solver, plus Sky Climb runs and a four-minute attract simulation.

Artwork and audio are found next to the executable or in the installed share
directory. Set `KILIX_HANGMAN_DATA_DIR` to override that. Settings, statistics
and high scores live in `$XDG_DATA_HOME/kilix-hangman`, which is normally
`~/.local/share/kilix-hangman`.

## Controls

| Action | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Guess a letter | A-Z, or arrows then Enter/Space | Click a key | D-pad or stick, then A |
| Hints: reveal / sweep | 1 / 2 | Click the hint button | X / Y |
| Continue after a word | Enter | Click the button | A |
| Pause menu | Esc | Right click | Start |
| Help | ? or F1 | | Select |
| Request quit, then confirm | Ctrl+Q or Ctrl+C | | |

Menus use the arrows and Enter, the mouse wheel, or the d-pad. See
[docs/CONTROLS.md](docs/CONTROLS.md) for every binding and
[docs/HOW-TO-PLAY.md](docs/HOW-TO-PLAY.md) for the full rules and scoring.

## Development

```sh
make test                     # rules, app, CLI, terminal restore and audio checks
make sanitize                 # the same under ASan and UBSan
make test-clang               # clang with -Werror
make generate-audio           # re-render assets/audio from src/sfx.c
make test-install             # staged install, asset check and uninstall
./bin/kilix-hangman --selftest 1000 7
```

- The game builds on the [Kilix Game SDK](third_party/kilix-game-sdk). It is pinned as a submodule; set `KILIX_GAME_SDK_DIR` to build against another checkout.
- The rules tests cover scoring, hints, every mode and the daily rotation.
- The app tests drive whole sessions through the input router: menus, overlays, saves, mouse clicks in both editions and many window sizes.
- The terminal restore test needs Python 3. It also checks saving to a linked data directory.
- `packaging/kilix-content.json` describes a standalone build. Kilix uses the launch mode and revision in the installed Kilix Content catalog.

Install with `make install` (`PREFIX=/usr/local` by default, `DESTDIR` for
staging). That installs the binary, the assets, the docs and the
`kilix-hangman(6)` manual page.

## Credits and license

- Code and word lists: MIT, see [LICENSE](LICENSE).
- Artwork, sound and music: original to this project. See `assets/*/PROVENANCE.md` for how each asset was made.
