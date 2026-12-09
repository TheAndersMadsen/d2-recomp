#!/usr/bin/env bash
# build_ios_ffmpeg.sh — cross-compile minimal LGPL dynamic FFmpeg (.dylib)
# slices for iOS Simulator, iOS Device, and macOS (arm64) into build/<round>/apple/.
#
# Usage:
#   platform/apple/scripts/build_ios_ffmpeg.sh [--round <name>]
#       [--version 7.1.1] [--jobs N] [--targets sim,device,macos]
set -euo pipefail

ROUND="${D2R_ROUND:-bnet-ios}"
FFMPEG_VERSION="7.1.1"
JOBS=""
TARGETS="sim,device"

die() { echo "ERROR: $*" >&2; exit 1; }
usage() { sed -n '2,8p' "${BASH_SOURCE[0]}"; exit 0; }
value() { [ $# -ge 2 ] && [ -n "$2" ] || { echo "ERROR: $1 needs a value" >&2; exit 2; }; }
while [ $# -gt 0 ]; do
    case "$1" in
        --round) value "$@"; ROUND="$2"; shift 2 ;;
        --version) value "$@"; FFMPEG_VERSION="$2"; shift 2 ;;
        --jobs) value "$@"; JOBS="$2"; shift 2 ;;
        --targets) value "$@"; TARGETS="$2"; shift 2 ;;
        -h|--help) usage ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

case "$ROUND" in
    ""|.*|*/*|*[!A-Za-z0-9._-]*) die "--round must be a plain directory name, got: $ROUND" ;;
esac
if [ -z "$JOBS" ]; then
    ncpu="$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)"
    JOBS="$ncpu"
fi

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
APPLE_BUILD="$REPO/build/$ROUND/apple"
SRC_CACHE="$APPLE_BUILD/ffmpeg-src"
TARBALL="$SRC_CACHE/ffmpeg-${FFMPEG_VERSION}.tar.xz"
SRC_DIR="$SRC_CACHE/ffmpeg-${FFMPEG_VERSION}"

mkdir -p "$SRC_CACHE"
if [ ! -f "$TARBALL" ]; then
    echo "== downloading ffmpeg-${FFMPEG_VERSION}.tar.xz"
    rm -f "$TARBALL.partial"
    curl -fL --retry 3 -o "$TARBALL.partial" \
        "https://ffmpeg.org/releases/ffmpeg-${FFMPEG_VERSION}.tar.xz"
    mv -f "$TARBALL.partial" "$TARBALL"
fi

if [ ! -f "$SRC_DIR/configure" ]; then
    echo "== extracting ffmpeg-${FFMPEG_VERSION}"
    rm -rf "$SRC_DIR"
    tar -xJf "$TARBALL" -C "$SRC_CACHE"
fi
[ -f "$SRC_DIR/configure" ] || die "missing configure in $SRC_DIR"

build_slice() {
    local kind="$1" sdk="$2" min_flag="$3" target_triple="$4" prefix="$5"
    local work="$APPLE_BUILD/ffmpeg-build-$kind"
    local cc ld ar ranlib strip sysroot
    cc="$(xcrun --sdk "$sdk" --find clang)"
    ld="$cc"
    ar="$(xcrun --sdk "$sdk" --find ar)"
    ranlib="$(xcrun --sdk "$sdk" --find ranlib)"
    strip="$(xcrun --sdk "$sdk" --find strip)"
    sysroot="$(xcrun --sdk "$sdk" --show-sdk-path)"

    echo "== building LGPL FFmpeg ${FFMPEG_VERSION} ($kind, $sdk arm64) -> $prefix"
    rm -rf "$work" "$prefix"
    mkdir -p "$work" "$prefix"

    local cflags="-arch arm64 -target ${target_triple} ${min_flag} -isysroot ${sysroot} -O2"
    local ldflags="-arch arm64 -target ${target_triple} ${min_flag} -isysroot ${sysroot} -Wl,-rpath,@loader_path"

    (
        cd "$work"
        "$SRC_DIR/configure" \
            --prefix="$prefix" \
            --disable-gpl \
            --disable-nonfree \
            --enable-shared \
            --disable-static \
            --disable-programs \
            --disable-doc \
            --disable-avdevice \
            --disable-avfilter \
            --disable-postproc \
            --disable-everything \
            --enable-demuxer=bink,smacker \
            --enable-decoder=bink,binkaudio_rdft,binkaudio_dct,smackvid,smackaud \
            --enable-swscale \
            --enable-swresample \
            --disable-videotoolbox \
            --disable-audiotoolbox \
            --disable-securetransport \
            --disable-iconv \
            --disable-bzlib \
            --disable-zlib \
            --disable-lzma \
            --disable-network \
            --enable-cross-compile \
            --arch=arm64 \
            --target-os=darwin \
            --cc="$cc" \
            --ld="$ld" \
            --ar="$ar" \
            --ranlib="$ranlib" \
            --strip="$strip" \
            --sysroot="$sysroot" \
            --extra-cflags="$cflags" \
            --extra-ldflags="$ldflags"
        make -j"$JOBS"
        make install
    )

    mkdir -p "$prefix/share/ffmpeg"
    if [ -f "$SRC_DIR/COPYING.LGPLv2.1" ]; then
        cp -f "$SRC_DIR/COPYING.LGPLv2.1" "$prefix/share/ffmpeg/COPYING.LGPLv2.1"
    fi

    python3 - "$prefix/lib" <<'PYEOF'
import os, re, shutil, subprocess, sys

libdir = sys.argv[1]
comps = ("avutil", "swscale", "swresample", "avcodec", "avformat")
majors = {}

for comp in comps:
    pat = re.compile(rf"^lib{comp}\.(\d+)(?:\.\d+)*\.dylib$")
    real_file = None
    major = None
    for name in sorted(os.listdir(libdir)):
        m = pat.match(name)
        if not m:
            continue
        p = os.path.join(libdir, name)
        if major is None:
            major = m.group(1)
        rp = os.path.realpath(p)
        if os.path.isfile(rp) and not os.path.islink(rp):
            real_file = rp
            m2 = pat.match(os.path.basename(rp))
            if m2:
                major = m2.group(1)
    if not real_file or not major:
        raise RuntimeError(f"missing built library for {comp} in {libdir}")
    majors[comp] = major
    target_name = f"lib{comp}.{major}.dylib"
    target_path = os.path.join(libdir, target_name)
    if real_file != target_path:
        if os.path.lexists(target_path):
            os.unlink(target_path)
        shutil.move(real_file, target_path)
    os.chmod(target_path, 0o755)
    for name in sorted(os.listdir(libdir)):
        if name.startswith(f"lib{comp}") and name.endswith(".dylib") and name != target_name:
            os.unlink(os.path.join(libdir, name))
    os.symlink(target_name, os.path.join(libdir, f"lib{comp}.dylib"))

dep_re = re.compile(r"^(?:\S*/)?lib(avutil|swscale|swresample|avcodec|avformat)(?:\.[^/]+)?\.dylib$")
for comp in comps:
    libpath = os.path.join(libdir, f"lib{comp}.{majors[comp]}.dylib")
    subprocess.run(
        ["install_name_tool", "-id", f"@rpath/lib{comp}.{majors[comp]}.dylib", libpath],
        check=True,
    )
    out = subprocess.check_output(["otool", "-L", libpath], text=True)
    for line in out.splitlines()[1:]:
        dep = line.strip().split(" (", 1)[0]
        m = dep_re.match(dep)
        if m:
            dcomp = m.group(1)
            want = f"@rpath/lib{dcomp}.{majors[dcomp]}.dylib"
            if dep != want:
                subprocess.run(["install_name_tool", "-change", dep, want, libpath], check=True)
    verify_deps = "\n".join(subprocess.check_output(["otool", "-L", libpath], text=True).splitlines()[1:])
    for forbidden in ("/Users/", "/opt/homebrew/", "/usr/local/"):
        if forbidden in verify_deps:
            raise RuntimeError(f"forbidden path {forbidden} in otool -L {libpath}:\n{verify_deps}")
    print(f"verified {libpath}")
PYEOF
}

IFS=',' read -r -a target_list <<< "$TARGETS"
for t in "${target_list[@]}"; do
    case "$t" in
        sim)
            build_slice "sim" "iphonesimulator" "-mios-simulator-version-min=16.0" \
                "arm64-apple-ios16.0-simulator" "$APPLE_BUILD/ffmpeg-ios-sim"
            ;;
        device)
            build_slice "device" "iphoneos" "-miphoneos-version-min=16.0" \
                "arm64-apple-ios16.0" "$APPLE_BUILD/ffmpeg-ios-device"
            ;;
        macos)
            build_slice "macos" "macosx" "-mmacosx-version-min=13.0" \
                "arm64-apple-macos13.0" "$APPLE_BUILD/ffmpeg-macos"
            ;;
        *)
            die "unknown target in --targets: $t (expected sim, device, macos, or comma list)"
            ;;
    esac
done
echo "OK: iOS FFmpeg build complete ($TARGETS) under $APPLE_BUILD"
