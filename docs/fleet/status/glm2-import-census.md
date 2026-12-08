# glm2-import-census — wave 44

State: **DONE** (2026-10-08). Static import census of 1.14d Game.exe vs the
runtime's actual bindings; read-only over binaries, no boot, no git writes.

## Delivered

- `tools/import_census.py` — stdlib PE-import census: parses the import
  table with `tools/recomp/pe.py`, builds the BOUND set from the winshim.h
  alias section + `d2r_*` identifiers in production `runtime/src/*.c` +
  adapter-table literals + token-pasted `ROW(...)` rows, and the STUB-KNOWN
  set from socket_stub (WS2_32, name- and ordinal-keyed) and audio_stub
  (ddraw/binkw32/smackw32 + deferred dsound/ijl11 ordinals). MISSING names
  annotated with `metadata/win32-import-contracts.json` status.
  Deterministic `--json`, sorted `--md`, human summary by default.
  Runtime: ~0.07 s (budget 30 s).
- `tests/glm_wave2/test_import_census.py` — 16 unittest cases: synthetic
  mini-PE (test_pe.py builder pattern) covering BOUND/STUB/MISSING
  precedence, DLL-aware stub matching, macro-alias mechanism notes, ordinal
  stubs with name hints, escaped-quote-proof literal extraction, plus a
  real-image layer (subprocess, totals add up, determinism, known facts,
  <30 s) that SKIPS cleanly when priv/ is absent (`OK (skipped=4)`).
- `docs/fleet/IMPORT_CENSUS.md` — 120 lines: methodology, per-DLL table,
  top-50 MISSING with inferred roles (marked), honesty notes.

## Headline numbers (real run)

- 371 imports across 19 DLLs (342 by name, 29 by ordinal).
- **263/371 bound (70.9%)**, 46 stub-known, 62 missing → 82.5% known.
- USER32 61/61, GDI32 23/23, IMM32 11/11 bound. WS2_32 (24), binkw32 (9),
  smackw32 (6), DDRAW (2) fully stub-covered.
- 1.14d imports WS2_32, DSOUND and ijl11 entirely by ordinal; all 29
  ordinals match runtime stub tables (socket k_table 24; deferred
  dsound #1/#2, ijl11 #2/#3/#5 — the latter never registered by default
  boot).
- Missing 62: KERNEL32 35 (W-twins, resource/mapping, toolhelp32,
  LocalAlloc/Free, RtlCaptureContext), ADVAPI32 16 (Reg*A legacy, service
  control, SID/token), CRYPT32 7 + WINTRUST 1 (Authenticode), PSAPI 2,
  SHELL32 1. 25 of the 62 are ABI-catalogued `verified`.

## Verified

- `python3 tests/glm_wave2/test_import_census.py` → OK (16 tests, 0.15 s).
- `python3 tools/import_census.py` → summary line above; `--json` byte-
  identical across runs; `--md` sorted.
- `python3 tools/repo_guard.py tree` clean; `make poc test runtime` green
  (see outbox for pasted tails).
