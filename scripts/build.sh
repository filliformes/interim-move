#!/bin/bash
set -e
MODULE_ID="interim"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# On Windows (Git-Bash) Docker needs Windows-style paths; elsewhere cygpath is absent.
winpath() {
  if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else printf '%s' "$1"; fi
}

# MSYS_NO_PATHCONV=1 stops MSYS mangling the ':' in the -v argument.
MSYS_NO_PATHCONV=1 docker build -t schwung-interim-builder "$(winpath "$SCRIPT_DIR")" || { echo "docker build failed"; exit 1; }

rm -rf "$ROOT/dist/$MODULE_ID"
mkdir -p "$ROOT/dist/$MODULE_ID"

MSYS_NO_PATHCONV=1 docker run --rm \
  -v "$(winpath "$ROOT"):/build" \
  schwung-interim-builder \
  aarch64-linux-gnu-gcc \
    -O3 -ffast-math -shared -fPIC -Wall -Wextra \
    -o "/build/dist/$MODULE_ID/$MODULE_ID.so" \
    "/build/src/dsp/$MODULE_ID.c" \
    "/build/src/engine/$MODULE_ID.c" \
    -lm || { echo "compile failed"; exit 1; }

cp "$ROOT/src/module.json" "$ROOT/src/help.json" "$ROOT/dist/$MODULE_ID/"
tar -czf "$ROOT/dist/$MODULE_ID-module.tar.gz" -C "$ROOT/dist" "$MODULE_ID/"
echo "Built: dist/$MODULE_ID-module.tar.gz"
