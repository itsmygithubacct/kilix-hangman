# Controls

Every screen works with the keyboard, the mouse or a gamepad, and you can mix
them freely.

The game remembers the renderer you select in Settings. Launch with
`--renderer=auto`, `--renderer=scalar`, `--renderer=gl` or `--text` to override
that preference for the current session.

## While guessing

| Action | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Guess a letter | A-Z | Click the key | |
| Move on the on-screen keyboard | Arrow keys | Hover | D-pad or left stick |
| Guess the highlighted letter | Enter or Space | | A |
| Reveal hint | 1 | Click *Reveal* | X |
| Sweep hint | 2 | Click *Sweep* | Y |
| Next word, after a result | Enter | Click the button | A |
| Back to the menu, after a result | Esc | Click the button | B |
| Pause menu | Esc | Right click | Start |
| Help | ? or F1 | | Select |
| Quit (asks first; press again to quit at once) | Ctrl+Q | | |

The keyboard layout on screen can be QWERTY or alphabetical (Settings).

## Menus and overlays

| Action | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Move | Up/Down (and Left/Right in grids) | Hover, wheel | D-pad or stick, shoulders for left/right |
| Choose | Enter or Space | Left click | A |
| Back | Esc or Backspace | Right click | B |
| Change a setting | Left/Right | Click either side of the value | D-pad left/right |
| Help pages | Left/Right; Enter turns the page and closes after the last; Up/Down scroll a page that does not fit | Click, wheel | Shoulders, A, d-pad |

On the title screen Start also chooses. When the game is idle on the title
screen for a while, the attract demo starts; any key, click or button returns
to the menu.

## Two players: typing the secret word

| Action | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Type | Letters and Space | Click the on-screen keys | D-pad to pick a key, A to type it |
| Erase | Backspace | Click *Erase* | X |
| Show or hide the word | Tab | Click *Show/Hide* | Y |
| Done | Enter | Click *Done* | Start |

## High-score initials

Type letters, or use Up/Down to change the highlighted letter and Left/Right
to move between the three. Enter signs the table.

## Quitting

Esc opens the pause menu during a round. Ctrl+Q asks whether to quit, with
*Keep playing* selected. Press Ctrl+Q again or choose *Quit* to leave.
Ctrl+C does nothing in graphical play. In text mode (`--text`) it also
opens the quit prompt. Progress is saved after every word.
