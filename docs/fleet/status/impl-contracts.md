# impl-contracts — wave-44 integration task ③: the contract re-seal + catalogue rows

STATUS: LANDED. IAT closure reached: **preflight 334/334 bound** (impl-seams:
329/334 with 5 named refusals), boot depth preserved (39/39 steps, Rogue Camp
render intact), ×2 stable. No git writes; root folds.

## What this lane did

1. **The 9 catalogue rows** (impl-seams outbox ask 2, data-only):
   `metadata/win32-import-contracts.json` gains verified stdcall rows
   FindResourceW 12 B, FindResourceExA/W 16 B, EnumResourceNamesA/W 16 B,
   EnumResourceTypesA/W 12 B, LocalAlloc 8 B, LocalFree 4 B — exactly the
   registered adapters' shapes (kernel32_rsrc lane: 3/4/4/4/4/3/3/2/1 args).
   Evidence: the pinned SDK headers (re-fetched at win32metadata 75ec935a and
   sha256-verified against the catalogue's recorded hashes; declaration lines
   extracted for locators) + 9 new `api:*` MS Learn sources (URLs 200-checked).
   334 → **343 rows** (328 verified / 15 partial / 0 unverified);
   `import_contracts.py validate` clean.
2. **The re-seal** (ask 1): `build/game/src/contracts.c` regenerated from the
   current catalogue via `build_game.emit_contracts()`; the sealed archive's
   stale `contracts.o` member replaced by bounded member replacement —
   **77 of 78 members byte-identical** (verified by per-member extraction and
   byte-compare against the pre-reseal archive), symbol index rebuilt. The 5
   refused ordinals now read verified stdcall (dsound #1 12, #2 8; ijl11 #2 4,
   #3 4, #5 8). Link-level probe against the re-sealed archive prints
   `contract_count=343` and all 14 touched rows. Catalogue sha recorded in the
   additive `contracts_reseal` record of build/game/build_report.json.

## The sealing mechanism, as actually found (differs from the assumption)

- `make test-game-runtime-prepare` is a host prepare-path unit test; it does
  NOT regenerate contracts.c. The only generator is build_game.py's lift
  (`emit_contracts()`, called from `lift_all`).
- `build/game/libgame114b.a` is NOT a plain build_game archive: its
  build_report.json says "Bounded archive replacement; base report binds
  unchanged members", and its `rebuild_note` lists the required supplements for
  any future full regeneration: canonical gaps AND 7 recovery decoded.jsonl.
  `build/ghidra/` (canonical pcode + game114b_gaps.jsonl) is DELETED;
  `build/game/obj/` holds cache manifests but zero `.o` files; archive members
  are plain-named (`contracts.o`), not compile_all's hash-suffixed names.
  A plain `make game` would therefore have silently DROPPED the overlay —
  the bounded member replacement is the faithful re-seal, and it is also what
  the mission asked for (zero code change, contracts only).
- The dsound/ijl11 rows were already verified in the JSON; only the archived
  snapshot was stale. No JSON change was needed for the 5 ordinals.

## One non-data file touched (flagged finding)

`tests/glm_wave1/abi_contract_test.py:86` pins the catalogue row count
(`assertEqual(len(...), 334)`). The 9 ordered rows made it 343, so the
constant moved 334 → 343 to keep `make test` green. No other code, runtime,
adapter, or dispatcher byte changed.

## Gates (final bytes, this tree, 2026-10-10)

- `make test-game-runtime-prepare` → exit 0.
- `make poc test runtime` → exit 0; **59 PASS / 0 FAIL**;
  runtime/kernel32_rsrc_adapters **5805 checks 0 failed** (unchanged).
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- Boot ×2 (below), runner exit 0, `tree_stable=true` both runs.

## Boot (impl-seams' exact invocation, fresh workdirs)

`nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65
--install-data auto --input metadata/boot/single-player-create.txt --out
build/impl-contracts/boot-create` (run 2: `--out .../boot-create-x2`).
Build "ok; 0 warnings"; all 21 lanes linked (incl. audio_deferred, ijl11,
kernel32_diag, kernel32_filetime).

| metric | impl-seams (before) | run 1 | run 2 |
|---|---|---|---|
| preflight bound | 329/334 (5 refused) | **334/334** | **334/334** |
| unbound_required_by_stage | {} | {} | {} |
| first_stage_with_unbound_core | null | null | null |
| input steps | 39/39 | 39/39 | 39/39 |
| stage | frame_loop #30 | frame_loop #30 | frame_loop #30 |
| last shot present | 888 | 888 | 888 |
| presents | 1312 | 1334 | 1303 (frame jitter, same class) |
| unresolved / traps | 0 / 0 | 0 / 0 | 0 / 0 |
| plan status | blocked rc=4 (watchdog) | rc=4 | rc=4 |
| initial save | FleetHero.d2s 335 B | 335 B | 335 B |
| world render | Rogue Camp + WARRIV | same (05-world-run1.png) | same (05-world-run2.png) |

PNG conversions kept: build/impl-contracts/0[45]-*-run[12].png. Evidence:
build/impl-contracts/{boot-create,boot-create-x2}/ (reports, entry.paths.txt,
shots), gates_poc_test_runtime.log, reseal/ (pre-reseal archive + contracts.c
backups, member lists, link probe). NOT a source lane; fresh workdirs only.
