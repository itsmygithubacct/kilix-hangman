# How to play Kilix Hangman

Kilix the cat floats in a basket held up by balloons. A word is hidden behind
blank tiles. Guess one letter at a time:

- **A right letter** flips every tile that holds it.
- **A wrong letter** pops a balloon and is listed under *Missed*.
- **Solve the word** before the last balloon pops and Kilix cheers.
- **Lose the last balloon** and Kilix opens an umbrella for a soft landing. The word is shown, and no cats are harmed.

Phrases have spaces between their words. The spaces are shown from the start.
Guessing a letter twice does nothing, so there is no penalty for a slip.

## Difficulty

| Difficulty | Balloons | Words | Points |
| --- | --- | --- | --- |
| Easy | 8 | short and common | x1 |
| Medium | 6 | everyday words | x1.5 |
| Hard | 5 | longer or rarer words, fewer vowels | x2 |

## Modes

### Classic

Choose a word pack and a difficulty, then solve as many words in a row as you
can. Each solve adds to your streak, and the streak boosts your points. A lost
word ends the streak, but you keep playing.

The 17 packs are:

| Pack | Words | Pack | Words |
| --- | --- | --- | --- |
| Animals | 73 | Jobs | 55 |
| Kilix's Corner | 52 | Around the House | 55 |
| Food | 71 | Sports & Games | 52 |
| Nature | 60 | Travel | 51 |
| Weather & Sky | 51 | Clothing | 51 |
| Ocean | 50 | Science | 49 |
| Space | 48 | Myths & Legends | 48 |
| Music | 53 | Countries | 58 |
| | | Sayings | 56 |

The **Mixed Bag** draws from every pack.

### Sky Climb

How high can Kilix float?

- You start with 7 balloons, and they **carry over** from word to word.
- Each solved word is one step of altitude.
- The sky changes and the words get harder as you climb:

| Band | Altitude | Words |
| --- | --- | --- |
| Meadow | 0-3 | easy |
| Cloudline | 4-8 | medium |
| Starlight | 9 and up | hard |

- A **clean solve** (one miss at most) wins a balloon back.
- Reaching a **new band** adds two more balloons. Kilix can carry 9 at most.
- The climb ends when a word takes your last balloon.
- A good climb earns a place on the **high-score table**: type three initials to sign it.

### Daily Word

Everyone gets the same medium word each day, with 6 balloons and one try. Win
or lose, you can see the summary until the next word arrives at midnight
(local time). Play on consecutive days to build your **daily streak**.

The summary line shows one `o` for each balloon you kept and one `x` for each
that popped, so you can share how you did without giving the word away.

### Two Players

Kilix and Mochi take turns on one keyboard:

1. The setter types a secret word or phrase while the other player looks away. Tab shows or hides what you typed. Letters and spaces only, up to 39 characters.
2. The guesser solves it with 6 balloons. No hints in two-player games.
3. A solve scores for the guesser. If the balloons run out, the setter scores 100.
4. Then swap roles.

## Hints

Yarn balls are hint tokens. You start with 3, can hold up to 99, and earn more
by solving words:

- Classic: 1 for a solve, 2 for a perfect solve
- Sky Climb: 1 for a perfect solve or every second word, 2 for a new band
- Daily Word: 2 for playing

The two hints:

- **Reveal (1)** shows the hidden letter that fills the most tiles. It never finishes the word for you.
- **Sweep (2)** clears three common letters that are not in the word from the keyboard. They do not count as misses.

Each hint used on a word trims its points by a quarter, down to a quarter of
the full score.

## Points

For each solved word:

- 10 per different letter
- 2 per letter
- 20 per balloon left
- 50 for a perfect word (no misses)

The total is then multiplied by:

- the difficulty: x1, x1.5 or x2
- your streak: +10% per word in a row, up to double
- any hints you used

## Statistics

The statistics screen shows:

- words played and won, your streaks and your best Sky Climb altitude
- a histogram of misses per solved word
- per-mode records
- letter accuracy

Everything saves automatically after each word.
