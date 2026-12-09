#!/usr/bin/env bash
# setup.sh — Verify Diablo II 1.14d files, lift Game.exe to native C11, and build/install D2 Recomp.
#
# Usage:
#   ./setup.sh [game-dir] [options]
#
# Options:
#   --game-dir DIR        Path to your Diablo II: Lord of Destruction 1.14d folder
#   --target TARGET       mac | linux | ios-sim | ios-device (default: auto from OS)
#   --udid UDID           Simulator or physical device UDID (for ios-sim / ios-device)
#   --bundle TGZ          Pre-exported game-bundle-*.tar.gz (skips local Ghidra lift)
#   --ffmpeg-root DIR     SDK-specific LGPL FFmpeg prefix (headers + dynamic libraries)
#   --battlenet           Check/install retail CD keys and enable Battle.net networking
#   --no-ffmpeg           Build without FFmpeg Bink cinematic playback
#   --round NAME          Build directory name under build/<name>/ (default: setup)
#   --jobs N              Concurrent shard compile jobs (1..99, auto by RAM/cores)
#   --no-open             Build and install without launching the game afterwards
#   --check-only          Validate toolchain, game files, and cached lift state, then exit
#   -h, --help            Show this help message
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [ -t 1 ] && [ -z "${NO_COLOR:-}" ]; then
    BOLD='\033[1m'
    DIM='\033[2m'
    GOLD='\033[0;33m'
    GREEN='\033[0;32m'
    RED='\033[0;31m'
    NC='\033[0m'
else
    BOLD='' DIM='' GOLD='' GREEN='' RED='' NC=''
fi

step() { printf "\n${BOLD}${GOLD}==> %s${NC}\n" "$*"; }
info() { printf "  ${DIM}->${NC} %s\n" "$*"; }
ok()   { printf "  ${GREEN}OK${NC} %s\n" "$*"; }
warn() { printf "  ${GOLD}WARN${NC} %s\n" "$*" >&2; }
die()  { printf "\n  ${RED}ERROR:${NC} %s\n\n" "$*" >&2; exit 1; }
usage() { sed -n '2,19p' "${BASH_SOURCE[0]}"; exit 0; }
need_val() { [ $# -ge 2 ] && [ -n "$2" ] || die "$1 requires a value"; }

GAME_DIR=""
TARGET=""
UDID=""
BUNDLE_TGZ=""
FFMPEG_ROOT="${D2R_FFMPEG_ROOT:-}"
BATTLENET=0
NO_FFMPEG=0
ROUND="${D2R_ROUND:-setup}"
JOBS=""
NO_OPEN=0
CHECK_ONLY=0

if [ $# -gt 0 ] && [ "${1#-}" = "$1" ]; then
    GAME_DIR="$1"
    shift
fi

while [ $# -gt 0 ]; do
    case "$1" in
        --game-dir)    need_val "$@"; GAME_DIR="$2"; shift 2 ;;
        --target)      need_val "$@"; TARGET="$2"; shift 2 ;;
        --udid)        need_val "$@"; UDID="$2"; shift 2 ;;
        --bundle)      need_val "$@"; BUNDLE_TGZ="$2"; shift 2 ;;
        --ffmpeg-root) need_val "$@"; FFMPEG_ROOT="$2"; shift 2 ;;
        --battlenet)   BATTLENET=1; shift ;;
        --no-ffmpeg)   NO_FFMPEG=1; shift ;;
        --round)       need_val "$@"; ROUND="$2"; shift 2 ;;
        --jobs)        need_val "$@"; JOBS="$2"; shift 2 ;;
        --no-open)     NO_OPEN=1; shift ;;
        --check-only)  CHECK_ONLY=1; shift ;;
        -h|--help)     usage ;;
        -*)            die "Unknown option: $1 (try --help)" ;;
        *)
            if [ -z "$GAME_DIR" ]; then
                GAME_DIR="$1"
                shift
            else
                die "Unexpected argument: $1 (try --help)"
            fi
            ;;
    esac
done

case "$ROUND" in
    ""|.*|*/*|*[!A-Za-z0-9._-]*) die "--round must be a plain name, got: $ROUND" ;;
esac

OS="$(uname -s)"
if [ -z "$TARGET" ]; then
    case "$OS" in
        Darwin) TARGET="mac" ;;
        Linux)  TARGET="linux" ;;
        *)      die "Unsupported OS '$OS' — specify --target" ;;
    esac
fi

case "$TARGET" in
    mac|linux|ios-sim|ios-device) ;;
    *) die "Invalid --target '$TARGET' (expected: mac, linux, ios-sim, ios-device)" ;;
esac

if [ "$OS" = "Linux" ] && [ "$TARGET" != "linux" ]; then
    die "--target $TARGET requires macOS with Xcode"
fi
if [ "$OS" = "Darwin" ] && [ "$TARGET" = "linux" ]; then
    die "--target linux is only supported on Linux hosts"
fi

# Resolve saved .game-dir if omitted.
if [ -z "$GAME_DIR" ] && [ -f "$REPO/.game-dir" ]; then
    GAME_DIR="$(cat "$REPO/.game-dir" 2>/dev/null || true)"
fi
if [ -z "$GAME_DIR" ]; then
    die "Missing Diablo II 1.14d folder. Run: ./setup.sh /path/to/DiabloII"
fi
if [ -f "$GAME_DIR" ]; then
    GAME_DIR="$(dirname "$GAME_DIR")"
fi
[ -d "$GAME_DIR" ] || die "Game directory does not exist: $GAME_DIR"
GAME_DIR="$(cd "$GAME_DIR" && pwd)"

if [ -n "$BUNDLE_TGZ" ]; then
    [ -f "$BUNDLE_TGZ" ] || die "Bundle archive not found: $BUNDLE_TGZ"
    [ -f "${BUNDLE_TGZ}.MANIFEST.json" ] || die "Missing bundle manifest: ${BUNDLE_TGZ}.MANIFEST.json"
    BUNDLE_TGZ="$(cd "$(dirname "$BUNDLE_TGZ")" && pwd)/$(basename "$BUNDLE_TGZ")"
fi

# Pick memory-safe default compile concurrency (~1.5 GiB peak per -O2 shard).
if [ -z "$JOBS" ]; then
    if [ "$OS" = "Darwin" ]; then
        ncpu="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
        ram_gb="$(sysctl -n hw.memsize 2>/dev/null | awk '{printf "%d", $1/1073741824}' || echo 8)"
    else
        ncpu="$(nproc 2>/dev/null || echo 4)"
        ram_gb="$(awk '/MemTotal:/ {printf "%d", $2/1048576}' /proc/meminfo 2>/dev/null || echo 8)"
    fi
    half_cpu=$(( ncpu / 2 ))
    [ "$half_cpu" -ge 1 ] || half_cpu=1
    ram_jobs=$(( ram_gb / 2 ))
    [ "$ram_jobs" -ge 1 ] || ram_jobs=1
    JOBS="$half_cpu"
    [ "$ram_jobs" -lt "$JOBS" ] && JOBS="$ram_jobs"
    [ "$JOBS" -le 8 ] || JOBS=8
fi
case "$JOBS" in
    [1-9]|[1-9][0-9]) ;;
    *) die "--jobs must be an integer 1..99, got: $JOBS" ;;
esac

sha256_file() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | awk '{print $1}'
    else
        shasum -a 256 "$1" | awk '{print $1}'
    fi
}

find_ci_file() {
    local dir="$1" target="$2" f=""
    while IFS= read -r f; do
        printf '%s' "$f"
        return 0
    done < <(find "$dir" -maxdepth 1 \( -type f -o -type l \) -iname "$target" 2>/dev/null)
    return 1
}

is_lift_complete() {
    local d="$1"
    [ -f "$d/game_protos.h" ] \
        && [ -f "$d/targets.c" ] \
        && [ -f "$d/contracts.c" ] \
        && [ -f "$d/game_thunks.c" ] \
        && [ -f "$d/game_000.c" ]
}

# ── Step 1: Toolchain check ─────────────────────────────────────────────────
step "1. Checking toolchain ($TARGET on $OS)"

LINUX_SDL3_PROVIDER="find_package"
LINUX_HAS_FFMPEG=0
MAC_CC=""

if [ "$OS" = "Darwin" ]; then
    for p in /opt/homebrew/bin /usr/local/bin; do
        case ":$PATH:" in
            *":$p:"*) ;;
            *) [ -d "$p" ] && PATH="$p:$PATH" ;;
        esac
    done
    export PATH

    if ! command -v brew >/dev/null 2>&1; then
        if [ "$CHECK_ONLY" -eq 1 ]; then
            warn "Homebrew not found (install from https://brew.sh for cmake/ninja)"
        else
            die "Homebrew is required on macOS. Install it from https://brew.sh and re-run."
        fi
    else
        missing_brew=()
        command -v cmake >/dev/null 2>&1 || missing_brew+=(cmake)
        command -v ninja >/dev/null 2>&1 || missing_brew+=(ninja)
        command -v python3 >/dev/null 2>&1 || missing_brew+=(python@3)
        if [ "${#missing_brew[@]}" -gt 0 ]; then
            if [ "$CHECK_ONLY" -eq 1 ]; then
                warn "Missing Homebrew packages: ${missing_brew[*]}"
            else
                info "Installing Homebrew tools: ${missing_brew[*]}"
                brew install "${missing_brew[@]}"
            fi
        fi
    fi

    if [ "$TARGET" = "ios-sim" ] || [ "$TARGET" = "ios-device" ]; then
        if ! xcodebuild -version >/dev/null 2>&1; then
            die "Full Xcode.app is required for $TARGET (run: sudo xcode-select -s /Applications/Xcode.app)"
        fi
        ok "$(xcodebuild -version | head -n 1)"
    fi
    command -v cmake >/dev/null 2>&1 && ok "$(cmake --version | head -n 1)"
    command -v python3 >/dev/null 2>&1 && ok "$(python3 --version)"
else
    missing_linux=()
    command -v python3 >/dev/null 2>&1 || missing_linux+=(python3)
    command -v cmake >/dev/null 2>&1 || missing_linux+=(cmake)
    command -v pkg-config >/dev/null 2>&1 || missing_linux+=(pkg-config)
    if command -v cc >/dev/null 2>&1; then
        MAC_CC="cc"
    elif command -v gcc >/dev/null 2>&1; then
        MAC_CC="gcc"
    elif command -v clang >/dev/null 2>&1; then
        MAC_CC="clang"
    else
        missing_linux+=(clang/gcc)
    fi

    if [ -n "$MAC_CC" ]; then
        if ! printf '#include <zlib.h>\nint main(void){return 0;}\n' | "$MAC_CC" -x c - -o /dev/null -lz >/dev/null 2>&1; then
            missing_linux+=(zlib-dev)
        fi
        if ! printf '#include <bzlib.h>\nint main(void){return 0;}\n' | "$MAC_CC" -x c - -o /dev/null -lbz2 >/dev/null 2>&1; then
            missing_linux+=(libbz2-dev)
        fi
    fi

    if [ "${#missing_linux[@]}" -gt 0 ]; then
        warn "Missing Linux build dependencies: ${missing_linux[*]}"
        info "Ubuntu/Debian: sudo apt install build-essential cmake ninja-build python3 pkg-config zlib1g-dev libbz2-dev libsdl3-dev"
        info "Arch Linux:    sudo pacman -S base-devel cmake ninja python pkgconf zlib bzip2 sdl3"
        info "Fedora:        sudo dnf install @development-tools cmake ninja-build python3 pkgconf-pkg-config zlib-devel bzip2-devel SDL3-devel"
        [ "$CHECK_ONLY" -eq 1 ] || die "Install the missing packages above and re-run setup.sh."
    fi

    if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists "sdl3 >= 3.2" 2>/dev/null; then
        LINUX_SDL3_PROVIDER="find_package"
        ok "SDL3 system package detected ($(pkg-config --modversion sdl3 2>/dev/null || echo ok))"
    elif cmake --find-package -DNAME=SDL3 -DCOMPILER_ID=GNU -DLANGUAGE=C -DMODE=EXIST >/dev/null 2>&1; then
        rm -rf "$PWD/CMakeFiles" 2>/dev/null || true
        LINUX_SDL3_PROVIDER="find_package"
        ok "SDL3 CMake package detected"
    else
        rm -rf "$PWD/CMakeFiles" 2>/dev/null || true
        LINUX_SDL3_PROVIDER="fetch"
        info "System SDL3 >= 3.2 not found — CMake will fetch SDL3 statically."
    fi

    if [ "$NO_FFMPEG" -eq 0 ] && command -v pkg-config >/dev/null 2>&1 \
       && pkg-config --exists libavformat libavcodec libavutil libswscale libswresample 2>/dev/null; then
        LINUX_HAS_FFMPEG=1
        ok "FFmpeg libraries detected for Bink cinematics"
    fi
fi

# ── Step 2: Game data validation ────────────────────────────────────────────
step "2. Checking Diablo II 1.14d game files in $GAME_DIR"

EXPECTED_GAME_EXE_SHA="631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
REQUIRED_FILES=(
    Game.exe
    d2data.mpq
    d2char.mpq
    d2exp.mpq
    d2sfx.mpq
    d2speech.mpq
    d2music.mpq
    d2xmusic.mpq
    d2xtalk.mpq
    patch_d2.mpq
    D2.LNG
)
OPTIONAL_FILES=(d2video.mpq d2xvideo.mpq)

MISSING_FILES=()
FOUND_GAME_EXE=""

for name in "${REQUIRED_FILES[@]}"; do
    found="$(find_ci_file "$GAME_DIR" "$name" || true)"
    if [ -z "$found" ] || [ ! -s "$found" ]; then
        MISSING_FILES+=("$name")
    else
        [ "$name" = "Game.exe" ] && FOUND_GAME_EXE="$found"
    fi
done

if [ "${#MISSING_FILES[@]}" -gt 0 ]; then
    warn "Missing required 1.14d files: ${MISSING_FILES[*]}"
    info "Required set: ${REQUIRED_FILES[*]}"
    info "If your folder has an older patch or needs MPQ repair, see: python3 tools/first_run/restore_game_data.py --help"
    [ "$CHECK_ONLY" -eq 1 ] && exit 1
    die "Incomplete Diablo II 1.14d directory: $GAME_DIR"
fi

GAME_EXE_SHA="$(sha256_file "$FOUND_GAME_EXE")"
if [ "$GAME_EXE_SHA" = "$EXPECTED_GAME_EXE_SHA" ]; then
    ok "All 11 required 1.14d files present (Game.exe SHA-256 verified)"
else
    warn "Game.exe SHA-256 ($GAME_EXE_SHA) differs from pinned retail 1.14d ($EXPECTED_GAME_EXE_SHA)."
    info "Proceeding, though non-1.14d images are unsupported."
fi

for opt in "${OPTIONAL_FILES[@]}"; do
    if find_ci_file "$GAME_DIR" "$opt" >/dev/null 2>&1; then
        ok "Optional cinematics present: $opt"
    else
        info "Optional cinematics archive not found: $opt (game runs without it)"
    fi
done

ROUND_DIR="$REPO/build/$ROUND"
LIFT_DIR="$ROUND_DIR/lift"
LIFT_SRC="$LIFT_DIR/game/src"

CACHED_LIFT=""
if is_lift_complete "$LIFT_SRC"; then
    CACHED_LIFT="$LIFT_SRC"
elif is_lift_complete "$REPO/build/w94-100pct/lift/game/src"; then
    CACHED_LIFT="$REPO/build/w94-100pct/lift/game/src"
fi

if [ "$CHECK_ONLY" -eq 1 ]; then
    step "Check summary"
    if [ -n "$BUNDLE_TGZ" ]; then
        ok "Pre-exported game bundle ready: $BUNDLE_TGZ"
    elif [ -n "$CACHED_LIFT" ]; then
        ok "Cached lifted C11 game sources ready: $CACHED_LIFT"
    else
        info "No cached lift yet — normal setup will run headless Ghidra + lift into build/$ROUND/lift/"
    fi
    ok "Ready for ./setup.sh --target $TARGET \"$GAME_DIR\""
    exit 0
fi

# ── Step 3: Stage Game.exe + obtain lifted C11 sources ──────────────────────
step "3. Preparing native C11 game sources (round: $ROUND)"

mkdir -p "$ROUND_DIR"
STAGED_GAME_EXE="$ROUND_DIR/game-image/Game.exe"
if [ ! -f "$STAGED_GAME_EXE" ] || [ "$(sha256_file "$STAGED_GAME_EXE")" != "$GAME_EXE_SHA" ]; then
    mkdir -p "$(dirname "$STAGED_GAME_EXE")"
    cp -f "$FOUND_GAME_EXE" "$STAGED_GAME_EXE"
fi

ensure_ghidra_env() {
    local base="${GHIDRA_BASE:-$HOME/.local/share/ghidra-agent}"
    local g_dir="${GHIDRA_INSTALL_DIR:-$base/ghidra_12.1.4_PUBLIC}"
    local j_dir="${JAVA_HOME:-$base/jdk}"
    local v_dir="${GHIDRA_VENV:-$base/venv}"
    mkdir -p "$base"

    if [ ! -d "$g_dir" ]; then
        info "Ghidra 12.1.4 not found at $g_dir — downloading official NSA release..."
        local url
        url="$(python3 - <<'PYEOF'
import json, urllib.request
fallback = "https://github.com/NationalSecurityAgency/ghidra/releases/download/Ghidra_12.1.4_build/ghidra_12.1.4_PUBLIC_20260921.zip"
try:
    req = urllib.request.Request(
        "https://api.github.com/repos/NationalSecurityAgency/ghidra/releases/tags/Ghidra_12.1.4_build",
        headers={"Accept": "application/vnd.github+json", "User-Agent": "d2-recomp-setup"})
    with urllib.request.urlopen(req, timeout=20) as resp:
        data = json.load(resp)
    for asset in data.get("assets", []):
        name = asset.get("name", "")
        if name.startswith("ghidra_12.1.4_PUBLIC_") and name.endswith(".zip"):
            print(asset["browser_download_url"])
            raise SystemExit(0)
except Exception:
    pass
print(fallback)
PYEOF
)"
        local zip_path="$base/ghidra_12.1.4.zip"
        curl -fL --retry 3 -o "$zip_path" "$url"
        local tmp_g="$base/ghidra_unpack"
        rm -rf "$tmp_g"
        mkdir -p "$tmp_g"
        if command -v unzip >/dev/null 2>&1; then
            unzip -q "$zip_path" -d "$tmp_g"
        else
            python3 -m zipfile -e "$zip_path" "$tmp_g"
        fi
        local unpacked=""
        for d in "$tmp_g"/ghidra_*; do
            [ -d "$d" ] && { unpacked="$d"; break; }
        done
        [ -n "$unpacked" ] || die "Failed to unpack Ghidra archive from $url"
        rm -rf "$g_dir"
        mv "$unpacked" "$g_dir"
        rm -rf "$tmp_g" "$zip_path"
        ok "Installed Ghidra 12.1.4 to $g_dir"
    fi

    if [ ! -x "$j_dir/bin/java" ]; then
        if [ "$OS" = "Darwin" ] && [ -x "/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home/bin/java" ]; then
            j_dir="/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home"
        else
            local jdk_os jdk_arch
            case "$OS" in
                Darwin) jdk_os="mac" ;;
                Linux)  jdk_os="linux" ;;
            esac
            case "$(uname -m)" in
                arm64|aarch64) jdk_arch="aarch64" ;;
                x86_64|amd64)  jdk_arch="x64" ;;
                *) die "Unsupported CPU architecture for Temurin JDK 21: $(uname -m)" ;;
            esac
            info "JDK 21 not found — downloading Eclipse Temurin 21 ($jdk_os/$jdk_arch)..."
            local jdk_tgz="$base/temurin21.tar.gz"
            local tmp_j="$base/jdk_unpack"
            curl -fL --retry 3 -o "$jdk_tgz" \
                "https://api.adoptium.net/v3/binary/latest/21/ga/${jdk_os}/${jdk_arch}/jdk/hotspot/normal/eclipse"
            rm -rf "$tmp_j"
            mkdir -p "$tmp_j"
            tar -xzf "$jdk_tgz" -C "$tmp_j"
            local home_cand=""
            for d in "$tmp_j"/*; do
                if [ -x "$d/Contents/Home/bin/java" ]; then
                    home_cand="$d/Contents/Home"
                    break
                elif [ -x "$d/bin/java" ]; then
                    home_cand="$d"
                    break
                fi
            done
            [ -x "$home_cand/bin/java" ] || die "Failed to locate bin/java inside Temurin archive"
            rm -rf "$j_dir"
            mv "$home_cand" "$j_dir"
            rm -rf "$tmp_j" "$jdk_tgz"
            ok "Installed JDK 21 to $j_dir"
        fi
    fi

    if [ ! -x "$v_dir/bin/pyghidra" ]; then
        info "Creating PyGhidra Python virtualenv at $v_dir..."
        python3 -m venv "$v_dir"
        "$v_dir/bin/python" -m pip install --upgrade pip >/dev/null
        "$v_dir/bin/python" -m pip install "pyghidra>=2.0.0"
        ok "Installed pyghidra into $v_dir"
    fi

    export GHIDRA_INSTALL_DIR="$g_dir"
    export JAVA_HOME="$j_dir"
    export GHIDRA_VENV="$v_dir"
    export MAXMEM="${MAXMEM:-16G}"
}

if [ -n "$BUNDLE_TGZ" ]; then
    if [ "$TARGET" = "mac" ] || [ "$TARGET" = "linux" ]; then
        BUNDLE_UNPACK="$ROUND_DIR/game-bundle"
        bundle_sha="$(sha256_file "$BUNDLE_TGZ")"
        if [ -f "$BUNDLE_UNPACK/Game.exe" ] && [ "$(cat "$ROUND_DIR/game-bundle.sha256" 2>/dev/null || true)" = "$bundle_sha" ]; then
            ok "Reusing unpacked game bundle at $BUNDLE_UNPACK"
        else
            info "Unpacking $BUNDLE_TGZ..."
            rm -rf "$BUNDLE_UNPACK" "$ROUND_DIR/bundle-tmp" "$ROUND_DIR/game-bundle.sha256"
            mkdir -p "$ROUND_DIR/bundle-tmp"
            tar -xzf "$BUNDLE_TGZ" -C "$ROUND_DIR/bundle-tmp"
            [ -d "$ROUND_DIR/bundle-tmp/game-bundle" ] || die "Bundle archive has no game-bundle/ directory"
            mv "$ROUND_DIR/bundle-tmp/game-bundle" "$BUNDLE_UNPACK"
            rmdir "$ROUND_DIR/bundle-tmp"
            printf '%s\n' "$bundle_sha" > "$ROUND_DIR/game-bundle.sha256"
        fi
        LIFT_SRC="$BUNDLE_UNPACK"
    else
        ok "Using supplied game bundle: $BUNDLE_TGZ"
    fi
elif [ -n "$CACHED_LIFT" ]; then
    LIFT_SRC="$CACHED_LIFT"
    ok "Reusing lifted C11 sources: $LIFT_SRC"
else
    ensure_ghidra_env
    mkdir -p "$LIFT_DIR"
    ghidra_proj="d2r_${ROUND//[^A-Za-z0-9_]/_}"

    if [ ! -f "$LIFT_DIR/baseline_meta.json" ]; then
        info "Running Ghidra baseline analysis (first run takes a few minutes)..."
        "$REPO/tools/ghidra/run_headless.sh" -k "$ghidra_proj" "$STAGED_GAME_EXE" "$LIFT_DIR/baseline_meta.json"
    fi
    if [ ! -f "$LIFT_DIR/seeds.json" ]; then
        info "Discovering Indirect/Callback function seeds..."
        python3 "$REPO/tools/recomp/boot_trace.py" codeptrs --code "$LIFT_DIR/baseline_meta.json" "$STAGED_GAME_EXE" -o "$LIFT_DIR/seeds.json"
    fi
    if [ ! -f "$LIFT_DIR/pcode.jsonl" ] || [ ! -f "$LIFT_DIR/meta.json" ]; then
        info "Exporting full P-code IR from Ghidra..."
        rm -f "$LIFT_DIR/meta.json" "$LIFT_DIR/pcode.jsonl" "$LIFT_DIR/summary.txt" "$LIFT_DIR/seed_failed.json"
        "$REPO/tools/ghidra/run_headless.sh" -k "$ghidra_proj" "$STAGED_GAME_EXE" \
            "$REPO/tools/ghidra/seed_functions.py" \
            "$LIFT_DIR/seeds.json" "$LIFT_DIR/meta.json" "$LIFT_DIR/pcode.jsonl" "$LIFT_DIR/summary.txt"
        grep -q "d2r-seed: \[OK\]" "$LIFT_DIR/summary.txt" 2>/dev/null \
            || die "Ghidra seed export failed — inspect $LIFT_DIR/summary.txt"
    fi
    if ! is_lift_complete "$LIFT_SRC"; then
        info "Translating 14,600+ functions into standalone C11 shards..."
        python3 "$REPO/tools/recomp/build_game.py" \
            --pcode "$LIFT_DIR/pcode.jsonl" \
            --meta "$LIFT_DIR/meta.json" \
            --no-supplement \
            --image "$STAGED_GAME_EXE" \
            --out "$LIFT_DIR/game" \
            --opt -O2 \
            --lift-only \
            --guest-hook 0x00467a10 \
            -j "$JOBS"
    fi
    is_lift_complete "$LIFT_SRC" || die "Lift output incomplete at $LIFT_SRC"
    ok "Generated lifted C11 shards at $LIFT_SRC"
fi

# ── Step 4: Optional Battle.net setup ───────────────────────────────────────
OPTIONAL_CMAKE=()
if [ -n "${D2R_OPENSSL_ROOT:-}" ]; then
    OPTIONAL_CMAKE+=("-DOPENSSL_ROOT_DIR=$D2R_OPENSSL_ROOT" "-DCMAKE_PREFIX_PATH=$D2R_OPENSSL_ROOT")
elif [ "$OS" = "Darwin" ] && command -v brew >/dev/null 2>&1 && brew --prefix openssl@3 >/dev/null 2>&1; then
    o_root="$(brew --prefix openssl@3)"
    if [ -d "$o_root" ]; then
        OPTIONAL_CMAKE+=("-DOPENSSL_ROOT_DIR=$o_root")
        [ -f "$o_root/lib/libcrypto.a" ] && OPTIONAL_CMAKE+=("-DOPENSSL_USE_STATIC_LIBS=ON")
    fi
fi
if [ -n "${D2R_CHECKREV_LIB:-}" ] && [ -n "${D2R_CHECKREV_SHA256:-}" ]; then
    OPTIONAL_CMAKE+=("-DD2R_CHECKREV_LIB=$D2R_CHECKREV_LIB" "-DD2R_CHECKREV_SHA256=$D2R_CHECKREV_SHA256")
fi
if [ -n "${D2R_WARDEN_MAIEV_LIB:-}" ] && [ -n "${D2R_WARDEN_MAIEV_SHA256:-}" ]; then
    OPTIONAL_CMAKE+=("-DD2R_WARDEN_MAIEV_LIB=$D2R_WARDEN_MAIEV_LIB" "-DD2R_WARDEN_MAIEV_SHA256=$D2R_WARDEN_MAIEV_SHA256")
fi

if [ "$BATTLENET" -eq 1 ]; then
    step "4. Checking Battle.net CD keys & configuration"
    key_out="$(python3 "$REPO/tools/bnet/cdkey.py" show --game-dir "$GAME_DIR" 2>&1 || true)"
    printf '  %s\n' "$key_out"
    if printf '%s' "$key_out" | grep -qiE "missing|none|not installed" && [ -t 0 ] && [ -r /dev/tty ]; then
        printf "\n  Install your 16- or 26-character Diablo II + LoD CD keys into your local MPQs now? [y/N] "
        read -r ans < /dev/tty || ans="n"
        if [ "$ans" = "y" ] || [ "$ans" = "Y" ]; then
            python3 "$REPO/tools/bnet/cdkey.py" install --game-dir "$GAME_DIR" < /dev/tty
        fi
    fi
    info "Battle.net wiring reference: $REPO/docs/platform/BATTLENET.md"
fi

# Helper: package portable game-bundle.tar.gz for Apple iOS scripts on Darwin or Linux.
pack_portable_bundle() {
    local src_dir="$1" exe_path="$2" out_dir="$3"
    mkdir -p "$out_dir"
    local stamp
    stamp="$(date -u +%Y%m%dT%H%M%SZ)"
    local tgz="$out_dir/game-bundle-$stamp.tar.gz"
    python3 - "$src_dir" "$exe_path" "$tgz" "$stamp" <<'PYEOF'
import glob, hashlib, json, os, shutil, sys, tarfile, tempfile

src_dir, exe_path, tgz_path, stamp = sys.argv[1:5]
man_outer_path = tgz_path + ".MANIFEST.json"

def sha256(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest(), os.path.getsize(p)

img_sha, img_sz = sha256(exe_path)
ver = "1.14d" if img_sha == "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf" else "1.14b"

files_to_pack = []
for pattern in ("game_[0-9]*.c", "world_*.c"):
    files_to_pack.extend(sorted(glob.glob(os.path.join(src_dir, pattern))))
shards = len(glob.glob(os.path.join(src_dir, "game_[0-9]*.c")))
overrides = len(glob.glob(os.path.join(src_dir, "world_*.c")))
for req in ("game_thunks.c", "targets.c", "contracts.c", "game_protos.h"):
    p = os.path.join(src_dir, req)
    if not os.path.isfile(p):
        raise SystemExit(f"missing {p}")
    files_to_pack.append(p)

with tempfile.TemporaryDirectory() as tmp:
    stage = os.path.join(tmp, "game-bundle")
    os.makedirs(stage)
    shutil.copy2(exe_path, os.path.join(stage, "Game.exe"))
    for p in files_to_pack:
        shutil.copy2(p, os.path.join(stage, os.path.basename(p)))
    inner_files = {}
    for fn in sorted(os.listdir(stage)):
        fp = os.path.join(stage, fn)
        s, z = sha256(fp)
        inner_files[fn] = {"sha256": s, "size_bytes": z}
    with open(os.path.join(stage, "MANIFEST.json"), "w") as f:
        json.dump({"schema_version": 1, "game_version": ver, "files": inner_files}, f, indent=2)
    with tarfile.open(tgz_path, "w:gz", compresslevel=1) as tf:
        tf.add(stage, arcname="game-bundle")

t_sha, t_sz = sha256(tgz_path)
with open(man_outer_path, "w") as f:
    json.dump({
        "schema_version": 1,
        "tarball": os.path.basename(tgz_path),
        "tarball_sha256": t_sha,
        "tarball_size_bytes": t_sz,
        "game_version": ver,
        "game_exe_sha256": img_sha,
        "shard_count": shards,
        "override_count": overrides,
        "created_utc": stamp,
    }, f, indent=2)
PYEOF
    printf '%s' "$tgz"
}

stage_game_data() {
    local dst="$1"
    mkdir -p "$dst"
    local f
    for name in "${REQUIRED_FILES[@]}" "${OPTIONAL_FILES[@]}"; do
        f="$(find_ci_file "$GAME_DIR" "$name" || true)"
        [ -n "$f" ] || continue
        if [ "$OS" = "Darwin" ]; then
            cp -c -f "$f" "$dst/$name" 2>/dev/null || cp -f "$f" "$dst/$name"
        else
            cp -f "$f" "$dst/$name"
        fi
    done
}

# ── Step 5: Build & install target ──────────────────────────────────────────
step "5. Building D2 Recomp ($TARGET, jobs=$JOBS, round=$ROUND)"

case "$TARGET" in
    linux)
        BUILD_DIR="$ROUND_DIR/linux"
        GEN_ARGS=()
        command -v ninja >/dev/null 2>&1 && GEN_ARGS=(-G Ninja)
        CMAKE_ARGS=(
            "${GEN_ARGS[@]}"
            -S "$REPO/platform/apple"
            -B "$BUILD_DIR"
            -DCMAKE_BUILD_TYPE=RelWithDebInfo
            -DD2R_SDL3_PROVIDER="$LINUX_SDL3_PROVIDER"
            -DD2R_APPLE_CORE_ONLY=ON
            -DD2R_APPLE_BUILD_CHECKS=OFF
            -DD2R_APPLE_BUILD_MPQ=ON
            -DD2R_APPLE_BUILD_RESOURCES=ON
            -DD2R_APPLE_BUILD_PRIMARY_HOST=ON
            -DD2R_APPLE_GAME=ON
            -DD2R_APPLE_GAME_LAUNCH=ON
            -DD2R_GAME_VERSION=auto
            -DD2R_GAME_SOURCE_DIR="$LIFT_SRC"
            -DD2R_GAME_IMAGE="$STAGED_GAME_EXE"
            -DD2R_GAME_COMPILE_JOBS="$JOBS"
            "${OPTIONAL_CMAKE[@]}"
        )
        if [ "$NO_FFMPEG" -eq 0 ] && [ "$LINUX_HAS_FFMPEG" -eq 1 ]; then
            CMAKE_ARGS+=(-DD2R_APPLE_FFMPEG=ON)
        fi
        cmake "${CMAKE_ARGS[@]}"
        cmake --build "$BUILD_DIR" --target d2r-playhost --parallel "$JOBS"

        PLAYHOST="$BUILD_DIR/d2r-playhost"
        [ -x "$PLAYHOST" ] || die "Expected binary missing: $PLAYHOST"
        LAUNCHER="$ROUND_DIR/play-d2.sh"
        extra_bnet=""
        [ "$BATTLENET" -eq 1 ] && extra_bnet=" --battlenet"
        cat > "$LAUNCHER" <<EOF
#!/usr/bin/env bash
exec "$PLAYHOST" --glide --audio --game-dir "$GAME_DIR"$extra_bnet "\$@"
EOF
        chmod +x "$LAUNCHER"
        ok "Built d2r-playhost -> $LAUNCHER"
        if [ "$NO_OPEN" -eq 0 ]; then
            step "Launching D2 Recomp"
            exec "$LAUNCHER"
        fi
        ;;

    mac)
        BUILD_DIR="$ROUND_DIR/apple/macos"
        CMAKE_ARGS=(
            -G Ninja
            -S "$REPO/platform/apple"
            -B "$BUILD_DIR"
            -DCMAKE_OSX_ARCHITECTURES=arm64
            -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
            -DCMAKE_BUILD_TYPE=RelWithDebInfo
            -DD2R_SDL3_PROVIDER=fetch
            -DD2R_APPLE_CORE_ONLY=OFF
            -DD2R_APPLE_BUILD_CHECKS=OFF
            -DD2R_APPLE_BUILD_MPQ=ON
            -DD2R_APPLE_BUILD_RESOURCES=ON
            -DD2R_APPLE_BUILD_PRIMARY_HOST=ON
            -DD2R_APPLE_GAME=ON
            -DD2R_APPLE_GAME_LAUNCH=ON
            -DD2R_GAME_VERSION=auto
            -DD2R_GAME_SOURCE_DIR="$LIFT_SRC"
            -DD2R_GAME_IMAGE="$STAGED_GAME_EXE"
            -DD2R_GAME_COMPILE_JOBS="$JOBS"
            "${OPTIONAL_CMAKE[@]}"
        )
        if [ "$NO_FFMPEG" -eq 0 ]; then
            if [ -n "$FFMPEG_ROOT" ]; then
                [ -d "$FFMPEG_ROOT" ] || die "--ffmpeg-root is not a directory: $FFMPEG_ROOT"
                CMAKE_ARGS+=(-DD2R_APPLE_FFMPEG=ON -DD2R_FFMPEG_ROOT="$FFMPEG_ROOT")
            else
                local_ff_dir="$ROUND_DIR/apple/ffmpeg-macos"
                if [ ! -f "$local_ff_dir/lib/libavcodec.dylib" ]; then
                    info "Building sandbox-safe LGPL FFmpeg (macOS arm64)..."
                    "$REPO/platform/apple/scripts/build_ios_ffmpeg.sh" \
                        --round "$ROUND" --targets macos --jobs "$JOBS"
                fi
                CMAKE_ARGS+=(-DD2R_APPLE_FFMPEG=ON -DD2R_FFMPEG_ROOT="$local_ff_dir")
            fi
        fi
        cmake "${CMAKE_ARGS[@]}"
        cmake --build "$BUILD_DIR" --target d2r-macos --parallel "$JOBS"

        BUILT_APP="$BUILD_DIR/d2r-macos.app"
        [ -d "$BUILT_APP" ] || die "Expected macOS app bundle missing: $BUILT_APP"

        if [ -d "$BUILT_APP/Contents/Frameworks" ]; then
            for fw in "$BUILT_APP/Contents/Frameworks"/*.dylib; do
                [ -e "$fw" ] || continue
                codesign --force --sign - --timestamp=none "$fw"
            done
        fi
        codesign --force --sign - --timestamp=none \
            --entitlements "$REPO/platform/apple/entitlements-macos.plist" \
            "$BUILT_APP"

        APP_DST="/Applications/D2 Recomp.app"
        if [ -w "/Applications" ]; then
            rm -rf "$APP_DST"
            ditto "$BUILT_APP" "$APP_DST"
        else
            mkdir -p "$HOME/Applications"
            APP_DST="$HOME/Applications/D2 Recomp.app"
            rm -rf "$APP_DST"
            ditto "$BUILT_APP" "$APP_DST"
        fi

        MAC_GAMEDATA="$HOME/Library/Containers/com.d2recomp.d2r-macos/Data/Library/Application Support/com.d2recomp.d2r-macos/GameData"
        stage_game_data "$MAC_GAMEDATA"
        ok "Installed to $APP_DST"
        ok "Game files staged to $MAC_GAMEDATA"
        if [ "$NO_OPEN" -eq 0 ]; then
            step "Opening D2 Recomp"
            open "$APP_DST"
        fi
        ;;

    ios-sim|ios-device)
        if [ -z "$BUNDLE_TGZ" ]; then
            info "Packaging C11 shards into build/$ROUND/transfer/..."
            BUNDLE_TGZ="$(pack_portable_bundle "$LIFT_SRC" "$STAGED_GAME_EXE" "$ROUND_DIR/transfer")"
            ok "Created bundle: $BUNDLE_TGZ"
        fi

        SCRIPT_ARGS=(--round "$ROUND" --bundle "$BUNDLE_TGZ" --jobs "$JOBS")

        if [ "$NO_FFMPEG" -eq 0 ]; then
            local_ff_target="sim"
            local_ff_dir="$ROUND_DIR/apple/ffmpeg-ios-sim"
            if [ "$TARGET" = "ios-device" ]; then
                local_ff_target="device"
                local_ff_dir="$ROUND_DIR/apple/ffmpeg-ios-device"
            fi
            if [ -n "$FFMPEG_ROOT" ]; then
                SCRIPT_ARGS+=(--ffmpeg-root "$FFMPEG_ROOT")
            else
                if [ ! -f "$local_ff_dir/lib/libavcodec.dylib" ]; then
                    info "Cross-compiling LGPL FFmpeg ($local_ff_target)..."
                    "$REPO/platform/apple/scripts/build_ios_ffmpeg.sh" \
                        --round "$ROUND" --targets "$local_ff_target" --jobs "$JOBS"
                fi
                SCRIPT_ARGS+=(--ffmpeg-root "$local_ff_dir")
            fi
        fi

        if [ -n "$UDID" ]; then
            SCRIPT_ARGS+=(--udid "$UDID" --game-dir "$GAME_DIR")
            [ "$NO_OPEN" -eq 0 ] && SCRIPT_ARGS+=(--launch)
        else
            warn "No --udid specified; building the app without installing to a simulator/device."
            if [ "$TARGET" = "ios-sim" ]; then
                info "List simulators with: xcrun simctl list devices available"
            else
                info "List devices with: xcrun devicectl list devices"
            fi
        fi

        if [ "$TARGET" = "ios-sim" ]; then
            "$REPO/platform/apple/scripts/ios_sim_build.sh" "${SCRIPT_ARGS[@]}"
        else
            "$REPO/platform/apple/scripts/ios_device_build.sh" "${SCRIPT_ARGS[@]}"
        fi
        ;;
esac
