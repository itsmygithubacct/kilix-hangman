#!/bin/sh
# Command-line contract tests. Usage: tests/cli.sh path/to/kilix-hangman
set -eu
bin=${1:-bin/kilix-hangman}
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -f "$work"/*.png "$work"/*.ppm "$work"/*.txt "$work"/*.ans "$work"/out; rmdir "$work"' EXIT
pass=0
fail=0
ok() { pass=$((pass + 1)); }
bad() { fail=$((fail + 1)); echo "  FAIL: $1"; }
expect_status() { # want description command...
    want=$1; what=$2; shift 2
    set +e; "$@" >"$work/out" 2>&1; got=$?; set -e
    if [ "$got" -eq "$want" ]; then ok; else bad "$what (exit $got, wanted $want)"; fi
}

expect_status 0 "--help" "$bin" --help
grep -q -- "--render-test OUTPUT SCENE" "$work/out" && ok || bad "--help lists --render-test"
grep -q "KILIX_HANGMAN_DATA_DIR" "$work/out" && ok || bad "--help documents the data dir"
grep -q -- "--text" "$work/out" && ok || bad "--help documents the text edition"
expect_status 0 "--version" "$bin" --version
grep -Eq '^kilix-hangman [0-9]+\.[0-9]+\.[0-9]+$' "$work/out" && ok || bad "--version format"
expect_status 2 "unknown option" "$bin" --bogus
expect_status 2 "bad renderer" "$bin" --renderer=vulkan
expect_status 0 "--list-scenes" "$bin" --list-scenes
grep -q '^title ' "$work/out" && ok || bad "scene list has title"
grep -q '^daily-done ' "$work/out" && ok || bad "scene list has daily-done"
expect_status 0 "--daily" "$bin" --daily
grep -q '^daily word #' "$work/out" && ok || bad "--daily prints the word number"

expect_status 0 "render title" "$bin" --render-test "$work/title.png" title --size=640x360
head -c 8 "$work/title.png" | od -An -tx1 | tr -d ' \n' | grep -q '^89504e470d0a1a0a$' && ok || bad "PNG signature"
expect_status 0 "render balloon burst" "$bin" --render-test "$work/pop.png" pop --size=640x360
expect_status 0 "replay balloon burst" "$bin" --render-test "$work/replay.png" pop --size=640x360
cmp -s "$work/pop.png" "$work/replay.png" && ok || bad "burst frame replay"
expect_status 0 "render ppm at a custom size" "$bin" --render-test "$work/s.ppm" play --size=320x240
head -c 2 "$work/s.ppm" | grep -q P6 && ok || bad "PPM header"
expect_status 0 "text edition as plain text" "$bin" --render-test "$work/t.txt" title --edition=text
grep -q "CLASSIC" "$work/t.txt" && ok || bad "text title lists Classic"
[ "$(wc -l <"$work/t.txt")" -eq 30 ] && ok || bad "text render has 30 rows"
expect_status 0 "text edition as ANSI" "$bin" --render-test "$work/t.ans" play --edition=text --size=80x24
grep -q "$(printf '\033')\[" "$work/t.ans" && ok || bad "ANSI output has escapes"
expect_status 0 "text edition rasterized" "$bin" --render-test "$work/t.png" help --edition=text --size=60x20
expect_status 1 "unknown scene" "$bin" --render-test "$work/x.png" nosuchscene
expect_status 2 "bad size" "$bin" --render-test "$work/x.png" play --size=12x
expect_status 2 "bad edition" "$bin" --render-test "$work/x.png" play --edition=crayon
expect_status 1 "unwritable output" "$bin" --render-test "$work/missing/dir/x.png" title

KILIX_HANGMAN_DATA_DIR="$root" expect_status 0 "asset check from the source tree" "$bin" --asset-check
KILIX_HANGMAN_DATA_DIR="$work" expect_status 1 "asset check with an empty data dir" "$bin" --asset-check

expect_status 0 "selftest" "$bin" --selftest 20 5
grep -q "replay determinism: identical" "$work/out" && ok || bad "selftest reports determinism"
expect_status 2 "selftest bad count" "$bin" --selftest 0

# not a terminal: a clear message, no hang
expect_status 1 "refuses without a terminal" sh -c "\"$bin\" --text </dev/null >/dev/null"

echo "cli: $pass checks, $fail failures"
[ "$fail" -eq 0 ]
