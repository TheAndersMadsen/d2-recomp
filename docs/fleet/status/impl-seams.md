# impl-seams — wave-44 INTEGRATION milestone: post-create gameplay seams

STATUS: LANDED (bounded integration). Boot verification recorded in this file
and `docs/fleet/outbox/impl-seams.md`; nothing committed; no git writes.
Task ② of INTEGRATION_STATE (post-create gameplay seams): the beyond-census
rsrc catalogue completed, the 12 preflight-unbound imports bound or decided,
boot re-measured.

## What this lane is

WORLD ENTRY landed (impl-d2lng, 79502929): the boot renders the Rogue Camp
in-world at the 65 s watchdog (rc=4 BY DESIGN). The named next integration
surface was (1) the beyond-census rsrc thunks — registered adapters that the
contract-gated dispatcher could not admit — and (2) the 12 imports the boot
preflight reported unbound (322/334). This lane closed the rsrc family to
full coverage, bound 7 of the 12, and pinned the other 5 to named owners
(their refusal is the sealed library's stale contract snapshot, not a code
gap — see the ask to root in the outbox).

## Files (all deltas vs the tree as inherited)

- `runtime/src/kernel32_rsrc_adapters.c` + `.h` — ADDITIVE: walk mode
  `RW_ENUM_TYPES` (records the ROOT directory's entries, IDs and custom
  string types, no descent), core `d2r_rsrc_types`/`d2r_rsrc_type_at`
  (bulk + exact, mirroring the name enumerators), guest adapters
  `EnumResourceTypesA/W` (3 args, 12 B; callback via `d2r_call_guest`,
  stop-on-zero still TRUE, unknown module 0 + 1812; the A form folds
  UTF-16 type names to Latin-1, the W form copies them through). Table
  17 → 19 rows. No existing row or path changed.
- `runtime/src/kernel32_diag_adapters.c` + `.h` — NEW lane (auto-discovered
  by the boot): FlushInstructionCache 3 / SetConsoleCtrlHandler 2 /
  FatalAppExitA 2 / CreateProcessA 10 / ReadProcessMemory 5, all stdcall
  with the catalogue widths. Decisions per import below.
- `runtime/src/kernel32_filetime_adapters.c` + `.h` — NEW lane:
  GetFileTime 4 / SetFileTime 4, marshaling over the winshim bodies.
- `runtime/src/audio_deferred_adapters.c` + `.h` — NEW lane: binds the
  deferred DSOUND ordinals (#1 DirectSoundCreate, #2 DirectSoundEnumerateA)
  through the existing audio_stub registrar.
- `runtime/src/ijl11_adapters.c` — NEW file = the (formerly orphan)
  ijl11_ordinals.c bodies verbatim + a no-arg lane registrar
  `d2r_register_ijl11()` pinning the verified ordinals (#2 ijlInit,
  #3 ijlFree, #5 ijlWrite). `runtime/src/ijl11_ordinals.c` is now a
  one-line include shim of it (nothing linked the old TU; no duplicate
  symbol surface). Header gains the `d2r_register_ijl11` declaration.
- `runtime/src/winshim.c` + `runtime/include/d2r/winshim.h` — ADDITIVE
  host bodies `d2r_GetFileTime`/`d2r_SetFileTime` over the stdio file
  table (fstat; FILETIME {low, high} dword pairs by host address) and the
  matching `#define` aliases in the kernel32-files block.
- `Makefile` + `platform/apple/CMakeLists.txt` — GAME_RUNTIME_ADAPTERS_SRC
  and d2rgame_primary_host gain kernel32_diag_adapters.c,
  kernel32_filetime_adapters.c, audio_deferred_adapters.c,
  ijl11_adapters.c (the link set that gains the four lane TUs).
- `tests/glm_wave2/kernel32_rsrc_adapters_test.c` — ADDITIVE
  `test_enum_types` (walker + adapters, both fixtures, stop-on-zero,
  1812 miss) + a 3-arg fake `EnumResTypeProc` target; registration
  expectations 17 → 19. No expectation weakened.
- `tests/glm_wave2/kernel32_diag_adapters_test.c`,
  `kernel32_filetime_adapters_test.c`,
  `audio_deferred_adapters_test.c` — NEW canonical suites; one-line
  include shims in `runtime/src/` (stock wildcard, lng/rsrc pattern).
- `build/impl-seams/` (ignored) — verification workdir: gate logs, boot
  workdir `build/impl-seams/boot-create/`, 04/05 PNG conversions. NOT a
  source lane.

## The catalogue — beyond-census rsrc thunks

The 1.14b boot image imports ONLY five resource APIs (FindResourceA,
LoadResource, LockResource, SizeofResource, FreeResource) — all bound
since impl-d2lng, catalogue rows verified, and none of the beyond-census
names below has a thunk in this image, so none can trap a Game.exe
caller today. The trap risk is a FUTURE import surface (the 1.14d image
imports LocalAlloc/LocalFree; a guest-loaded DLL could import any).

| Thunk | adapter | registered | catalogue row (JSON) | notes |
|---|---|---|---|---|
| FindResourceA | rsrc lane | yes (row-backed) | verified | binds; arg-order fix was impl-d2lng |
| LoadResource | rsrc lane | yes | verified | arena copy, cached |
| LockResource | rsrc lane | yes | verified | identity |
| SizeofResource | rsrc lane | yes | verified | exact |
| FreeResource | rsrc lane | yes | verified | re-copy on reload |
| FindResourceW | rsrc lane | yes | none | registered; binds only with a row |
| FindResourceExA/W | rsrc lane | yes | none | (hmod, TYPE, name, LANGID) |
| EnumResourceNamesA/W | rsrc lane | yes | none | guest callback via d2r_call_guest |
| EnumResourceTypesA/W | rsrc lane | yes (NEW this lane) | none | was entirely absent |
| LocalAlloc | rsrc lane + winshim alias | yes | none | lifted C callers use the alias, no dispatch |
| LocalFree | rsrc lane + winshim alias | yes | none | same |
| LocalReAlloc/Size/Lock/Unlock/Discard | rsrc lane | yes | none | Win32 error semantics, 512-slot table |

"Registered but no catalogue row" = the shim sits in the table; a thunk
for it would fail `contract_pop` ("has no ABI contract in the catalogue")
until `metadata/win32-import-contracts.json` gains rows (exact proposal in
the outbox — that file is not this lane's write).

## The 12 preflight-unbound imports — decisions

| import | decision | where |
|---|---|---|
| KERNEL32!GetFileTime | ADAPTER (real): fstat access/write times; creation reports the write time (POSIX has no birth time — documented deviation) | kernel32_filetime + winshim body |
| KERNEL32!SetFileTime | ADAPTER (validated no-op): handle checked, stamps not persisted (no portable C11 write) | kernel32_filetime + winshim body |
| KERNEL32!FlushInstructionCache | STUB: no-op TRUE — lifted guest code never rewrites executed code on this runtime | kernel32_diag |
| KERNEL32!SetConsoleCtrlHandler | STUB: accepted TRUE, handlers never invoked (no console signal source) | kernel32_diag |
| KERNEL32!FatalAppExitA | ADAPTER: bounded message read + one stderr line (`d2r: FatalAppExit: …`), returns — the watchdog owns termination | kernel32_diag |
| KERNEL32!CreateProcessA | STUB (refusal): FALSE + ERROR_NOT_SUPPORTED (50), counted in stats | kernel32_diag |
| KERNEL32!ReadProcessMemory | ADAPTER: current-process pseudo-handle only — bounded page-stepped guest→guest copy, Win32 partial-copy semantics (ERROR_PARTIAL_COPY 299, bytes-read written); other handles 6 | kernel32_diag |
| DSOUND!#1 | REGISTERED (existing audio_stub body, ordinal 1) — bind refused by the sealed archive's stale contract snapshot (see outbox ask 1) | audio_deferred |
| DSOUND!#2 | REGISTERED (existing audio_stub body, ordinal 2) — same refusal | audio_deferred |
| ijl11!#2/#3/#5 | REGISTERED (the bodies' own TU became lane "ijl11", `d2r_register_ijl11` pins 2/3/5) — same refusal | ijl11 |

## Gates (final bytes, this tree, this date)

- `make poc test runtime` → exit 0; **58 PASS / 0 FAIL** (was 56: +3 new
  suites). Suite detail: runtime/kernel32_rsrc_adapters **5805 checks 0
  failed** (was 5745), runtime/kernel32_diag_adapters 43/0,
  runtime/kernel32_filetime_adapters 33/0, runtime/audio_deferred_adapters
  19/0. All four also ASan/UBSan clean (leak detection on).
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `make test-game-runtime-prepare` → exit 0 (the link set gained the four
  lane TUs).

## Boot (ladder c) — MEASURED, same invocation as impl-d2lng

`nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65
--install-data auto --input metadata/boot/single-player-create.txt --out
build/impl-seams/boot-create` (fresh workdir; never build/game,
build/w12-boot, or the impl-d2lng evidence). Runner exit 0; build "ok;
0 warnings".

| metric | impl-d2lng (before) | impl-seams (this run) |
|---|---|---|
| preflight bound | 322/334 (12 unbound) | **329/334** (5 refused, named) |
| lanes linked | 17 | **21** (+audio_deferred, ijl11, kernel32_diag, kernel32_filetime) |
| input steps | 39/39 | 39/39 |
| last shot present | 888 | 888 |
| total presents | 1296 | 1312 (watchdog cut later in the loop) |
| imports called | 145,015,482 | 144,653,458 (frame-loop jitter, same class) |
| plan status | blocked rc=4 (watchdog) | blocked rc=4 (watchdog) |
| unresolved transfers / traps | 0 / 0 | 0 / 0 |
| initial save | FleetHero.d2s 335 B v96 | FleetHero.d2s 335 B v96 |
| world render | Rogue Camp + WARRIV hover | Rogue Camp + WARRIV hover (shot 05) |

Honest reading: EXECUTION DEPTH is unchanged — 39/39 steps, frame_loop
stage, guest ALIVE at the watchdog — because the in-world loop touches
none of the newly bound surfaces (0 calls to GetFileTime/SetFileTime/
FlushInstructionCache/SetConsoleCtrlHandler/FatalAppExitA/CreateProcessA/
ReadProcessMemory/DSOUND/ijl11 in entry.paths.txt). The measured gain is
IAT closure (322 → 329 shim-bound, remaining 5 with named owners and
reasons), plus the completed rsrc family for the next import surface.
The new blockers are NAMED, not new: the 5 ordinal refusals are the sealed
libgame114b.a contract snapshot predating the catalogue's ordinal
verification (build/game/src/contracts.c rows are D2R_CONTRACT_UNKNOWN
where metadata/win32-import-contracts.json says verified) — a library
re-seal admits the existing registrations with zero code change.
