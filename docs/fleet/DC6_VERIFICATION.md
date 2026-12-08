# DC6 verification — w18-dc6-fixtures (wave 18)

Isolated re-verification of the **existing** DC6 focused suite
(`runtime/src/dc6_test.c`, decoder `runtime/src/dc6.c`) under GCC and Clang,
normal and sanitized, from a frozen source snapshot with unique per-run
outputs. Runner: `tests/astra_wave18/dc6_verify.py`.

**Scope honesty up front:** this verifies the authored decoder tests only.
The real-asset smoke path was **not** exercised (no extracted `.dc6` or
palette file exists in this tree; none was downloaded or published), and no
claim is made about actual in-game sprite rendering or boot integration —
w17-world exclusively owns boot and the canonical archive.

## Run record (2026-10-07)

- Run dir: `build/w18-dc6-fixtures/run-20261007T174324Z-p324190/`
  (manifest with all 42 frozen input hashes, exact argv, per-config logs:
  `manifest.json`)
- Git HEAD at run time: `80c922e556af47c3f89ddbc313fd67c1938c060f`
- Host: Linux 7.1.13-3-2-ARCH aarch64, Python 3.14.7, all builds/runs under
  `nice -n 10`, one compiler at a time (serial configs)
- Toolchains: `gcc (GCC) 16.1.1 20260430`, `clang version 22.1.8`
- Flags: `-std=c11 -Wall -Wextra -Werror`; normal `-O2`; sanitize `-O1
  -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all`
  with `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
  UBSAN_OPTIONS=halt_on_error=1` (byte-identical to Makefile
  `SANITIZE_FLAGS` / `runtime-sanitize` env)

### Frozen source snapshot (sha256, full values in manifest.json)

| Input | sha256 | bytes |
|---|---|---|
| `runtime/src/dc6_test.c` | `f33d1d31daaecb266f5d3f5393ff234dedfbd3a3b8d2ba5be63c45ed44a2200e` | 18452 |
| `runtime/src/dc6.c` | `4f4bab22d3d4e153f5dbf77c1299e169a7c42dc76c133a87d362030d5895882b` | 8850 |
| `runtime/src/address_space.c` | `dd64685959b4d1781be34631ec596908498c003fc5a1bebd51966a6503e3656d` | 30338 |
| `runtime/include/d2r/dc6.h` | `49e52fc47dcffd5f6f3dc8ac3058c45fe5ce2a285f82b9a52f6425632238f6eb` | 4594 |

All 42 inputs (these + every `runtime/include/d2r/*.h`, matching the
Makefile `%_test` rule's wildcard deps) were copied read-only into the run
dir before building and re-hashed after the run: **no drift**.

### Results — 4/4 configs PASS

| Config | Build | Run rc | Checks | Binary sha256 (distinctness proof) | Wall |
|---|---|---|---|---|---|
| gcc-normal | OK | 0 | 6/6 | `7fb7323dddd56394…4e8604eef3` | 0.507s |
| gcc-sanitize | OK | 0 | 6/6 | `f7a28cf6fe74059d…c4502568` | 0.754s |
| clang-normal | OK | 0 | 6/6 | `222437693d0439a4…f144552f` | 0.312s |
| clang-sanitize | OK | 0 | 6/6 | `44b5eea25d5ea21e…c37eee09ce` | 0.526s |

All four binary hashes differ (hard runner requirement — identical binaries
would mean the second toolchain was never actually exercised). ASan+UBSan
reported no errors, no leaks.

## Verify (reproduce)

```
python3 tests/astra_wave18/dc6_verify.py
# optional single-file real-asset smoke (NOT run here; see Unsupported):
python3 tests/astra_wave18/dc6_verify.py --smoke FILE.dc6 PAL.dat
```

Actual output of the recorded run:

```
[dc6_verify] run dir: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w18-dc6-fixtures/run-20261007T174324Z-p324190
[dc6_verify] frozen runtime/src/dc6_test.c sha256=f33d1d31daaecb26... (18452 B)
[dc6_verify] frozen runtime/src/dc6.c sha256=4f4bab22d3d4e153... (8850 B)
[dc6_verify] frozen runtime/src/address_space.c sha256=dd64685959b4d178... (30338 B)
...
[dc6_verify] PASS gcc-normal rc=0 checks=6/6 (0.507s)
[dc6_verify] PASS gcc-sanitize rc=0 checks=6/6 (0.754s)
[dc6_verify] PASS clang-normal rc=0 checks=6/6 (0.312s)
[dc6_verify] PASS clang-sanitize rc=0 checks=6/6 (0.526s)
[dc6_verify] binaries distinct: True
[dc6_verify] VERDICT PASS (4 configs, coverage pinned at 6 checks)
```

Per-check lines printed identically by all four binaries:

```
dc6: basic decode exact
dc6: shared frame pointer decodes through both entries
dc6: flipped (top-down) storage decodes exact
dc6: row boundaries, transparent runs, output guards and negative errors exact
dc6: two directions, reordered pointers, signed extrema and output reuse exact
dc6: malformed input (truncation+garble at every byte) handled
runtime dc6: PASS
```

## Precise coverage (retained authored fixtures)

All fixtures are **hand-encoded inside `dc6_test.c`** (RLE written byte by
byte; expected pixels are independent of the decoder) — no game bytes, no
published binary assets. The runner pins these six checks by exact output
line; an upstream test change that adds/removes a check fails the next run
instead of silently passing against this doc.

1. **Basic frame** (`test_basic`) — 5×3 frame, transparent + opaque runs,
   bottom-up scanline storage, exact pixel equality, header fields
   (w/h/offsets) verbatim.
2. **Shared frame pointer** (`test_shared_pointer`) — two frame headers, one
   RLE payload via duplicate pointer (the D2CMP seek-by-pointer trap); both
   entries decode to identical pixels.
3. **Flipped storage** (`test_flipped`) — top-down (Flipped=1) scanline order.
4. **RLE boundaries + guards** (`test_run_boundaries`) — direct hand-written
   scanlines: skip past width, truncated literal, missing end-of-row,
   max-length skip, output-buffer guard (writes confined to requested
   canvas), `-D2R_DC6_ERR_ARG`/`-D2R_DC6_ERR_OVERFLOW` negative paths,
   `d2r_dc6_errstr` text.
5. **Multi-direction layout** (`test_multidirection`) — 2 directions × 2
   frames, pointer-table order ≠ payload order, INT32_MIN/MAX offsets,
   double-free safety, `d2r_dc6_from_file` error cleanup contract.
6. **Malformed-input fuzz (bounded)** (`test_malformed`) — one synthetic 4×4
   fixture truncated at **every** byte offset and garbled at **every**
   offset × 6 values (0x00/0x01/0x7F/0x80/0xFF/0x7A); plus targeted
   structural errors: huge directions, zero frames, out-of-range pointer,
   zero width, RLE overrun, undersized buffer, bad frame index. Must never
   crash — proven under ASan+UBSan in both sanitize configs.

## Explicitly unsupported / not covered

- **Real-asset smoke not exercised.** The suite's
  `dc6_test FILE.dc6 PAL.dat OUT.ppm` mode compiled and linked (it is part
  of the binary) but was never run: no extracted `.dc6` or palette file
  exists in this worktree (`find priv/game -iname '*.dc6'` → empty). The
  runner exposes it opt-in (`--smoke`); no assets were downloaded and none
  published. Any future smoke result must be recorded separately from the
  six synthetic checks above.
- **No in-game rendering claim.** DC6 decode is not wired to any verified
  game boot/frame path here; current boot stops at D2.LNG loading (w17-world
  owns boot/canonical archive). This doc verifies the decoder unit contract.
- **Encoding 2 and 24-bit (flags=4) DC6 variants untested.** Fixtures use
  encoding 1 / flags 1 only; `dc6.c` stores `version`/`flags`/`encoding`
  verbatim without branching, so those variants have no authored coverage.
- **Fuzz is bounded by design.** The malformed-input sweep covers exactly
  one authored fixture file (all offsets × truncation/garble), not a corpus.
  w18-dc6-fixtures deliberately performs **no broad corpus sweep**.
- **Single host/toolchain.** aarch64 Linux, gcc 16.1.1 / clang 22.1.8. No
  macOS/iOS or other-target toolchain was exercised (platform Apple work is
  w18-apple-startup's).

## Current source drift

`git status` at run time shows `runtime/src/dc6.c`, `runtime/src/dc6_test.c`
and `runtime/include/d2r/dc6.h` **unmodified** relative to HEAD
`80c922e5…` — the tested snapshot is exactly the committed DC6 source. The
broader worktree carries in-flight edits owned by other agents (Makefile,
platform/, several runtime modules); none are inputs to this build, and the
post-run re-hash proved no input changed underneath this run. The Makefile's
aggregate `runtime` target is w18-build's to verify; this runner never
touches shared `build/` paths.

`python3 tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard
binaries/assets tracked (0 violations)`.
