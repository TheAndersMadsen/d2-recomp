# Storm scratch-overlap repair — independent integration verification (wave 18)

w18-storm-check, 2026-10-07. Independent re-verification of the terminal
w16-storm scratch-overlap repair using its exact retained bounded
archive-member comparison. This report records what was rerun, the exact
hashes of every input, and the hard scope limits. No storm harness,
runner or canonical library byte was modified.

## What w16-storm claimed

The inherited 64 MiB harness scratch mapping at `[0x7e000000,0x82000000)`
occupied worker TEB pages, so `CreateThread` failed and synchronous Storm
reads waited forever (rc=4 / timeout=15 / phase=file baseline). The repair
moves scratch to `[0x60000000,0x64000000)` in the documented free arena
(`platform/host/storm_harness.c` lines 105–110, `SCRATCH_VA 0x60000000u`,
`SCRATCH_SIZE 0x04000000u`). Verification was one archive member:
`data\local\lng\eng\patchstring.tbl` from the retained
`build/drlg-harness/installer-patch_d2.mpq`, read through the game's own
Storm (global `SFileOpenFile` and per-archive `SFileOpenFileEx`) and
compared byte-for-byte against `runtime/src/mpq.c`.

## Method (tests/astra_wave18/storm_verify.py)

1. Pin the three retained binary inputs by SHA-256 and copy the first
   candidate matching the recorded hash (retained w16-storm freeze first,
   canonical path as fallback).
2. Freeze the live sources the build reads — `platform/host/storm_harness.c`,
   `tools/recomp/run_storm.py`, `tools/recomp/run_boot.py`,
   `tests/storm_harness_test.py`, all of `runtime/src` and
   `runtime/include` — 110 files, each hashed into `manifest.json`.
3. Run the retained asset-free scratch/worker regression
   (`tests/storm_harness_test.py`) with `CC=gcc`, then `CC=clang`,
   strictly sequentially (one nice-10 compiler at a time).
4. Run the retained one-member comparison once per compiler, exactly as
   documented in `docs/reversing/STORM_HARNESS.md`
   (`--archive patch_d2.mpq:5000:2 --file
   'data\local\lng\eng\patchstring.tbl' --no-tables --timeout 15`).
5. Hash the native member dump (`dump/file000.bin`) and check size,
   CRC32 and SHA-256 against the retained record.
6. Re-hash every live source (drift introduced during the run) and
   diff the live tree against the retained
   `build/w16-storm/verify-b1mbyghj/final-manifest.json`.

## Pinned input hashes (all matched)

| Input | SHA-256 | Size |
| --- | --- | --- |
| 1.14b `Game.exe` | `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178` | 3,590,120 B |
| lifted `libgame114b.a` | `aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d` | 51,315,302 B |
| `installer-patch_d2.mpq` | `81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc` | 3,915,305 B |

The canonical `priv/game/1.14b/PC/Game.exe` and `build/game/libgame114b.a`
hash identically to the retained copies: the binary inputs are unchanged
since w16-storm. The prebuilt lifted library was linked as-is, never
recompiled.

Frozen source SHA-256 (full 110-file list in the run's `manifest.json`):

| Source | SHA-256 |
| --- | --- |
| `platform/host/storm_harness.c` | `72ecbc48de3ed5266f31a3e2f8a776c3538605730ea3f3bf69f08e460dbba42c` |
| `tools/recomp/run_storm.py` | `3398beb8b9d3d83520a15d973dec36f13a393e167bdc50cfae00eb7a45bc1080` |
| `tools/recomp/run_boot.py` | `7c168f785259e8e43e63667dcbef61771ff8b234ae4751529dc0e026f3d2072c` |
| `tests/storm_harness_test.py` | `e70ef7f0e0fc8b72015c8a7b0924fd94e565d4fced377ba4133b0cc55baf3a75` |
| `runtime/src/mpq.c` | `5ce211011f462b5916eac735b4c07b9ae87279918c6d8204314a814d8e972308` |

## Results (run `build/w18-storm-check/verify-20261007T194555-a3898a`)

Toolchain: gcc 16.1.1, clang 22.1.8, Python 3.14.7, aarch64 Linux.

Asset-free scratch/worker regression (`Ran 1 test ... OK` on stderr,
rc=0 both): it maps the real harness scratch range and completes a real
winshim worker lifecycle (`CreateThread` → `WaitForObject` → exit code),
and its negative control maps the original `[0x7e000000,…)` range and
proves worker creation fails there.

- GCC: `Ran 1 test in 0.594s` / `OK`
- Clang: `Ran 1 test in 0.301s` / `OK`

One-member archive comparison, both compilers:

```text
winmain hook reached after 1174 CRT imports
init fog    00404510 eax=00000000
init storm  004021e0 eax=00000001
archive C:\Diablo II\patch_d2.mpq prio=5000 ok=1 handle=7eea0088
file MATCH storm=ok        size=   53008 crc=ae637d6b native=ok data\local\lng\eng\patchstring.tbl
per-archive SFileOpenFileEx reads: 1/1 match
status: pass (rc=0)
```

Both runs: `report.json` status `pass`, rc 0, build `warnings=[]`,
flags `-std=c11 -O1 -g -fno-strict-aliasing -Wall -Wextra -Werror`,
`SUMMARY files=1 match=2 mismatch=0 tables=0/0 archives_ok=1/1`, `END`.
Native member dump `dump/file000.bin` in each output:

- size 53,008 bytes (exact)
- CRC32 `ae637d6b` (exact)
- SHA-256 `9a7fe7625d9a63dea3786a69d0059aa67d76831d1618ff2cd842462a72412d49`
  (exact, matches the w16-storm record and STORM_HARNESS.md)

The positive byte claim is backed by `storm=ok`, `native=ok`, equal
sizes, equal CRCs on both read paths, and the dumped member hash — not
by `match=1` alone (which can also mean both readers reported absence).

## Live-tree drift recorded

- Harness, runner and test sources: zero drift versus the retained
  w16-storm freeze (byte-identical `platform/`, `tools/recomp`
  runners, `tests/storm_harness_test.py`).
- Zero drift was introduced while the verification ran (all 110 frozen
  files re-hashed identically afterwards; `drift.json` empty).
- Six live files differ from the retained w16-storm
  `final-manifest.json` (`live-vs-w16.json`), i.e. peer edits landed
  after w16-storm's final check:

| File | w16 frozen SHA-256 | live SHA-256 |
| --- | --- | --- |
| `runtime/src/pe_image.c` | `60e6fdcc315a511481879d6c0e9a5feeb85e9e7de8db6ea626cc4ed7bed62f0f` | `87e2bcf3b7e67dfb10f64ec3e4182e6ea42b4e5e2a503edd4ce53049b9397bc0` |
| `runtime/src/misc_adapters.c` | `5a831fa32cb2a8bde404f25045c0e40212313c508aa99a85eedf5beb6ac76776` | `82f1153ed028a67a007d67f811c35c8069a2a5eb6b31f1314b0a7887300978fd` |
| `runtime/src/kernel32_files_adapters.c` | `b5539164cd9464c58b26bce5b52424b7abc92de2da630fcd360204f29b8d0660` | `f3d72aaa9fcec168fd7497859d7c270e251ad23d5778c40f0b152fb9f50c4203` |
| `runtime/src/winsock_adapters.c` | `2f6809bdf05003f30421be5aadc2ec430667552cb92b0ca1eea56329095df83f` | `8c6c033a89b73d1b7854c642b512e7cc732c2c500849ada1c5bf4078010cb034` |
| `runtime/include/d2r/pe_image.h` | `480b0b5fa1157116bbbb0fc4c3b0d6df001eddb69c8fdbe9a5e25475ef4b3941` | `acc841fbe5728cb663ce7c949448d895aed5766608b9381f1f49fed26e099422` |
| `runtime/include/d2r/misc_adapters.h` | `82c942f442b16129692b4e1dc3418f71ebdf118f2a461e9486a0925771ba4f27` | `1851e0f3d7d17a12bfc7be6272cca20fe2bfdb6300987ec2b14ea3df561cb658` |

This run is therefore *newer* than the w16-storm result: the measured
harness binaries were built from the live tree with those edits included
(14 lanes linked: `kernel32_*`, `advapi`, `user32`, `gdi32`, `misc`,
`audio_stub`, `import_gap`, `kernel32_boot`, `socket_stub`, `winsock` —
`dsound` reported no-register-function). The scratch repair still holds
against the current live integration state.

## Scope limits (no overclaim)

- **One archive member.** This is not corpus coverage, not the default
  three-archive set, not table-loader verification, not gameplay,
  multiplayer, Apple execution or determinism proof. w16-storm's
  unverified-scope list carries over unchanged.
- **No sanitizers.** The archive comparison was rerun as retained
  (normal builds only): the lifted library is a prebuilt, uninstrumented
  archive, so sanitized harness runs would not instrument guest-side
  code and could only produce false signals. The retained asset-free
  regression likewise has no sanitizer mode.
- **No canonical build or boot.** The library and image were linked
  read-only from retained, hash-pinned copies.
- **Runner limitation inherited:** `run_storm.py` still does not freeze
  sources or hash/drift them itself; the freeze/drift evidence here is
  external (this runner). It can count matching absence as a match;
  positive claims above carry read-status and size evidence.
- **Worker lifecycle:** the inherited harness still uses process exit
  for worker teardown; the regression covers start→wait→exit-code only.
- An earlier abandoned run (`verify-20261007T194507-44fb6c`) produced
  identical archive results but was discarded because the verification
  script itself checked the unittest `OK` line on the wrong stream; the
  script was fixed, not the test.

## Reproduce

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave18/storm_verify.py
```

Each run creates a fresh unique `build/w18-storm-check/verify-<id>/`
(about 4 minutes, one nice-10 compiler at a time) and exits 0 only if
every check passes. Direct retained-fragment reruns, if preferred:

```sh
CC=gcc   PYTHONDONTWRITEBYTECODE=1 python3 tests/storm_harness_test.py
CC=clang PYTHONDONTWRITEBYTECODE=1 python3 tests/storm_harness_test.py
```

(they use unique `build/w16-storm/worker-*` dirs and clean up), plus the
per-compiler `run_storm.py` invocation with a fresh `--out` exactly as in
`docs/reversing/STORM_HARNESS.md`.

## Writes

Only `tests/astra_wave18/storm_verify.py`, this file,
`docs/fleet/status/w18-storm-check.md`,
`docs/fleet/outbox/w18-storm-check.md`, and ignored
`build/w18-storm-check/**` were created. No git writes; no file outside
OWNED was touched; all inherited dirt preserved.
