#!/usr/bin/env bash
# ios_install.sh — build the d2r-ios platform-check app for a USB-connected
# iPhone and install it with free (personal-team) provisioning.
#
# FREE PROVISIONING FACTS (Apple, 2026, subject to change — see
# docs/platform/MAC_FIRST_RUN.md for the current checklist):
#   - requires only a free Apple ID signed into Xcode (Settings > Accounts);
#   - the Personal Team signs with a wildcard App ID, so the com.d2recomp.*
#     bundle prefix works unchanged;
#   - installed apps EXPIRE after 7 days (reinstall/re-run from Xcode to
#     refresh) and at most 3 free-signed apps stay installed per device;
#   - first run: trust the developer profile on the phone (Settings >
#     General > VPN & Device Management);
#   - the paid-only entitlements (extended virtual addressing, increased
#     memory limit) are NOT available: keep D2R_IOS_EXTENDED_VA=OFF (default).
#
# Usage:
#   platform/apple/scripts/ios_install.sh --team ABCDE12345 [--configure-only]
#       [--build-only] [--udid <device-udid>] [--skip-build]
#
# UNVERIFIED-ON-MAC: authored and bash -n checked on Linux aarch64. Device
# signing, provisioning and installation require the user's Mac + iPhone.
set -euo pipefail

TEAM=""
MODE=install       # install | build-only | configure-only
UDID=""
SKIP_BUILD=0

usage() { sed -n '2,31p' "${BASH_SOURCE[0]}"; exit 0; }
while [ $# -gt 0 ]; do
    case "$1" in
        --team) TEAM="$2"; shift 2 ;;
        --configure-only) MODE=configure-only; shift ;;
        --build-only) MODE=build-only; shift ;;
        --udid) UDID="$2"; shift 2 ;;
        --skip-build) SKIP_BUILD=1; shift ;;
        -h|--help) usage ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
[ -n "$TEAM" ] || { echo "ERROR: --team <10-char Team ID> required (Xcode > Settings > Accounts > View Details)" >&2; exit 1; }

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
BUILD_ROOT="${D2R_IOS_BUILD:-$HOME/d2r-apple-build}"
BUILD_DIR="$BUILD_ROOT/ios"
mkdir -p "$BUILD_DIR"

echo "== toolchain check"
xcodebuild -version
xcrun --sdk iphoneos --show-sdk-path

if [ "$MODE" = "configure-only" ] || [ "$SKIP_BUILD" -eq 0 ]; then
    echo "== configuring d2r-ios (device, arm64, automatic signing)"
    cmake -S "$REPO/platform/apple" -B "$BUILD_DIR" \
        -G Xcode \
        -DCMAKE_SYSTEM_NAME=iOS \
        -DCMAKE_OSX_SYSROOT=iphoneos \
        -DCMAKE_OSX_ARCHITECTURES=arm64 \
        -DD2R_APPLE_BUILD_CHECKS=OFF \
        -DD2R_APPLE_BUILD_SHELL_CHECK=OFF \
        -DD2R_SDL3_PROVIDER=fetch \
        -DXCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$TEAM" \
        -DXCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic
fi

if [ "$MODE" = "configure-only" ]; then
    echo "OK: Xcode project at $BUILD_DIR/d2r_apple.xcodeproj"
    echo "    Open it once, select the d2r-ios target > Signing & Capabilities,"
    echo "    confirm your Personal Team, connect the iPhone and press Run —"
    echo "    that first GUI run creates the free provisioning profile that"
    echo "    later xcodebuild/devicectl installs reuse."
    exit 0
fi

if [ "$SKIP_BUILD" -eq 0 ]; then
    echo "== building d2r-ios (Debug, device)"
    # -allowProvisioningUpdates lets xcodebuild create/renew the free profile
    # non-interactively once the Apple ID is signed into Xcode.
    xcodebuild -project "$BUILD_DIR/d2r_apple.xcodeproj" \
        -scheme d2r-ios -configuration Debug \
        -destination 'generic/platform=iOS' \
        -allowProvisioningUpdates \
        -derivedDataPath "$BUILD_DIR/DerivedData" \
        build
fi
APP=$(find "$BUILD_DIR/DerivedData/Build/Products" -maxdepth 3 -name "d2r-ios.app" -type d | head -1)
[ -n "$APP" ] || { echo "ERROR: d2r-ios.app not produced" >&2; exit 1; }
echo "built: $APP"

if [ "$MODE" = "build-only" ]; then
    echo "OK: build-only, nothing installed."
    exit 0
fi

echo "== devices"
if [ -z "$UDID" ]; then
    xcrun devicectl list devices
    echo "Re-run with --udid < UDID from the table above >." >&2
    exit 3
fi
echo "== installing to $UDID"
xcrun devicectl device install app --device "$UDID" "$APP"
echo "== launching com.d2recomp.d2r-ios"
xcrun devicectl device process launch --device "$UDID" com.d2recomp.d2r-ios \
    || echo "NOTE: launch failed — if this is the first install, trust the"
echo "      developer profile on the phone: Settings > General >"
echo "      VPN & Device Management > Apple Development: <you> > Trust."
echo
echo "Provision game files (UIFileSharingEnabled is on):"
echo "  Finder > [your iPhone] > Files > D2 Recomp, or the Files app."
echo "The in-app picker imports into Documents/GameData (see"
echo "docs/platform/MAC_FIRST_RUN.md step 'Provision game data')."
