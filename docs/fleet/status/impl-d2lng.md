# impl-d2lng — wave-44 INTEGRATION milestone: D2.LNG datafile → resource-API wiring

STATUS: LANDED (bounded integration). Boot verification recorded in this file
and `docs/fleet/outbox/impl-d2lng.md`; nothing committed; no git writes.

## What this lane is

The NAMED INTEGRATION TASK (FLEET_WAVE44.md §"NAMED INTEGRATION TASK", recon
2026-10-10): the boot's LNG blocker decomposed into (1) a flag-2
(LOAD_LIBRARY_AS_DATAFILE) LoadLibraryExA path and (2) minimal resource APIs
reading the mapped bytes. When this lane started, the tree already contained
the flag-2 mapping (w17-world's `load_datafile` + `d2r_pe_load_datafile`,
boot-verified in docs/reversing/BOOT_PROGRESS.md "Wave17") and the wave-44
KERNEL32 resource lane `kernel32_rsrc_adapters.c` (walker + FindResource* /
LoadResource / LockResource / SizeofResource / FreeResource + Local* family,
own test lane) — but **nothing connected them**: `load_datafile` never bound
`d2r_rsrc_set_module`, so every FindResource*/LoadResource on a datafile
handle failed with ERROR_RESOURCE_DATA_NOT_FOUND. This lane is that
integration, plus the verification ladder.

## Files (all deltas vs the tree as inherited)

- `runtime/src/misc_adapters.c` — ADDITIVE, flag-2 branch only:
  include `d2r/kernel32_rsrc_adapters.h`; `load_datafile` binds
  `d2r_rsrc_set_module(base|1, host_ptr(base,len), len)` after the mapping
  succeeds (rollback + ERROR_NOT_ENOUGH_MEMORY when the 8-slot registry is
  full); `datafile_destroy` unbinds BEFORE the bytes unmap. The registered
  module path (flags 0/8) is untouched.
- `runtime/src/kernel32_rsrc_adapters.c` — 2-line correctness fix found by
  the real-bytes unit test: `find_resource` read the NON-Ex FindResourceA/W
  arguments as (h, NAME, TYPE); Win32 is (h, lpType, lpName) for BOTH shapes
  (FindResourceEx only appends wLANGID). The Ex path was already correct.
- `tests/glm_wave2/kernel32_rsrc_adapters_test.c` — the canonical test's
  FindResourceA/W call sites were written against the inverted order (they
  hit the fixture's RCDATA id 7 leaf only because the adapter swapped the
  args); all sites mechanically moved to the Win32 (TYPE, NAME) order,
  comments updated. No expectation weakened; misses still assert 1813/1814.
- `Makefile` + `platform/apple/CMakeLists.txt` — `kernel32_rsrc_adapters.c`
  added beside `misc_adapters.c` in GAME_RUNTIME_ADAPTERS_SRC and
  d2rgame_primary_host (any binary linking misc_adapters.c now needs the
  rsrc TU for `d2r_rsrc_set_module`).
- `build/impl-d2lng/` (ignored) — verification workdir: real-byte unit test
  `d2lng_walk_test.c`, gate/boot logs, run artifacts. NOT a source lane.

## Real D2.LNG facts proven (unit tier, build/impl-d2lng/d2lng_walk_test)

42/42 checks, gcc -Wall -Wextra -Werror, ASan/UBSan clean, deterministic;
inputs/D2.LNG is a read-only copy of priv/game/1.14d/D2.LNG
(444-byte-identical sha256 443b06d96aea1465…):
- RT_ACCELERATOR(9)/name 100/lang 0x409 → 8 bytes: fVirt 0x93, key 0x58,
  cmd 0x9CA4 — the leaf Game.exe's LNG manager wants via
  LoadAcceleratorsA(hLNG, MAKEINTRESOURCE(0x64)) (FUN_0044c940, Ghidra).
- RT_MESSAGETABLE(11)/name 1/lang 0x409 → 0x134 bytes, 1 block, ids
  0xEFFF0001..0xEFFF0008 (Storm launcher error tier; contents withheld per
  LNG_READER.md policy).
- no RT_STRING(6) leaf (NOT_FOUND), FindResourceEx best-language fallback
  (exact → neutral → first) proven on real bytes.
- adapter seam on a real arena/CPU: verbatim map at 0x50000000 → registry
  bind → FindResourceExA/FindResourceA/SizeofResource/LoadResource (copy +
  idempotence)/LockResource/FreeResource → foreign-handle miss → unbind
  stops lookups.

## Gates (ladder b, this tree, this date)

- `make poc test runtime` → exit 0, 56 PASS / 0 FAIL (includes
  runtime/kernel32_rsrc_adapters 5745 checks 0 failed with the order fix).
- `make test-game-runtime-prepare` → exit 0 (the link set that gained the
  rsrc TU).
- `python3 tools/repo_guard.py tree` → clean, 0 violations.

## Boot library provenance (deviation, recorded)

`build/game/libgame114b.a` (canonical aa714de2…) was missing from the tree
(cleaned). Restored as a reflink copy of the sealed wave-45 archive-recovery
rebuild `build/w45-archive-recovery/rebuild-114b-4y319t59/libgame114b.a`
sha256 527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c —
78 members, 13,702 lifted definitions, source hashes matched against the
historical cache by that lane (see its archive-validation.json +
historical-source-comparison.json). The boot therefore binds a rebuilt
archive of the same lift, not the deleted canonical bytes.

## Boot (ladder c) — MEASURED

Command + full measured outcome: `docs/fleet/outbox/impl-d2lng.md`. Workdir
`build/impl-d2lng/boot-create/` (fresh; never build/game, never the frozen
build/w12-boot or build/w17-world evidence). Headline: runner exit 0;
`LoadLibraryExA("D2.LNG", NULL, 2) -> eax=50000001` (entry.paths.txt:407);
"Unable to start LNG manager." absent; 39/39 input steps; 1296 presents;
145,015,482 imports; rc=4 at the 65 s watchdog BY DESIGN with the guest
ALIVE in the frame loop; shots 04/05 show the ROGUE CAMP rendered in-world
(Barbarian, NPCs, full HUD; 05 carries a "WARRIV" hover name label) — the
first world-entry frames in fleet evidence. Initial save FleetHero.d2s 335 B
version 96 (+ .key/.map/.ma0). The w17 cpu-trap 0x464d65 did not reproduce
on this tree. The boot path calls no resource APIs (LNG init gates on the
load + LoadAcceleratorsA only) — the resource seam is proven by the unit
tier and the lane suite, not by this trace.
