#!/usr/bin/env bash
# smoke.sh — pre-boot smoke check for the Mac/iPhone first-run kit.
#
# Host-side ONLY: nothing here runs game code, mounts an MPQ or executes any
# Windows binary. It verifies, before you attempt a boot (docs/platform/
# MAC_FIRST_RUN.md):
#   1. kit artifacts   every file the kit references exists, and the load-bearing
#                      claims the kit makes about them still hold (launch gate
#                      fatal by default, wired-only session_start call site,
#                      allowlist shape, loader's game-control API, pins);
#   2. toolchain       the Mac prerequisites from kit step 0 (Xcode, CMake>=3.24,
#                      Ninja, python3, git, zlib/bzip2 in the SDK or Homebrew);
#   3. game data       your Diablo II folder: file presence, exact size +
#                      sha256 against the identities this campaign tracks
#                      (1.14d retail tree + the 1.14b loader binary), and the
#                      MPQ signature byte of every archive;
#   4. game bundle     the private translated-game tarball from Linux
#                      (priv/transfer/game-bundle-*.tar.gz) against its
#                      manifest and the pinned export.
#
# Everything checked here is metadata (names, sizes, hashes, magic bytes) —
# no Blizzard bytes are embedded or shipped by this script.
#
# Usage:
#   tools/first_run/smoke.sh                                   # repo + bundle (Linux box)
#   tools/first_run/smoke.sh --game-dir "/path/to/Diablo II"   # + game data (Mac)
#   tools/first_run/smoke.sh --cd --game-dir priv/game/1.14d   # + CD-variant MPQs & CD-assembled 1.14d patch_d2.mpq
#   tools/first_run/smoke.sh --bundle ~/Downloads/game-bundle-*.tar.gz
#   tools/first_run/smoke.sh --fast        # presence + exact size only (skip multi-GB hashing)
#
# Exit codes: 0 = every check that ran PASSed (SKIP is allowed),
#             1 = at least one FAIL, 2 = usage error.
#
# Pinned identities live in the PINNED_* blocks below. If you re-export a
# game bundle or the campaign re-pins an identity, update those blocks —
# a stale pin is a loud FAIL, never a silent pass.
#
# Portability: macOS bash 3.2 + BSD coreutils and GNU/Linux (sha256sum/shasum,
# stat -c/-f). bash is required (arrays); python3 is NOT required.

set -u

# ----------------------------------------------------------------------------
# Pinned identities (the 1.14d binaries + 1.14b loader inputs we track).
# Sources: priv/game/1.14d/MANIFEST.txt (1.14d tree), RECOMP_STATE.md
# (both Game.exe), tools/recomp/run_boot.py PATCH_D2_114B (1.14b patch_d2),
# priv/transfer export manifest (the w80-apple bundle).
# ----------------------------------------------------------------------------
PINNED_GAME_EXE_114D_SHA=631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf
PINNED_GAME_EXE_114D_SIZE=3618792
PINNED_GAME_EXE_114B_SHA=0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178
PINNED_GAME_EXE_114B_SIZE=3590120

# name|size|sha256|class   class: required|optional|patch_114b|patch_114d|locale
# (locale = required to be PRESENT, but its exact bytes are locale-variant and
# carry no identity gate — D2.LNG only.)
PINNED_GAME_FILES='
d2data.mpq|267642202|99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431|required
d2char.mpq|263369609|8b6a08d39f7262912f1e96e21417bc352c684ba4f6f3f4537e290da7f3b5a37d|required
d2exp.mpq|250156780|04e35bffeae8d9959042832055702f8b5b4567ca5505ff1df0cf3fd6d5beb6c2|required
d2sfx.mpq|48927301|abfa2d1e4e2a990d007fcdc7bf87c8a689388cca8294b87ba8a7e85f0ac36c00|required
d2speech.mpq|163021838|7a238f808be9fbc74da55c98dc629ab7fac9a4f40c537cec3c1b042fa45d211a|required
d2music.mpq|348433635|5c367f95694cd45a60dc0c02ed9d7c349c05b0f701be787c172087544ddd2e65|required
d2xmusic.mpq|54691647|4aae5a0c456236693226380d062daa3f5cd36a90a9010d036a7da0ba132f71a1|required
d2xtalk.mpq|60278192|305a35331629e7054c34682774e18398f5cbcbed293ddf0ce3c16e25c3f0463c|required
patch_d2.mpq|3915305|81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc|patch_114b
patch_d2.mpq|24695068|918ab73631e95ca6e652df939e808380856c79265068d7c9e7c9fa82ecc0c10f|patch_114d
d2video.mpq|441697807|7bf1bbcd6e73a415775444ff78e1bfcce83ca1af75c52b1f33998526e6e186b6|optional
d2xvideo.mpq|110685575|209c7a250e2117bac2720e40f0c3687549678cf5e993e5f74a6dbb2914c97591|optional
D2.LNG|1536|443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433|locale
'

# The bundle this kit currently ships (w94-lift100 1.14d export from the
# 100 % lift — 3,800,882/3,800,882 ops, 0 hooked, 0 trapped:
# 74 shards + 0 inline-world overrides, Game.exe = the 1.14d identity above).
PINNED_BUNDLE_NAME=game-bundle-20261207T124908Z.tar.gz
PINNED_BUNDLE_SHA=6c7cf6215a7bf36dbdf10c1c502c5f36480f3d5bf77902dd49dc4fc79fcabed5
PINNED_BUNDLE_SIZE=53813037
PINNED_BUNDLE_SHARDS=74
PINNED_BUNDLE_OVERRIDES=0
PINNED_BUNDLE_EXE_SHA="$PINNED_GAME_EXE_114D_SHA"

# The Apple import allowlist (platform/apple/apple_assets.c) as of 2026-10-15:
# 9 required MPQs + D2.LNG + Game.exe (A6 closed); d2video/d2xvideo optional.
EXPECTED_ALLOWLIST_REQUIRED='d2char.mpq d2data.mpq d2exp.mpq d2sfx.mpq d2speech.mpq d2music.mpq d2xmusic.mpq d2xtalk.mpq patch_d2.mpq D2.LNG Game.exe'

# CD-variant MPQ identities (accepted when --cd is passed):
# 3 CD-VARIANT base MPQs (d2exp, d2music, d2sfx) + proven CD-assembled 1.14d patch_d2.mpq.
CD_VARIANT_FILES='
d2exp.mpq|250156780|c4e48f7ef5e348743104d6d014024e30f2ca053b59294e5bcdf41896f9082284
d2music.mpq|345349632|107da6ea2dcf822e272e48733e47d108a888e11066dab004cf101a6086a72ac9
d2sfx.mpq|48928963|c8d91c1b4a2cbc999450f4a94883c66039ded992a564a0b1336020fd6afa74c8
'
PINNED_PATCH_114D_CD_SHA=551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9
PINNED_PATCH_114D_CD_SIZE=21868019

PASS=0; FAIL=0; SKIP=0
GAME_DIR=""
BUNDLE=""
FAST=0
CD_MODE=0

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

pass() { PASS=$((PASS+1)); printf '  [PASS] %s\n' "$1"; }
fail() { FAIL=$((FAIL+1)); printf '  [FAIL] %s\n' "$1"; }
skip() { SKIP=$((SKIP+1)); printf '  [SKIP] %s\n' "$1"; }
note() { printf '         %s\n' "$1"; }
section() { printf '\n== %s\n' "$1"; }

usage() { sed -n '2,30p' "${BASH_SOURCE[0]}"; exit 2; }
while [ $# -gt 0 ]; do
    case "$1" in
        --game-dir) [ $# -ge 2 ] || usage; GAME_DIR="$2"; shift 2 ;;
        --bundle)   [ $# -ge 2 ] || usage; BUNDLE="$2"; shift 2 ;;
        --fast)     FAST=1; shift ;;
        --cd)       CD_MODE=1; shift ;;
        -h|--help)  usage ;;
        *) echo "unknown option: $1" >&2; usage ;;
    esac
done

# --- portable helpers --------------------------------------------------------
if command -v sha256sum >/dev/null 2>&1; then
    sha256_file() { sha256sum "$1" | awk '{print $1}'; }
else
    sha256_file() { shasum -a 256 "$1" | awk '{print $1}'; }
fi
if stat -L -c %s . >/dev/null 2>&1; then
    file_size() { stat -L -c %s "$1"; }
else
    file_size() { stat -L -f %z "$1"; }
fi

cd_variant_info() {
    _cvi_name="$1"
    printf '%s\n' "$CD_VARIANT_FILES" | while IFS='|' read -r n sz h; do
        if [ "$n" = "$_cvi_name" ]; then
            printf '%s|%s' "$sz" "$h"
            break
        fi
    done
}

# First 4 bytes == "MPQ\x1a"? (writes the signature to a temp file; the script
# itself stays byte-clean so repo_guard never sees an archive magic.)
MPQ_MAGIC="$(mktemp "${TMPDIR:-/tmp}/d2r-smoke.XXXXXX")"
printf 'MPQ\032' > "$MPQ_MAGIC"
# First MPQ header in the reader's scan order: offset 0, then every 0x200
# multiple within 1 MiB (patch archives zero the first sector; installer
# tomes embed archives). Mirrors runtime/src/mpq.c find_header().
mpq_magic_off() {
    _mm_file="$1"
    _mm_size="$(file_size "$_mm_file")"
    _mm_off=0
    while [ "$_mm_off" -le 1048576 ] && [ "$_mm_size" -gt 0 ]; do
        if dd if="$_mm_file" bs=1 skip="$_mm_off" count=4 2>/dev/null | cmp -s - "$MPQ_MAGIC"; then
            printf '%s' "$_mm_off"
            return 0
        fi
        _mm_off=$((_mm_off + 512))
    done
    return 1
}

# ----------------------------------------------------------------------------
section "1. kit artifacts (repo: $REPO)"
# ----------------------------------------------------------------------------
for f in \
    docs/platform/MAC_FIRST_RUN.md \
    platform/apple/README.md \
    platform/apple/CMakeLists.txt \
    platform/apple/cmake/TranslatedGame.cmake \
    platform/apple/apple_assets.c \
    platform/apple/app_main.c \
    platform/apple/apple_session.c \
    platform/apple/scripts/export_game_sources.sh \
    platform/apple/scripts/macos_build.sh \
    platform/apple/scripts/ios_install.sh \
    platform/apple/scripts/ios_sim_build.sh \
    tools/check_apple_game_identity.py \
    tools/recomp/run_boot.py \
    platform/host/boot_probe.c \
    docs/fleet/GAME_CONTROL_API.md \
    docs/fleet/CANONICAL_CORPUS_REPORT.md \
    docs/fleet/SAVE_POSITION_ENCODING.md \
    docs/fleet/TCPIP_SESSION.md \
    tests/glm_wave2/canonical_corpus_report_test.py \
    runtime/src/d2s.c
do
    if [ -f "$REPO/$f" ]; then pass "$f"; else fail "missing kit artifact: $f"; fi
done

for s in export_game_sources.sh macos_build.sh ios_install.sh ios_sim_build.sh; do
    if [ -x "$REPO/platform/apple/scripts/$s" ]; then
        pass "platform/apple/scripts/$s is executable"
    else
        fail "platform/apple/scripts/$s not executable (chmod +x)"
    fi
done

# Load-bearing claim: the app launch gate is still FATAL BY DEFAULT (kit gap
# A1); D2R_APPLE_GAME_LAUNCH is the boot-integration lane's explicit opt-in.
if grep -q "Apple game launch requires boot-owned runtime startup" \
        "$REPO/platform/apple/CMakeLists.txt" 2>/dev/null \
        && grep -q 'option(D2R_APPLE_GAME_LAUNCH' "$REPO/platform/apple/CMakeLists.txt" 2>/dev/null; then
    pass "launch gate fatal by default + D2R_APPLE_GAME_LAUNCH opt-in declared (gap A1)"
else
    fail "launch-gate text or D2R_APPLE_GAME_LAUNCH option not found in platform/apple/CMakeLists.txt — the kit's A1 claim is stale, update MAC_FIRST_RUN.md"
fi

# A1: the wired d2r_apple_session_start call site exists only behind the
# D2R_APPLE_BOOT_WIRING guard, and boot_run still refuses to boot.
if grep -q "D2R_APPLE_BOOT_WIRING" "$REPO/platform/apple/app_main.c" 2>/dev/null \
        && grep -q "boot-owned runtime startup is not linked" "$REPO/platform/apple/app_main.c" 2>/dev/null; then
    pass "app_main.c wires d2r_apple_session_start behind D2R_APPLE_BOOT_WIRING; boot_run refuses (gap A1 call site wired, boot callback still missing)"
else
    fail "app_main.c A1 wiring markers missing (D2R_APPLE_BOOT_WIRING guard / boot_run refusal) — gap A1 moved, update MAC_FIRST_RUN.md"
fi

# A5: a failed 4 GiB arena reserve must fall back to the capacity ladder and
# report the largest reservation the host grants (refusal verdict unchanged).
if grep -q "fallback capacity" "$REPO/platform/apple/apple_arena.c" 2>/dev/null \
        && grep -q "apple-arena-fallback" "$REPO/platform/apple/CMakeLists.txt" 2>/dev/null; then
    pass "arena probe reports fallback capacity when the 4 GiB reserve fails (gap A5, host-side); signed-device behavior still belongs to gap A4"
else
    fail "arena fallback-ladder markers missing (apple_arena.c / CMakeLists apple-arena-fallback) — gap A5 moved, update MAC_FIRST_RUN.md"
fi

# A2: an executable links d2rapple_primary_host + game114b together (closed
# host-side 2026-10-15); the AppleClang repetition stays with gaps A3/A4.
if grep -q "d2r-combined-link-check" "$REPO/platform/apple/CMakeLists.txt" 2>/dev/null \
        && grep -q "d2rapple_primary_host game114b" "$REPO/platform/apple/CMakeLists.txt" 2>/dev/null; then
    pass "d2r-combined-link-check links the primary host + translated game in one executable (gap A2, host-side); running the game is still gap A1's remaining step"
else
    fail "combined-link markers missing in platform/apple/CMakeLists.txt — gap A2 moved, update MAC_FIRST_RUN.md"
fi

# The Apple import allowlist must still match what this script and the kit
# document require (9 required MPQs + Game.exe; d2video/d2xvideo optional).
allow_required="$(grep -oE '"[A-Za-z0-9_.]+", 1\}' "$REPO/platform/apple/apple_assets.c" 2>/dev/null \
    | sed 's/", 1}$//; s/^"//' | sort | tr '\n' ' ' | sed 's/ $//')"
expected_required="$(printf '%s\n' "$EXPECTED_ALLOWLIST_REQUIRED" | tr ' ' '\n' | sort | tr '\n' ' ' | sed 's/ $//')"
if [ -n "$allow_required" ] && [ "$allow_required" = "$expected_required" ]; then
    pass "apple_assets.c allowlist matches the kit (9 required MPQs + D2.LNG + Game.exe)"
else
    fail "apple_assets.c allowlist drifted (found: ${allow_required:-nothing}; expected: $expected_required) — update MAC_FIRST_RUN.md step 6 and this script"
fi

# The loader still carries the game-control API the reality section cites.
if grep -q "walkto" "$REPO/platform/host/boot_probe.c" 2>/dev/null; then
    pass "loader platform/host/boot_probe.c still has the control.fifo game-control API (read/write/call/callf/walkto)"
else
    fail "walkto not found in platform/host/boot_probe.c — the loader's game-control API changed, update MAC_FIRST_RUN.md"
fi

# The tracked Game.exe identity in RECOMP_STATE.md + loader patch pin.
if { grep -q "$PINNED_GAME_EXE_114D_SHA" "$REPO/RECOMP_STATE.md" 2>/dev/null \
        || grep -q "$PINNED_GAME_EXE_114B_SHA" "$REPO/RECOMP_STATE.md" 2>/dev/null; } \
        && grep -q "81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc" \
            "$REPO/tools/recomp/run_boot.py" 2>/dev/null; then
    pass "pinned Game.exe + patch_d2.mpq identities match RECOMP_STATE.md and run_boot.py"
else
    fail "identity pins drifted between this script, RECOMP_STATE.md and tools/recomp/run_boot.py — re-pin"
fi

# The generated shard tree is NOT retained (storage hygiene); the kit must say so.
if [ -d "$REPO/build/game/src" ] && ls "$REPO"/build/game/src/game_[0-9]*.c >/dev/null 2>&1; then
    pass "generated shard tree present: build/game/src/ (re-exportable)"
else
    skip "build/game/src/ absent (expected: completed build trees are deleted) — the priv/transfer bundle is the artifact; regeneration needs tools/recomp/build_game.py --lift-only + the Ghidra p-code export"
fi

# ----------------------------------------------------------------------------
section "2. toolchain (host: $(uname -s))"
# ----------------------------------------------------------------------------
host_os="$(uname -s)"
check_tool() {  # check_tool <name> <command...> <label>
    _ct_name="$1"; _ct_label="$3"; shift 3
    if command -v "$_ct_name" >/dev/null 2>&1; then
        pass "$_ct_label"
    else
        fail "missing tool: $_ct_name ($_ct_label)"
    fi
}
if [ "$host_os" = "Darwin" ]; then
    check_tool git    git    "git"
    check_tool python3 python3 "python3 (identity checks, CMake scripting)"
    if command -v cmake >/dev/null 2>&1; then
        cmver="$(cmake --version 2>/dev/null | sed -n 's/^cmake version \([0-9][0-9]*\)\.\([0-9][0-9]*\).*/\1 \2/p')"
        cmmaj="${cmver%% *}"; cmmin="${cmver#* }"
        if [ "${cmmaj:-0}" -gt 3 ] || { [ "${cmmaj:-0}" -eq 3 ] && [ "${cmmin:-0}" -ge 24 ]; }; then
            pass "cmake >= 3.24 ($(cmake --version | head -1))"
        else
            fail "cmake >= 3.24 required, found: $(cmake --version 2>/dev/null | head -1) (brew install cmake)"
        fi
    else
        fail "missing tool: cmake (brew install cmake)"
    fi
    check_tool ninja ninja "Ninja (brew install ninja)"
    if command -v xcodebuild >/dev/null 2>&1; then
        pass "xcodebuild present ($(xcodebuild -version 2>/dev/null | head -1))"
    else
        fail "missing tool: xcodebuild — install FULL Xcode, then xcode-select -s /Applications/Xcode.app"
    fi
    # SDL3 is built from source by the build scripts (Homebrew's sdl3 has no
    # static library). zlib and bzip2 come with the SDK; Homebrew's copies are
    # the fallback the kit's step 0 names.
    sdk_path="$(xcrun --sdk macosx --show-sdk-path 2>/dev/null || true)"
    for pair in z:zlib bz2:bzip2; do
        lib="${pair%%:*}"; formula="${pair#*:}"
        if [ -n "$sdk_path" ] && [ -e "$sdk_path/usr/lib/lib$lib.tbd" ]; then
            pass "lib$lib in the macOS SDK"
        elif command -v brew >/dev/null 2>&1 && brew list --versions "$formula" >/dev/null 2>&1; then
            pass "brew formula $formula ($(brew list --versions "$formula" | awk '{print $2}')); pass its prefix in CMAKE_PREFIX_PATH"
        else
            fail "lib$lib is neither in the macOS SDK nor installed with Homebrew (brew install $formula)"
        fi
    done
else
    skip "toolchain checks are Mac-side; on $host_os only git/python3 are sanity-checked"
    check_tool git git "git"
    check_tool python3 python3 "python3"
fi

# ----------------------------------------------------------------------------
section "3. game data${GAME_DIR:+: $GAME_DIR}"
# ----------------------------------------------------------------------------
if [ -z "$GAME_DIR" ]; then
    skip "no --game-dir given — game-data checks not run"
    note "run: tools/first_run/smoke.sh --game-dir \"/path/to/Diablo II\" [--bundle ...]"
else
    if [ -d "$GAME_DIR" ]; then
        pass "game folder exists"
    else
        fail "game folder not found: $GAME_DIR"
    fi

    # --- Game.exe identity -------------------------------------------------
    game_exe="$GAME_DIR/Game.exe"
    if [ -f "$game_exe" ]; then
        gsize="$(file_size "$game_exe")"
        gsha="$(sha256_file "$game_exe")"
        if [ "$gsha" = "$PINNED_GAME_EXE_114D_SHA" ]; then
            pass "Game.exe = 1.14d (the product target), sha256 ${gsha:0:16}…"
        elif [ "$gsha" = "$PINNED_GAME_EXE_114B_SHA" ]; then
            pass "Game.exe = 1.14b (the binary the current Linux boot evidence uses), sha256 ${gsha:0:16}…"
        else
            fail "Game.exe identity UNKNOWN (size $gsize, sha256 $gsha)"
            note "expected one of: 1.14d $PINNED_GAME_EXE_114D_SHA"
            note "                  1.14b $PINNED_GAME_EXE_114B_SHA"
            note "do not boot on an unidentified Game.exe — this campaign's evidence is pinned to the two above"
        fi
    else
        fail "missing: Game.exe in $GAME_DIR"
    fi

    # --- the MPQ list + pinned checksums -----------------------------------
    # (patch_d2.mpq has TWO tracked identities and is judged in its own block
    # below, so its table rows are skipped here.)
    while IFS='|' read -r name size sha class; do
        [ -n "$name" ] || continue
        case "$class" in
            patch_114b|patch_114d) continue ;;
        esac
        f="$GAME_DIR/$name"
        if [ ! -f "$f" ]; then
            case "$class" in
                required) fail "missing required file: $name" ;;
                optional) skip "optional file absent: $name (movies only)" ;;
                locale) fail "missing required file: $name (the Apple app imports it since gap A6 closed; every retail install carries it)" ;;
            esac
            continue
        fi
        actual_size="$(file_size "$f")"
        cd_size=""; cd_sha=""
        if [ "$CD_MODE" = "1" ]; then
            cd_pair="$(cd_variant_info "$name")"
            if [ -n "$cd_pair" ]; then
                cd_size="${cd_pair%%|*}"
                cd_sha="${cd_pair#*|}"
            fi
        fi
        if [ "$actual_size" != "$size" ] && [ -z "$cd_size" -o "$actual_size" != "$cd_size" ]; then
            fail "$name size mismatch: got $actual_size, campaign tracks $size"
            continue
        fi
        if [ "$FAST" = "1" ] && [ "$actual_size" -gt 8388608 ]; then
            pass "$name (size $actual_size matches pin; --fast skipped hashing)"
            continue
        fi
        actual_sha="$(sha256_file "$f")"
        case "$class" in
            required)
                if [ "$actual_sha" = "$sha" ]; then
                    pass "$name (size + sha256 match the tracked 1.14d copy)"
                elif [ "$CD_MODE" = "1" ] && [ -n "$cd_sha" ] && [ "$actual_sha" = "$cd_sha" ]; then
                    pass "$name (size + sha256 match documented CD-VARIANT)"
                else
                    fail "$name sha256 mismatch: got $actual_sha, tracked $sha — not the copy this campaign verified (provenance of the tracked tree is itself flagged unverified in priv/game/1.14d/MANIFEST.txt; investigate before booting)"
                fi
                ;;
            optional)
                if [ "$actual_sha" = "$sha" ]; then
                    pass "$name (size + sha256 match)"
                else
                    fail "$name sha256 mismatch: got $actual_sha, tracked $sha"
                fi
                ;;
            locale)
                if [ "$actual_sha" = "$sha" ]; then
                    pass "$name (size + sha256 match the tracked 1.14d copy)"
                else
                    skip "$name present but not the tracked 1.14d copy (locale variants exist; the app validates it as a PE32 datafile, no identity gate)"
                fi
                ;;
        esac
    done <<EOF
$PINNED_GAME_FILES
EOF

    # patch_d2.mpq: two tracked identities (1.14b = the proven loader input
    # extracted from the LoD tome; 1.14d = the retail 1.14d patch).
    pf="$GAME_DIR/patch_d2.mpq"
    if [ ! -f "$pf" ]; then
        fail "missing required file: patch_d2.mpq"
    else
        psha="$(sha256_file "$pf")"
        psize="$(file_size "$pf")"
        if [ "$psha" = "81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc" ]; then
            pass "patch_d2.mpq = the 1.14b patch the proven Linux install assembles (run_boot.py PATCH_D2_114B)"
        elif [ "$psha" = "918ab73631e95ca6e652df939e808380856c79265068d7c9e7c9fa82ecc0c10f" ]; then
            pass "patch_d2.mpq = the retail 1.14d patch (valid file; the 1.14b loader recipe extracts the 1.14b one instead)"
        elif [ "$CD_MODE" = "1" ] && [ "$psha" = "$PINNED_PATCH_114D_CD_SHA" ] && [ "$psize" = "$PINNED_PATCH_114D_CD_SIZE" ]; then
            pass "patch_d2.mpq = proven CD-assembled 1.14d patch (size $psize, sha256 ${psha:0:16}…)"
        else
            fail "patch_d2.mpq identity UNKNOWN (size $psize, sha256 $psha)"
        fi
    fi

    # --- MPQ signature sanity (every archive present) ----------------------
    mpq_bad=0; mpq_ok=0; mpq_off_notes=""
    for mpq in "$GAME_DIR"/*.mpq; do
        [ -f "$mpq" ] || continue
        if magic_off="$(mpq_magic_off "$mpq")"; then
            mpq_ok=$((mpq_ok+1))
            [ "$magic_off" != "0" ] && mpq_off_notes="$mpq_off_notes $(basename "$mpq")@0x$(printf '%x' "$magic_off")"
        else
            mpq_bad=$((mpq_bad+1))
            fail "$(basename "$mpq"): first bytes are not the MPQ signature (truncated/renamed file?)"
        fi
    done
    if [ "$mpq_bad" -eq 0 ] && [ "$mpq_ok" -gt 0 ]; then
        pass "MPQ header scan: $mpq_ok archive(s) carry the 'MPQ\\x1a' signature in the reader's search window${mpq_off_notes:+ (patch-style headers:$mpq_off_notes)}"
    elif [ "$mpq_ok" -eq 0 ]; then
        skip "no .mpq files found in $GAME_DIR (naming/case?)"
    fi
fi

# ----------------------------------------------------------------------------
section "4. private game bundle (translated shards from Linux)"
# ----------------------------------------------------------------------------
if [ -z "$BUNDLE" ]; then
    if compgen -G "$REPO/priv/transfer/game-bundle-*.tar.gz" >/dev/null; then
        for cand in "$REPO"/priv/transfer/game-bundle-*.tar.gz; do
            BUNDLE="$cand"   # keep the newest stamp
        done
    fi
fi
if [ -z "$BUNDLE" ]; then
    skip "no bundle found (searched priv/transfer/ and --bundle was not given)"
    note "on the Mac pass --bundle /path/to/game-bundle-*.tar.gz after the private transfer"
else
    manifest="$BUNDLE.MANIFEST.json"
    if [ ! -f "$manifest" ]; then
        fail "bundle manifest missing: $manifest (export_game_sources.sh writes it NEXT to the tarball)"
    else
        pass "bundle manifest present: $(basename "$manifest")"
    fi
    bsize="$(file_size "$BUNDLE")"
    bsha="$(sha256_file "$BUNDLE")"
    bname="$(basename "$BUNDLE")"
    if [ "$bname" = "$PINNED_BUNDLE_NAME" ]; then
        if [ "$bsha" = "$PINNED_BUNDLE_SHA" ] && [ "$bsize" = "$PINNED_BUNDLE_SIZE" ]; then
            pass "bundle matches the pinned 1.14d export: $bname (size + sha256)"
        else
            fail "pinned bundle $bname does NOT match its pin (size $bsize, sha256 $bsha; expected $PINNED_BUNDLE_SIZE / $PINNED_BUNDLE_SHA) — re-export from Linux"
        fi
        man_shards="$(sed -n 's/.*"shard_count": \([0-9]*\).*/\1/p' "$manifest" | head -1)"
        man_over="$(sed -n 's/.*"override_count": \([0-9]*\).*/\1/p' "$manifest" | head -1)"
        man_exe="$(sed -n 's/.*"game_exe_sha256": "\([0-9a-f]*\)".*/\1/p' "$manifest" | head -1)"
        if [ "$man_shards" = "$PINNED_BUNDLE_SHARDS" ] && [ "$man_over" = "$PINNED_BUNDLE_OVERRIDES" ]; then
            pass "bundle content: $man_shards shards + $man_over overrides (as pinned)"
        else
            fail "bundle manifest counts unexpected: shards=${man_shards:-?} overrides=${man_over:-?} (pinned: $PINNED_BUNDLE_SHARDS / $PINNED_BUNDLE_OVERRIDES)"
        fi
        if [ "$man_exe" = "$PINNED_BUNDLE_EXE_SHA" ]; then
            pass "bundle Game.exe identity = pinned 1.14d identity (identity-gate input)"
        else
            fail "bundle manifest Game.exe identity ${man_exe:-missing} != pinned identity — re-export"
        fi
    else
        # A re-exported bundle: verify internal consistency, point at the pin.
        if [ -f "$manifest" ]; then
            man_sha="$(sed -n 's/.*"tarball_sha256": "\([0-9a-f]*\)".*/\1/p' "$manifest" | head -1)"
            if [ -n "$man_sha" ] && [ "$man_sha" = "$bsha" ]; then
                skip "unpinned bundle $bname: tarball hash matches ITS OWN manifest — update the PINNED_BUNDLE block in this script to make it the kit's tracked export"
            else
                fail "unpinned bundle $bname: tarball sha256 does not match its own manifest (${bsha:0:16}… vs ${man_sha:-none}) — corrupted transfer, re-export"
            fi
        else
            fail "unpinned bundle $bname has no manifest to check against"
        fi
    fi
fi

# ----------------------------------------------------------------------------
printf '\n== SMOKE SUMMARY: %d pass, %d fail, %d skip\n' "$PASS" "$FAIL" "$SKIP"
rm -f "$MPQ_MAGIC"
if [ "$FAIL" -gt 0 ]; then
    printf '   RESULT: NOT READY — fix the [FAIL] lines above before attempting a boot.\n'
    printf '   Procedure + expected outputs: docs/platform/MAC_FIRST_RUN.md\n'
    exit 1
fi
printf '   RESULT: READY (as far as host-side checks reach) — continue with docs/platform/MAC_FIRST_RUN.md\n'
printf '   Host-side checks cannot prove Apple-device behavior; the kit gap table is authoritative (see MAC_FIRST_RUN.md).\n'
exit 0
