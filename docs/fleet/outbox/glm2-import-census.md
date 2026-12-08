# outbox — glm2-import-census (wave 44)

FILES:
- tools/import_census.py — stdlib import census (pe.py imports; BOUND =
  winshim.h aliases + d2r_* impls + adapter-table literals + ROW() rows;
  STUB-KNOWN = socket_stub/audio_stub incl. ordinal-keyed rows; MISSING
  annotated with win32-import-contracts.json status; --json/--md/summary).
- tests/glm_wave2/test_import_census.py — 16 unittest cases; synthetic
  mini-PE (test_pe.py builder pattern) + real-image layer that skips
  cleanly when priv/ is absent.
- docs/fleet/IMPORT_CENSUS.md — 120-line methodology + per-DLL table +
  top-50 MISSING with inferred roles + honesty notes.
- docs/fleet/status/glm2-import-census.md — this lane's status.
- artifacts: build/glm2-import-census/run-20261008-wave44/{census.json,
  census.md, summary.txt} (gitignored).

VERIFY:
- python3 tests/glm_wave2/test_import_census.py
  → "Ran 16 tests in 0.150s / OK" (and "OK (skipped=4)" with
  D2R_CENSUS_GAME_EXE pointed at a missing path — skip path proven).
- python3 tools/import_census.py →
  "263/371 imports bound (70.9%) | stub-known 46 | missing 62"
  (--json byte-identical across runs; ~0.07 s, budget 30 s).
- python3 tools/repo_guard.py tree →
  "repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)".
- make poc test runtime → exit 0; tail:
  "runtime unitcomp: PASS / PASS runtime/unitcomp ... runtime winshim:
  PASS / PASS runtime/winshim".

STATUS: done. Key facts: 371 imports / 19 DLLs (342 by name, 29 by
ordinal). USER32/GDI32/IMM32 100% bound; WS2_32/binkw32/smackw32/ddraw
100% stubbed. 1.14d imports WS2_32/DSOUND/ijl11 entirely by ordinal — all
29 ordinals match runtime stub tables; dsound #1/#2 + ijl11 #2/#3/#5 are
deferred rows never registered by default boot. 62 missing (KERNEL32 35:
W-twins/resource-mapping/toolhelp32/LocalAlloc; ADVAPI32 16: Reg*A +
service + SID/token; CRYPT32 7 + WINTRUST 1 Authenticode; PSAPI 2;
SHELL32 1); 25 of 62 ABI-catalogued verified.

PROPOSALS (files I don't own):
- platform/host/game_runtime.c: after catalogue verification of dsound
  ordinals 1/2, call d2r_register_audio_stub_dsound_ordinals(1, 2) so the
  DSOUND ordinal imports stop trapping (AUDIO_STUBS.md documents the
  opt-in gate).
- winsock_adapters.c: register real ws2_32 bodies by ORDINAL too (or make
  d2r_register_shim alias name→ordinal), else the 24 ordinal socket
  imports always hit the failure stubs even with real adapters compiled
  in.
- kernel32_process_adapters (or boot): LocalAlloc/LocalFree deserve winshim
  shims over the process heap (CRT-era callers commonly use them).

NEXT: highest-leverage adapter batches, in order — (1) resource/mapping
family (verified ABI), (2) W-twins of bound A functions, (3) Reg*A legacy
registry twins, (4) toolhelp32 fail-empty enumeration; then re-run this
census to confirm the bound% moves (the tool doubles as the lane's
acceptance metric).
