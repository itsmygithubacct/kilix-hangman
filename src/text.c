#include "hm_text.h"
#include "hm_app.h"

static const char *const pages[HM_HELP_PAGES] = {
    "Kilix floats over the countryside in a wicker basket held up by balloons.\n"
    "\n"
    "Guess the hidden word one letter at a time. Every right letter lights up "
    "wherever it appears in the word. Every wrong letter pops a balloon.\n"
    "\n"
    "Find every letter before the last balloon pops and Kilix sails on. Lose them "
    "all and Kilix opens a trusty umbrella for a soft landing: no harm done, try the "
    "next word!\n"
    "\n"
    "Spaces in sayings are shown for free. Easy words start with 8 balloons, medium "
    "with 6 and hard with 5.",

    "CLASSIC  Pick a word pack (or the Mixed Bag) and a difficulty, then solve as many "
    "words in a row as you can. Your streak boosts your points.\n"
    "\n"
    "SKY CLIMB  Balloons carry over from word to word. Words get harder as Kilix rises "
    "from the Meadow to the Cloudline and the Starlight. A clean solve (one miss at "
    "most) wins a balloon back, and each new band adds two. The climb ends when the last balloon "
    "pops.\n"
    "\n"
    "DAILY WORD  Everyone gets the same word each day. One try, then come back tomorrow "
    "to keep your daily streak.\n"
    "\n"
    "TWO PLAYERS  Take turns: one player types a secret word while the other looks "
    "away, then guesses it. The setter scores if the guesser runs out of balloons.",

    "YARN BALLS are hint tokens. You start with 3 and earn more by solving words "
    "(perfect solves and new altitudes give extra).\n"
    "\n"
    "1  REVEAL  Kilix spots the hidden letter that fills the most spaces.\n"
    "2  SWEEP   Three common letters that are NOT in the word are cleared from the keyboard.\n"
    "\n"
    "Each hint costs one yarn ball and trims the points for that word. A reveal never "
    "finishes the word for you.\n"
    "\n"
    "POINTS  10 per different letter, 2 per letter, 20 per balloon left and 50 for a "
    "perfect word, multiplied by difficulty (x1, x1.5, x2) and by your streak (+10% per "
    "word, up to double).",

    "Letters A-Z     guess that letter\n"
    "Arrow keys      move around the on-screen keyboard\n"
    "Enter / Space   guess the highlighted letter, continue after a word\n"
    "1 / 2           hints: reveal / sweep\n"
    "Esc             pause menu (resume, help, settings, quit)\n"
    "?  or F1        this help\n"
    "Ctrl+Q          quit\n"
    "\n"
    "Mouse: click keys, buttons and menu rows. Gamepad: d-pad moves, A selects or "
    "guesses, B goes back, X and Y are the hints, Start pauses.\n"
    "\n"
    "Settings (volume, difficulty, keyboard layout, reduced motion, high-contrast tiles "
    "and renderer), statistics and high scores are saved automatically.",
};

const char *hm_help_page_text(int page)
{
    if (page < 0 || page >= HM_HELP_PAGES) return "";
    return pages[page];
}
