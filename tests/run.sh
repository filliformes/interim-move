#!/bin/bash
# Adapter tests, plus the engine probe and fuzz when present. Needs Docker.
# Usage: tests/run.sh
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
OUT=build/test; rm -rf "$OUT"; mkdir -p "$OUT"
M="$ROOT"; command -v cygpath >/dev/null && M="$(cygpath -w "$ROOT")"
IMG="${INTERIM_GCC:-gcc:13-bookworm}"
HAVE="${INTERIM_CPUS:-$(docker info --format '{{.NCPU}}')}"      # Docker refuses more than the machine has (4 on GitHub)
cpus() { [ "$1" -le "$HAVE" ] && echo "$1" || echo "$HAVE"; }
job() { MSYS_NO_PATHCONV=1 docker run --rm --init --cpus "$(cpus "${CPUS:-2}")" -v "$M:/p" -w /p "$IMG" bash -ec "$2" > "$OUT/$1.txt" 2>&1 && echo "PASS $1" || { echo "FAIL $1"; touch "$OUT/failed"; }; }

SRC="src/engine/interim.c -lm"
job adapter "gcc -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all tests/adapter.c $SRC -o /tmp/a; mkdir -p /tmp/d; /tmp/a /tmp/d; python3 -I tests/check_ui.py /tmp/d" &
job adapter_fast "gcc -O3 -ffast-math -Wall -Wextra tests/adapter.c $SRC -o /tmp/a; /tmp/a" &
[ -f tests/probe.c ] && CPUS=4 job probe "gcc -O2 tests/probe.c $SRC -o /tmp/p; seq 0 \$((\$(/tmp/p count) - 1)) | xargs -P 4 -I{} sh -c '/tmp/p {} > /tmp/o{} 2>&1 || touch /tmp/bad'; for i in \$(seq 0 \$((\$(/tmp/p count) - 1))); do cat /tmp/o\$i; done; [ ! -e /tmp/bad ]" &
CPUS=4 job random "gcc -O2 tests/random.c $SRC -o /tmp/r; seq 1 8 | xargs -P 4 -I{} sh -c '/tmp/r {} > /tmp/o{} 2>&1 || touch /tmp/bad'; cat /tmp/o?; [ ! -e /tmp/bad ]" &
job level "gcc -O2 tests/level.c $SRC -o /tmp/l; /tmp/l" &
[ -f tests/fuzz.c ] && job fuzz_asan "gcc -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all tests/fuzz.c $SRC -o /tmp/g; /tmp/g 3 30000" &
[ -f tests/fuzz.c ] && job fuzz "gcc -O2 -ffast-math tests/fuzz.c $SRC -o /tmp/f; /tmp/f" &
wait
for f in "$OUT"/*.txt; do echo "--- $f"; tail -n 8 "$f"; done
[ ! -e "$OUT/failed" ] || { echo "SOME TESTS FAILED: see $OUT"; exit 1; }
