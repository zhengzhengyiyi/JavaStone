#!/usr/bin/env bash
# Builds and runs the headless ghost-chunk regression test via CMake —
# uses the project's own toolchain/libs, no manual SDK paths or object lists.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$REPO_ROOT/build"
BINARY="$BUILD_DIR/bin/GhostChunkTest"

if [[ ! -f "$BUILD_DIR/CMakeCache.txt" ]]; then
    echo "error: no cmake build dir at $BUILD_DIR — run 'cmake -S . -B build' first" >&2
    exit 1
fi

echo "== building GhostChunkTest =="
cmake --build "$BUILD_DIR" --target GhostChunkTest -j8

echo "== running test (from repo root so assets/ resolves) =="
cd "$REPO_ROOT"
exec "$BINARY" "$@"
