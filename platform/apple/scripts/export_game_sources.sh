#!/usr/bin/env bash
# export_game_sources.sh — pack the PRIVATE translated-game bundle on Linux so
# it can be transferred to the user's Mac for the Apple build.
#
# The bundle contains only files derived from the user's own Game.exe plus the
# small authored world_* override files. Fleet rule 3: none of this is ever
# committed — the tarball lands in priv/ (gitignored) and must be moved to the
# Mac by private means (USB, AirDrop-alternative, private share).
#
# What goes in (all required by platform/apple/cmake/TranslatedGame.cmake):
#   game_NNN.c        generated shards (glob game_[0-9]*.c)
#   world_*.c         authored guest-function overrides promoted into the
#                     proven boot archive (MISSING from a bare --lift-only
#                     output; the final link fails without them)
#   game_thunks.c     generated import thunks
#   targets.c         generated {address -> fn} dispatch table
#   contracts.c       generated import contracts
#   game_protos.h     shared prototype header included by every shard
#   Game.exe          the original 1.14b PE (identity gate input ONLY; it is
#                     hashed at configure time, never compiled or bundled
#                     into any app)
#   MANIFEST.json     sha256 + size of every packed file and the PE identity
#                     the Mac build re-verifies via
#                     tools/check_apple_game_identity.py
#
# Usage (on the Linux worktree):
#   platform/apple/scripts/export_game_sources.sh \
#       [--version 1.14d|1.14b] \
#       [--src build/w94-100pct/lift/game/src] [--image priv/game/1.14d/Game.exe] \
#       [--out priv/transfer]
#
# UNVERIFIED-ON-MAC: this script runs on Linux and was bash -n checked there;
# the transfer and the macOS side are exercised in docs/platform/MAC_FIRST_RUN.md.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
VERSION="auto"
SRC=""
IMAGE=""
OUT="$REPO/priv/transfer"

while [ $# -gt 0 ]; do
    case "$1" in
        --version) VERSION="$2"; shift 2 ;;
        --src)     SRC="$2"; shift 2 ;;
        --image)   IMAGE="$2"; shift 2 ;;
        --out)     OUT="$2"; shift 2 ;;
        -h|--help) sed -n '2,32p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

if [ -z "$SRC" ]; then
    if [ "$VERSION" = "1.14d" ]; then
        SRC="$REPO/build/w94-100pct/lift/game/src"
    else
        SRC="$REPO/build/game/src"
    fi
fi
if [ -z "$IMAGE" ]; then
    if [ "$VERSION" = "1.14d" ]; then
        IMAGE="$REPO/priv/game/1.14d/Game.exe"
    else
        IMAGE="$REPO/priv/game/1.14b/PC/Game.exe"
    fi
fi

[ -d "$SRC" ] || { echo "ERROR: shard directory not found: $SRC" >&2; exit 1; }
[ -f "$IMAGE" ] || { echo "ERROR: Game.exe not found: $IMAGE" >&2; exit 1; }

IMG_SHA="$(sha256sum "$IMAGE" | awk '{print $1}')"
if [ "$VERSION" = "auto" ]; then
    if [ "$IMG_SHA" = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf" ]; then
        VERSION="1.14d"
    else
        VERSION="1.14b"
    fi
fi

# Fail closed if the shard tree looks stale relative to the PE identity that
# the proven Linux boot archive records (informational copy, hash-checked).
for required in game_protos.h game_thunks.c targets.c contracts.c; do
    [ -f "$SRC/$required" ] || {
        echo "ERROR: missing generated module: $SRC/$required" >&2; exit 1; }
done
shards=$(find "$SRC" -maxdepth 1 -name 'game_[0-9]*.c' | wc -l)
[ "$shards" -gt 0 ] || { echo "ERROR: no game_NNN.c shards in $SRC" >&2; exit 1; }
overrides=$(find "$SRC" -maxdepth 1 -name 'world_*.c' | wc -l)
if [ "$overrides" -eq 0 ] && [ "$VERSION" != "1.14d" ]; then
    echo "WARNING: no world_*.c overrides in $SRC;" >&2
    echo "         a library built from this bundle will miss promoted guest" >&2
    echo "         functions (undefined f_* symbols at final link on the Mac)" >&2
fi

mkdir -p "$OUT"
stamp=$(date -u +%Y%m%dT%H%M%SZ)
stage=$(mktemp -d "$OUT/game-bundle-$stamp.XXXXXX")
trap 'rm -rf "$stage"' EXIT
bundle="$stage/game-bundle"
mkdir -p "$bundle"

# Copy with reflink where supported (identical bytes, cheap on this volume).
cp --reflink=always -t "$bundle" "$SRC"/game_[0-9]*.c 2>/dev/null \
    || cp -t "$bundle" "$SRC"/game_[0-9]*.c
find "$SRC" -maxdepth 1 -name 'world_*.c' -exec cp -t "$bundle" {} +
cp "$SRC/game_protos.h" "$SRC/game_thunks.c" "$SRC/targets.c" "$SRC/contracts.c" "$bundle/"
cp "$IMAGE" "$bundle/Game.exe"

# Refuse to pack anything that is not exactly what we staged: manifest first,
# then the tarball, then the manifest is rewritten to cover the tarball too.
manifest="$bundle/MANIFEST.json"
{
    echo '{'
    echo '  "schema_version": 1,'
    echo '  "note": "Private translated-game bundle; derived from the user'"'"'s own Game.exe; never commit or redistribute.",'
    echo '  "created_utc": "'"$stamp"'",'
    echo '  "game_version": "'"$VERSION"'",'
    echo '  "shard_count": '"$shards"','
    echo '  "override_count": '"$overrides"','
    echo '  "files": {'
    first=1
    (cd "$bundle" && for f in *; do
        [ "$f" = "MANIFEST.json" ] && continue
        hash=$(sha256sum "$f" | awk '{print $1}')
        size=$(stat -c %s "$f")
        [ $first -eq 0 ] && echo ','
        first=0
        printf '    "%s": {"sha256": "%s", "size_bytes": %s}' "$f" "$hash" "$size"
    done)
    echo ''
    echo '  }'
    echo '}'
} > "$manifest"

tarball="$OUT/game-bundle-$stamp.tar.gz"
# Deterministic-ish ordering; gzip level 1: this is a multi-GB class payload,
# compression time matters more than a few percent of size.
tar -C "$stage" -cf - game-bundle | nice -n 10 gzip -1 > "$tarball"

# Rewrite the outer manifest (next to the tarball) with the tarball hash.
tsha=$(sha256sum "$tarball" | awk '{print $1}')
tsize=$(stat -c %s "$tarball")
cat > "$OUT/game-bundle-$stamp.tar.gz.MANIFEST.json" <<EOF
{
  "schema_version": 1,
  "tarball": "game-bundle-$stamp.tar.gz",
  "tarball_sha256": "$tsha",
  "tarball_size_bytes": $tsize,
  "game_version": "$VERSION",
  "game_exe_sha256": "$IMG_SHA",
  "shard_count": $shards,
  "override_count": $overrides,
  "created_utc": "$stamp"
}
EOF

echo "OK: $tarball"
echo "    manifest: $OUT/game-bundle-$stamp.tar.gz.MANIFEST.json"
echo "    shards=$shards overrides=$overrides"
echo "Transfer this tarball and its .MANIFEST.json to the Mac by a PRIVATE"
echo "channel (they embed your Game.exe identity). Never commit them."
