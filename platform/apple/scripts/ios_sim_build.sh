#!/usr/bin/env bash
# ios_sim_build.sh — build the playable d2r-ios app for the iOS Simulator and,
# optionally, install it into a simulator together with its game data.
#
# Simulator sibling of ios_install.sh (USB iPhone, free provisioning) and
# macos_build.sh. It needs no Apple ID and no team: a simulator app runs with
# an ad-hoc signature.
#
# Usage:
#   platform/apple/scripts/ios_sim_build.sh --round <name>
#       [--bundle priv/transfer/game-bundle-<stamp>.tar.gz] [--jobs N]
#       [--configure-only] [--skip-build]
#       [--udid <simulator-udid> [--game-dir <dir>] [--launch]]
#
#   --round NAME     All build output goes to <repo>/build/NAME/apple/ and
#                    nowhere else (AGENTS.md build hygiene: one directory per
#                    round). D2R_ROUND in the environment works too.
#   --bundle TGZ     Private game bundle written by export_game_sources.sh;
#                    its .MANIFEST.json must sit next to it. It is verified,
#                    unpacked into the round directory and identity-checked.
#                    Omit it to reuse the bundle an earlier run unpacked there.
#   --jobs N         Concurrent shard compiles (D2R_GAME_COMPILE_JOBS, 1..99).
#                    Default: half the cores. One -O2 shard job peaks around
#                    1.5 GiB with Apple clang.
#   --configure-only Stop after CMake configure.
#   --skip-build     Reuse the app already built in the round directory.
#   --udid UDID      Install into this simulator; it is booted first if needed
#                    (list them with: xcrun simctl list devices available).
#   --game-dir DIR   With --udid: copy the installation's MPQs, D2.LNG and
#                    Game.exe into the app's Documents/GameData, as APFS clones
#                    where the volume allows. The app validates them on every
#                    launch and starts the game by itself once they are
#                    complete, so no in-app import is needed.
#   --launch         With --udid: start the app afterwards.
#
# Requirements: full Xcode with an iOS Simulator runtime and the Metal
# toolchain; CMake >= 3.24 and Ninja (brew install cmake ninja); network
# access on the first configure, because SDL is fetched and built statically
# (Homebrew's sdl3 keg ships only a dylib). Apple Silicon Mac (arm64 simulator).
#
# VERIFIED-ON-MAC 2026-12-07: Xcode 27.1 (iphonesimulator27.1), Apple clang
# 21.0.0, CMake 4.4.3, Ninja 1.13.2. Diablo II LoD 1.14d reached the title
# screen, created a character and entered Act 1 in an iOS 27.1 simulator
# (docs/fleet/status/w94-lift100.md).
set -euo pipefail

ROUND="${D2R_ROUND:-}"
BUNDLE_TGZ=""
JOBS=""
CONFIGURE_ONLY=0
SKIP_BUILD=0
UDID=""
GAME_DIR=""
LAUNCH=0
FFMPEG_ROOT="${D2R_FFMPEG_ROOT:-}"
BUNDLE_ID="com.d2recomp.d2r-ios"

die() { echo "ERROR: $*" >&2; exit 1; }
usage() { sed -n '2,44p' "${BASH_SOURCE[0]}"; exit 0; }
value() { [ $# -ge 2 ] && [ -n "$2" ] || { echo "ERROR: $1 needs a value" >&2; exit 2; }; }
while [ $# -gt 0 ]; do
    case "$1" in
        --round) value "$@"; ROUND="$2"; shift 2 ;;
        --bundle) value "$@"; BUNDLE_TGZ="$2"; shift 2 ;;
        --ffmpeg-root) value "$@"; FFMPEG_ROOT="$2"; shift 2 ;;
        --jobs) value "$@"; JOBS="$2"; shift 2 ;;
        --configure-only) CONFIGURE_ONLY=1; shift ;;
        --skip-build) SKIP_BUILD=1; shift ;;
        --udid) value "$@"; UDID="$2"; shift 2 ;;
        --game-dir) value "$@"; GAME_DIR="$2"; shift 2 ;;
        --launch) LAUNCH=1; shift ;;
        -h|--help) usage ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
[ -n "$ROUND" ] || die "--round <name> is required (build output lands in build/<name>/apple/)"
case "$ROUND" in
    .*|*/*|*[!A-Za-z0-9._-]*) die "--round must be a plain directory name, got: $ROUND" ;;
esac
if [ -z "$UDID" ] && { [ -n "$GAME_DIR" ] || [ "$LAUNCH" -eq 1 ]; }; then
    die "--game-dir and --launch need --udid <simulator-udid>"
fi
if [ -n "$GAME_DIR" ] && [ ! -d "$GAME_DIR" ]; then
    die "--game-dir is not a directory: $GAME_DIR"
fi

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$REPO/build/$ROUND/apple"
BUILD_DIR="$OUT/ios-sim"
GAME_SRC="$OUT/game-bundle"
APP="$BUILD_DIR/d2r-ios.app"
mkdir -p "$OUT"

# `ssh host command` and other non-login shells skip the Homebrew shellenv.
for brew_bin in /opt/homebrew/bin /usr/local/bin; do
    case ":$PATH:" in
        *":$brew_bin:"*) ;;
        *) if [ -d "$brew_bin" ]; then PATH="$PATH:$brew_bin"; fi ;;
    esac
done

echo "== toolchain check"
xcodebuild -version || die "full Xcode required (xcode-select -s /Applications/Xcode.app)"
xcrun --sdk iphonesimulator --show-sdk-path
cmake --version | head -1
echo "ninja $(ninja --version)"

# --- unpack + verify the private game bundle ---------------------------------
if [ -n "$BUNDLE_TGZ" ]; then
    manifest="${BUNDLE_TGZ}.MANIFEST.json"
    [ -f "$BUNDLE_TGZ" ] || die "no such bundle: $BUNDLE_TGZ"
    [ -f "$manifest" ] || die "missing $manifest"
    echo "== verifying bundle manifest"
    bundle_sha=$(python3 - "$BUNDLE_TGZ" "$manifest" <<'EOF'
import hashlib, json, sys
tgz, man = sys.argv[1], sys.argv[2]
m = json.load(open(man))
h = hashlib.sha256()
with open(tgz, "rb") as f:
    for block in iter(lambda: f.read(1 << 22), b""):
        h.update(block)
if h.hexdigest() != m["tarball_sha256"]:
    sys.exit("tarball hash mismatch - re-export from Linux")
print("bundle OK:", m["shard_count"], "shards,", m["override_count"], "overrides", file=sys.stderr)
print(h.hexdigest())
EOF
    )
    # Unpacking again would touch every shard and rebuild all of them, so an
    # identical bundle that is already in place is left alone.
    if [ -f "$GAME_SRC/Game.exe" ] && [ "$(cat "$OUT/game-bundle.sha256" 2>/dev/null)" = "$bundle_sha" ]; then
        echo "bundle already unpacked at $GAME_SRC"
    else
        rm -rf "$GAME_SRC" "$OUT/bundle-unpack" "$OUT/game-bundle.sha256"
        mkdir -p "$OUT/bundle-unpack"
        tar -xzf "$BUNDLE_TGZ" -C "$OUT/bundle-unpack"
        [ -d "$OUT/bundle-unpack/game-bundle" ] || die "bundle has no game-bundle/ directory"
        mv "$OUT/bundle-unpack/game-bundle" "$GAME_SRC"
        rmdir "$OUT/bundle-unpack"
        printf '%s\n' "$bundle_sha" > "$OUT/game-bundle.sha256"
    fi
fi
if [ ! -f "$GAME_SRC/Game.exe" ] || [ ! -f "$GAME_SRC/MANIFEST.json" ]; then
    die "no unpacked game bundle at $GAME_SRC; pass --bundle <game-bundle tarball>"
fi

echo "== verifying Game.exe identity (the configure and build gates re-check it)"
python3 - "$GAME_SRC/MANIFEST.json" "$OUT/identity-manifest.json" <<'EOF'
import json, sys
game = json.load(open(sys.argv[1]))["files"]["Game.exe"]
json.dump({"schema_version": 1, "image": {
    "path": "Game.exe (staged bundle copy)",
    "sha256": game["sha256"], "size_bytes": game["size_bytes"]}},
    open(sys.argv[2], "w"), indent=1)
EOF
python3 "$REPO/tools/check_apple_game_identity.py" \
    --executable "$GAME_SRC/Game.exe" \
    --manifest "$OUT/identity-manifest.json" \
    || die "Game.exe identity check failed"

# --- configure + build -------------------------------------------------------
if [ -z "$JOBS" ]; then
    cores=$(sysctl -n hw.ncpu 2>/dev/null || echo 2)
    JOBS=$(( cores / 2 ))
    [ "$JOBS" -ge 1 ] || JOBS=1
    [ "$JOBS" -le 99 ] || JOBS=99
fi
case "$JOBS" in
    [1-9]|[1-9][0-9]) ;;
    *) die "--jobs must be an integer from 1 to 99, got: $JOBS" ;;
esac

if [ "$SKIP_BUILD" -eq 0 ]; then
    echo "== configuring d2r-ios (simulator, arm64, $JOBS shard jobs)"
    EXTRA_CMAKE=()
    if [ -n "${D2R_OPENSSL_ROOT:-}" ]; then
        EXTRA_CMAKE+=("-DOPENSSL_ROOT_DIR=$D2R_OPENSSL_ROOT" "-DCMAKE_PREFIX_PATH=$D2R_OPENSSL_ROOT")
    fi
    if [ -n "${D2R_CHECKREV_LIB:-}" ]; then
        EXTRA_CMAKE+=("-DD2R_CHECKREV_LIB=$D2R_CHECKREV_LIB")
    fi
    if [ -n "${D2R_CHECKREV_SHA256:-}" ]; then
        EXTRA_CMAKE+=("-DD2R_CHECKREV_SHA256=$D2R_CHECKREV_SHA256")
    fi
    if [ -n "${D2R_WARDEN_MAIEV_LIB:-}" ]; then
        EXTRA_CMAKE+=("-DD2R_WARDEN_MAIEV_LIB=$D2R_WARDEN_MAIEV_LIB")
    fi
    if [ -n "${D2R_WARDEN_MAIEV_SHA256:-}" ]; then
        EXTRA_CMAKE+=("-DD2R_WARDEN_MAIEV_SHA256=$D2R_WARDEN_MAIEV_SHA256")
    fi
    if [ -n "$FFMPEG_ROOT" ]; then
        [ -d "$FFMPEG_ROOT" ] || die "--ffmpeg-root is not a directory: $FFMPEG_ROOT"
        EXTRA_CMAKE+=("-DD2R_APPLE_FFMPEG=ON" "-DD2R_FFMPEG_ROOT=$FFMPEG_ROOT")
    fi
    cmake -G Ninja -S "$REPO/platform/apple" -B "$BUILD_DIR" \
        -DCMAKE_SYSTEM_NAME=iOS \
        -DCMAKE_OSX_SYSROOT=iphonesimulator \
        -DCMAKE_OSX_ARCHITECTURES=arm64 \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0 \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo \
        -DD2R_SDL3_PROVIDER=fetch \
        -DD2R_APPLE_CORE_ONLY=OFF \
        -DD2R_APPLE_BUILD_CHECKS=OFF \
        -DD2R_APPLE_BUILD_MPQ=ON \
        -DD2R_APPLE_BUILD_RESOURCES=ON \
        -DD2R_APPLE_BUILD_PRIMARY_HOST=ON \
        -DD2R_APPLE_GAME=ON \
        -DD2R_APPLE_GAME_LAUNCH=ON \
        -DD2R_GAME_VERSION=auto \
        -DD2R_GAME_SOURCE_DIR="$GAME_SRC" \
        -DD2R_GAME_IMAGE="$GAME_SRC/Game.exe" \
        -DD2R_GAME_COMPILE_JOBS="$JOBS" \
        ${EXTRA_CMAKE[@]+"${EXTRA_CMAKE[@]}"}
    if [ "$CONFIGURE_ONLY" -eq 1 ]; then
        echo "OK: configured $BUILD_DIR"
        exit 0
    fi
    echo "== building d2r-ios"
    cmake --build "$BUILD_DIR" --target d2r-ios
    # Ninja has no signing step. A simulator app needs only an ad-hoc
    # signature; it carries the configured (empty unless D2R_IOS_EXTENDED_VA)
    # entitlements.
    echo "== signing (ad hoc)"
    if [ -d "$APP/Frameworks" ]; then
        shopt -s nullglob
        for fw in "$APP/Frameworks"/*.dylib; do
            codesign --force --sign - --timestamp=none "$fw"
        done
        shopt -u nullglob
    fi
    codesign --force --sign - --timestamp=none \
        --entitlements "$BUILD_DIR/d2r-ios.entitlements" "$APP"
    codesign --verify --deep --strict "$APP" || die "the signature does not verify"
elif [ "$CONFIGURE_ONLY" -eq 1 ]; then
    die "--configure-only and --skip-build exclude each other"
fi
[ -x "$APP/d2r-ios" ] || die "d2r-ios.app not found at $APP (build it first, without --skip-build)"
echo "built: $APP"

# --- install + game data -----------------------------------------------------
if [ -z "$UDID" ]; then
    echo "OK: nothing installed. Re-run with --udid <simulator-udid> [--game-dir DIR]."
    exit 0
fi
echo "== booting simulator $UDID (no-op when it already runs)"
xcrun simctl bootstatus "$UDID" -b
echo "== installing $BUNDLE_ID"
xcrun simctl install "$UDID" "$APP"

if [ -n "$GAME_DIR" ]; then
    data=$(xcrun simctl get_app_container "$UDID" "$BUNDLE_ID" data)
    dest="$data/Documents/GameData"
    mkdir -p "$dest"
    echo "== game data -> $dest"
    # Names and required/optional split mirror d2r_apple_assets in
    # platform/apple/apple_assets.c. The app rejects symlinks, so every file is
    # copied (a clone where APFS allows it, which costs no extra space).
    copy_game_file() {  # <name> <required: 1|0>
        local name="$1" required="$2" src
        src=$(find -L "$GAME_DIR" -maxdepth 1 -type f -iname "$name" -print -quit)
        if [ -z "$src" ]; then
            if [ "$required" -eq 1 ]; then die "$name missing from $GAME_DIR"; fi
            echo "  skip $name (optional, not present)"
            return 0
        fi
        rm -f "$dest/$name.partial"
        cp -c "$src" "$dest/$name.partial" 2>/dev/null || cp "$src" "$dest/$name.partial"
        mv -f "$dest/$name.partial" "$dest/$name"
        echo "  ok   $name"
    }
    for name in d2data.mpq d2char.mpq d2exp.mpq d2sfx.mpq d2speech.mpq d2music.mpq \
                d2xmusic.mpq d2xtalk.mpq patch_d2.mpq D2.LNG Game.exe; do
        copy_game_file "$name" 1
    done
    for name in d2video.mpq d2xvideo.mpq; do
        copy_game_file "$name" 0
    done
fi

if [ "$LAUNCH" -eq 1 ]; then
    echo "== launching $BUNDLE_ID"
    xcrun simctl launch "$UDID" "$BUNDLE_ID"
fi
echo
echo "OK: $BUNDLE_ID installed in simulator $UDID."
echo "Open the Simulator app to see it. With complete game data the title screen"
echo "appears a few seconds after launch; touch the image to move the cursor and"
echo "click, and use the Keys pad to type (for example a character name)."
echo "Saves: Documents/GameData/Diablo II/Save/ inside the app's data container"
echo "  xcrun simctl get_app_container $UDID $BUNDLE_ID data"
