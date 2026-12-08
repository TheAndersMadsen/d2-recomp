# W47 commit inventory — dependency-closed groups after de8b899

Lane: w47-commit-inventory (flash, review). Read-only pass, 2026-10-08.
Snapshot base: `de8b899` ("Preserve audio cleanup ownership until retirement
completes"); all 17 modified + 71 untracked paths inventoried at that state.
REFRESH: while this lane ran, root landed five integration commits
(`fa82142` dcc16 provenance, `f85792a` PL2 sizes, `950e671` boot runner deps,
`57cfbb6` DT1 provisional mapping, `8ea92af` DT1 portable recipe) — current
HEAD `8ea92af`. Groups G3/G4 below were committed by those; the active-owner
table and dirty-state numbers reflect the refresh. Nothing staged by this
lane, no git writes, all inherited dirty edits preserved. Focused checks
replaced the global fleet gate per FLEET_WAVE47; evidence dir
`build/w47-commit-inventory/inv-20261008-093025/` (gitignored).

## 1. Active W47/W48-owned paths — NOT commit candidates now

| Path (dirty/untracked) | Active owner |
|---|---|
| `Makefile` (now 71 dirty lines: finished 38-line excel block + in-flight audio registration) | w47-audio-registration (sole Makefile owner; must preserve the excel block) |
| `tools/recomp/difftest/emu.py`, `harness.c`, `run.py` (grew to +48/+118/+122 during this pass) | w47-difftest-x87 |
| `runtime/src/excel_compile.c`, `runtime/include/d2r/excel_compile.h`, `tests/astra_wave47/excel_linker_test.c` | w47-excel-linkers |
| `tests/astra_wave47/difftest_x87_test.py`, `docs/fleet/W47_DIFFTEST_X87.md` | w47-difftest-x87 |
| `tests/glm_wave47/audio_registration_test.py`, `tests/glm_wave47/audio_recipe.py`, `docs/fleet/W47_AUDIO_REGISTRATION.md` | w47-audio-registration |
| `runtime/src/tbl.c`, `runtime/include/d2r/tbl.h`, `runtime/src/tbl_test.c`, `tests/glm_wave2/tbl_real_verify_test.py` (all newly dirty), `tests/glm_wave47/tbl_portable_test.py`, `docs/fleet/W47_TBL_HASH.md`, `W48_TBL_LOOKUP_TASK.md`, w47-tbl-hash + w48-tbl-lookup status/outbox | w47-tbl-hash (research) / w48-tbl-lookup (tbl.c edits — appeared after the FLEET_WAVE47 snapshot; treat as active, do not commit) |
| All `docs/fleet/{W47_*,W48_*}`, `status/w47-*`, `outbox/w47-*` lane files | their respective active W47 lanes |

Committed during this pass (were active at snapshot): dcc16 provenance set
(`fa82142`), boot-runner deps (`950e671`), dt1 recipe (`8ea92af`).

## 2. Dependency-closed commit groups (stable finished candidates)

Each group is self-contained: code+header+test+report+status/outbox, or
docs-only. Verify lines were executed this wave unless marked *owner
evidence*.

### G1 — w45-tbl_verify (code+docs)
- `tests/glm_wave45/tbl_real_test.py` (new)
- `docs/fleet/W45_TBL_VERIFY.md` (new), `docs/fleet/TBL_REAL_VERIFY.md` (M: verdict-2 counterexample correction)
- `docs/fleet/status/w45-tbl_verify.md`, `docs/fleet/outbox/w45-tbl_verify.md` (new)
- VERIFY: `nice -n 10 python3 tests/glm_wave45/tbl_real_test.py` → `Ran 24 tests ... OK` (7.8s, needs priv MPQs; ran ✓)
- No W47 conflict: w47-tbl-hash is research-only (tbl.c READONLY), w47-tbl-portable wraps without editing this test.

### G2 — w45-dcc_tail (docs+audit test)
- `docs/fleet/DCC_REMAINDER.md` (M: status line + wave-45 audit section)
- `tests/glm_wave45/dcc_tail_test.py` (new)
- `docs/fleet/status/w45-dcc_tail.md`, `docs/fleet/outbox/w45-dcc_tail.md`
- VERIFY: `python3 tests/glm_wave45/dcc_tail_test.py` → OK + 3-file live probe AGREE; `python3 tests/glm_wave2/dcc_remainder_test.py` → OK (skipped=1, private corpus) (ran ✓)
- Independent of w47-dcc16-provenance (different files).

### G3 — w46-pl2_variant (code+docs) — ✅ COMMITTED during this pass
- `runtime/src/d2pal.c`, `runtime/include/d2r/d2pal.h`, `runtime/src/d2pal_test.c` + `docs/fleet/W46_PL2_VARIANT.md` + status/outbox
- Landed as `f85792a` ("Validate exact PL2 sizes and support explicit layout
  selection"). Snapshot-time evidence: focused gcc+clang C11 `-Wall -Wextra
  -Werror` build+run of `d2pal_test.c` + `d2pal.c` + `address_space.c` → both
  OK; auto-registered via the `make runtime` wildcard. No open items.

### G4 — w46-dt1_shared (code+docs) — ✅ COMMITTED during this pass
- `runtime/src/dt1.c`, `runtime/include/d2r/dt1.h`, `tests/astra_wave46/dt1_shared_test.c` + `docs/fleet/W46_DT1_SHARED.md` + status/outbox
- Landed as `57cfbb6` ("Qualify provisional DT1 mapping and record oracle
  investigation") + `8ea92af` (w47-dt1-recipe portable verification recipe).
  Snapshot-time evidence: focused gcc+clang build+run of `dt1_shared_test.c`
  + `dt1.c` + `address_space.c` → both OK. Standing caveats remain: mission
  partial (76 empty tiles unresolved) — never claim them resolved; default
  test mode needs six private v4.1 files.

### G5 — w45-dt1_full (test+docs)
- `tests/glm_wave45/dt1_full_pixel_test.py` (new), `docs/fleet/W45_DT1_FULL.md`, `docs/fleet/status/w45-dt1_full.md`, `docs/fleet/outbox/w45-dt1_full.md`
- VERIFY: owner evidence (268/268 PASS, three identical runs); a fresh rerun
  sweeps the full private corpus — orchestrator's choice, frozen evidence
  stands on its own.
- Ordering: land AFTER G3/G4 (d2pal.c/dt1.c changed after this lane's run; a
  rerun re-derives by design via the source-hash drift guard — expected, not
  a failure).

### G6 — resource header pair (HELD — unresolved ownership)
- `runtime/src/kernel32_rsrc_adapters.c` (M: +48 d2r_LocalDiscard), `runtime/include/d2r/kernel32_rsrc_adapters.h` (M)
- `tests/glm_wave45/resource_header_test.c` (new), `docs/fleet/status/w45-resource_finish.md` (new)
- HOLD: w45-ownership → root "pin the ownerless dirty kernel32_rsrc_adapters.c"
  is Blocking: yes and UNANSWERED; w45-resource_finish was a root rescue after
  a rate-limited worker and never said READY. No W47 owner; w47-header-check's
  header list does NOT include kernel32_rsrc_adapters.
- FINDING (missing tracked dependency): the working link closure is SIX
  modules, not the three w45-resource_finish recorded:
  `kernel32_rsrc_adapters.c dispatch.c pe_image.c cpu.c winshim.c address_space.c`
  (`d2r_register_shim`, `d2r_thread_entry_hook` ← dispatch.c; `d2r_call_guest`
  ← dispatch.c; `d2r_pe_thunk_lookup` ← pe_image.c). A 3-module link fails
  with undefined references.
- VERIFY (this lane, exact commands that pass):
  `gcc -std=c11 -O1 -Wall -Wextra -Werror -Iruntime/include -o <out> tests/glm_wave45/resource_header_test.c runtime/src/{kernel32_rsrc_adapters,dispatch,pe_image,cpu,winshim,address_space}.c` → BUILD+RUN OK;
  C++17 consumer: gcc-compile the six objects, `g++ -std=c++17` the test, link → BUILD+RUN OK (ran ✓). Compiling the .c sources AS C++ fails (implicit void* conversions) — consumers must link gcc-built C objects.

### G7 — excel compiler stack (HELD on two active owners)
- Code/test: `runtime/src/excel_compile.c`, `runtime/include/d2r/excel_compile.h`,
  `tests/astra_wave45/excel_compile_test.c`, `tests/astra_wave46/excel_review_test.c` (all new)
- Registration: the finished 38-line `Makefile` excel block — now BURIED under
  in-flight w47-audio-registration edits (Makefile dirty diff grew 38 → 71
  lines during this pass), so the old "commit the Makefile early" option is
  gone; the whole file waits for the audio lane.
- Docs: `docs/fleet/EXCEL_COMPILE.md`, `W45_EXCEL_SEMANTICS.md`, `W46_EXCEL_REVIEW.md`,
  `W46_LINKER_SEMANTICS.md`, `W46_EXCEL_REGISTRATION.md`, statuses/outboxes
  w45-excel_compiler, w45-excel_semantics, w46-compiler_review, w46-linker_semantics,
  w46-excel_register, `tests/glm_wave46/excel_registration_test.py`
- All four lanes said READY/COMPLETE, but excel_compile.c/.h are re-owned
  by active w47-excel-linkers and the Makefile by active w47-audio-registration.
  Hold the stack until both land.
- VERIFY: `nice -n 10 make test-excel-compile` → `synthetic: PASS (primitive widths, holes, defaults, link order, rejection, 2000 malformed inputs)` rc=0 (ran ✓ at snapshot; target unchanged). Sanitize/clang variants + `python3 tests/glm_wave46/excel_registration_test.py` (7 OK): owner evidence. Focused `excel_review_test.c` + `excel_compile.c` gcc+clang build+run OK (ran ✓).

### G8 — difftest callee-stub package (HELD on w47-difftest-x87)
- `tools/recomp/difftest/{emu.py,harness.c,image.py,run.py,scale.py}` (M),
  `tests/glm_wave2/callee_stubs_test.py` (new), `docs/fleet/CALLEE_STUBS.md` (new),
  `docs/fleet/status/w45-difftest_recovery.md`, `docs/fleet/outbox/w45-difftest_recovery.md`
- w45-difftest_recovery said READY for all five tools files, but emu/harness/run
  are re-owned by active w47-difftest-x87. Commit ATOMICALLY after that lane
  lands. Do NOT split image.py/scale.py out: `dump(pins=…)`/D2DP and
  `--nonleaf-float` are consumed by the dirty run.py/harness.c, and the group's
  test only passes against the dirty implementation.
- VERIFY: `python3 tests/glm_wave2/callee_stubs_test.py` → `Ran 12 tests ... OK` on the current mixed tree (ran ✓).

### G9 — docs-only bookkeeping (no code deps; commit anytime)
- Rosters: `FLEET_WAVE45.md`, `FLEET_WAVE46.md`, `FLEET_WAVE47.md` (root-owned)
- Task docs: `W45_ARCHIVE_RECOVERY_TASK.md`, `W45_NONLEAF_TRIAGE_TASK.md`, `W46_AUDIO_REVIEW_TASK.md`, `W45_AUDIO_CLEANUP_TASK.md`
- Reports: `W45_OWNER_INDEX.md`, `W45_ARCHIVE_RECOVERY.md`, `W45_BOOT.md`, `W45_BUILD_AUDIT.md`, `W45_ASSET_REMAINING.md`, `W45_RUNTIME_REVIEW.md`, `W45_DT1_FULL.md` (→G5), `W46_STATUS.md`
- Milestones: `VERIFIED_MILESTONES.md` (M, 155 lines), `WAVE44_MANIFEST.md` (M: tail un-truncated)
- Statuses/outboxes: w45-{archive-recovery, asset_remaining, boot_tail, build_audit, nonleaf-triage, runtime_review}, w46-{audio-independent, milestones}
- `docs/fleet/status/w45-resource_finish.md` belongs to held G6.
- VERIFY: `python3 tools/repo_guard.py tree` → clean, 0 violations; `git diff --check` → clean (both ran ✓).

## 3. Committed at de8b899 but UNREGISTERED (registration now in-flight)

- `tests/astra_wave45/audio_cleanup_retry_test.c`
- `tests/astra_wave45/runtime_integration_test.c`

Zero Makefile/check_all.sh/ci.yml references at HEAD (the `make runtime`
wildcard only covers `runtime/src/*_test.c`). REFRESH: w47-audio-registration
has already added `test-audio-cleanup-retry{,-sanitize}` and
`test-audio-runtime-integration{,-sanitize}` targets in the dirty Makefile —
the fix is in flight, commit the Makefile with that lane's READY status.

## 4. Unregistered tests summary (after de8b899, excluding W47-active files)

| Test | Registered? | Working? | Action |
|---|---|---|---|
| tests/astra_wave45/audio_cleanup_retry_test.c | NO at HEAD; targets in dirty Makefile | committed | w47-audio-registration (in flight) |
| tests/astra_wave45/runtime_integration_test.c | NO at HEAD; targets in dirty Makefile | committed | w47-audio-registration (in flight) |
| tests/astra_wave45/excel_compile_test.c | YES (dirty Makefile block) | ✓ ran | rides G7 |
| tests/astra_wave46/dt1_shared_test.c | committed 57cfbb6; recipe route via tests/glm_wave47/dt1_recipe.py (8ea92af) | ✓ ran (gcc+clang) | no Make target; recipe is the intended path |
| tests/astra_wave46/excel_review_test.c | NO | ✓ ran (gcc+clang) | propose Make lane → build owner |
| tests/glm_wave45/resource_header_test.c | NO | ✓ ran (6-module link) | document exact link line; G6 hold |
| tests/glm_wave45/dt1_full_pixel_test.py | NO (needs priv corpus) | owner evidence | optional Make opt-in |
| tests/glm_wave45/tbl_real_test.py | NO (needs priv MPQs) | ✓ ran 24 OK | standalone by design; w47-tbl-portable adds wrapper |
| tests/glm_wave45/dcc_tail_test.py | NO (needs w44 state + probe) | ✓ ran | standalone by design |
| tests/glm_wave2/callee_stubs_test.py | NO | ✓ ran 12 OK | rides G8 |
| tests/glm_wave46/excel_registration_test.py | NO (tests the Make targets) | owner evidence 7 OK | rides G7 |
| tests/glm_wave2/tbl_real_verify_test.py (newly dirty) | active-lane file | n/a | w48-tbl-lookup / w47-tbl-hash — not a candidate |

## 5. Unresolved review holds

1. **kernel32_rsrc_adapters.c ownership** — w45-ownership → root, Blocking: yes,
   unanswered (G6). Unblock: root pins ownership (or takes the commit decision)
   and records the 6-module link closure.
2. **difftest atomicity** — w45 READY superseded by w47-difftest-x87 ownership
   of 3/5 files (G8). Unblock: that lane's READY status.
3. **excel stack** — w45/w46 READY superseded by w47-excel-linkers (code) and
   w47-audio-registration (Makefile) (G7). Unblock: those lanes' statuses.
4. **pl2 root review** — "READY TO COMMIT (root review required)"; w47-pl2-review
   in flight is the natural reviewer (G3).
5. **dt1 partial** — committed with explicit qualification (`57cfbb6`);
   claim-hold on the 76 empty tiles stands (w47-dt1-oracle continues).
6. **Wave-45 test registration proposal** — w45-ownership → build coordinator,
   Blocking "for aggregate coverage claims", partially addressed (excel done,
   audio in flight, table in §4). Keep open until the remaining C tests have
   Make lanes or explicit standalone status.
7. **Boot blocker (not a commit hold)** — w45-boot_tail "accepted archive
   missing" was superseded by w45-archive-recovery's fresh archive
   `527cdcff…` (not historical acceptance); the live blocker now belongs to
   active w47-boot-assets.

## 6. Suggested commit order (refreshed at HEAD `8ea92af`)

Already landed mid-pass: dcc16 provenance `fa82142`, PL2 `f85792a`, boot-runner
deps `950e671`, DT1 mapping `57cfbb6` + recipe `8ea92af`.
Remaining: G9 → G1 → G2 immediately; G5 (after G3/G4 — done, so ready); G6
(after hold 1 resolves); G7 (after w47-excel-linkers + w47-audio-registration);
G8 (after w47-difftest-x87). G1/G2/G9/G5 are committable now; nothing below
depends on them. New-in-refresh `tbl.c/tbl.h/tbl_test.c/tbl_real_verify_test.py`
edits belong to the active tbl lanes — do not fold into any group.
