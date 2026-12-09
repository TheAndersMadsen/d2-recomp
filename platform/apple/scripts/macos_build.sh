#!/usr/bin/env bash
# macos_build.sh — configure + build the Apple graph on macOS with Xcode.
#
# Modes:
#   libraries   Core-only library graph INCLUDING the private translated game
#               (game114b from real shards) and the primary-host libraries.
#               This is the first thing to make green on a new Mac.
#   app         The platform-check app bundle (d2r-macos): the import/status
#               shell with no game linked.
#   play        The same bundle with the translated game linked and started
#               (D2R_APPLE_GAME=ON, D2R_APPLE_GAME_LAUNCH=ON; `app --launch` is
#               the same). Needs --bundle. Experimental: CMake warns that the
#               guest-wide safe points are unverified.
#
# Options:
#   --bundle <tgz>      game bundle from export_game_sources.sh (libraries, play)
#   --ffmpeg-root <dir> SDK-specific LGPL FFmpeg prefix for Bink cinematics
#   --version <v>       auto (default) | 1.14b | 1.14d
#   --sdl <provider>    fetch (default: SDL3 is built from source, needs
#                       network) | find_package | provided. The app links a
#                       static SDL3, which Homebrew's sdl3 does not install.
#   --build-root <dir>  output root (default ~/d2r-apple-build)
#   --team <id>         10-character Development Team ID
#   --generator <g>     CMake generator for libraries mode (default Ninja; the
#                       app modes always use Xcode)
#
# Prerequisites (see docs/platform/MAC_FIRST_RUN.md):
#   - Xcode (full, with iOS SDK for the ios mode) + `xcode-select -s`
#   - CMake >= 3.24 (brew install cmake) and Ninja (brew install ninja)
#   - zlib and bzip2: in the macOS SDK; if CMake does not find them there,
#     brew install zlib bzip2 and pass their prefixes in CMAKE_PREFIX_PATH
#   - the private game bundle exported from Linux by
#     export_game_sources.sh: game-bundle-*.tar.gz + its .MANIFEST.json
#
# Run on a Mac so far (Xcode 27.1, 2026-12-07): `app`, which configured, built
# and ad-hoc signed d2r-macos; the bundle was not launched. UNVERIFIED-ON-MAC:
# `libraries`, `play` and --team (authored and bash -n checked on Linux
# aarch64).
set -euo pipefail

MODE=libraries
BUNDLE_TGZ=""
FFMPEG_ROOT="${D2R_FFMPEG_ROOT:-}"
BUILD_ROOT="$HOME/d2r-apple-build"
GENERATOR=Ninja
TEAM=""
GAME_VERSION="auto"
SDL_PROVIDER=fetch
LAUNCH_APP=0

usage() { sed -n '2,38p' "${BASH_SOURCE[0]}"; exit 0; }
while [ $# -gt 0 ]; do
    case "$1" in
        libraries|app|play) MODE="$1"; shift ;;
        --bundle) BUNDLE_TGZ="$2"; shift 2 ;;
        --ffmpeg-root) FFMPEG_ROOT="$2"; shift 2 ;;
        --version) GAME_VERSION="$2"; shift 2 ;;
        --sdl) SDL_PROVIDER="$2"; shift 2 ;;
        --launch) LAUNCH_APP=1; shift ;;
        --build-root) BUILD_ROOT="$2"; shift 2 ;;
        --team) TEAM="$2"; shift 2 ;;     # 10-char Development Team ID (ios)
        --generator) GENERATOR="$2"; shift 2 ;;
        -h|--help) usage ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
if [ "$MODE" = "play" ]; then
    MODE=app
    LAUNCH_APP=1
fi

# --- repo: this script lives in <repo>/platform/apple/scripts/ ---------------
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"

echo "== toolchain check"
xcodebuild -version || { echo "ERROR: full Xcode required (xcode-select -s /Applications/Xcode.app)" >&2; exit 1; }
xcrun --sdk macosx --show-sdk-path
cmake --version | head -1
ninja --version || true

# --- unpack + verify the private game bundle ---------------------------------
if [ -n "$BUNDLE_TGZ" ]; then
    manifest="${BUNDLE_TGZ}.MANIFEST.json"
    [ -f "$manifest" ] || { echo "ERROR: missing $manifest" >&2; exit 1; }
    echo "== verifying bundle manifest"
    python3 - "$BUNDLE_TGZ" "$manifest" <<'EOF'
import hashlib, json, sys
tgz, man = sys.argv[1], sys.argv[2]
m = json.load(open(man))
h = hashlib.sha256(open(tgz, "rb").read()).hexdigest()
assert h == m["tarball_sha256"], "tarball hash mismatch — re-export from Linux"
print("bundle OK:", m["shard_count"], "shards,", m["override_count"], "overrides")
EOF
    mkdir -p "$BUILD_ROOT"
    tar -xzf "$BUNDLE_TGZ" -C "$BUILD_ROOT"
    GAME_SRC="$BUILD_ROOT/game-bundle"
    GAME_IMAGE="$BUILD_ROOT/game-bundle/Game.exe"
    # The CMake private-path guard requires generated inputs under <repo>/build
    # or <repo>/priv; stage the unpacked bundle there instead.
    STAGE="$REPO/build/macos-bundle"
    rm -rf "$STAGE"; mkdir -p "$STAGE"
    mv "$GAME_SRC" "$STAGE/game-bundle"
    GAME_SRC="$STAGE/game-bundle"
    GAME_IMAGE="$STAGE/game-bundle/Game.exe"
    echo "== re-verifying Game.exe identity (configure gate also re-checks)"
    python3 - "$GAME_SRC/MANIFEST.json" "$STAGE/identity-manifest.json" <<'EOF'
import json, sys
files = json.load(open(sys.argv[1]))["files"]
game = files["Game.exe"]
json.dump({"schema_version": 1, "image": {
    "path": "Game.exe (staged bundle copy)",
    "sha256": game["sha256"], "size_bytes": game["size_bytes"]}},
    open(sys.argv[2], "w"), indent=1)
EOF
    python3 "$REPO/tools/check_apple_game_identity.py" \
        --executable "$GAME_IMAGE" \
        --manifest "$STAGE/identity-manifest.json" \
        || { echo "ERROR: Game.exe identity check failed" >&2; exit 1; }
else
    GAME_SRC=""
    GAME_IMAGE=""
    if [ "$MODE" = "libraries" ] || [ "$LAUNCH_APP" -eq 1 ]; then
        echo "ERROR: --bundle <game-bundle tarball> is required for $MODE (launch=$LAUNCH_APP)" >&2
        exit 1
    fi
fi

BUILD_DIR="$BUILD_ROOT/$MODE"
mkdir -p "$BUILD_DIR"

if [ "$MODE" = "app" ]; then
    # Signing attributes (DEVELOPMENT_TEAM, hardened runtime, entitlements)
    # are Xcode-generator features; use Xcode for the app, Ninja for libraries.
    GENERATOR=Xcode
fi

COMMON=(-DCMAKE_BUILD_TYPE=RelWithDebInfo
    -DCMAKE_OSX_ARCHITECTURES=arm64
    -DD2R_SDL3_PROVIDER="$SDL_PROVIDER")

if [ "$MODE" = "libraries" ]; then
    # Library-only proof on the Apple toolchain: real shards + primary host.
    # D2R_APPLE_CORE_ONLY=ON keeps the (intentionally closed) app launch gate
    # out of the graph; the game still compiles and the link check runs.
    cmake -G "$GENERATOR" -S "$REPO/platform/apple" -B "$BUILD_DIR" "${COMMON[@]}" \
        -DD2R_APPLE_CORE_ONLY=ON \
        -DD2R_APPLE_BUILD_CHECKS=ON \
        -DD2R_APPLE_BUILD_SHELL_CHECK=OFF \
        -DD2R_APPLE_GAME=ON \
        -DD2R_GAME_VERSION="$GAME_VERSION" \
        -DD2R_GAME_SOURCE_DIR="$GAME_SRC" \
        -DD2R_GAME_IMAGE="$GAME_IMAGE" \
        -DD2R_APPLE_BUILD_PRIMARY_HOST=ON \
        -DD2R_APPLE_BUILD_RESOURCES=ON \
        -DD2R_APPLE_BUILD_MPQ=ON
    # The generated shards dominate: one compile job, the rest in parallel.
    cmake --build "$BUILD_DIR" --target d2rapple_primary_host --parallel 3
    nice -n 10 cmake --build "$BUILD_DIR" --target game114b --parallel 1
    cmake --build "$BUILD_DIR" --target d2r-game-link-check --parallel 2
    ctest --test-dir "$BUILD_DIR" --output-on-failure \
        -R 'apple-translated-linkage|apple-core|apple-mpq|apple-arena|apple-lifecycle'
    echo "OK: libraries mode green. Full target list:"
    echo "  $BUILD_DIR/libgame114b.a (translated game, Apple toolchain)"
    echo "  $BUILD_DIR/libd2rapple_primary_host.a (authored primary host)"
else
    # The app bundle: the platform-check shell (import/controls), or with
    # --launch / play the same bundle with the game linked. The Xcode generator
    # ignores CMAKE_BUILD_TYPE, so the bundle lands in $BUILD_DIR/Debug.
    ARGS=("${COMMON[@]}" -DD2R_APPLE_BUILD_CHECKS=OFF -DOPENSSL_USE_STATIC_LIBS=ON)
    [ -n "$TEAM" ] && ARGS+=("-DXCODE_ATTRIBUTE_DEVELOPMENT_TEAM=$TEAM")
    if [ -n "$FFMPEG_ROOT" ]; then
        ARGS+=("-DD2R_APPLE_FFMPEG=ON" "-DD2R_FFMPEG_ROOT=$FFMPEG_ROOT")
    fi
    if [ "$LAUNCH_APP" -eq 1 ]; then
        ARGS+=(
            -DD2R_APPLE_BUILD_MPQ=ON
            -DD2R_APPLE_BUILD_RESOURCES=ON
            -DD2R_APPLE_BUILD_PRIMARY_HOST=ON
            -DD2R_APPLE_GAME=ON
            -DD2R_APPLE_GAME_LAUNCH=ON
            -DD2R_GAME_VERSION="$GAME_VERSION"
            -DD2R_GAME_SOURCE_DIR="$GAME_SRC"
            -DD2R_GAME_IMAGE="$GAME_IMAGE"
        )
    fi
    cmake -G "$GENERATOR" -S "$REPO/platform/apple" -B "$BUILD_DIR" "${ARGS[@]}" \
        -DD2R_APPLE_CORE_ONLY=OFF
    cmake --build "$BUILD_DIR" --target d2r-macos --parallel 3
    echo "OK: app bundle at:"
    ls -d "$BUILD_DIR"/d2r-macos.app 2>/dev/null \
        || find "$BUILD_DIR" -maxdepth 5 -name "d2r-macos.app" -print
fi
