#!/usr/bin/env python3
r"""restore_game_data.py — rebuild priv/ from the two 1.14b installer tomes.

One command that re-creates the private game-file tree the fleet's tools
expect (docs/platform/RESTORE_GAME_DATA.md), from the user's own installer
files, and proves the result against every hash pin the tracked docs carry.

Inputs (read-only; the pack directory is never modified):
  classic tome   <pack>/Diablo.II.v1.14b/Installer Tome.mpq          (--tome-classic)
  LoD tome       <pack>/Diablo.II.Lord.Of.Destruction.v1.14b/Installer Tome.mpq
                                                                      (--tome-lod)
  1.14d patchers <pack>/Diablo.II.v1.14d.Patch/D2Patch_114d.exe
                 <pack>/Diablo.II.Lord.Of.Destruction.v1.14d.Patch/LODPatch_114d.exe

Pipeline (the EXISTING extraction code; no MPQ parsing is duplicated here):
  1. validate inputs: presence (dangling symlinks named), size, sha256/md5
     where tracked docs pin them, tome membership (block-table sizes,
     in-tome member hashes, swapped-tome detection) and the tome's own
     (attributes) CRC32 table via mpq.verify_archive;
  2. stage "intake": tools/intake.py assembles the 1.14d candidate tree
     (10 data MPQs, rebuilt patch_d2.mpq, Game.exe 1.14d, loose files,
     MANIFEST.txt, INTAKE_REPORT.json) — the G1-verified pipeline;
  3. stage "g2": tools/fleet/g2_delta.py derives the delta-terminal 1.14d
     members (G2_DELTA_REPORT.json + decoded/) — skip with --no-g2;
  4. stage "tree": every named non-Common\ member of the LoD tome is
     mirrored into game/1.14b/ (PC\Game.exe -> game/1.14b/PC/Game.exe, the
     DLL-era PC-100x\ tree, MAC\, Files\ ...), plus the alias
     game/1.14b/MAC/Diablo II (the Mach-O mac_twin.py reads);
  5. install into --priv with NO-OVERWRITE semantics: an absent file is
     created (hard link from staging, else copy) and made 0444; an existing
     identical file is left alone; an existing DIFFERENT file is refused
     and reported (never overwritten, never deleted). Concurrent writers
     (e.g. another lane restoring Game.exe) are therefore safe;
  6. a pinned file that no stage placed at its path but whose exact bytes
     were produced elsewhere is placed by content (reported as such);
  7. verify every pin (OK / MISSING / MISMATCH; historical stale-reader
     values are listed as SUPERSEDED and do not fail), write
     priv/manifest.json (only when absent) and a per-run report under
     priv/restore-reports/.

Layout written under --priv (default <repo>/priv):
  game/1.14d/                       intake output (the product-target tree)
  game/1.14d/reextract-2026-10-15/  the same files (hard links) — the path
                                    G1/G2 tools and scratch_114d_sandbox read
  game/1.14d/delta-2026-10-15/      g2_delta.py output
  game/1.14b/{PC,PC-100x,MAC,Files,...}/  LoD tome program tree
  pack-view/                        symlinks laid out like the pack, only
                                    when a tome was given via --tome-*; use
                                    D2R_PACK_DIR=<priv>/pack-view for
                                    run_boot.py --install-data auto
  manifest.json                     path/size/sha256 of every game/ file
  restore-reports/<UTC>.json        what this run did

Usage:
  python3 tools/first_run/restore_game_data.py --dry-run
  python3 tools/first_run/restore_game_data.py
  python3 tools/first_run/restore_game_data.py \
      --tome-classic ~/Downloads/d2/Installer\ Tome.mpq \
      --tome-lod ~/Downloads/d2lod/Installer\ Tome.mpq
  python3 tools/first_run/restore_game_data.py --verify-only
  python3 tools/first_run/restore_game_data.py --list-pins

CD mode (restores priv/game/1.14d/ from the 10 retail CD data MPQs,
recovered D2.LNG, and 1.14d patchers / recovered patch_d2.mpq — no 1.14b
installer tomes needed; 3 CD-variant MPQs are honestly labeled CD-VARIANT):
  python3 tools/first_run/restore_game_data.py --cd --dry-run
  python3 tools/first_run/restore_game_data.py --cd
  python3 tools/first_run/restore_game_data.py --cd --verify-only
  python3 tools/first_run/restore_game_data.py --cd --list-pins

Exit codes:
  0  success (dry-run: inputs valid; verify-only: every required pin OK)
  2  usage error (bad flags, unsafe --priv/--staging)
  3  INPUT MISSING  — a tome or patcher is absent or a dangling symlink;
                      the message names each file to supply and where
  4  INPUT INVALID  — present but wrong size/hash/membership/CRC
  5  STAGE FAILED   — intake / g2 / tree extraction failed (successful
                      stages are still installed)
  6  CONFLICT       — an existing priv/ file differs from the restored
                      bytes and was left untouched (all else installed)
  7  VERIFY FAILED  — a required pin is MISSING/MISMATCH or a report
                      check failed
  Precedence when several apply: 3, 4, 5, 7, 6.

Stdlib only. Everything printed is metadata (names, sizes, hashes); no
game bytes are embedded in this file.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import stat
import subprocess
import sys
import time
from pathlib import Path, PureWindowsPath

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))
import intake  # noqa: E402  (pack layout constants, archive open, path checks)
import mpq     # noqa: E402  (clean-room reader: membership + (attributes))

DEFAULT_PACK = Path(
    "/data/d2-recomp-priv/pack")
DEFAULT_CD_DIR = Path("/data/d2-recomp-priv/cd")
DEFAULT_RECOVERED_DIR = Path("/data/d2-recomp-priv/recovered")
# Paths this tool must never write under (live MCP Ghidra project, backups).
FORBIDDEN_ROOTS = (Path("/home/anders/GhidraProjects"),
                   Path("/srv/dev/backups"))

EXIT_OK, EXIT_USAGE = 0, 2
EXIT_INPUT_MISSING, EXIT_INPUT_INVALID = 3, 4
EXIT_STAGE_FAILED, EXIT_CONFLICT, EXIT_VERIFY_FAILED = 5, 6, 7
EXIT_MEANING = {
    0: "OK", 2: "USAGE", 3: "INPUT MISSING", 4: "INPUT INVALID",
    5: "STAGE FAILED", 6: "CONFLICT", 7: "VERIFY FAILED"}

D14D = "game/1.14d"
REEXTRACT = "game/1.14d/reextract-2026-10-15"
DELTA = "game/1.14d/delta-2026-10-15"
D14B = "game/1.14b"
# Explicit aliases: (produced path, extra path) — mac_twin.py reads the
# Mach-O at game/1.14b/MAC/Diablo II (d2-114-corpus.md §3.6 names the
# tome member MAC\Diablo II.app\Contents\MacOS\Diablo II).
ALIASES = (("game/1.14b/MAC/Diablo II.app/Contents/MacOS/Diablo II",
            "game/1.14b/MAC/Diablo II"),)

# ---------------------------------------------------------------------------
# Pins: every value below is quoted from a tracked file named in "sources"
# (tools/first_run/restore_game_data_test.py checks each hash/size string
# really occurs in a cited source). "ghidra-mcp:" sources are the analyzed
# programs in the Ghidra MCP project (read-only metadata), not tracked files.
# class: required = must match; superseded = historical value from the
# stale-reader 1.14d tree G1 replaced (reported, never fails);
# info = reported, never fails.
# ---------------------------------------------------------------------------
_SMOKE = "tools/first_run/smoke.sh"
_NOTES = "docs/research/mpq-notes.md"
_G1 = "docs/fleet/PROVENANCE_114D_G1.md"
_G2 = "docs/fleet/PROVENANCE_114D_G2.md"
_G3 = "docs/fleet/PROVENANCE_114D_G3.md"
_AUDIT = "docs/fleet/PROVENANCE_114D.md"
_INV = "docs/fleet/BOOT_INVENTORY_RESUME.md"
_CD_DOC = "docs/fleet/PATCH_D2_FROM_CD.md"
_PD2_114B = "81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc"
_GAME_114B = "0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178"
_GAME_114D = "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"
_D2_LNG_SHA = "443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433"
_PD2_114D_CD_SIZE = 8844490
_PD2_114D_CD_SHA = "48d859ab9a945742be5a75f866e816d9749eed2187be3e29531dae75e97c43af"

# Last-write times, as Windows FILETIMEs, that the 1.14d Lord of Destruction
# patcher stamps on the loose files it installs: the PatchHeader.filetime of
# each patched file in LODPatch_114d.exe, and the (attributes) time of the one
# stored plain (BNUpdate.exe); read with tools/mpq.py. The game reports
# Game.exe's date and size to Battle.net when it logs on ("Game.exe 05/31/16
# 19:02:24 3618792", the FILETIME rendered in UTC: the public server
# catalogue lists that one string for every client), so an install that is to
# be taken for retail must carry these times. See docs/platform/BATTLENET.md.
_FILETIME_UNIX_EPOCH = 116444736000000000   # FILETIME of 1970-01-01T00:00:00Z
_RETAIL_114D_FILETIMES = {
    "Game.exe": 0x01D1BB6EF7C416A0,          # 2016-05-31 19:02:24.807 UTC
    "BlizzardError.exe": 0x01D1AB214883FBCC,  # 2016-05-11 01:06:00.933 UTC
    "BNUpdate.exe": 0x01D1A166B0481D2D,       # 2016-04-28 15:57:38.670 UTC
    "binkw32.dll": 0x01D1BC7156225534,        # 2016-06-02 01:51:53.287 UTC
    "ijl11.dll": 0x01D1BC715914CE82,          # 2016-06-02 01:51:58.231 UTC
    "SmackW32.dll": 0x01D1BC715C458429,       # 2016-06-02 01:52:03.584 UTC
    "SystemSurvey.exe": 0x01D1B25F61A05ABA,   # 2016-05-20 06:18:09.999 UTC
}


def filetime_to_ns(filetime: int) -> int:
    """Nanoseconds since the Unix epoch of a Windows FILETIME (100 ns ticks
    since 1601-01-01 UTC)."""
    return (filetime - _FILETIME_UNIX_EPOCH) * 100


def filetime_matches(path: Path, filetime: int) -> bool:
    try:
        return os.stat(path).st_mtime_ns == filetime_to_ns(filetime)
    except OSError:
        return False


def set_filetime(path: Path, filetime: int) -> None:
    """Give path the retail last-write time. A hard link to the staged or the
    backup copy is broken first, so that only the installed file changes."""
    ns = filetime_to_ns(filetime)
    st = os.stat(path)
    if st.st_nlink > 1:
        tmp = path.with_name(f".{path.name}.time-{os.getpid()}")
        shutil.copyfile(path, tmp)
        os.chmod(tmp, stat.S_IMODE(st.st_mode))
        os.replace(tmp, path)
    os.utime(path, ns=(ns, ns))


def pinned_filetimes(pins: dict) -> dict:
    """Installed path -> retail FILETIME, for the pins that carry one."""
    return {p["path"]: p["mtime_filetime"] for p in pins["files"]
            if p.get("mtime_filetime")}


def _pin(path, cls="required", sources=(), note=None, provenance=None, **digests):
    entry = {"path": path, "class": cls, "sources": list(sources)}
    entry.update({k: v for k, v in digests.items() if v is not None})
    if provenance:
        entry["provenance"] = provenance
    if note:
        entry["note"] = note
    return entry


def _both(name, sources, note=None, **digests):
    """The same bytes at game/1.14d/NAME and the G1 re-extraction path."""
    return [_pin(f"{D14D}/{name}", sources=sources, note=note, **digests),
            _pin(f"{REEXTRACT}/{name}", sources=sources, note=note, **digests)]


_DATA_MPQS = [  # name, size, sha256 (smoke.sh PINNED_GAME_FILES; sizes also mpq-notes)
    ("d2data.mpq", 267642202, "99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431"),
    ("d2char.mpq", 263369609, "8b6a08d39f7262912f1e96e21417bc352c684ba4f6f3f4537e290da7f3b5a37d"),
    ("d2exp.mpq", 250156780, "04e35bffeae8d9959042832055702f8b5b4567ca5505ff1df0cf3fd6d5beb6c2"),
    ("d2sfx.mpq", 48927301, "abfa2d1e4e2a990d007fcdc7bf87c8a689388cca8294b87ba8a7e85f0ac36c00"),
    ("d2speech.mpq", 163021838, "7a238f808be9fbc74da55c98dc629ab7fac9a4f40c537cec3c1b042fa45d211a"),
    ("d2music.mpq", 348433635, "5c367f95694cd45a60dc0c02ed9d7c349c05b0f701be787c172087544ddd2e65"),
    ("d2xmusic.mpq", 54691647, "4aae5a0c456236693226380d062daa3f5cd36a90a9010d036a7da0ba132f71a1"),
    ("d2xtalk.mpq", 60278192, "305a35331629e7054c34682774e18398f5cbcbed293ddf0ce3c16e25c3f0463c"),
    ("d2video.mpq", 441697807, "7bf1bbcd6e73a415775444ff78e1bfcce83ca1af75c52b1f33998526e6e186b6"),
    ("d2xvideo.mpq", 110685575, "209c7a250e2117bac2720e40f0c3687549678cf5e993e5f74a6dbb2914c97591"),
]
_PC100X = [  # 1.07 DLL-era PEs the corpus families pin (tests/glm_wave2/*)
    ("Bnclient.dll", "e72b6065ae0a6e72a49245e4824276036fb0c4cb542702f1b24139bee69ffcb8", "bnclient_difftest_test.py"),
    ("D2CMP.dll", "08535bef41b29b1f2951dd66d670008a5e3ab727c99f676020bde4a937ac8765", "d2cmp_difftest_test.py"),
    ("D2Client.dll", "f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a", "d2client_difftest_test.py"),
    ("D2Common.dll", "646f0dc49a50be136437e42acf8a0c8e5c0e5c5c8984d32811312cf3075f6e1b", "d2common_difftest_test.py"),
    ("D2DDraw.dll", "718754ff75cd81f506ede297cf0fb96aa95d663952464f467c2e66a7c49104c4", "d2ddraw_difftest_test.py"),
    ("D2Direct3D.dll", "cb1437e7aa435748842042f123398ba51152d9b7b879dad1afb877d16ce48fe8", "d2direct3d_difftest_test.py"),
    ("D2Game.dll", "a9f8f9c014a760b568212c99f17f2c1b4e0e4d6082f9971d04bd3250fa931927", "d2game_difftest_test.py"),
    ("D2Gdi.dll", "8a63072935d74b4a783985deabe3756ea4c048b3a5a481be01bce1b1e102840e", "d2gdi_difftest_test.py"),
    ("D2Glide.dll", "042d82ffb52d6da600cee408de68d861c04d4cd132f20bcdcac6190d0b06beac", "d2glide_difftest_test.py"),
    ("D2Lang.dll", "d4fd2f9625bbaf746203ef98c5876c82802b0de861dc1ebdba4e887ad04c843c", "d2lang_difftest_test.py"),
    ("D2Launch.dll", "292ed20df036d6bb21cf2df5ace0f4b6d346ef769da2099b3b141eab77bff36b", "d2launch_difftest_test.py"),
    ("D2MCPClient.dll", "7d759347355e3f25d0cfca80e3b4f40f8938d71ecf6334564a3a6623d7386fc0", "d2mcpclient_difftest_test.py"),
    ("D2Multi.dll", "a5d7baf947a9ae47172976ccfab7e565239ffda6418f11b0d7d45cc8103fa745", "d2multi_difftest_test.py"),
    ("D2Net.dll", "b2bf278c4f13d457aee701795ebdf3abe5668e8476399c598d272a1fd4028eb2", "d2net_difftest_test.py"),
    ("D2VidTst.exe", "4143fef1a244eee82edc90052bc7aba26bfbab29832e39456132af19d332274f", "d2vidtst_difftest_test.py"),
    ("D2Win.dll", "5db1c83b1f57dbfc65b835eb09a6b2925e340e64196263b6b30b9e51a2c40e6a", "d2win_difftest_test.py"),
    ("D2gfx.dll", "e0368aa137784da3897b000605bbbcc059b324ece0c39d1157349ead20e3b7e5", "d2gfx_difftest_test.py"),
    ("D2sound.dll", "2c2625b5371f9f2c7e9b1125563edc9c5645b18344d1b3f239fdeb02915a84b7", "d2sound_difftest_test.py"),
    ("Fog.dll", "896f09a25a4fdcc36b99cf56991feb2c897cbd8d0351a49b8bac2fbd5f3a1b1a", "fog_difftest_test.py"),
    ("Storm.dll", "602dcd199e9fc7e109933ca2e2fa8722e5a2a97e00eeed37b600a62b6e9f316c", "storm_difftest_test.py"),
]


def default_pins() -> dict:
    files = [
        _pin(f"{D14B}/PC/Game.exe", size=3590120, sha256=_GAME_114B,
             sources=["RECOMP_STATE.md", _INV, "metadata/assets/d2s_114b_tables.json"]),
        _pin(f"{D14B}/PC/binkw32.dll", size=200704,
             sha256="3cd2c70b7245d5d358a5d7d36c8ec68195818a3197cf02d72debeb6f7cd4f273",
             sources=["docs/reversing/CINE_ABI.md",
                      "metadata/abi/game_audio_imports_verified.json"]),
        _pin(f"{D14B}/PC/Diablo II.exe", size=42984, sha256_prefix="84ff0fb3",
             sources=[_INV, _NOTES],
             note="byte-identical in the 1.14b and 1.14d trees (BOOT_INVENTORY §5)"),
        _pin(f"{D14B}/MAC/Diablo II", size=4213104, sha256_prefix="79113c95",
             sources=["docs/research/prior-art/d2-114-corpus.md"],
             note="i386 Mach-O from MAC\\Diablo II.app\\Contents\\MacOS\\Diablo II"),
    ]
    files += [_pin(f"{D14B}/PC-100x/{name}", sha256=sha,
                   sources=[f"tests/glm_wave2/{test}"])
              for name, sha, test in _PC100X]
    for name, size, sha in _DATA_MPQS:
        files += _both(name, [_SMOKE, _NOTES, _G1], size=size, sha256=sha)
    files += _both("D2.LNG", [_SMOKE, _INV, _G1], size=1536,
                   sha256="443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433")
    files += _both("Game.exe", [_G3, "RECOMP_STATE.md", _G1], size=3618792,
                   sha256=_GAME_114D, md5="2b3600c10ee0d6387675a2f6cf0ebed2",
                   sha1="af0ea93d2a652ceb11ac01ee2e4ae1ef613444c2")
    files += _both("patch_d2.mpq", ["docs/reversing/D2S_TABLE_PROVENANCE.md", _G1],
                   size=24682927,
                   sha256="410e37ac015e6c8ad2d215976c00ca9992592960267a82d00bcb785351ab6971",
                   note="G1 fresh rebuild (deterministic; == wave-4 rebuild)")
    files += _both("BNUpdate.exe", [_G2, "tools/mpq.py", "ghidra-mcp:/BNUpdate.exe-31bb6f"],
                   sha256_prefix="4c720560d0481b0e",
                   sha256="4c720560d0481b0e6793b9feb88f99844596c7b2a58d6f1e5c7cf11c8499ba85",
                   note="full sha256 from the Ghidra MCP program metadata; the "
                        "tracked docs carry the 16-hex prefix")
    files += _both("Patch.txt", [_G1], size=102646, sha256_prefix="322b26af")
    files += _both("Diablo II.exe", [_NOTES, _INV], size=42984,
                   sha256_prefix="84ff0fb3")
    files += [
        _pin(f"{REEXTRACT}/INTAKE_REPORT.json", cls="info", size=570924,
             sources=[_G1], note="report size of the G1 run (bookkeeping)"),
    ]
    # Sizes mpq-notes recorded for the pre-G1 tree's loose patch outputs;
    # G1 found those bytes stale but sizes are a cheap cross-check (info).
    files += [_pin(f"{D14D}/{name}", cls="info", size=size, sources=[_NOTES],
                   note="size of the pre-G1 tree's copy")
              for name, size in (("binkw32.dll", 206824), ("ijl11.dll", 186344),
                                 ("SmackW32.dll", 101352),
                                 ("SystemSurvey.exe", 2075112),
                                 ("BlizzardError.exe", 735720),
                                 ("BNUpdate.exe", 243688))]
    files += [
        # Historical values of the pre-G1 stale-reader tree. Restoring with
        # the current reader reproduces the G1 bytes instead (by design).
        _pin(f"{D14D}/patch_d2.mpq", cls="superseded", size=24695068,
             sha256="918ab73631e95ca6e652df939e808380856c79265068d7c9e7c9fa82ecc0c10f",
             sources=[_SMOKE, _AUDIT, _G1],
             note="retained stale-reader rebuild (corrupt members, G1 §2)"),
        _pin(f"{D14D}/BNUpdate.exe", cls="superseded", sha256_prefix="6236e430",
             sources=[_AUDIT], note="retained tree MANIFEST row (stale reader)"),
        _pin(f"{D14D}/BNUpdate.exe", cls="superseded", sha256_prefix="1324b8d2",
             sources=[_AUDIT], note="lost priv/manifest.json row (stale)"),
        _pin(f"{D14D}/Patch.txt", cls="superseded", size=90627,
             sources=[_G1, _NOTES], note="retained tree carried classic's Patch.txt"),
    ]
    inputs = {
        "tome_classic": {
            "rel": intake.TOME_BASE, "flag": "--tome-classic",
            "label": "classic Diablo II 1.14b installer tome",
            "supply": ("\"Installer Tome.mpq\" from the Diablo II (classic) "
                       "1.14b installer"),
            "sources": [_NOTES, "tools/intake.py", "tools/recomp/run_boot.py"],
            "signature_member": "Common\\d2data.mpq",
            "members": dict(
                [(f"Common\\{n}", {"size": s}) for n, s, _ in _DATA_MPQS
                 if n in intake.BASE_MPQS]
                + [("Common\\patch_d2.mpq", {"size": 3915305, "sha256": _PD2_114B})]),
        },
        "tome_lod": {
            "rel": intake.TOME_LOD, "flag": "--tome-lod",
            "label": "Lord of Destruction 1.14b installer tome",
            "supply": ("\"Installer Tome.mpq\" from the Diablo II: Lord of "
                       "Destruction 1.14b installer"),
            "size": 490397999,
            "sha256": "8f8613c4b658f50a031ec2936a1012ddb3f187cb4b0c3c769c23fceaa47e00cc",
            "sources": ["docs/reversing/D2S_114B_TABLE_MANIFEST.md",
                        "metadata/assets/d2s_114b_tables.json", _AUDIT, _NOTES],
            "signature_member": "Common\\d2exp.mpq",
            "members": dict(
                [(f"Common\\{n}", {"size": s}) for n, s, _ in _DATA_MPQS
                 if n in intake.LOD_MPQS]
                + [("Common\\patch_d2.mpq", {"size": 3915305, "sha256": _PD2_114B}),
                   ("PC\\Game.exe", {"size": 3590120, "sha256": _GAME_114B})]),
        },
        "patch_classic": {
            "rel": intake.PATCH_D2, "flag": None,
            "label": "classic 1.14d patcher",
            "supply": "D2Patch_114d.exe (Blizzard classic 1.14d patch)",
            "size": 10671384,
            "sha256": "eea16f314fc7b806eb797c39774fa7b36a080bda11f85a1bafae68c03e9e07d1",
            "md5": "0819cfe74238b5bd91a800d15fc1e118",
            "sources": [_G3, _G1],
        },
        "patch_lod": {
            "rel": intake.PATCH_LOD, "flag": None,
            "label": "LoD 1.14d patcher",
            "supply": "LODPatch_114d.exe (Blizzard LoD 1.14d patch)",
            "size": 6343200,
            "sha256": "5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d",
            "md5": "8f8e78966fbfdc67438262464baa1516",
            "sources": [_G3, _G1],
        },
    }
    reports = [
        {"path": f"{D14D}/INTAKE_REPORT.json", "stage": "intake", "sources": [_G1],
         "expect": {"status": "incomplete", "stats.full": 1140,
                    "stats.delta_identified": 181, "stats.delta_kept": 47,
                    "stats.fallback_base": 164, "stats.missing_payload": 0,
                    "stats.unresolved": 0, "problems#len": 0,
                    "targets#len": 1232}},
        {"path": f"{DELTA}/G2_DELTA_REPORT.json", "stage": "g2", "sources": [_G2],
         "expect": {"summary.targets": 1232, "summary.delta_terminal": 164,
                    "summary.proven_already_correct": 160, "summary.healed": 4,
                    "stats.delta_applied": 165, "stats.delta_failed": 0,
                    "stats.unresolved": 0}},
        {"path": f"{DELTA}/decoded", "stage": "g2", "sources": [_G2],
         "kind": "file_count", "expect": 4},
    ]
    return {"schema": 1, "inputs": inputs, "files": files, "reports": reports}


# Retail CD data MPQs (PATCH_D2_FROM_CD.md §1): 7 exact 1.14b tome matches
# and 3 retail CD variants (honestly labeled CD-VARIANT).
_CD_DATA_MPQS = [  # name, cd_rel, size, sha256, provenance, sources, note
    ("d2data.mpq", "install/D2DATA.MPQ", 267642202,
     "99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431",
     "CD-EXACT-MATCH", [_SMOKE, _NOTES, _G1, _CD_DOC],
     "exact match to 1.14b tome pin; supplies 135/227 MPQ delta sources"),
    ("d2char.mpq", "play/D2CHAR.MPQ", 263369609,
     "8b6a08d39f7262912f1e96e21417bc352c684ba4f6f3f4537e290da7f3b5a37d",
     "CD-EXACT-MATCH", [_SMOKE, _NOTES, _G1, _CD_DOC],
     "exact match to 1.14b tome pin"),
    ("d2speech.mpq", "install/D2SPEECH.MPQ", 163021838,
     "7a238f808be9fbc74da55c98dc629ab7fac9a4f40c537cec3c1b042fa45d211a",
     "CD-EXACT-MATCH", [_SMOKE, _NOTES, _G1, _CD_DOC],
     "exact match to 1.14b tome pin"),
    ("d2video.mpq", "cinematics/D2VIDEO.MPQ", 441697807,
     "7bf1bbcd6e73a415775444ff78e1bfcce83ca1af75c52b1f33998526e6e186b6",
     "CD-EXACT-MATCH", [_SMOKE, _NOTES, _G1, _CD_DOC],
     "exact match to 1.14b tome pin"),
    ("d2xmusic.mpq", "lod/D2XMUSIC.MPQ", 54691647,
     "4aae5a0c456236693226380d062daa3f5cd36a90a9010d036a7da0ba132f71a1",
     "CD-EXACT-MATCH", [_SMOKE, _NOTES, _G1, _CD_DOC],
     "exact match to 1.14b tome pin"),
    ("d2xtalk.mpq", "lod/D2XTALK.MPQ", 60278192,
     "305a35331629e7054c34682774e18398f5cbcbed293ddf0ce3c16e25c3f0463c",
     "CD-EXACT-MATCH", [_SMOKE, _NOTES, _G1, _CD_DOC],
     "exact match to 1.14b tome pin"),
    ("d2xvideo.mpq", "lod/D2XVIDEO.MPQ", 110685575,
     "209c7a250e2117bac2720e40f0c3687549678cf5e993e5f74a6dbb2914c97591",
     "CD-EXACT-MATCH", [_SMOKE, _NOTES, _G1, _CD_DOC],
     "exact match to 1.14b tome pin"),
    ("d2exp.mpq", "lod/D2EXP.MPQ", 250156780,
     "c4e48f7ef5e348743104d6d014024e30f2ca053b59294e5bcdf41896f9082284",
     "CD-VARIANT", [_CD_DOC],
     "retail CD pressing (same size as 1.14b tome 04e35bff…; all 92/92 1.14d delta source CRCs match)"),
    ("d2sfx.mpq", "install/D2SFX.MPQ", 48928963,
     "c8d91c1b4a2cbc999450f4a94883c66039ded992a564a0b1336020fd6afa74c8",
     "CD-VARIANT", [_CD_DOC],
     "retail CD pressing (+1,662 B vs 1.14b tome abfa2d1e…)"),
    ("d2music.mpq", "play/D2MUSIC.MPQ", 345349632,
     "107da6ea2dcf822e272e48733e47d108a888e11066dab004cf101a6086a72ac9",
     "CD-VARIANT", [_CD_DOC],
     "retail CD pressing (-3,084,003 B vs 1.14b tome 5c367f95…)"),
]

# 8 loose 1.14d binaries derived from LODPatch_114d.exe (PATCH_D2_FROM_CD.md §1).
_CD_LOOSE_114D = [
    ("Game.exe", 3618792, _GAME_114D,
     {"md5": "2b3600c10ee0d6387675a2f6cf0ebed2",
      "sha1": "af0ea93d2a652ceb11ac01ee2e4ae1ef613444c2"},
     [_G3, "RECOMP_STATE.md", _G1, _CD_DOC], "LoD:L210:Game.exe"),
    ("BNUpdate.exe", 243688,
     "4c720560d0481b0e6793b9feb88f99844596c7b2a58d6f1e5c7cf11c8499ba85",
     {"sha256_prefix": "4c720560d0481b0e"},
     [_G2, "tools/mpq.py", _CD_DOC], "LoD:prepatch.lst:BNUpdate.exe"),
    ("Patch.txt", 102646,
     "322b26af6e66ba50e40e5dfda526d488c27d33dfd77e94de8881c1c667af2e1e",
     {"sha256_prefix": "322b26af"},
     [_G1, _CD_DOC], "LoD:prepatch.lst:Patch.txt"),
    ("binkw32.dll", 206824,
     "0475cd223e29bfa06c5672a2ad0e2c04f0ff0b0f17b6173595db33ff11638cda",
     {}, [_CD_DOC], "LoD:L214:binkw32.dll"),
    ("ijl11.dll", 186344,
     "e9a77903b1aa13465b3d82a8e99d7fa726fec849735127c663d7f0f5a38bf3c1",
     {}, [_CD_DOC], "LoD:L213:ijl11.dll"),
    ("SmackW32.dll", 101352,
     "7f5de6eaff3e027fc1bfa5ad8fa8cef2ef9de9a7d5fc38df4678858408a1ec32",
     {}, [_CD_DOC], "LoD:L215:SmackW32.dll"),
    ("SystemSurvey.exe", 2075112,
     "c4375b3dd63ffa3e7b84d925ed33e7fbb16e2af3c57f5a8f4e9a1f7127d8e0c6",
     {}, [_CD_DOC], "LoD:L211:SystemSurvey.exe"),
    ("BlizzardError.exe", 735720,
     "98a6e5a041abeee079a3c0af024b2f12611e32329758f66a0921866a4898d2fe",
     {}, [_CD_DOC], "LoD:L212:BlizzardError.exe"),
]


def cd_pins() -> dict:
    """Pin table for --cd mode (priv/game/1.14d/ from retail CD MPQs + patchers)."""
    tome_inputs = default_pins()["inputs"]
    inputs = {}
    files = []
    for name, cd_rel, size, sha, prov, sources, note in _CD_DATA_MPQS:
        key = f"cd_{name[:-4]}"
        inputs[key] = {
            "kind": "cd_mpq", "name": name, "cd_rel": cd_rel,
            "label": f"CD data MPQ {name}",
            "supply": f"{cd_rel} (or {name}) from the retail Diablo II / LoD CDs",
            "size": size, "sha256": sha, "provenance": prov,
            "sources": list(sources), "note": note,
        }
        files.append(_pin(f"{D14D}/{name}", sources=sources, provenance=prov,
                          note=note, size=size, sha256=sha))
    inputs["d2_lng"] = {
        "kind": "recovered", "name": "D2.LNG", "rel": "D2.LNG",
        "label": "recovered D2.LNG (locale datafile)",
        "supply": "D2.LNG recovered from retail Install CD SETUP.MPQ",
        "size": 1536, "sha256": _D2_LNG_SHA,
        "provenance": "RECOVERED-FROM-CD/PINNED-MATCH",
        "sources": [_SMOKE, _INV, _G1, _CD_DOC],
    }
    files.append(_pin(f"{D14D}/D2.LNG", sources=[_SMOKE, _INV, _G1, _CD_DOC],
                      provenance="RECOVERED-FROM-CD/PINNED-MATCH",
                      size=1536, sha256=_D2_LNG_SHA))
    for pname in ("patch_classic", "patch_lod"):
        spec = dict(tome_inputs[pname])
        spec["kind"] = "pack"
        spec["provenance"] = "PATCHER-PINNED"
        inputs[pname] = spec
    inputs["recovered_patch_d2"] = {
        "kind": "recovered_optional", "name": "patch_d2.mpq",
        "rel": "patch_d2-1.14d/patch_d2.mpq",
        "label": "pre-assembled 1.14d patch_d2.mpq (optional)",
        "supply": "patch_d2.mpq built by tools/fleet/g2_delta.py --cd-dir "
                  "(assembled automatically if absent)",
        "size": _PD2_114D_CD_SIZE, "sha256": _PD2_114D_CD_SHA,
        "provenance": "CD-PATCH-ASSEMBLED",
        "sources": [_CD_DOC],
    }
    files.append(_pin(f"{D14D}/patch_d2.mpq", sources=[_CD_DOC],
                      provenance="CD-PATCH-ASSEMBLED",
                      note="209 unique named LoD members (209/209 G1 match, "
                           "0 Classic chars/*.dcc overrides, 0 unresolved, 0 shadowed blocks)",
                      size=_PD2_114D_CD_SIZE, sha256=_PD2_114D_CD_SHA))
    for name, size, sha, extra, sources, note in _CD_LOOSE_114D:
        files.append(_pin(f"{D14D}/{name}", sources=sources,
                          provenance="PATCHER-DERIVED", note=note,
                          size=size, sha256=sha,
                          mtime_filetime=_RETAIL_114D_FILETIMES.get(name),
                          **extra))
    return {"schema": 1, "mode": "cd", "inputs": inputs, "files": files, "reports": []}


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------

def out(msg: str = "") -> None:
    print(msg, flush=True)


def human(n) -> str:
    return "?" if n is None else f"{n:,}"


class Hasher:
    """File digests, cached per inode (hard links are hashed once)."""

    def __init__(self):
        self._cache: dict[tuple, dict] = {}

    def digest(self, path: Path, algos=("sha256",)) -> dict:
        st = os.stat(path)
        key = (st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns)
        have = self._cache.setdefault(key, {"size": st.st_size})
        need = [a for a in algos if a not in have]
        if need:
            hs = {a: hashlib.new(a) for a in need}
            with open(path, "rb") as fh:
                for chunk in iter(lambda: fh.read(1 << 20), b""):
                    for h in hs.values():
                        h.update(chunk)
            have.update({a: h.hexdigest() for a, h in hs.items()})
        return have


def within(child: Path, parent: Path) -> bool:
    try:
        child.resolve().relative_to(parent.resolve())
        return True
    except ValueError:
        return False


def pin_algos(pin: dict) -> tuple:
    algos = ["sha256"]
    if "md5" in pin:
        algos.append("md5")
    if "sha1" in pin:
        algos.append("sha1")
    return tuple(algos)


def compare_pin(pin: dict, dig: dict) -> list[str]:
    """Return mismatch descriptions (empty = every pinned field matches)."""
    bad = []
    if "size" in pin and dig["size"] != pin["size"]:
        bad.append(f"size {human(dig['size'])} != pinned {human(pin['size'])}")
    if "sha256" in pin and dig.get("sha256") != pin["sha256"]:
        bad.append(f"sha256 {dig.get('sha256', '?')[:16]}… != pinned {pin['sha256'][:16]}…")
    if "sha256_prefix" in pin and not dig.get("sha256", "").startswith(pin["sha256_prefix"]):
        bad.append(f"sha256 {dig.get('sha256', '?')[:16]}… lacks pinned prefix {pin['sha256_prefix']}")
    for algo in ("md5", "sha1"):
        if algo in pin and dig.get(algo) != pin[algo]:
            bad.append(f"{algo} {dig.get(algo, '?')[:16]}… != pinned {pin[algo][:16]}…")
    return bad


def pin_desc(pin: dict) -> str:
    parts = []
    if "size" in pin:
        parts.append(f"{human(pin['size'])} B")
    if "sha256" in pin:
        parts.append(f"sha256 {pin['sha256'][:12]}…")
    elif "sha256_prefix" in pin:
        parts.append(f"sha256 {pin['sha256_prefix']}…")
    return " ".join(parts) or "(no digest)"


# ---------------------------------------------------------------------------
# 1. inputs
# ---------------------------------------------------------------------------

def resolve_inputs(args, pins) -> dict:
    """name -> {path, state, detail} (state: OK-PRESENT / MISSING / DANGLING / NOT-A-FILE)."""
    overrides = {"tome_classic": args.tome_classic, "tome_lod": args.tome_lod}
    res = {}
    for name, spec in pins["inputs"].items():
        override = overrides.get(name)
        path = Path(override).expanduser() if override else Path(args.pack) / spec["rel"]
        rec = {"name": name, "path": str(path), "override": bool(override),
               "default_path": str(Path(args.pack) / spec["rel"])}
        if os.path.lexists(path) and not path.exists():
            rec.update(state="DANGLING", detail=f"dangling symlink -> {os.readlink(path)} (target is gone)")
        elif not path.exists():
            rec.update(state="MISSING", detail="no such file")
        elif not path.is_file():
            rec.update(state="NOT-A-FILE", detail="exists but is not a regular file")
        else:
            rec.update(state="PRESENT", detail="")
        res[name] = rec
    return res


def validate_input(rec: dict, spec: dict, hasher: Hasher, deep: bool) -> list[str]:
    """Size/hash/membership checks of one present input. Returns problems."""
    path = Path(rec["path"])
    problems = []
    algos = ("sha256", "md5")
    dig = hasher.digest(path, algos)
    rec.update(size=dig["size"], sha256=dig["sha256"], md5=dig["md5"],
               resolved=str(path.resolve()))
    for field in ("size", "sha256", "md5"):
        if field in spec and dig[field] != spec[field]:
            problems.append(f"{field} {dig[field]} != pinned {spec[field]} "
                            f"({', '.join(spec['sources'])})")
    if "sha256" not in spec:
        rec["pin"] = "none tracked — record the observed sha256 above as the new pin"
    members = spec.get("members")
    if not members:
        return problems
    # data members are stored uncompressed (mpq-notes), so the tome can be
    # no smaller than the sum of the pinned member sizes
    min_size = sum(m["size"] for m in members.values())
    if dig["size"] < min_size:
        problems.append(f"size {human(dig['size'])} is smaller than the "
                        f"{human(min_size)} B its pinned members need")
        return problems
    try:
        arch = intake.open_archive(str(path))
    except (OSError, mpq.MpqError, NotImplementedError) as exc:
        problems.append(f"not a readable MPQ archive: {exc}")
        return problems
    try:
        sig = spec["signature_member"]
        if not _has_member(arch, sig):
            other = ("Common\\d2exp.mpq" if sig != "Common\\d2exp.mpq"
                     else "Common\\d2data.mpq")
            hint = (" — it contains " + other + ": this looks like the OTHER "
                    "tome (swapped --tome-classic/--tome-lod?)"
                    if _has_member(arch, other) else "")
            problems.append(f"missing signature member {sig}{hint}")
            return problems
        checked = []
        for member, want in members.items():
            he = arch.find_hash(member)
            if he is None or he.block_index >= len(arch.blocks):
                problems.append(f"member {member} not found")
                continue
            block = arch.blocks[he.block_index]
            if block.fsize != want["size"]:
                problems.append(f"member {member} size {human(block.fsize)} != "
                                f"pinned {human(want['size'])}")
                continue
            if "sha256" in want:
                got = hashlib.sha256(arch.read_block(block, member)).hexdigest()
                if got != want["sha256"]:
                    problems.append(f"member {member} sha256 {got[:16]}… != "
                                    f"pinned {want['sha256'][:16]}…")
                    continue
            checked.append(member)
        rec["members_checked"] = checked
        if deep:
            _rows, summ = mpq.verify_archive(arch)
            rec["attributes_verify"] = {k: summ[k] for k in
                                        ("table", "files", "ok", "bad", "absent", "unreadable")}
            if summ["bad"]:
                problems.append(f"(attributes) CRC32 check: {summ['bad']} BAD member(s) "
                                f"of {summ['files']} — the file is damaged")
    finally:
        del arch
    return problems


def _has_member(arch, name: str) -> bool:
    he = arch.find_hash(name)
    return he is not None and he.block_index < len(arch.blocks)


def print_missing_help(inputs: dict, pins: dict, pack: Path) -> None:
    out("")
    out("== WHAT TO SUPPLY")
    for name, rec in inputs.items():
        if rec["state"] not in ("MISSING", "DANGLING", "NOT-A-FILE"):
            continue
        spec = pins["inputs"][name]
        out(f"MISSING INPUT: {spec['label']}")
        out(f"  looked at : {rec['path']}")
        out(f"  found     : {rec['detail']}")
        out(f"  supply    : {spec['supply']}")
        if "sha256" in spec:
            out(f"  pinned    : {human(spec.get('size'))} B, sha256 {spec['sha256']}")
        elif spec.get("members"):
            need = sum(m["size"] for m in spec["members"].values())
            out(f"  pinned    : no whole-file hash is tracked; it must contain "
                f"{', '.join(sorted(spec['members']))} (>= {human(need)} B)")
        how = ("replace the dangling symlink with the real file"
               if rec["state"] == "DANGLING" else "copy the real file there")
        out(f"  put it at : {rec['default_path']}")
        if spec.get("flag"):
            out(f"              ({how}), or pass")
            out(f"              {spec['flag']} /path/to/Installer\\ Tome.mpq")
        out("")
    out("The two tomes are both named \"Installer Tome.mpq\"; keep them in separate")
    out("folders. Source: the 1.14b classic installers of Diablo II and Diablo II:")
    out("Lord of Destruction from your own Blizzard account (the Windows or Mac")
    out("\"classic\" installer downloads). Guide: docs/platform/RESTORE_GAME_DATA.md")


# ---------------------------------------------------------------------------
# 2-4. stages
# ---------------------------------------------------------------------------

def make_pack_view(view: Path, inputs: dict, pins: dict) -> None:
    for name, rec in inputs.items():
        link = view / pins["inputs"][name]["rel"]
        link.parent.mkdir(parents=True, exist_ok=True)
        link.symlink_to(Path(rec["path"]).resolve())


def run_logged(cmd: list[str], log: Path) -> int:
    with open(log, "w", encoding="utf-8") as fh:
        fh.write("$ " + " ".join(cmd) + "\n")
        fh.flush()
        return subprocess.run(cmd, stdout=fh, stderr=subprocess.STDOUT,
                              cwd=str(REPO)).returncode


def stage_intake(view: Path, dest: Path, rundir: Path) -> dict:
    log = rundir / "intake.log"
    cmd = [sys.executable, "-I", str(REPO / "tools/intake.py"), str(view), str(dest)]
    rc = run_logged(cmd, log)
    # intake exits 2 when deltas were skipped ("incomplete") — expected on the
    # real patchers; the G2 stage derives those members.
    ok = rc in (0, 2) and (dest / "MANIFEST.txt").is_file() \
        and (dest / "INTAKE_REPORT.json").is_file()
    return {"stage": "intake", "ok": ok, "rc": rc, "log": str(log),
            "note": "rc 2 = deltas skipped (expected)" if rc == 2 else ""}


def stage_g2(view: Path, fresh: Path, dest: Path, rundir: Path) -> dict:
    log = rundir / "g2.log"
    cmd = [sys.executable, "-I", str(REPO / "tools/fleet/g2_delta.py"),
           "--pack", str(view), "--fresh", str(fresh), "--out", str(dest)]
    rc = run_logged(cmd, log)
    ok = rc == 0 and (dest / "G2_DELTA_REPORT.json").is_file()
    return {"stage": "g2", "ok": ok, "rc": rc, "log": str(log), "note": ""}


def stage_tree(tome_lod: Path, dest: Path, rundir: Path) -> dict:
    """Mirror every named non-Common\\ member of the LoD tome into dest."""
    log_lines, written, failed, skipped = [], 0, [], 0
    arch = intake.open_archive(str(tome_lod))
    try:
        for name, block in arch.files():
            if name.startswith(("block ", "(")):
                skipped += 1
                continue
            if name.lower().startswith("common\\"):
                continue
            try:
                rel = intake.relative_name(name)
                data = arch.read_block(block, name)
            except (ValueError, mpq.MpqError, NotImplementedError) as exc:
                failed.append(f"{name}: {exc}")
                continue
            path = dest.joinpath(*PureWindowsPath(rel).parts)
            if not within(path, dest):
                failed.append(f"{name}: escapes the tree")
                continue
            path.parent.mkdir(parents=True, exist_ok=True)
            with open(path, "wb") as fh:
                fh.write(data)
            written += 1
            log_lines.append(f"{name}\t{len(data)}\t{hashlib.sha256(data).hexdigest()}")
    finally:
        del arch
    log = rundir / "tree.log"
    log.write_text("\n".join(log_lines + [f"FAILED {f}" for f in failed]) + "\n",
                   encoding="utf-8")
    note = f"{written} members mirrored, {skipped} unnamed/special skipped"
    if failed:
        note += f", {len(failed)} FAILED (see log)"
    return {"stage": "tree", "ok": not failed and written > 0, "rc": 0,
            "log": str(log), "note": note, "failed": failed}


# ---------------------------------------------------------------------------
# CD-mode inputs, stages, plan
# ---------------------------------------------------------------------------

def _classify_path(path: Path) -> tuple[str, str]:
    if os.path.lexists(path) and not path.exists():
        return "DANGLING", f"dangling symlink -> {os.readlink(path)} (target is gone)"
    if not path.exists():
        return "MISSING", "no such file"
    if not path.is_file():
        return "NOT-A-FILE", "exists but is not a regular file"
    return "PRESENT", ""


def resolve_cd_inputs(args, pins) -> dict:
    """Resolve --cd mode inputs against --cd-dir, --recovered-dir, and --pack."""
    cd_dir = Path(args.cd_dir).expanduser()
    rec_dir = Path(args.recovered_dir).expanduser()
    pack = Path(args.pack).expanduser()
    res = {}
    for name, spec in pins["inputs"].items():
        kind = spec["kind"]
        if kind == "cd_mpq":
            cands = [cd_dir / spec["cd_rel"], cd_dir / spec["name"],
                     cd_dir / spec["name"].upper()]
            path = next((p for p in cands if os.path.lexists(p)), cands[0])
            default_path = cd_dir / spec["cd_rel"]
        elif kind in ("recovered", "recovered_optional"):
            path = rec_dir / spec["rel"]
            default_path = path
        else:
            path = pack / spec["rel"]
            default_path = path
        state, detail = _classify_path(path)
        if kind == "recovered_optional" and state == "MISSING":
            state = "OPTIONAL-ABSENT"
            detail = "will assemble from CD MPQs + 1.14d patchers"
        res[name] = {
            "name": name, "kind": kind, "path": str(path),
            "default_path": str(default_path), "state": state,
            "detail": detail, "provenance": spec.get("provenance", ""),
        }
    return res


def _has_mpq_magic(path: Path) -> bool:
    """Fast header signature check at offset 0 or 0x200 without loading whole file."""
    with open(path, "rb") as fh:
        head = fh.read(0x204)
    return head[:4] == mpq.MPQ_MAGIC or head[0x200:0x204] == mpq.MPQ_MAGIC


def validate_cd_input(rec: dict, spec: dict, hasher: Hasher) -> list[str]:
    """Validate one present --cd mode input (size/sha256/md5 + MPQ signature)."""
    path = Path(rec["path"])
    problems = []
    algos = ("sha256", "md5") if "md5" in spec else ("sha256",)
    dig = hasher.digest(path, algos)
    rec.update(size=dig["size"], sha256=dig["sha256"],
               resolved=str(path.resolve()))
    if "md5" in dig:
        rec["md5"] = dig["md5"]
    for field in ("size", "sha256", "md5"):
        if field in spec and dig.get(field) != spec[field]:
            src_str = ", ".join(spec.get("sources", [])) or "pins"
            problems.append(f"{field} {dig.get(field)} != pinned {spec[field]} ({src_str})")
    if spec["kind"] in ("cd_mpq", "recovered_optional"):
        try:
            if not _has_mpq_magic(path):
                problems.append("missing MPQ archive header signature at offset 0 or 0x200")
        except OSError as exc:
            problems.append(f"unreadable: {exc}")
    return problems


def print_cd_missing_help(inputs: dict, pins: dict) -> None:
    out("")
    out("== WHAT TO SUPPLY (--cd mode)")
    for name, rec in inputs.items():
        if rec["state"] not in ("MISSING", "DANGLING", "NOT-A-FILE"):
            continue
        spec = pins["inputs"][name]
        out(f"MISSING INPUT: {spec['label']} [{spec.get('provenance', '')}]")
        out(f"  looked at : {rec['path']}")
        out(f"  found     : {rec['detail']}")
        out(f"  supply    : {spec['supply']}")
        if "sha256" in spec:
            out(f"  pinned    : {human(spec.get('size'))} B, sha256 {spec['sha256']}")
        out(f"  put it at : {rec['default_path']}")
        out("")
    out("Pass --cd-dir, --recovered-dir, and/or --pack to point at custom locations.")
    out("Guide: docs/fleet/PATCH_D2_FROM_CD.md")


def stage_cd_loose(pack_classic: Path, pack_lod: Path, dest: Path,
                   rundir: Path) -> dict:
    """Extract the 8 loose 1.14d binaries from the pin-verified patchers (LoD wins)."""
    dest.mkdir(parents=True, exist_ok=True)
    log_lines, written, failed = [], 0, []
    derived: dict[str, tuple[str, bytes]] = {}
    try:
        for tag, path in (("classic", pack_classic), ("LoD", pack_lod)):
            lines, bad, headers, prepatch = intake.read_patch_archive(str(path), tag)
            if bad:
                failed.append(f"{tag}: {len(bad)} corrupt patch.lst line(s)")
                continue
            for lineno, target, flat in lines:
                if "\\" in target:
                    continue
                hdr = headers.get(flat)
                if hdr is None or not hdr.is_full:
                    continue
                derived[target] = (f"{tag}:L{lineno}:{flat}", hdr.payload)
            for name in prepatch:
                low = name.lower()
                rel = ("BNUpdate.exe" if low == "bnupdate.exe"
                       else "Patch.txt" if low == "patch.txt" else None)
                if rel is None:
                    continue
                hdr = next((h for k, h in headers.items() if k.lower() == low), None)
                if hdr is None:
                    failed.append(f"{tag}: missing prepatch member {name}")
                    continue
                derived[rel] = (f"{tag}:prepatch.lst:{name}", hdr.payload)
        for rel, (origin, data) in sorted(derived.items()):
            target_path = dest / rel
            if not within(target_path, dest):
                failed.append(f"{rel}: escapes staging dir")
                continue
            target_path.write_bytes(data)
            written += 1
            log_lines.append(
                f"{rel}\t{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{origin}")
    except (OSError, ValueError, mpq.MpqError, NotImplementedError) as exc:
        failed.append(str(exc))
    log_path = rundir / "cd_loose.log"
    log_path.write_text("\n".join(log_lines + [f"FAILED {f}" for f in failed]) + "\n",
                        encoding="utf-8")
    note = f"{written} loose 1.14d binaries extracted"
    if failed:
        note += f", {len(failed)} FAILED (see log)"
    return {"stage": "cd_loose", "ok": not failed and written > 0, "rc": 0 if not failed else 1,
            "log": str(log_path), "note": note, "failed": failed}


def stage_cd_patch(pack: Path, cd_dir: Path, dest: Path, rundir: Path,
                   pins: dict, custom_pins: bool) -> dict:
    """Assemble 1.14d patch_d2.mpq from CD MPQs + patchers via g2_delta.py --cd-dir."""
    dest.mkdir(parents=True, exist_ok=True)
    log_path = rundir / "cd_patch.log"
    out_mpq = dest / "patch_d2.mpq"
    cmd = [sys.executable, "-I", str(REPO / "tools/fleet/g2_delta.py"),
           "--pack", str(pack), "--cd-dir", str(cd_dir),
           "--out", str(dest), "--build-patch", str(out_mpq)]
    pin_cl = pins["inputs"]["patch_classic"].get("sha256")
    pin_lod = pins["inputs"]["patch_lod"].get("sha256")
    if pin_cl:
        cmd += ["--pin-classic", pin_cl]
    if pin_lod:
        cmd += ["--pin-lod", pin_lod]
    if custom_pins:
        cmd += ["--g1-tsv", ""]
    rc = run_logged(cmd, log_path)
    ok = rc == 0 and out_mpq.is_file() and (dest / "PATCH_D2_FROM_CD_REPORT.json").is_file()
    return {"stage": "cd_patch", "ok": ok, "rc": rc, "log": str(log_path),
            "note": f"assembled {out_mpq.name}" if ok else "assembly failed (see log)"}


def build_cd_plan(inputs: dict, stages: dict, staged: dict, pins: dict) -> list[dict]:
    """Build no-overwrite install plan for --cd mode (symlinks to durable CD/recovered
    files + 0444 copies for patcher-derived loose binaries / newly assembled patch_d2)."""
    plan: dict[str, dict] = {}

    def add(dest, src, origin, *, link=False, provenance=""):
        plan.setdefault(dest, {"dest": dest, "src": str(src), "origin": origin,
                               "link": link, "provenance": provenance})

    for name, rec in inputs.items():
        spec = pins["inputs"][name]
        if rec["state"] != "PRESENT":
            continue
        if spec["kind"] == "cd_mpq":
            add(f"{D14D}/{spec['name']}", rec["path"],
                f"cd-symlink:{spec.get('provenance', 'CD')}",
                link=True, provenance=spec.get("provenance", ""))
        elif spec["kind"] == "recovered":
            add(f"{D14D}/{spec['name']}", rec["path"],
                f"recovered-symlink:{spec.get('provenance', 'RECOVERED')}",
                link=True, provenance=spec.get("provenance", ""))
        elif spec["kind"] == "recovered_optional":
            add(f"{D14D}/{spec['name']}", rec["path"],
                f"recovered-symlink:{spec.get('provenance', 'CD-PATCH-ASSEMBLED')}",
                link=True, provenance=spec.get("provenance", ""))
    if stages.get("cd_patch", {}).get("ok"):
        built = staged["cd_patch"] / "patch_d2.mpq"
        if built.is_file():
            add(f"{D14D}/patch_d2.mpq", built, "cd-patch-stage:g2_delta.py",
                link=False, provenance="CD-PATCH-ASSEMBLED")
    if stages.get("cd_loose", {}).get("ok"):
        root = staged["cd_loose"]
        for f in walk_files(root):
            rel = f.relative_to(root).as_posix()
            add(f"{D14D}/{rel}", f, f"patcher-derived:{rel}",
                link=False, provenance="PATCHER-DERIVED")
    return sorted(plan.values(), key=lambda e: e["dest"])


# ---------------------------------------------------------------------------
# 5-6. install plan
# ---------------------------------------------------------------------------

def walk_files(root: Path, *, follow_symlinks: bool = False) -> list[Path]:
    found = []
    for dirpath, _dirs, files in os.walk(root):
        for f in files:
            p = Path(dirpath) / f
            if p.is_file() and (follow_symlinks or not p.is_symlink()):
                found.append(p)
    return sorted(found)


def build_plan(stages: dict, staged: dict, pins: dict, hasher: Hasher) -> list[dict]:
    """[{dest, src, origin}] from successful stages, aliases, content matches."""
    plan: dict[str, dict] = {}

    def add(dest, src, origin):
        plan.setdefault(dest, {"dest": dest, "src": str(src), "origin": origin})

    if stages.get("intake", {}).get("ok"):
        root = staged["intake"]
        for f in walk_files(root):
            rel = f.relative_to(root).as_posix()
            add(f"{D14D}/{rel}", f, f"intake:{rel}")
            add(f"{REEXTRACT}/{rel}", f, f"intake:{rel}")
    if stages.get("g2", {}).get("ok"):
        root = staged["g2"]
        for f in walk_files(root):
            rel = f.relative_to(root).as_posix()
            add(f"{DELTA}/{rel}", f, f"g2:{rel}")
    if "tree" in stages:   # per-member success: install what was mirrored
        root = staged["tree"]
        for f in walk_files(root):
            rel = f.relative_to(root).as_posix()
            add(f"{D14B}/{rel}", f, f"tree:{rel}")
    for src_dest, alias in ALIASES:
        if src_dest in plan:
            add(alias, plan[src_dest]["src"], f"alias of {src_dest}")
    # content-addressed placement for pinned paths no stage produced
    wanted = [p for p in pins["files"] if p["class"] == "required"
              and p["path"] not in plan and ("sha256" in p or
                                            ("sha256_prefix" in p and "size" in p))]
    if wanted:
        candidates = {}
        for entry in plan.values():
            candidates.setdefault(entry["src"], entry)
        for pin in wanted:
            for src, entry in candidates.items():
                if "size" in pin and os.stat(src).st_size != pin["size"]:
                    continue
                if not compare_pin(pin, hasher.digest(Path(src), pin_algos(pin))):
                    add(pin["path"], src, f"content match of {entry['dest']}")
                    break
    return sorted(plan.values(), key=lambda e: e["dest"])


def place(src: Path, dst: Path) -> None:
    """Create dst with src's bytes; never replaces an existing dst."""
    dst.parent.mkdir(parents=True, exist_ok=True)
    try:
        os.link(src, dst)                  # atomic, fails if dst exists
        return
    except FileExistsError:
        raise
    except OSError:
        pass                               # cross-device / no hard links
    tmp = dst.with_name(f".{dst.name}.restore-{os.getpid()}")
    shutil.copyfile(src, tmp)
    try:
        os.link(tmp, dst)
    finally:
        os.unlink(tmp)


def _apply_retail_time(dst: Path, filetime, res: dict) -> None:
    """The patcher stamps each file it installs; the restore does the same.
    An installed file that already carries the time is left alone."""
    if not filetime or dst.is_symlink():
        return
    if filetime_matches(dst, filetime):
        res["time"] = "retail"
        return
    try:
        set_filetime(dst, filetime)
        res["time"] = "set to the patcher's time"
    except OSError as exc:
        res["time"] = f"not set: {exc}"


def install(plan: list[dict], priv: Path, hasher: Hasher, filetimes=None) -> list[dict]:
    filetimes = filetimes or {}
    results = []
    for entry in plan:
        dst = priv / entry["dest"]
        src = Path(entry["src"])
        res = dict(entry)
        try:
            if os.path.lexists(dst):
                res.update(_compare_existing(src, dst, hasher))
                if res["status"] == "PRESENT-IDENTICAL":
                    _apply_retail_time(dst, filetimes.get(entry["dest"]), res)
            else:
                try:
                    if entry.get("link"):
                        dst.parent.mkdir(parents=True, exist_ok=True)
                        os.symlink(src.resolve(), dst)
                        res["status"] = "INSTALLED"
                        res["install_kind"] = "symlink"
                    else:
                        place(src, dst)
                        os.chmod(dst, 0o444)
                        res["status"] = "INSTALLED"
                        _apply_retail_time(dst, filetimes.get(entry["dest"]), res)
                except FileExistsError:   # raced with another writer
                    res.update(_compare_existing(src, dst, hasher))
        except OSError as exc:
            res.update(status="ERROR", detail=str(exc))
        results.append(res)
    return results


def _compare_existing(src: Path, dst: Path, hasher: Hasher) -> dict:
    if not dst.exists():
        return {"status": "CONFLICT", "detail": "existing dangling symlink"}
    if dst.is_dir():
        return {"status": "CONFLICT", "detail": "a directory is in the way"}
    a, b = hasher.digest(src), hasher.digest(dst)
    if a["sha256"] == b["sha256"] and a["size"] == b["size"]:
        return {"status": "PRESENT-IDENTICAL"}
    return {"status": "CONFLICT",
            "detail": f"existing {human(b['size'])} B sha256 {b['sha256'][:16]}… != "
                      f"restored {human(a['size'])} B sha256 {a['sha256'][:16]}…"}


def install_pack_view(priv: Path, inputs: dict, pins: dict) -> dict | None:
    """Persistent symlink pack (run_boot.py D2R_PACK_DIR) when a tome came
    from --tome-*; never replaces a differing existing link."""
    if not any(rec["override"] for rec in inputs.values()):
        return None
    view = priv / "pack-view"
    status = {"path": str(view), "links": [], "conflicts": []}
    for name, rec in inputs.items():
        link = view / pins["inputs"][name]["rel"]
        target = Path(rec["path"]).resolve()
        if os.path.lexists(link):
            if link.is_symlink() and Path(os.readlink(link)) == target:
                status["links"].append(str(link))
            else:
                status["conflicts"].append(f"{link} exists and is not a link to {target}")
            continue
        link.parent.mkdir(parents=True, exist_ok=True)
        link.symlink_to(target)
        status["links"].append(str(link))
    return status


# ---------------------------------------------------------------------------
# 7. verification
# ---------------------------------------------------------------------------

def verify(priv: Path, pins: dict, hasher: Hasher, skipped_stages=()) -> tuple[list, list]:
    rows = []
    for pin in pins["files"]:
        path = priv / pin["path"]
        row = {"path": pin["path"], "class": pin["class"], "sources": pin["sources"],
               "expected": pin_desc(pin)}
        if pin.get("provenance"):
            row["provenance"] = pin["provenance"]
        if pin.get("note"):
            row["note"] = pin["note"]
        if not path.is_file():
            row["status"] = "MISSING" if pin["class"] == "required" else "ABSENT"
            row["detail"] = "not present"
        else:
            dig = hasher.digest(path, pin_algos(pin))
            bad = compare_pin(pin, dig)
            row["observed"] = {"size": dig["size"], "sha256": dig["sha256"]}
            if pin["class"] == "required":
                row["status"] = "MISMATCH" if bad else "OK"
            elif pin["class"] == "superseded":
                row["status"] = "SUPERSEDED"
                row["detail"] = ("historical value differs (expected after G1)"
                                 if bad else "matches the historical value")
            else:
                row["status"] = "INFO-DIFFERS" if bad else "INFO-OK"
            if bad and pin["class"] == "required":
                row["detail"] = "; ".join(bad)
            elif not bad:
                row.setdefault("detail", pin_desc(pin))
            elif "detail" not in row:
                row["detail"] = "; ".join(bad)
            if pin.get("mtime_filetime") and path.is_file() and not path.is_symlink():
                if filetime_matches(path, pin["mtime_filetime"]):
                    row["mtime"] = "retail"
                else:
                    row["mtime"] = "DIFFERS"
                    note = "last-write time differs from the patcher's"
                    row["detail"] = f"{row['detail']}; {note}" if row.get("detail") else note
        rows.append(row)
    checks = []
    for spec in pins.get("reports", []):
        path = priv / spec["path"]
        if spec.get("stage") in skipped_stages:
            checks.append({"path": spec["path"], "status": "SKIPPED",
                           "detail": f"stage {spec['stage']} not run"})
            continue
        if spec.get("kind") == "file_count":
            if not path.is_dir():
                checks.append({"path": spec["path"], "status": "MISSING",
                               "detail": "directory not present"})
                continue
            n = len(walk_files(path))
            ok = n == spec["expect"]
            checks.append({"path": spec["path"], "status": "OK" if ok else "MISMATCH",
                           "detail": f"{n} files (pinned {spec['expect']})"})
            continue
        if not path.is_file():
            checks.append({"path": spec["path"], "status": "MISSING",
                           "detail": "report not present"})
            continue
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError) as exc:
            checks.append({"path": spec["path"], "status": "MISMATCH",
                           "detail": f"unreadable: {exc}"})
            continue
        bad = []
        for key, want in spec["expect"].items():
            got = _lookup(data, key)
            if got != want:
                bad.append(f"{key}={got!r} (pinned {want!r})")
        checks.append({"path": spec["path"], "status": "MISMATCH" if bad else "OK",
                       "detail": "; ".join(bad) if bad else
                       f"{len(spec['expect'])} pinned values match"})
    return rows, checks


def _lookup(data, key: str):
    want_len = key.endswith("#len")
    key = key[:-4] if want_len else key
    cur = data
    for part in key.split("."):
        if not isinstance(cur, dict) or part not in cur:
            return None
        cur = cur[part]
    return len(cur) if want_len and hasattr(cur, "__len__") else cur


def print_table(rows: list, checks: list, priv: Path) -> None:
    out("")
    out(f"== PIN TABLE (priv = {priv})")
    out(f"{'STATUS':<12} {'PATH':<56} DETAIL")
    order = {"MISMATCH": 0, "MISSING": 1, "OK": 2, "SUPERSEDED": 3,
             "INFO-DIFFERS": 4, "INFO-OK": 5, "ABSENT": 6}
    for row in sorted(rows, key=lambda r: (order.get(r["status"], 9), r["path"])):
        detail = row.get("detail", "")
        if row.get("provenance"):
            detail = f"[{row['provenance']}] {detail}" if detail else f"[{row['provenance']}]"
        if row["status"] in ("MISSING", "MISMATCH") and row["sources"]:
            detail += f"  [{row['sources'][0]}]"
        out(f"{row['status']:<12} {row['path']:<56} {detail}")
    if checks:
        out("")
        out("== REPORT CHECKS")
        for c in checks:
            out(f"{c['status']:<12} {c['path']:<56} {c['detail']}")


# ---------------------------------------------------------------------------
# manifest + report
# ---------------------------------------------------------------------------

def write_manifest(priv: Path, hasher: Hasher, rundir: Path, *,
                   follow_symlinks: bool = False,
                   provenance_map: dict[str, str] | None = None) -> dict:
    game = priv / "game"
    files = []
    for f in walk_files(game, follow_symlinks=follow_symlinks) if game.is_dir() else []:
        dig = hasher.digest(f)
        rel = f.relative_to(priv).as_posix()
        row = {"path": rel, "size": dig["size"], "sha256": dig["sha256"]}
        if follow_symlinks and f.is_symlink():
            row["symlink_target"] = os.readlink(f)
        if provenance_map and rel in provenance_map:
            row["provenance"] = provenance_map[rel]
        files.append(row)
    doc = {"schema": 2, "generated_by": "tools/first_run/restore_game_data.py",
           "note": "path/size/sha256 of every regular file under priv/game at "
                   "restore time; provenance: priv/restore-reports/",
           "files": files}
    text = json.dumps(doc, indent=1, sort_keys=True) + "\n"
    dst = priv / "manifest.json"
    if os.path.lexists(dst):
        try:
            same = dst.read_text(encoding="utf-8") == text
        except OSError:
            same = False
        if same:
            return {"status": "PRESENT-IDENTICAL", "path": str(dst), "files": len(files)}
        proposed = rundir / "manifest.json.proposed"
        proposed.write_text(text, encoding="utf-8")
        return {"status": "NOT-OVERWRITTEN", "path": str(dst), "files": len(files),
                "proposed": str(proposed)}
    tmp = priv / f".manifest.json.restore-{os.getpid()}"
    tmp.write_text(text, encoding="utf-8")
    try:
        os.link(tmp, dst)
        os.chmod(dst, 0o444)
    finally:
        os.unlink(tmp)
    return {"status": "WRITTEN", "path": str(dst), "files": len(files)}


def utc_stamp() -> str:
    return time.strftime("%Y%m%dT%H%M%SZ", time.gmtime())


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def parse_args(argv):
    ap = argparse.ArgumentParser(
        description="Rebuild priv/ from the two 1.14b installer tomes (or "
                    "priv/game/1.14d/ in --cd mode) and verify it against "
                    "every tracked pin.",
        epilog="Exit codes: 0 OK, 2 usage, 3 input missing, 4 input invalid, "
               "5 stage failed, 6 conflict, 7 verify failed. "
               "Guide: docs/platform/RESTORE_GAME_DATA.md")
    ap.add_argument("--pack", default=str(DEFAULT_PACK),
                    help="installer pack directory (read-only; default: %(default)s)")
    ap.add_argument("--tome-classic", help="classic Diablo II 1.14b 'Installer Tome.mpq'")
    ap.add_argument("--tome-lod", help="Lord of Destruction 1.14b 'Installer Tome.mpq'")
    ap.add_argument("--cd", action="store_true",
                    help="restore priv/game/1.14d/ from retail CD MPQs + "
                         "recovered D2.LNG + 1.14d patchers / recovered patch_d2.mpq")
    ap.add_argument("--cd-dir", default=str(DEFAULT_CD_DIR),
                    help="directory of extracted retail CD data MPQs for --cd "
                         "(read-only; default: %(default)s)")
    ap.add_argument("--recovered-dir", default=str(DEFAULT_RECOVERED_DIR),
                    help="durable recovered-files dir (D2.LNG, optional "
                         "patch_d2-1.14d/patch_d2.mpq) for --cd "
                         "(read-only; default: %(default)s)")
    ap.add_argument("--priv", default=str(REPO / "priv"),
                    help="destination tree (default: %(default)s)")
    ap.add_argument("--staging", default=None,
                    help="scratch dir below <repo>/build, outside --priv "
                         "(default: <repo>/build/restore-game-data/run-<UTC>)")
    ap.add_argument("--dry-run", action="store_true",
                    help="validate inputs, print the plan and the current priv/ "
                         "pin table; write nothing")
    ap.add_argument("--verify-only", action="store_true",
                    help="only verify the existing priv/ against the pins")
    ap.add_argument("--no-g2", action="store_true",
                    help="skip the G2 delta pass (delta-2026-10-15/)")
    ap.add_argument("--no-attributes-check", action="store_true",
                    help="skip the tomes' (attributes) CRC32 pass (~1 min)")
    ap.add_argument("--keep-staging", action="store_true")
    ap.add_argument("--pins", help="JSON pin table replacing the built-in one")
    ap.add_argument("--json", help="also write the run report to this path")
    ap.add_argument("--list-pins", action="store_true",
                    help="print the built-in pin table as JSON and exit")
    return ap.parse_args(argv)


def _provenance_summary(pins: dict) -> dict[str, int]:
    counts: dict[str, int] = {}
    for pin in pins.get("files", []):
        prov = pin.get("provenance")
        if prov:
            counts[prov] = counts.get(prov, 0) + 1
    return counts


def run_cd_mode(args, pins: dict, priv: Path, pack: Path,
                hasher: Hasher, report: dict) -> int:
    if args.tome_classic or args.tome_lod:
        out("error: --tome-classic/--tome-lod cannot be combined with --cd")
        return EXIT_USAGE
    cd_dir = Path(args.cd_dir).expanduser().absolute()
    rec_dir = Path(args.recovered_dir).expanduser().absolute()
    for bad_root in (pack, cd_dir, rec_dir, *FORBIDDEN_ROOTS):
        if within(priv, bad_root):
            out(f"error: --priv {priv} lies inside {bad_root}, which this tool never writes")
            return EXIT_USAGE
    report.update(cd_dir=str(cd_dir), recovered_dir=str(rec_dir),
                  source_mode="cd",
                  provenance_summary=_provenance_summary(pins))

    if args.verify_only:
        rows, checks = verify(priv, pins, hasher)
        print_table(rows, checks, priv)
        failed = [r for r in rows if r["status"] in ("MISSING", "MISMATCH")] + \
            [c for c in checks if c["status"] in ("MISSING", "MISMATCH")]
        return finish(report, rows, checks, EXIT_VERIFY_FAILED if failed else EXIT_OK,
                      args, priv, None)

    # -- 1. inputs ----------------------------------------------------------
    out(f"== INPUTS (--cd: cd={cd_dir}, recovered={rec_dir}, pack={pack})")
    inputs = resolve_cd_inputs(args, pins)
    report["inputs"] = inputs
    missing = [r for r in inputs.values()
               if r["state"] in ("MISSING", "DANGLING", "NOT-A-FILE")]
    for name, rec in inputs.items():
        spec = pins["inputs"][name]
        prov = f"[{spec['provenance']}] " if spec.get("provenance") else ""
        out(f"{rec['state']:<16} {spec['label']:<44} {prov}{rec['path']}"
            + (f"  ({rec['detail']})" if rec["detail"] else ""))
    if missing:
        rows, checks = verify(priv, pins, hasher)
        print_table(rows, checks, priv)
        print_cd_missing_help(inputs, pins)
        return finish(report, rows, checks, EXIT_INPUT_MISSING, args, priv, None)

    invalid = {}
    for name, rec in inputs.items():
        if rec["state"] != "PRESENT":
            continue
        spec = pins["inputs"][name]
        t0 = time.time()
        problems = validate_cd_input(rec, spec, hasher)
        rec["problems"] = problems
        status = "INVALID" if problems else "VALID"
        prov = f"[{spec['provenance']}] " if spec.get("provenance") else ""
        out(f"{status:<10} {spec['label']:<44} {prov}{human(rec['size'])} B sha256 "
            f"{rec['sha256']} ({time.time() - t0:.1f}s)")
        for p in problems:
            out(f"{'':<10} problem: {p}")
        if problems:
            invalid[name] = problems
    if invalid:
        rows, checks = verify(priv, pins, hasher)
        print_table(rows, checks, priv)
        out("")
        out("== INPUT INVALID: fix the CD / recovered / patcher files flagged above. "
            "Nothing was written.")
        return finish(report, rows, checks, EXIT_INPUT_INVALID, args, priv, None)

    have_recovered_patch = (
        inputs.get("recovered_patch_d2", {}).get("state") == "PRESENT")
    cd_variants = [pins["inputs"][n]["name"] for n in inputs
                   if pins["inputs"][n].get("provenance") == "CD-VARIANT"]

    if args.dry_run:
        out("")
        out("== PLAN (--cd dry-run: nothing written)")
        out(f"  data MPQs    : symlink 10 CD MPQs -> {priv / D14D} "
            f"(CD-VARIANT: {', '.join(cd_variants) or 'none'})")
        out(f"  D2.LNG       : symlink recovered D2.LNG -> {priv / D14D / 'D2.LNG'}")
        if have_recovered_patch:
            out(f"  patch_d2.mpq : symlink pre-assembled recovered patch_d2.mpq -> "
                f"{priv / D14D / 'patch_d2.mpq'}")
        else:
            out(f"  patch_d2.mpq : assemble via tools/fleet/g2_delta.py --cd-dir -> "
                f"{priv / D14D / 'patch_d2.mpq'} (0444)")
        out(f"  loose 1.14d  : extract 8 patcher-derived binaries -> {priv / D14D} (0444)")
        out("  install      : no-overwrite (existing identical files untouched); "
            "manifest.json if absent")
        rows, checks = verify(priv, pins, hasher)
        print_table(rows, checks, priv)
        return finish(report, rows, checks, EXIT_OK, args, priv, None)

    # -- 2. stages ----------------------------------------------------------
    stamp = utc_stamp()
    rundir = Path(args.staging).absolute() if args.staging else \
        REPO / "build" / "restore-game-data" / f"cd-run-{stamp}-{os.getpid()}"
    stage_root = rundir / "stage"
    try:
        intake.destination(str(stage_root / "1.14d"))
    except ValueError as exc:
        out(f"error: --staging {rundir}: {exc} (tools/intake.py confinement)")
        return EXIT_USAGE
    if within(rundir, priv):
        out("error: --staging must not lie inside --priv (staged files would "
            "be mistaken for restored ones)")
        return EXIT_USAGE
    if stage_root.exists():
        out(f"error: staging dir {stage_root} already exists; pass a fresh --staging")
        return EXIT_USAGE
    stage_root.mkdir(parents=True)
    staged = {"cd_loose": stage_root / "loose", "cd_patch": stage_root / "patch"}
    stages = {}
    out("")
    out(f"== STAGES (--cd, run dir {rundir})")
    t0 = time.time()
    stages["cd_loose"] = stage_cd_loose(
        Path(inputs["patch_classic"]["path"]), Path(inputs["patch_lod"]["path"]),
        staged["cd_loose"], rundir)
    out(f"{'OK' if stages['cd_loose']['ok'] else 'FAILED':<10} cd_loose "
        f"{stages['cd_loose']['note']} ({time.time() - t0:.1f}s)")
    if have_recovered_patch:
        stages["cd_patch"] = {
            "stage": "cd_patch", "ok": True, "rc": 0,
            "note": f"reused verified recovered {inputs['recovered_patch_d2']['path']}",
        }
        out(f"{'REUSED':<10} cd_patch {stages['cd_patch']['note']}")
    else:
        t0 = time.time()
        stages["cd_patch"] = stage_cd_patch(
            pack, cd_dir, staged["cd_patch"], rundir, pins,
            custom_pins=bool(args.pins))
        out(f"{'OK' if stages['cd_patch']['ok'] else 'FAILED':<10} cd_patch "
            f"rc={stages['cd_patch']['rc']} {stages['cd_patch']['note']} "
            f"({time.time() - t0:.1f}s, log {stages['cd_patch']['log']})")
    report["stages"] = stages

    # -- 3. install ---------------------------------------------------------
    plan = build_cd_plan(inputs, stages, staged, pins)
    results = install(plan, priv, hasher, pinned_filetimes(pins))
    report["install"] = results
    counts = {}
    for r in results:
        counts[r["status"]] = counts.get(r["status"], 0) + 1
    out("")
    out("== INSTALL " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))
    for r in results:
        if r["status"] in ("CONFLICT", "ERROR"):
            out(f"{r['status']:<10} {r['dest']}: {r.get('detail', '')}")
        elif r.get("time") and r["time"] != "retail":
            out(f"{'TIME':<10} {r['dest']}: {r['time']}")

    # -- 4. verify ----------------------------------------------------------
    rows, checks = verify(priv, pins, hasher)
    print_table(rows, checks, priv)
    prov_map = {p["path"]: p["provenance"] for p in pins["files"]
                if p.get("provenance")}
    man = write_manifest(priv, hasher, rundir, follow_symlinks=True,
                         provenance_map=prov_map)
    report["manifest"] = man
    out("")
    out(f"manifest   {man['status']} {man['path']} ({man['files']} files)"
        + (f"; proposed replacement: {man['proposed']}" if man.get("proposed") else ""))

    stage_failed = [s for s in stages.values() if not s.get("ok")]
    conflicts = [r for r in results if r["status"] in ("CONFLICT", "ERROR")]
    failed = [r for r in rows if r["status"] in ("MISSING", "MISMATCH")] + \
        [c for c in checks if c["status"] in ("MISSING", "MISMATCH")]
    if stage_failed:
        rc = EXIT_STAGE_FAILED
    elif failed:
        rc = EXIT_VERIFY_FAILED
    elif conflicts:
        rc = EXIT_CONFLICT
    else:
        rc = EXIT_OK
    keep = args.keep_staging or bool(conflicts) or bool(stage_failed)
    if keep:
        out(f"staging kept: {stage_root}")
    else:
        shutil.rmtree(stage_root, ignore_errors=True)
    return finish(report, rows, checks, rc, args, priv, rundir)


def main(argv=None) -> int:
    args = parse_args(argv)
    pins = cd_pins() if args.cd else default_pins()
    if args.pins:
        pins = json.loads(Path(args.pins).read_text(encoding="utf-8"))
    if args.list_pins:
        print(json.dumps(pins, indent=1))
        return EXIT_OK

    priv = Path(args.priv).expanduser().absolute()
    pack = Path(args.pack).expanduser().absolute()
    hasher = Hasher()
    mode_prefix = "cd-" if args.cd else ""
    report = {"tool": "tools/first_run/restore_game_data.py", "started_utc": utc_stamp(),
              "argv": sys.argv[1:] if argv is None else list(argv),
              "priv": str(priv), "pack": str(pack),
              "mode": mode_prefix + ("verify-only" if args.verify_only else
                                     "dry-run" if args.dry_run else "restore")}

    if args.cd:
        return run_cd_mode(args, pins, priv, pack, hasher, report)

    for bad_root in (pack, *FORBIDDEN_ROOTS):
        if within(priv, bad_root):
            out(f"error: --priv {priv} lies inside {bad_root}, which this tool never writes")
            return EXIT_USAGE

    if args.verify_only:
        rows, checks = verify(priv, pins, hasher)
        print_table(rows, checks, priv)
        failed = [r for r in rows if r["status"] in ("MISSING", "MISMATCH")] + \
            [c for c in checks if c["status"] in ("MISSING", "MISMATCH")]
        return finish(report, rows, checks, EXIT_VERIFY_FAILED if failed else EXIT_OK,
                      args, priv, None)

    # -- 1. inputs ----------------------------------------------------------
    out(f"== INPUTS (pack {pack})")
    inputs = resolve_inputs(args, pins)
    report["inputs"] = inputs
    missing = [r for r in inputs.values() if r["state"] != "PRESENT"]
    for name, rec in inputs.items():
        out(f"{rec['state']:<10} {pins['inputs'][name]['label']:<44} {rec['path']}"
            + (f"  ({rec['detail']})" if rec["detail"] else ""))
    if missing:
        rows, checks = verify(priv, pins, hasher)
        print_table(rows, checks, priv)
        print_missing_help(inputs, pins, pack)
        return finish(report, rows, checks, EXIT_INPUT_MISSING, args, priv, None)

    invalid = {}
    for name, rec in inputs.items():
        spec = pins["inputs"][name]
        t0 = time.time()
        problems = validate_input(rec, spec, hasher,
                                  deep=not args.no_attributes_check)
        rec["problems"] = problems
        status = "INVALID" if problems else "VALID"
        extra = ""
        if "attributes_verify" in rec:
            av = rec["attributes_verify"]
            extra = f", attributes CRC ok={av['ok']} bad={av['bad']} absent={av['absent']}"
        out(f"{status:<10} {spec['label']:<44} {human(rec['size'])} B sha256 "
            f"{rec['sha256']}{extra} ({time.time() - t0:.1f}s)")
        if rec.get("pin"):
            out(f"{'':<10} {'':<44} pin: {rec['pin']}")
        for p in problems:
            out(f"{'':<10} problem: {p}")
        if problems:
            invalid[name] = problems
    if invalid:
        rows, checks = verify(priv, pins, hasher)
        print_table(rows, checks, priv)
        out("")
        out("== INPUT INVALID: fix or re-download the files flagged above. "
            "Nothing was written.")
        return finish(report, rows, checks, EXIT_INPUT_INVALID, args, priv, None)

    if args.dry_run:
        out("")
        out("== PLAN (dry-run: nothing written)")
        out(f"  stage intake : tools/intake.py -> {priv / D14D} (+ {REEXTRACT} hard links)")
        out("  stage g2     : " + ("skipped (--no-g2)" if args.no_g2 else
                                   f"tools/fleet/g2_delta.py -> {priv / DELTA}"))
        out(f"  stage tree   : LoD tome program tree -> {priv / D14B}")
        out("  install      : no-overwrite, files 0444; manifest.json if absent")
        rows, checks = verify(priv, pins, hasher)
        print_table(rows, checks, priv)
        return finish(report, rows, checks, EXIT_OK, args, priv, None)

    # -- 2-4. stages ---------------------------------------------------------
    stamp = utc_stamp()
    rundir = Path(args.staging).absolute() if args.staging else \
        REPO / "build" / "restore-game-data" / f"run-{stamp}-{os.getpid()}"
    stage_root = rundir / "stage"
    try:
        intake.destination(str(stage_root / "1.14d"))
    except ValueError as exc:
        out(f"error: --staging {rundir}: {exc} (tools/intake.py confinement)")
        return EXIT_USAGE
    if within(rundir, priv):
        out("error: --staging must not lie inside --priv (staged files would "
            "be mistaken for restored ones)")
        return EXIT_USAGE
    if stage_root.exists():
        out(f"error: staging dir {stage_root} already exists; pass a fresh --staging")
        return EXIT_USAGE
    stage_root.mkdir(parents=True)
    view = rundir / "pack-view"
    make_pack_view(view, inputs, pins)
    staged = {"intake": stage_root / "1.14d", "g2": stage_root / "delta",
              "tree": stage_root / "1.14b"}
    stages = {}
    out("")
    out(f"== STAGES (run dir {rundir})")
    t0 = time.time()
    stages["intake"] = stage_intake(view, staged["intake"], rundir)
    out(f"{'OK' if stages['intake']['ok'] else 'FAILED':<10} intake rc={stages['intake']['rc']} "
        f"{stages['intake']['note']} ({time.time() - t0:.0f}s, log {stages['intake']['log']})")
    skipped = []
    if args.no_g2:
        skipped.append("g2")
        out(f"{'SKIPPED':<10} g2 (--no-g2)")
    elif stages["intake"]["ok"]:
        t0 = time.time()
        stages["g2"] = stage_g2(view, staged["intake"], staged["g2"], rundir)
        out(f"{'OK' if stages['g2']['ok'] else 'FAILED':<10} g2 rc={stages['g2']['rc']} "
            f"({time.time() - t0:.0f}s, log {stages['g2']['log']})")
    else:
        stages["g2"] = {"stage": "g2", "ok": False, "rc": None,
                        "note": "not run: intake failed"}
        out(f"{'FAILED':<10} g2 not run (intake failed)")
    t0 = time.time()
    try:
        stages["tree"] = stage_tree(Path(inputs["tome_lod"]["path"]), staged["tree"], rundir)
    except (OSError, mpq.MpqError, NotImplementedError) as exc:
        stages["tree"] = {"stage": "tree", "ok": False, "rc": None, "note": str(exc)}
    out(f"{'OK' if stages['tree']['ok'] else 'FAILED':<10} tree {stages['tree']['note']} "
        f"({time.time() - t0:.0f}s)")
    report["stages"] = stages

    # -- 5-6. install ----------------------------------------------------------
    plan = build_plan(stages, staged, pins, hasher)
    results = install(plan, priv, hasher, pinned_filetimes(pins))
    report["install"] = results
    counts = {}
    for r in results:
        counts[r["status"]] = counts.get(r["status"], 0) + 1
    out("")
    out("== INSTALL " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())))
    for r in results:
        if r["status"] in ("CONFLICT", "ERROR"):
            out(f"{r['status']:<10} {r['dest']}: {r.get('detail', '')}")
        elif r.get("time") and r["time"] != "retail":
            out(f"{'TIME':<10} {r['dest']}: {r['time']}")
        elif r["origin"].startswith(("content match", "alias")):
            out(f"{r['status']:<10} {r['dest']}  <- {r['origin']}")
    pv = install_pack_view(priv, inputs, pins)
    report["pack_view"] = pv
    if pv:
        for c in pv["conflicts"]:
            out(f"CONFLICT   pack-view: {c}")
        out(f"pack-view  {pv['path']}  (for run_boot.py: export D2R_PACK_DIR={pv['path']})")

    # -- 7. verify -------------------------------------------------------------
    rows, checks = verify(priv, pins, hasher, skipped_stages=skipped)
    print_table(rows, checks, priv)
    pinned = {r["path"] for r in rows}
    unpinned = sum(1 for r in results if r["dest"] not in pinned)
    out("")
    out(f"== {unpinned} installed path(s) have no tracked pin; their hashes go to "
        f"priv/manifest.json")
    man = write_manifest(priv, hasher, rundir)
    report["manifest"] = man
    out(f"manifest   {man['status']} {man['path']} ({man['files']} files)"
        + (f"; proposed replacement: {man['proposed']}" if man.get("proposed") else ""))

    stage_failed = [s for s in stages.values() if not s.get("ok")]
    conflicts = [r for r in results if r["status"] in ("CONFLICT", "ERROR")] + \
        ([1] if pv and pv["conflicts"] else [])
    failed = [r for r in rows if r["status"] in ("MISSING", "MISMATCH")] + \
        [c for c in checks if c["status"] in ("MISSING", "MISMATCH")]
    if stage_failed:
        rc = EXIT_STAGE_FAILED
    elif failed:
        rc = EXIT_VERIFY_FAILED
    elif conflicts:
        rc = EXIT_CONFLICT
    else:
        rc = EXIT_OK
    keep = args.keep_staging or bool(conflicts) or bool(stage_failed)
    if keep:
        out(f"staging kept: {stage_root}")
    else:
        shutil.rmtree(stage_root, ignore_errors=True)
        shutil.rmtree(view, ignore_errors=True)
    return finish(report, rows, checks, rc, args, priv, rundir)


def finish(report, rows, checks, rc, args, priv: Path, rundir: Path | None) -> int:
    summary = {}
    for r in rows + checks:
        summary[r["status"]] = summary.get(r["status"], 0) + 1
    report.update(rows=rows, checks=checks, summary=summary, exit=rc,
                  exit_meaning=EXIT_MEANING[rc], finished_utc=utc_stamp())
    text = json.dumps(report, indent=1, sort_keys=True, default=str) + "\n"
    if rundir is not None:
        (rundir / "RESTORE_REPORT.json").write_text(text, encoding="utf-8")
        reports = priv / "restore-reports"
        reports.mkdir(parents=True, exist_ok=True)
        dst = reports / f"{report['started_utc']}-{os.getpid()}.json"
        if not dst.exists():
            dst.write_text(text, encoding="utf-8")
            os.chmod(dst, 0o444)
        out(f"report     {dst}")
    if args.json:
        Path(args.json).write_text(text, encoding="utf-8")
    out("")
    out("== SUMMARY " + ", ".join(f"{k} {v}" for k, v in sorted(summary.items())))
    out(f"== EXIT {rc} ({EXIT_MEANING[rc]})")
    return rc


if __name__ == "__main__":
    sys.exit(main())
