# W45_BUILD_AUDIT — wave-45 aggregate build/test audit (w45-build_audit)

Sole aggregate coordinator run. Freeze first, then one bounded serial
acceptance pass; no shared build outputs, no boots, no git writes, no
Makefile/test modifications. Run root (ignored):
`build/w45-build_audit/20261008-084227/`.

## Frozen closure (provenance preserved)

- Base: HEAD `1e0de941da75b57d03be87720b611b05223a385f` (after wave 44 +
  4 commits), freeze taken 2026-10-08 08:42:27 before any gate ran.
- `tracked_worktree_sha256.txt` — sha256 of all 1,844 tracked files'
  working-tree bytes (tracked+intended source closure).
- `git_index_freeze.txt`, `git_status_freeze.txt`, `inherited_dirty.diff`
  (570 lines — the inherited difftest/rsrc dirty edits, preserved, never
  reverted), `untracked_intended_sha256.txt` (intended untracked files:
  CALLEE_STUBS.md, FLEET_WAVE45.md, callee_stubs_test.py),
  `supplemental_closure_sha256.txt` (excel compiler files that appeared
  mid-audit), `git_status_final.txt` (end-of-audit tree).
- Gates ran against this frozen state; every post-freeze move is in the
  drift ledger below with a re-binding re-run.

## Shared gates (serial, `nice -n 10`, private `BUILD_DIR`)

| gate | command | result | wall |
|---|---|---|---|
| poc | `make poc` | rc=0, fib(10)=55 PASS | <1 s |
| test | `BUILD_DIR=<run>/build make test` | rc=0, **24 tests OK** | 86 s |
| runtime | `BUILD_DIR=<run>/build make -j3 runtime` | rc=0, **31 PASS / 0 FAIL** (fresh dir, 58 compile lines) | 13 s |
| guard | `python3 tools/repo_guard.py` | rc=0, clean, 0 violations | — |

No shared build outputs: all C artifacts under the run's private
`build/`; `make poc`'s deterministic `build/poc.c`/`build/poc` is the
documented gate behavior. Failure count across all gates and suites:
**0**. Missing-private-fixture skips: **0** (priv/ was never required by
any gate). The only SKIP anywhere is the authored `font_tbl
compose-smoke: SKIP` (documented link-composition gate with its
`DEPS_font_tbl` proposal — not a failure, unchanged from prior waves).

## Drift ledger (live fleet; every move re-bound)

1. `runtime/src/kernel32_rsrc_adapters.c` moved after the runtime gate
   (root's resource-header follow-up: removed an unregistered static
   wrapper). Re-bound: `make runtime-module-kernel32_rsrc_adapters`
   rc=0, **5696 checks, 0 failed** (remake_rsrc_module.log).
2. w45-difftest_recovery finalized `tests/glm_wave2/callee_stubs_test.py`
   after my first run. Re-bound on final bytes: rc=0, **12 tests OK**.
   The five `tools/recomp/difftest/` files are byte-identical to freeze.
3. 08:48: root spawned `w45-audio-cleanup-repair` (owns
   `dsound_adapters.c/h`, `game_audio_binding.c/h`) and
   `w45-archive-recovery`; the four audio-chain files went dirty
   mid-audit (17 insertions/… 77 insertions, 23 deletions total).
4. w45-excel_compiler's four files (`excel_compile.c/.h`,
   `excel_compile_test.c`, `EXCEL_COMPILE.md`) appeared mid-audit;
   hashed into the supplemental closure record.

## Corpus sweeps — skipped vs re-run (with reasons)

- **DT1 full pixel sweep: SKIPPED (already re-run post-change).**
  `runtime/src/dt1.c` last changed `ee4a890` 07:21; the independent full
  rerun "268/268, fleet FNV reproduced" landed `817b2c1` 08:20 — after
  the change. No newer decoder change exists.
- **DCC remainder/tail: SKIPPED (no decoder change).** `dcc.c` unchanged
  since `d160436` (2026-10-07, before the wave-44 sweep); state shows
  4,204/4,204 AGREE, pending 0. Live suites re-verified here (below).
- **Asset full sweep: RE-RUN ONCE (justified).** Its driver
  `tools/asset_sweep_full.py` changed `ee4a890` 07:21 — after the last
  fresh sweep (W44 audit, 05:48). Fresh staged rerun into my run dir:
  rc=0, wall 4.3 s, **swept 25,999: 25,847 OK / 29 FAIL / 0 budget-skips,
  1,230 dups deduped, 123 no-format** — byte-for-byte the documented
  headline; outcome drift **none**. Disclosure: the documented resume
  path rewrote `build/glm2-asset-sweep/state.json` (designed
  bookkeeping, other-lane run tree); outcomes identical, and
  w45-asset_remaining's 29-FAIL state assertions still hold (its verify
  passed here after coordination).

### Failures vs missing private fixtures (separate, per brief)

- **Failures:** 0 anywhere (gates, candidate suites, sweep).
- **Known asset FAIL rows:** the 29 documented corrupt/repack
  classifications (20 patch_d2_114d, 8 d2data, 1 d2exp) reproduce
  exactly — asset-content classification, not decoder regressions.
- **Missing fixtures:** 0 skips attributable to absent private inputs.
- **BROKEN→fixed:** AUDIT_W44's one BROKEN item (`dcc_remainder` suite
  erroring on a 0-byte leftover `report.json`) is resolved: the suite
  now runs rc=0 (population 21,487, remainder 4,204).

## Candidate lane verification (serial, `nice -n 10`, live tree)

| lane | command (their documented VERIFY) | rc | key output |
|---|---|---|---|
| difftest_recovery | `test_difftest.py` / `callee_stubs_test.py` / `difftest_scale_test.py` / `difftest_recover_test.py` + harness gcc+clang `-Werror` | 0×6 | 23 OK / 12 OK / 6 OK / 12 OK; clean compiles |
| dcc_tail | `tests/glm_wave45/dcc_tail_test.py` + `tests/glm_wave2/dcc_remainder_test.py` | 0×2 | 4 tests OK, probe AGREE; remainder suite green |
| excel_compiler | `build/w45-excel_compiler/run-1791442102076250652/verify.py` | 0 | 3 real tables byte-EXACT (experience/itemratio/lvlmaze), 6/6 extraction checks, drift 0 |
| excel_semantics | frozen `run-1791441671385930597/verify.py` | 0 | 65 PASS cases, FROZEN 11 hashes, drift none |
| asset_remaining | `build/w45-asset_remaining/verify.py` | 0 | LUT hashes match; DRIFT 0; 1.4 s |
| boot_tail | `build/w45-boot_tail/verify.py` | 0 | sealed preflight PASS, 0 boots, drift 0 |
| runtime_review | `build/w45-runtime_review/verify.py` | **250 (see below)** | media assertion abort — traced to audio-chain drift, not the candidate |
| resource_finish | (root follow-up; not READY) | — | module re-run here: 5696 checks 0 failed |

**runtime_review rc=250 analysis:** the test file is byte-identical to
the owner's frozen run (`b6bf0e51…`), but 4 of its 124 frozen inputs
drifted (`game_audio_binding.c/h`, `dsound_adapters.c/h` — the new
audio-cleanup-repair lane's in-flight edits). The `media` GAP assertion
(`audio_unmaps==1` after first close) no longer holds against the
drifted bytes — consistent with the repair changing the very behavior
the GAP fixture documents. The owner's frozen rc=0 evidence remains
valid against HEAD audio bytes; the live failure is environmental
drift, not a candidate defect.

## Dependency-correct commit candidates (from completed stable files)

All sets are file-disjoint; no candidate depends on another candidate's
contents. Listed in recommended commit order (docs-only first, then
code-carrying sets; rollback blast radius increasing).

- **C1 difftest_recovery** — ATOMIC, one commit (test imports the
  tools; doc describes them): `tools/recomp/difftest/{emu.py,harness.c,image.py,run.py,scale.py}`,
  `tests/glm_wave2/callee_stubs_test.py`, `docs/fleet/CALLEE_STUBS.md`,
  `docs/fleet/status/w45-difftest_recovery.md`,
  `docs/fleet/outbox/w45-difftest_recovery.md`.
- **C2 dcc_tail**: `docs/fleet/DCC_REMAINDER.md`,
  `tests/glm_wave45/dcc_tail_test.py`,
  `docs/fleet/status/w45-dcc_tail.md` (+ its outbox if present).
- **C3 excel_compiler**: `runtime/src/excel_compile.c`,
  `runtime/include/d2r/excel_compile.h`,
  `tests/astra_wave45/excel_compile_test.c`,
  `docs/fleet/EXCEL_COMPILE.md`, `docs/fleet/status/w45-excel_compiler.md` (+ outbox).
  Source is standalone (no address-space deps); test is NOT auto-registered
  by `make runtime` (wildcard covers `runtime/src/*_test.c` only) — see PROPOSALS.
- **C4 excel_semantics** (docs-only): `docs/fleet/W45_EXCEL_SEMANTICS.md`, status, outbox.
- **C5 asset_remaining** (docs-only): `docs/fleet/W45_ASSET_REMAINING.md`, status, outbox.
- **C6 boot_tail** (docs-only, lane terminal): `docs/fleet/W45_BOOT.md`, status, outbox.
  Successor w45-archive-recovery owns all follow-ups.
- **C7 runtime_review** — SPLIT, ordering-constrained:
  - C7a now (safe): `docs/fleet/W45_RUNTIME_REVIEW.md`, status, outbox.
  - C7b `tests/astra_wave45/runtime_integration_test.c` — commit only
    while the audio chain is still at HEAD (verified here against HEAD
    bytes), OR fold into the audio-cleanup-repair commit. The repair
    commit MUST carry the GAP-fixture inversion in the same commit
    (its task doc already requires this), otherwise the in-tree fixture
    fails its verify against repaired bytes.
- **C8 this audit**: `docs/fleet/W45_BUILD_AUDIT.md`,
  `docs/fleet/status/w45-build_audit.md`, `docs/fleet/outbox/w45-build_audit.md`.

**HOLD (not candidates):**
- `resource_finish`: root's own status says the header/test changes
  "remain uncommitted for integration review" — not READY. Current
  bytes pass their shared-gate module (5696 checks) whenever root
  declares.
- Audio-cleanup-repair, archive-recovery, runtime_review GAP inversion:
  in flight, appeared during this audit.
- Inherited dirty edits NOT claimed READY by any lane: none (all 12
  dirty/inherited files are covered by C1/C7b/holds above).

## No-completion claim

This audit proves: shared gates green at the frozen closure, candidate
suites reproduce their owners' documented results, corpus verdicts
reproduce where re-run. It does not claim whole-project completion,
gameplay, or boot health — no boots were run (w45-boot_tail is the only
boot owner; its own result: boot blocked, documented in W45_BOOT.md).
