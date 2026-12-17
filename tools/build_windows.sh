#!/usr/bin/env bash
# Cross-compile JavaStone to a Windows x86_64 .exe from macOS/Linux using
# mingw-w64 + vcpkg. Everything lands in build-win/ — the normal macOS
# build/ directory is untouched.
#
#   tools/build_windows.sh            # configure (if needed) + build
#   tools/build_windows.sh --deps     # only install vcpkg deps
#
# Produces:  build-win/bin/JavaStone.exe  (+ required DLLs alongside)

set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
BUILD_DIR="$ROOT/build-win"
TRIPLET="x64-mingw-dynamic"
VCPKG_PORT="glfw3 libpng zlib glew"

die() { echo "error: $*" >&2; exit 1; }

# --- 1. mingw-w64 compiler -------------------------------------------------
if ! command -v x86_64-w64-mingw32-g++ >/dev/null 2>&1; then
    die "x86_64-w64-mingw32-g++ not found. Install it with: brew install mingw-w64"
fi

# --- 2. vcpkg ----------------------------------------------------------------
# VCPKG_ROOT resolution: env override, brew vcpkg share dir, then the
# conventional ~/vcpkg clone. brew's `vcpkg` formula ships only the binary —
# the ports registry lives in a git clone, which we create on first run.
if [ -z "${VCPKG_ROOT:-}" ]; then
    for cand in \
        "$HOME/vcpkg" \
        "$(brew --prefix vcpkg 2>/dev/null)/share/vcpkg" \
        "$(brew --prefix vcpkg 2>/dev/null)/libexec/vcpkg"; do
        if [ -f "$cand/scripts/buildsystems/vcpkg.cmake" ]; then
            VCPKG_ROOT="$cand"; break
        fi
    done
fi
if [ -z "${VCPKG_ROOT:-}" ]; then
    echo "==> cloning vcpkg to ~/vcpkg (first run only, ~1 GB)"
    git clone --depth 1 https://github.com/microsoft/vcpkg "$HOME/vcpkg"
    VCPKG_ROOT="$HOME/vcpkg"
fi
[ -f "$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" ] || \
    die "vcpkg scripts not found under $VCPKG_ROOT"
export VCPKG_ROOT

echo "==> vcpkg root: $VCPKG_ROOT"
# Prefer the repo's own binary — it always uses VCPKG_ROOT. A vcpkg found
# on PATH (e.g. the macOS runner image's /usr/local/share/vcpkg) may ignore
# VCPKG_ROOT and install into its own tree, so bootstrap ours if missing.
if [ ! -x "$VCPKG_ROOT/vcpkg" ]; then
    echo "==> bootstrapping vcpkg binary"
    "$VCPKG_ROOT/bootstrap-vcpkg.sh" -disableMetrics
fi
if [ -x "$VCPKG_ROOT/vcpkg" ]; then
    VCPKG_BIN="$VCPKG_ROOT/vcpkg"
    VCPKG_ARGS=()
elif command -v vcpkg >/dev/null 2>&1; then
    VCPKG_BIN="$(command -v vcpkg)"
    # A PATH vcpkg (e.g. /usr/local/share/vcpkg on CI images) ignores
    # VCPKG_ROOT unless told otherwise — keep installs in our clone.
    VCPKG_ARGS=(--vcpkg-root "$VCPKG_ROOT")
else
    die "no usable vcpkg binary under $VCPKG_ROOT"
fi

# --- 3. deps for the mingw triplet ------------------------------------------
need_install=0
for port in $VCPKG_PORT; do
    # vcpkg lays out <port>-config.cmake under lib/cmake/<port>/ (case varies
    # by port) — a missing dir means the port isn't installed for the triplet.
    if ! ls "$VCPKG_ROOT/installed/$TRIPLET/lib/cmake"/*"$port"*config.cmake \
            >/dev/null 2>&1; then
        need_install=1; break
    fi
done
if [ "$need_install" = 1 ] || [ "${1:-}" = "--deps" ]; then
    echo "==> installing vcpkg packages ($TRIPLET): $VCPKG_PORT"
    "$VCPKG_BIN" install "${VCPKG_ARGS[@]}" --triplet "$TRIPLET" $VCPKG_PORT
fi

INSTALLED="$VCPKG_ROOT/installed/$TRIPLET"
[ -d "$INSTALLED" ] || die "vcpkg installed tree missing: $INSTALLED"

# --- 4. configure + build ----------------------------------------------------
if [ ! -f "$BUILD_DIR/CMakeCache.txt" ] || [ "${1:-}" = "--reconfigure" ]; then
    echo "==> configuring $BUILD_DIR (toolchain: cmake/mingw-w64.toolchain.cmake)"
    cmake -S "$ROOT" -B "$BUILD_DIR" \
        -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/mingw-w64.toolchain.cmake" \
        -DCMAKE_BUILD_TYPE=Release \
        -DVCPKG_ROOT="$VCPKG_ROOT"
fi

echo "==> building"
cmake --build "$BUILD_DIR" --config Release -j"$(sysctl -n hw.ncpu 2>/dev/null || nproc)"

EXE="$BUILD_DIR/bin/JavaStone.exe"
[ -f "$EXE" ] || die "expected output missing: $EXE"

# Dynamic triplet: copy the runtime DLLs next to the exe so it runs
# standalone on Windows.
if [ -d "$INSTALLED/bin" ]; then
    cp -n "$INSTALLED"/bin/*.dll "$BUILD_DIR/bin/" 2>/dev/null || true
fi
# Static mingw runtime flags cover libgcc/libstdc++; libwinpthread-1.dll is
# still dynamic. Locate it via the compiler, then fall back to globbing the
# brew toolchain dirs (sysroot layout differs across mingw-w64 packages).
WINPTHREAD="$(x86_64-w64-mingw32-g++ -print-file-name=libwinpthread-1.dll 2>/dev/null)"
if [ -f "$WINPTHREAD" ]; then
    cp -n "$WINPTHREAD" "$BUILD_DIR/bin/"
else
    for dll in \
        "$(x86_64-w64-mingw32-g++ -print-sysroot)/x86_64-w64-mingw32/bin"/*.dll \
        "$(x86_64-w64-mingw32-g++ -print-sysroot)/../bin"/*.dll; do
        [ -f "$dll" ] && cp -n "$dll" "$BUILD_DIR/bin/" 2>/dev/null || true
    done
fi

echo
echo "Done: $EXE"
echo "DLLs copied to: $BUILD_DIR/bin/"
