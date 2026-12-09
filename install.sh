#!/usr/bin/env bash
# install.sh — One-command bootstrap installer for D2 Recomp.
#
# Usage:
#   curl -fsSL https://raw.githubusercontent.com/TheAndersMadsen/d2-recomp/main/install.sh | bash
#   curl -fsSL ... | bash -s -- --target ios-sim --udid <UDID>
#
# Clones (or updates) D2 Recomp into $HOME/d2-recomp (override with D2_RECOMP_DIR),
# asks for your Diablo II: Lord of Destruction 1.14d folder, and runs setup.sh.
set -euo pipefail

REPO_URL="${D2_RECOMP_REPO:-https://github.com/TheAndersMadsen/d2-recomp.git}"
DIR="${D2_RECOMP_DIR:-$HOME/d2-recomp}"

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

banner() {
    printf "\n${BOLD}${GOLD}  D2 Recomp Installer${NC}\n"
    printf "  ${DIM}Diablo II: Lord of Destruction (1.14d) — native static recompilation${NC}\n\n"
}

info() { printf "  ${DIM}->${NC} %s\n" "$*"; }
ok()   { printf "  ${GREEN}OK${NC} %s\n" "$*"; }
warn() { printf "  ${GOLD}NOTE${NC} %s\n" "$*" >&2; }
err()  { printf "\n  ${RED}ERROR:${NC} %s\n\n" "$*" >&2; }

clean_path() {
    local p="$1"
    # Trim leading/trailing ASCII whitespace (drag-and-drop often adds a trailing space).
    p="${p#"${p%%[![:space:]]*}"}"
    p="${p%"${p##*[![:space:]]}"}"
    # Strip matching surrounding quotes.
    case "$p" in
        \"*\") p="${p#\"}"; p="${p%\"}" ;;
        \'*\') p="${p#\'}"; p="${p%\'}" ;;
    esac
    # Unescape backslash-escaped characters inserted by shells on drag-and-drop.
    p="$(printf '%s' "$p" | sed -e 's/\\\(.\)/\1/g')"
    # Expand leading tilde.
    case "$p" in
        "~")   p="$HOME" ;;
        "~/"*) p="$HOME/${p#~/}" ;;
    esac
    printf '%s' "$p"
}

banner

OS="$(uname -s)"
ARCH="$(uname -m)"

case "$OS" in
    Darwin)
        if [ "$ARCH" != "arm64" ]; then
            warn "Detected macOS architecture '$ARCH'. Apple builds target Apple Silicon (arm64)."
        fi
        if ! xcode-select -p >/dev/null 2>&1; then
            info "Installing Apple Xcode Command Line Tools..."
            xcode-select --install || true
            err "Finish the Apple Command Line Tools installer window, then run this command again."
            exit 1
        fi
        ;;
    Linux)
        case "$ARCH" in
            x86_64|aarch64|arm64) ;;
            *) warn "Untested Linux architecture: $ARCH" ;;
        esac
        if ! command -v git >/dev/null 2>&1; then
            err "git is required. Install it first (e.g. 'sudo apt install git' or 'sudo pacman -S git') and re-run."
            exit 1
        fi
        ;;
    *)
        err "Unsupported OS: $OS (supports Apple Silicon macOS 13+ and Linux)"
        exit 1
        ;;
esac

if [ -d "$DIR/.git" ]; then
    info "Updating existing clone at $DIR..."
    if ! git -C "$DIR" pull --ff-only >/dev/null 2>&1; then
        warn "Could not fast-forward $DIR (continuing with current checkout)."
    else
        ok "Updated $DIR"
    fi
elif [ -e "$DIR" ]; then
    err "$DIR already exists and is not a git clone. Set D2_RECOMP_DIR to another path or move it aside."
    exit 1
else
    info "Downloading D2 Recomp into $DIR..."
    git clone --depth=1 "$REPO_URL" "$DIR"
    ok "Cloned into $DIR"
fi

# Inspect CLI arguments to see if help/game-dir were supplied.
HELP_REQ=0
EXPLICIT_GAME_DIR=""
PASSTHROUGH=()

if [ $# -gt 0 ] && [ "${1#-}" = "$1" ]; then
    EXPLICIT_GAME_DIR="$1"
    shift
fi

while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help)
            HELP_REQ=1
            PASSTHROUGH+=("$1")
            shift
            ;;
        --game-dir)
            if [ $# -lt 2 ]; then
                err "--game-dir requires a path"
                exit 2
            fi
            EXPLICIT_GAME_DIR="$2"
            PASSTHROUGH+=("$1" "$2")
            shift 2
            ;;
        *)
            PASSTHROUGH+=("$1")
            shift
            ;;
    esac
done

if [ "$HELP_REQ" -eq 1 ]; then
    exec "$DIR/setup.sh" "${PASSTHROUGH[@]}"
fi

GAME_DIR="${D2_GAME_DIR:-}"
if [ -n "$EXPLICIT_GAME_DIR" ]; then
    GAME_DIR="$(clean_path "$EXPLICIT_GAME_DIR")"
elif [ -z "$GAME_DIR" ] && [ -f "$DIR/.game-dir" ]; then
    saved="$(cat "$DIR/.game-dir" 2>/dev/null || true)"
    saved="$(clean_path "$saved")"
    if [ -n "$saved" ] && [ -d "$saved" ]; then
        GAME_DIR="$saved"
        ok "Using saved Diablo II 1.14d folder: $GAME_DIR"
    fi
fi

if [ -z "$GAME_DIR" ]; then
    if [ ! -r /dev/tty ]; then
        err "No Diablo II folder provided and no interactive terminal (/dev/tty) is available."
        err "Pass the folder path as an argument: install.sh /path/to/DiabloII"
        exit 1
    fi
    printf "\n  ${BOLD}Drop your Diablo II: Lord of Destruction (1.14d) folder here${NC}\n"
    printf "  ${DIM}(or drop Game.exe / type a path and press Enter):${NC}\n\n"
    while true; do
        printf "  Folder path: "
        IFS= read -r raw_path < /dev/tty || { err "Aborted."; exit 1; }
        raw_path="$(clean_path "$raw_path")"
        [ -n "$raw_path" ] || continue
        if [ -f "$raw_path" ]; then
            raw_path="$(dirname "$raw_path")"
        fi
        if [ -d "$raw_path" ]; then
            GAME_DIR="$raw_path"
            break
        fi
        warn "Not a directory: $raw_path — try again."
    done
else
    if [ -f "$GAME_DIR" ]; then
        GAME_DIR="$(dirname "$GAME_DIR")"
    fi
    if [ ! -d "$GAME_DIR" ]; then
        err "Game folder not found: $GAME_DIR"
        exit 1
    fi
fi

GAME_DIR="$(cd "$GAME_DIR" && pwd)"
printf '%s\n' "$GAME_DIR" > "$DIR/.game-dir"

# Hand off to setup.sh; pass --game-dir only if user did not already supply it.
HAS_FLAG=0
for arg in "${PASSTHROUGH[@]}"; do
    if [ "$arg" = "--game-dir" ]; then
        HAS_FLAG=1
        break
    fi
done

if [ "$HAS_FLAG" -eq 1 ]; then
    if [ -r /dev/tty ]; then
        exec "$DIR/setup.sh" "${PASSTHROUGH[@]}" < /dev/tty
    else
        exec "$DIR/setup.sh" "${PASSTHROUGH[@]}"
    fi
else
    if [ -r /dev/tty ]; then
        exec "$DIR/setup.sh" "$GAME_DIR" "${PASSTHROUGH[@]}" < /dev/tty
    else
        exec "$DIR/setup.sh" "$GAME_DIR" "${PASSTHROUGH[@]}"
    fi
fi
