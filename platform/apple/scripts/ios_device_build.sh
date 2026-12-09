#!/usr/bin/env bash
# ios_device_build.sh — build the playable d2r-ios app for an iPhone or iPad,
# sign it with a development provisioning profile this Mac already has, and,
# optionally, install it on a connected device together with its game data.
#
# Device sibling of ios_sim_build.sh: the same round directory, bundle and
# build, with the iphoneos SDK and a real signature. (ios_install.sh is the
# older Xcode-project route; it builds the platform-check app without a game.)
#
# Usage:
#   platform/apple/scripts/ios_device_build.sh --round <name>
#       [--bundle priv/transfer/game-bundle-<stamp>.tar.gz] [--jobs N]
#       [--configure-only] [--skip-build]
#       [--profile <file.mobileprovision>] [--identity <SHA-1>]
#       [--udid <device-udid> [--game-dir <dir>] [--save-dir <dir>] [--launch]
#        [--launch-arg <arg>]...]
#
#   --round NAME     All build output goes to <repo>/build/NAME/apple/ and
#                    nowhere else (AGENTS.md build hygiene: one directory per
#                    round). D2R_ROUND in the environment works too.
#   --bundle TGZ     Private game bundle written by export_game_sources.sh;
#                    its .MANIFEST.json must sit next to it. Omit it to reuse
#                    the bundle an earlier run (this script's or
#                    ios_sim_build.sh's) unpacked into the round directory.
#   --jobs N         Concurrent shard compiles (1..99). Default: half the cores.
#   --configure-only Stop after CMake configure.
#   --skip-build     Reuse the app already built in the round directory (it is
#                    signed again).
#   --profile FILE   Development provisioning profile to sign with. Without
#                    it the usable one that expires last is taken from Xcode's
#                    profile folders: for iOS, not expired, with
#                    get-task-allow, an App ID that covers
#                    com.d2recomp.d2r-ios (a wildcard does), a certificate
#                    whose key is in the keychain and, with --udid, that
#                    device in its list. Xcode makes such a profile the first
#                    time it runs any app of the team on the device.
#   --identity SHA1  Signing identity (security find-identity -v -p
#                    codesigning). Default: the profile's certificates whose
#                    keys the keychains hold, the login keychain's first,
#                    until one signs. Over ssh the login keychain is locked:
#                    run `security unlock-keychain` in that shell first.
#   --udid UDID      Install on this device (xcrun devicectl list devices);
#                    it must be paired, unlocked and in Developer Mode.
#   --game-dir DIR   With --udid: copy the installation's MPQs, D2.LNG and
#                    Game.exe into the app's Documents/GameData. The app
#                    validates them on every launch and starts the game by
#                    itself once they are complete.
#   --save-dir DIR   With --udid: copy the saved characters in DIR (the files
#                    of a "Save" folder) into Documents/GameData/Diablo II/Save.
#   --launch         With --udid: start the app afterwards.
#   --launch-arg ARG With --launch: an argument for the app (repeatable), for
#                    example --trace.
#
# The 4 GiB guest arena needs no entitlement on the devices this was tried on;
# D2R_IOS_EXTENDED_VA (CMake) asks for the extended-addressing entitlement,
# which a wildcard profile cannot carry.
#
# Requirements: as ios_sim_build.sh, plus the iphoneos SDK and a development
# certificate with its key in the login keychain.
set -euo pipefail

ROUND="${D2R_ROUND:-}"
BUNDLE_TGZ=""
JOBS=""
CONFIGURE_ONLY=0
SKIP_BUILD=0
PROFILE=""
IDENTITY=""
UDID=""
GAME_DIR=""
SAVE_DIR=""
LAUNCH=0
LAUNCH_ARGS=()
FFMPEG_ROOT="${D2R_FFMPEG_ROOT:-}"
BUNDLE_ID="com.d2recomp.d2r-ios"

die() { echo "ERROR: $*" >&2; exit 1; }
usage() { sed -n '2,59p' "${BASH_SOURCE[0]}"; exit 0; }
value() { [ $# -ge 2 ] && [ -n "$2" ] || { echo "ERROR: $1 needs a value" >&2; exit 2; }; }
while [ $# -gt 0 ]; do
    case "$1" in
        --round) value "$@"; ROUND="$2"; shift 2 ;;
        --bundle) value "$@"; BUNDLE_TGZ="$2"; shift 2 ;;
        --ffmpeg-root) value "$@"; FFMPEG_ROOT="$2"; shift 2 ;;
        --jobs) value "$@"; JOBS="$2"; shift 2 ;;
        --configure-only) CONFIGURE_ONLY=1; shift ;;
        --skip-build) SKIP_BUILD=1; shift ;;
        --profile) value "$@"; PROFILE="$2"; shift 2 ;;
        --identity) value "$@"; IDENTITY="$2"; shift 2 ;;
        --udid) value "$@"; UDID="$2"; shift 2 ;;
        --game-dir) value "$@"; GAME_DIR="$2"; shift 2 ;;
        --save-dir) value "$@"; SAVE_DIR="$2"; shift 2 ;;
        --launch) LAUNCH=1; shift ;;
        --launch-arg) value "$@"; LAUNCH_ARGS+=("$2"); shift 2 ;;
        -h|--help) usage ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
[ -n "$ROUND" ] || die "--round <name> is required (build output lands in build/<name>/apple/)"
case "$ROUND" in
    .*|*/*|*[!A-Za-z0-9._-]*) die "--round must be a plain directory name, got: $ROUND" ;;
esac
if [ -z "$UDID" ] && { [ -n "$GAME_DIR" ] || [ -n "$SAVE_DIR" ] || [ "$LAUNCH" -eq 1 ]; }; then
    die "--game-dir, --save-dir and --launch need --udid <device-udid>"
fi
for dir in "$GAME_DIR" "$SAVE_DIR"; do
    if [ -n "$dir" ] && [ ! -d "$dir" ]; then die "not a directory: $dir"; fi
done
if [ -n "$PROFILE" ] && [ ! -f "$PROFILE" ]; then die "no such profile: $PROFILE"; fi
if [ "$CONFIGURE_ONLY" -eq 1 ] && [ "$SKIP_BUILD" -eq 1 ]; then
    die "--configure-only and --skip-build exclude each other"
fi

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$REPO/build/$ROUND/apple"
BUILD_DIR="$OUT/ios-device"
GAME_SRC="$OUT/game-bundle"
APP="$BUILD_DIR/d2r-ios.app"
SIGN_DIR="$OUT/ios-device-signing"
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
xcrun --sdk iphoneos --show-sdk-path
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
    echo "== configuring d2r-ios (device, arm64, $JOBS shard jobs)"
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
        -DCMAKE_OSX_SYSROOT=iphoneos \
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
fi
[ -x "$APP/d2r-ios" ] || die "d2r-ios.app not found at $APP (build it first, without --skip-build)"
echo "built: $APP"

# --- sign --------------------------------------------------------------------
# Ninja has no signing step. A device runs only what a provisioning profile
# vouches for: the profile goes into the bundle, and the signature carries the
# entitlements the profile grants this App ID.
mkdir -p "$SIGN_DIR"
echo "== choosing a provisioning profile"
python3 - "$BUNDLE_ID" "$UDID" "$PROFILE" "$IDENTITY" "$BUILD_DIR/d2r-ios.entitlements" "$SIGN_DIR" <<'EOF'
import datetime, glob, hashlib, os, plistlib, subprocess, sys
bundle, udid, chosen, identity, extra, out = sys.argv[1:7]
def identities(*keychain):
    found = subprocess.run(["security", "find-identity", "-v", "-p", "codesigning", *keychain],
                           capture_output=True, text=True).stdout
    return [line.split()[1] for line in found.splitlines() if ")" in line and len(line.split()) > 2]
keys = identities()
# The same team's certificates may sit in several keychains, some of them
# locked for this session: the default (login) keychain's are tried first.
default = subprocess.run(["security", "default-keychain"], capture_output=True,
                         text=True).stdout.strip().strip('"')
first = identities(default) if default else []
folders = ["~/Library/Developer/Xcode/UserData/Provisioning Profiles",
           "~/Library/MobileDevice/Provisioning Profiles"]
paths = [chosen] if chosen else sorted(
    p for f in folders for p in glob.glob(os.path.expanduser(f) + "/*.mobileprovision"))
now = datetime.datetime.now()
best, why = None, []
for path in paths:
    raw = subprocess.run(["security", "cms", "-D", "-i", path], capture_output=True).stdout
    if not raw:
        why.append(os.path.basename(path) + ": not readable")
        continue
    p = plistlib.loads(raw)
    ent = p.get("Entitlements", {})
    team, _, suffix = ent.get("application-identifier", "").partition(".")
    certs = [hashlib.sha1(c).hexdigest().upper() for c in p.get("DeveloperCertificates", [])]
    signers = [c for c in certs if c in keys and (not identity or c == identity.upper())]
    signers.sort(key=lambda c: c not in first)
    problems = []
    if "iOS" not in (p.get("Platform") or []): problems.append("not for iOS")
    if p.get("ExpirationDate") <= now: problems.append("expired")
    if not ent.get("get-task-allow"): problems.append("not a development profile")
    if not (suffix == bundle or suffix == "*" or
            (suffix.endswith("*") and bundle.startswith(suffix[:-1]))):
        problems.append("App ID does not cover " + bundle)
    if not signers: problems.append("no certificate of it has its key in the keychain")
    devices = p.get("ProvisionedDevices")
    if udid and devices is not None and udid not in devices:
        problems.append("the device is not in it")
    if problems:
        why.append(os.path.basename(path) + ": " + ", ".join(problems))
        continue
    # An exact App ID beats a wildcard; then the one that lasts longest.
    rank = (suffix == bundle, p["ExpirationDate"])
    if not best or rank > best[0]:
        best = (rank, path, p, team, signers)
if not best:
    sys.exit("no usable provisioning profile:\n  " + "\n  ".join(why or ["none found"]) +
             "\nRun any app on the device from Xcode once (it creates the team's "
             "development profile), or pass --profile.")
_, path, p, team, signers = best
granted = p["Entitlements"]
ent = {"application-identifier": team + "." + bundle,
       "com.apple.developer.team-identifier": team,
       "get-task-allow": True}
# What the build asked for (extended addressing), where the profile grants it.
with open(extra, "rb") as f:
    for key, wanted in plistlib.load(f).items():
        if key not in granted:
            sys.exit("the profile does not grant " + key + "; configure without it or pass "
                     "a profile that does")
        ent[key] = wanted
with open(os.path.join(out, "entitlements.plist"), "wb") as f:
    plistlib.dump(ent, f)
with open(os.path.join(out, "profile.path"), "w") as f:
    f.write(path + "\n")
with open(os.path.join(out, "identities.txt"), "w") as f:
    f.write("\n".join(signers) + "\n")
print("profile: %s (expires %s)" % (p.get("Name"), p["ExpirationDate"].strftime("%Y-%m-%d")))
EOF
cp "$(cat "$SIGN_DIR/profile.path")" "$APP/embedded.mobileprovision"
echo "== signing"
signed=0
while IFS= read -r sha; do
    [ -n "$sha" ] || continue
    fw_ok=1
    if [ -d "$APP/Frameworks" ]; then
        shopt -s nullglob
        for fw in "$APP/Frameworks"/*.dylib; do
            if ! codesign --force --sign "$sha" --timestamp=none "$fw" 2> "$SIGN_DIR/codesign.err"; then
                fw_ok=0
                break
            fi
        done
        shopt -u nullglob
    fi
    if [ "$fw_ok" -eq 1 ] && codesign --force --sign "$sha" --timestamp=none --generate-entitlement-der \
        --entitlements "$SIGN_DIR/entitlements.plist" "$APP" 2> "$SIGN_DIR/codesign.err"; then
        signed=1
        break
    fi
done < "$SIGN_DIR/identities.txt"
if [ "$signed" -eq 0 ]; then
    cat "$SIGN_DIR/codesign.err" >&2
    die "codesign could not use the signing key. errSecInternalComponent means the keychain that
holds it is locked for this shell, as it is for one that came in over ssh: run
  security unlock-keychain ~/Library/Keychains/login.keychain-db
in the same shell first, or run this script in a terminal on the Mac itself."
fi
codesign --verify --deep --strict "$APP" || die "the signature does not verify"

# --- install + game data -----------------------------------------------------
if [ -z "$UDID" ]; then
    echo "OK: signed, nothing installed. Re-run with --skip-build --udid <device-udid> [--game-dir DIR]."
    exit 0
fi
echo "== installing $BUNDLE_ID on $UDID"
xcrun devicectl device install app --device "$UDID" "$APP"

# devicectl copies a directory as a whole and leaves alone what has not
# changed, so the files are staged (APFS clones where the volume allows) under
# the names the app expects and sent in one go.
send() {  # <staged directory> <place under the app's data container>
    xcrun devicectl device copy to --device "$UDID" \
        --domain-type appDataContainer --domain-identifier "$BUNDLE_ID" \
        --source "$1" --destination "$2"
}
if [ -n "$GAME_DIR" ]; then
    stage="$SIGN_DIR/GameData"
    rm -rf "$stage"
    mkdir -p "$stage"
    echo "== game data -> Documents/GameData"
    # Names and required/optional split mirror d2r_apple_assets in
    # platform/apple/apple_assets.c.
    stage_game_file() {  # <name> <required: 1|0>
        local name="$1" required="$2" src
        src=$(find -L "$GAME_DIR" -maxdepth 1 -type f -iname "$name" -print -quit)
        if [ -z "$src" ]; then
            if [ "$required" -eq 1 ]; then die "$name missing from $GAME_DIR"; fi
            echo "  skip $name (optional, not present)"
            return 0
        fi
        cp -c "$src" "$stage/$name" 2>/dev/null || cp "$src" "$stage/$name"
        echo "  ok   $name"
    }
    for name in d2data.mpq d2char.mpq d2exp.mpq d2sfx.mpq d2speech.mpq d2music.mpq \
                d2xmusic.mpq d2xtalk.mpq patch_d2.mpq D2.LNG Game.exe; do
        stage_game_file "$name" 1
    done
    for name in d2video.mpq d2xvideo.mpq; do
        stage_game_file "$name" 0
    done
    send "$stage" "Documents/GameData"
    rm -rf "$stage"
fi
if [ -n "$SAVE_DIR" ]; then
    stage="$SIGN_DIR/Save"
    rm -rf "$stage"
    mkdir -p "$stage"
    echo "== saved characters -> Documents/GameData/Diablo II/Save"
    find -L "$SAVE_DIR" -maxdepth 1 -type f -exec cp {} "$stage/" \;
    send "$stage" "Documents/GameData/Diablo II/Save"
    rm -rf "$stage"
fi

if [ "$LAUNCH" -eq 1 ]; then
    echo "== launching $BUNDLE_ID"
    xcrun devicectl device process launch --device "$UDID" --terminate-existing \
        "$BUNDLE_ID" ${LAUNCH_ARGS[@]+"${LAUNCH_ARGS[@]}"}
fi
echo
echo "OK: $BUNDLE_ID installed on $UDID."
echo "With complete game data the title screen appears a few seconds after launch."
echo "Saves: Documents/GameData/Diablo II/Save/ inside the app's data container."
