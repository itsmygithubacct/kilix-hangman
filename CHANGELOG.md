# Changelog

## 1.1.2 - 2026-12-15

### Changed

- Esc opens the pause menu during a round, even if you hold the key.
- In graphical play, Ctrl+C no longer brings up the quit prompt or enters
  a guess. Use Ctrl+Q or the menu to quit. Text mode keeps both shortcuts.

## 1.1.1 - 2026-12-15

### Fixed

- The terminal recognizes Ctrl+Q and Ctrl+C on non-Latin layouts. A held
  shortcut now opens the quit prompt only once. Release and press again
  to confirm, or use the menu.
- Inline graphics stay aligned when the terminal is resized mid-frame.

## 1.1.0 - 2026-12-14

### Changed

- Both editions now fly above an alpine lake. The graphical edition pairs engraved balloons and printed mountain scenery with geometric lettering, a new title menu and a paper flight board.
- Wind sways the basket and its tethers. A miss bursts the balloon into rays and scraps. Solving the word lifts the pilot, while a loss brings the umbrella down to the lake.
- The terminal edition draws Kilix and Mochi in colored half-blocks and fits the flight and keyboard side by side at 60 × 20 cells.
- Headless scenes include the balloon burst and quit prompt.

### Fixed

- When Wayland leaves the window size to the game, the first window fits
  the logical display, including on scaled and rotated screens.
- A normal exit no longer sends redundant graphics resets to Kitty.
  Interrupted frames still receive a recovery sequence.
- Connecting a controller no longer changes the selected row. Unplugging it stops stick repeat and clears its button state.
- The game can load and save progress when `~/.local/share` is a symlink.
- The graphics probe waits three seconds and retries once when a new
  terminal tab is slow to respond.
- Quitting with Ctrl+Q, SIGINT or SIGTERM saves settings and restores
  terminal input, the cursor and the screen before the process exits.

## 1.0.0 - 2026-12-02

First release.

- **Modes.**
  - Classic, with 17 word packs plus the Mixed Bag at three difficulties (8, 6 or 5 balloons)
  - Sky Climb, where balloons carry over, words harden through three sky bands, and clean solves and new bands refill balloons
  - Daily Word, the same word for everyone each day, with a daily streak and a spoiler-free summary line
  - Two Players, with hidden secret-word entry, phrases and alternating setters
- **Words.** 933 original words and phrases, graded by length, letter variety and rarity, with 551 of them in the daily rotation.
- **Hints.** Yarn-ball tokens earned by solving: Reveal shows the most useful letter, and Sweep clears three wrong letters without counting as misses.
- **Progress.**
  - scoring with difficulty and streak multipliers
  - a Sky Climb high-score table with initials
  - statistics with a misses histogram, per-mode records and letter accuracy
  - saved automatically in the user data directory, with versioned, validated save files
- **Presentation.**
  - hand-painted artwork of Kilix and Mochi in four poses, three skies, clouds and yarn
  - balloon sway and pops, confetti, tile pops, score pop-ups, screen transitions and a gentle shake
  - a title screen with floating balloons and an attract demo
  - pause, help, settings and quit overlays
  - reduced-motion and high-contrast tile settings, and QWERTY or alphabetical keyboards
  - landscape and portrait layouts that adapt live to resizing, with a notice for windows that are too small
- **Sound.** 19 synthesized effects, generated reproducibly and checked by `make test`, and a procedural soundtrack whose mood follows the game.
- **Front ends.**
  - a native Wayland/EGL/GLES2 window
  - Kitty graphics in the terminal
  - a text edition in colour character cells for any terminal
  - keyboard, mouse and gamepad in all of them
- **Tooling.**
  - `--selftest` with expert and human-like solvers, Sky Climb runs and a deterministic attract replay
  - `--render-test` for every scene in both editions
  - rules, app and CLI test suites, sanitizer and clang builds, and a staged install test
