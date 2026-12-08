# Wave-45 ownership index (reconciliation snapshot)

Owner lane: `w45-ownership`. Snapshot transcribed **2026-10-08 at git
`1e0de94`** (post-wave-44 HEAD), live shared worktree. This is the wave-45
successor record of `w33-ownership-index` → `w35-owner-refresh`
(`tools/fleet_owner_index.py` + `OWNER_INDEX.md`) → `glm2-ship-manifest`
(`WAVE44_MANIFEST.md`). None of those lanes is rostered in wave 45; **no
edit right over the tool is claimed or exercised** — the tool is used
read-only (`--manifest`) exactly as its docs sanction.

Authoritative sources (root artefacts only):

- `docs/fleet/FLEET_WAVE45.md` — the 12-lane wave-45 roster (untracked at
  snapshot; root will commit it).
- `docs/fleet/W45_ARCHIVE_RECOVERY_TASK.md`,
  `docs/fleet/W45_AUDIO_CLEANUP_TASK.md` — two later root assignments that
  exist **outside** the roster file, each carrying a verbatim delegated-task
  id from the same MCP instance.
- `docs/fleet/WAVE44_MANIFEST.md` +
  `docs/fleet/outbox/glm2-ship-manifest.md` (Block A) — the wave-44
  closeout proposals this lane was told to read.

## Honesty contract (unchanged, restated for wave 45)

- **The root roster/task docs are the only truth.** Liveness is never
  inferred from `docs/fleet/` prose, status/outbox files, `READY TO
  COMMIT` markers, mtimes or file presence. Only root task statuses say
  who is running.
- **Supersession is explicit only.** A predecessor appears as superseded
  exactly when a source sentence names the succession. No guessing from
  wave numbers, names, dates or absence.
- **Presence is informational.** An owned path existing (tracked, dirty or
  untracked) does not make anyone active; a missing path is not a
  conflict — wave workers create files during their task. The tree was
  **live** while this snapshot was taken: several wave-45 outputs appeared
  between first observation and index generation, and presence counts
  below bind to the index-generation moment, not to "the wave forever".
- Validation is mechanical: `python3 tools/fleet_owner_index.py --manifest
  <wave-45 block> --check` → exit 0 (no `duplicate_path`, no
  `stale_successor`).

## Active wave-45 roster (13 owners / 29 owned paths)

Per-lane `docs/fleet/status/<lane>.md` + `docs/fleet/outbox/<lane>.md` and
the gitignored `build/<lane>/` are each lane's private channels/scratch per
`docs/fleet/README.md`; they follow the lanes and are **not** itemized in
the machine manifest (the roster `Owned:` lines are transcribed verbatim).

| Owner | Role (constraints that bind) | Owned paths | Source |
|---|---|---|---|
| w45-excel_compiler | typed TXT→bin compiler from D2COMMON_SCHEMA; 36 stride matches do NOT establish equivalence; no all-36 claim unless every byte matched | runtime/src/excel_compile.c, runtime/include/d2r/excel_compile.h, tests/astra_wave45/excel_compile_test.c, docs/fleet/EXCEL_COMPILE.md | FLEET_WAVE45 |
| w45-excel_semantics | defaults/filtering/linker-order/callback analysis; production read-only; no invented full-compiler spec | docs/fleet/W45_EXCEL_SEMANTICS.md | FLEET_WAVE45 |
| w45-difftest_recovery | sole owner of the interrupted callee-stubs work (emu/harness/image/run/scale); verdict taxonomy retained; no comparator weakening; no sweeping retranslation | tools/recomp/difftest (directory), tests/glm_wave2/callee_stubs_test.py, docs/fleet/CALLEE_STUBS.md | FLEET_WAVE45 |
| w45-runtime_review | wave-43 rollback/stop/audio-retirement integration review; production read-only | tests/astra_wave45/runtime_integration_test.c, docs/fleet/W45_RUNTIME_REVIEW.md | FLEET_WAVE45 |
| w45-asset_remaining | remaining 7 decoder-suspect + 2 unresolved assets; preserves corrupted/repack classification; production read-only | docs/fleet/W45_ASSET_REMAINING.md | FLEET_WAVE45 |
| w45-dt1_full | bounded exhaustive DT1 pixel completion, 262 v7.6 + 6 v4.1; reuse completed evidence; decoder read-only; missing corpus = explicit SKIP | tests/glm_wave45/dt1_full_pixel_test.py, docs/fleet/W45_DT1_FULL.md | FLEET_WAVE45 |
| w45-dcc_tail | resume DCC_REMAINDER pending tail with existing resumable driver/state; no duplicate completed files; decoder read-only | docs/fleet/DCC_REMAINDER.md, tests/glm_wave45/dcc_tail_test.py | FLEET_WAVE45 |
| w45-tbl_verify | tbl.c vs real language tables + authored collision/Unicode cases; no guessed CRC/hash semantics; production read-only | tests/glm_wave45/tbl_real_test.py, docs/fleet/W45_TBL_VERIFY.md | FLEET_WAVE45 |
| w45-resource_finish | resource-header declaration consistency + narrow C/C++ link test; **no other runtime writes** | runtime/include/d2r/kernel32_rsrc_adapters.h, tests/glm_wave45/resource_header_test.c, docs/fleet/W45_RESOURCE_FINISH.md | FLEET_WAVE45 |
| w45-build_audit | **sole aggregate coordinator**: frozen source closure, bounded serial make/test acceptance once; failures vs missing fixtures reported separately; no boot | docs/fleet/W45_BUILD_AUDIT.md | FLEET_WAVE45 |
| w45-ownership | this lane: ownership/dependency reconciliation; docs only; no tools/Makefile modifications | docs/fleet/W45_OWNER_INDEX.md | FLEET_WAVE45 |
| w45-archive-recovery | private reconstruction of the missing canonical archive with fresh provenance; **no shared library writes, no boots**; missing archive not assumed reproducible/accepted | docs/fleet/W45_ARCHIVE_RECOVERY.md | W45_ARCHIVE_RECOVERY_TASK.md |
| w45-audio-cleanup-repair | checked DirectSound shutdown + game-audio binding close; **no game activation**; GAP fixture unchanged until independently verified | runtime/src/dsound_adapters.c, runtime/include/d2r/dsound_adapters.h, runtime/src/game_audio_binding.c, runtime/include/d2r/game_audio_binding.h, tests/astra_wave45/audio_cleanup_retry_test.c, docs/fleet/W45_AUDIO_CLEANUP.md | W45_AUDIO_CLEANUP_TASK.md (names bare filenames; the `game_audio_binding.*` paths are the conventional new-module locations — root may pin exact paths) |

## Explicit successions (roster/task-doc sentences only)

| Successor | Superseded (terminal) | Exact source sentence |
|---|---|---|
| w45-difftest_recovery | glm2-callee-stubs | FLEET_WAVE45: "Take sole ownership interrupted callee-stubs dirty changes across emu/harness/image/run/scale" (W44 roster gave glm2-callee-stubs the same path set) |
| w45-excel_compiler | glm2-txtbin-compiler | FLEET_WAVE45: "Prior native compiler lane is no longer live and files were absent" (W44 roster Owned line matches the production paths; its rostered test `tests/glm_wave2/excel_compile_test.c` was never created, so the new `tests/astra_wave45/` path is conflict-free) |
| w45-dcc_tail | glm2-dcc-remainder | FLEET_WAVE45: "Resume existing DCC_REMAINDER pending tail with existing resumable driver/state" (`DCC_REMAINDER.md` moves into this lane; the W44 lane's `tests/glm_wave2/dcc_remainder_test.py` stays with its record, unclaimed) |
| w45-archive-recovery | w45-boot_tail | W45_ARCHIVE_RECOVERY_TASK: "Astra successor to terminal w45-boot_tail" (boot_tail's own status reports blocked-before-execution, zero boots; `W45_BOOT.md` stays with the terminal lane, unindexed here) |

History records with preserved task ids are in the embedded manifest below.
Wave-44 predecessors were native subagents (no delegated-task ids exist);
their history records carry the W44 anchor string adopted from
`outbox/glm2-ship-manifest.md` Block A.

## Lineage notes (facts, no succession claims)

- **dt1 track**: w45-dt1_full works over landed wave-44 evidence
  (glm2-dt1-full-pixel: 268/268 twice, fleet FNV `00d3ce11`;
  glm2-dt1-pixel-tier: goldens byte-exact). No wave-45 sentence names them,
  so no `supersedes` is recorded.
- **rsrc track**: the `.c`/`.h` lineage is glm2-rsrc-localalloc →
  glm2-rsrc-localalloc-relaunch → glm2-rsrc-exa (landed `0eae2ed`,
  terminal). w45-resource_finish holds the **header only**; see gap G1.
- **tbl track**: w45-tbl_verify is a new round over the landed
  glm2-tbl-real-verify record (29 real tables, name-hash REFUTED);
  `runtime/src/tbl.c` is read-only here **and has no active wave-45 owner**
  (module lineage glm2-text-stack is not rostered).
- **Boot**: w45-boot_tail was rostered sole boot and went
  terminal-blocked; its successor may not boot. **Wave 45 therefore has no
  active boot owner and zero boots by construction.**
- **Build rules**: `Makefile`, `tools/check_all.sh`, `ci.yml`,
  `docs/fleet/FLEET_STATUS.md` (w34-build-media-lanes lineage) have **no
  active wave-45 owner**; aggregate coordination is w45-build_audit's by
  roster. See gaps G2/G4.
- **Difftest lineage**: the directory claim resolves the W44 Block A
  contested edit-rights (scale.py → difftest-recover, compare.py →
  compare-fixes, then callee-stubs "per difftest-lane succession") under
  one owner.
- **Inherited dirty state preserved** (never authored by this lane):
  `runtime/include/d2r/kernel32_rsrc_adapters.h` + `runtime/src/…
  adapters.c` (LocalDiscard declarations/body) and the five callee-stubs
  files under `tools/recomp/difftest/` — the first pair belongs to G1, the
  second to w45-difftest_recovery.

## Dependency map

Hard shared-resource facts:

- `build/game/libgame114b.a` (the canonical shared archive every non-boot
  lane links read-only) is **absent** from the tree; w45-boot_tail's
  preflight failed on exactly this missing input. Only
  w45-archive-recovery may reconstruct an archive, privately, with fresh
  provenance — until its verified handoff, every lane that links the
  shared archive is structurally blocked (G7).
- Only w45-build_audit runs an aggregate; nobody else re-aggregates.
- Nobody boots. No boot owner is active (see lineage notes).

Cross-lane edges (observed as root assignments or lane outbox entries —
presence, not liveness):

- w45-excel_semantics → **w45-excel_compiler**: focused default/callback
  findings via outbox (observed: "TO w45-excel_compiler — Missing-header
  defaults and minimal cases"). The compiler rejects unsupported types
  rather than guessing.
- w45-runtime_review → **w45-audio-cleanup-repair**: the review
  reproduced the audio-cleanup GAP (retry state lost on close) that is the
  repair lane's stated precondition ("after W45_RUNTIME_REVIEW reproduced
  lost cleanup retry ownership").
- w45-difftest_recovery → **w45-build_audit**: registration/closure
  request (observed: "TO w45-build_audit — owned difftest recovery ready").
- w45-excel_compiler → **w45-build_audit**: stable closure ready for the
  aggregate (observed outbox entry).
- w45-boot_tail → root → **w45-archive-recovery**: "accepted archive
  missing; current boot blocked" is the assignment's origin.
- w45-asset_remaining → root: backlog/PL2-policy reconciliation request
  (observed outbox entry).
- Everyone → root: integration/commit; per FLEET.md root alone commits.

Read-only production surfaces this wave (no lane may edit):
`runtime/src/tbl.c`, DT1/DCC/asset decoders, wave-43 lifecycle code (the
repair lane's own `dsound_adapters.*` edits are its one owned exception),
`runtime/src/kernel32_rsrc_adapters.c` (see G1), `winshim.*`,
`metadata/win32-import-contracts.json`.

## Ownership gaps and stale handoffs

- **G1 — ownerless dirty `.c`.** `runtime/src/kernel32_rsrc_adapters.c`
  carries inherited uncommitted work (+48 lines: `d2r_LocalDiscard` body)
  matching the `.h` declarations w45-resource_finish owns, but the roster
  Owned line lists **only the header**. The lane's status records its
  worker dying on rate limits and **root completing the narrow check**,
  including removing an unused static wrapper **from the `.c`** — root has
  been the de-facto `.c` editor. Resolution proposed in PROPOSALS (P1).
- **G2 — every wave-45 test is unregistered.** A textual scan of
  `Makefile`, `platform/host/host.mk`, `.github/workflows/ci.yml` and
  `tools/check_all.sh` finds **zero** references to
  `tests/astra_wave45/*` or `tests/glm_wave45/*` (and to
  `tests/glm_wave2/callee_stubs_test.py`). The `make runtime` wildcard
  covers only `runtime/src/*_test.c`, so the three new C tests
  (`excel_compile`, `runtime_integration`, `resource_header`) and the
  Python tests never run in any aggregate until registered. This lane does
  not touch build files (P2).
- **G3 — `WAVE44_MANIFEST.md` is truncated mid-sentence** (file ends
  `…it is no` at line 143; the sentence about pulling w28-identity-repair's
  verbatim task id is cut). The full context survives in
  `docs/fleet/outbox/glm2-ship-manifest.md` + that lane's status file.
  Owner glm2-ship-manifest is terminal (P3).
- **G4 — wave-44 wiring proposals with no wave-45 target.** The W44
  carry-forward routed proposals to owners that wave 45 does not roster:
  ijl11-register / bink-smack-register call sites (winshim/dispatch
  owners), winshim aliases for the rsrc family (winshim owner),
  tbl-real-verify's refuted-hash follow-ups (text-stack owner), and
  cine-staging's 'record stage' adoption (gallery owner — so
  `glm2-cine-staging` stays blocked). These handoffs are **stale for
  wave 45**: they can only be served by root or a future roster.
- **G5 — wave-44 lanes dropped without terminal reports.**
  glm2-real-tier2 never started (`tools/real_tier2.py`,
  `docs/fleet/REAL_TIER2.md` absent); glm2-gameexe-widen2 landed only a
  checkpoint partial (`5d79320`; `docs/reversing/GAMEEXE_WIDEN2.md` exists,
  no status file); glm2-authenticode-stubs produced no files;
  glm2-dt1-pixel-tier's bench successor mission is absorbed by
  w45-dt1_full. Absence is not abandonment — a future roster should name
  or close each.
- **G6 — roster file drift.** `docs/fleet/FLEET_WAVE45.md` is untracked,
  and the two later assignments live only in separate task docs. Until
  root folds them in (or commits the task docs), the roster file alone
  under-describes wave 45 by two lanes.
- **G7 — shared archive absent.** See dependency map; the single highest
  structural risk for wave-45 verification.

## Missing test registrations — proposals, not edits

Mechanism recap: `make runtime` auto-builds `runtime/src/*_test.c` only;
focused C tests elsewhere need explicit Makefile rules (precedent:
`test-cine-surface-owner{,-sanitize}`); Python tests run only where
`make test`/`check_all.sh`/`ci.yml` name them (precedent: the W42 curated
table in `tools/check_test_registration.py`).

Unregistered at snapshot (verified by grep across the four build files;
also absent from the checker's curated table):

1. `tests/astra_wave45/excel_compile_test.c` (C; needs a rule linking
   `excel_compile.c` + `address_space.c` + winshim)
2. `tests/astra_wave45/runtime_integration_test.c` (C; portable complete
   command published in W45_RUNTIME_REVIEW.md)
3. `tests/glm_wave45/resource_header_test.c` (C/C++ narrow-link; root's
   rescue run documents the exact link line)
4. `tests/glm_wave45/dt1_full_pixel_test.py` (Python)
5. `tests/glm_wave45/dcc_tail_test.py` (Python; file appeared late)
6. `tests/glm_wave45/tbl_real_test.py` (Python; not yet created)
7. `tests/glm_wave2/callee_stubs_test.py` (Python; inherited, untracked)
8. `tests/astra_wave45/audio_cleanup_retry_test.c` (C; not yet created)

All eight go to **w45-build_audit** (aggregate coordinator) and root as
proposals; the Makefile/ci.yml/curated-table edits belong to root or a
rostered build owner (P2). Per the brief, purely cosmetic docs (including
this index) get **no** test registration demands — their check is the link
checker below.

## Machine-readable manifest (validated; for the next adopter)

`python3 tools/fleet_owner_index.py --manifest <this JSON> --check` →
exit 0, "13 owners, 29 paths, 4 superseded records". A copy lives at
`build/w45-ownership/w45-manifest.json` (gitignored; this block is the
durable copy). Byte-faithful to the sources above; `--manifest`
**replaces** the tool's embedded wave-34/35 roster rather than merging.

```json
{
  "schema": "fleet-owner-index/1",
  "note": "Wave-45 ownership snapshot transcribed 2026-10-08 by w45-ownership at git 1e0de94. Sources: docs/fleet/FLEET_WAVE45.md (12 roster lanes, verbatim delegated-task ids), docs/fleet/W45_ARCHIVE_RECOVERY_TASK.md and docs/fleet/W45_AUDIO_CLEANUP_TASK.md (two later root assignments outside the roster file). w45-boot_tail is recorded as terminal per the archive-recovery assignment sentence 'Astra successor to terminal w45-boot_tail'. Wave-44 predecessors have no delegated-task ids in their roster (native subagents); their history records carry the W44 anchor string used by the W44 proposal (outbox/glm2-ship-manifest.md Block A). Successions are recorded only where a source sentence is explicit. game_audio_binding.c/h paths are the conventional new-module locations; the task doc names bare filenames only - root may pin exact paths. runtime/src/kernel32_rsrc_adapters.c is deliberately claimed by NO owner: the roster gives w45-resource_finish only the header while the inherited dirty .c waits for root integration (gap W45-G1).",
  "owners": [
    {"agent": "w45-excel_compiler", "wave": 45, "role": "typed TXT-to-bin compiler from D2COMMON_SCHEMA (36 strides do not establish equivalence)", "owned": ["runtime/src/excel_compile.c", "runtime/include/d2r/excel_compile.h", "tests/astra_wave45/excel_compile_test.c", "docs/fleet/EXCEL_COMPILE.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-excel_compiler-r1", "supersedes": ["glm2-txtbin-compiler"], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Roster sentence: 'Prior native compiler lane is no longer live and files were absent.' Test path differs from the predecessor's rostered tests/glm_wave2/excel_compile_test.c, which was never created; the new path avoids a duplicate_path conflict."},
    {"agent": "w45-excel_semantics", "wave": 45, "role": "schema-semantics analysis support for the compiler (production read-only)", "owned": ["docs/fleet/W45_EXCEL_SEMANTICS.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-excel_semantics-r1", "supersedes": [], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Delivers findings to w45-excel_compiler via outbox."},
    {"agent": "w45-difftest_recovery", "wave": 45, "role": "sole owner of the interrupted callee-stubs difftest work (emu/harness/image/run/scale)", "owned": ["tools/recomp/difftest", "tests/glm_wave2/callee_stubs_test.py", "docs/fleet/CALLEE_STUBS.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-difftest_recovery-r1", "supersedes": ["glm2-callee-stubs"], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Directory-level claim covers scale.py/compare.py edit rights that the W44 roster routed 'per difftest-lane succession'."},
    {"agent": "w45-runtime_review", "wave": 45, "role": "wave-43 rollback/runtime-stop/audio-retirement integration review (production read-only)", "owned": ["tests/astra_wave45/runtime_integration_test.c", "docs/fleet/W45_RUNTIME_REVIEW.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-runtime_review-r1", "supersedes": [], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Reproduced the audio-cleanup GAP that triggered the w45-audio-cleanup-repair assignment."},
    {"agent": "w45-asset_remaining", "wave": 45, "role": "remaining decoder-suspect/unresolved asset analysis (production read-only)", "owned": ["docs/fleet/W45_ASSET_REMAINING.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-asset_remaining-r1", "supersedes": [], "source": "docs/fleet/FLEET_WAVE45.md"},
    {"agent": "w45-dt1_full", "wave": 45, "role": "bounded exhaustive DT1 pixel comparison completion (runtime decoder read-only)", "owned": ["tests/glm_wave45/dt1_full_pixel_test.py", "docs/fleet/W45_DT1_FULL.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-dt1_full-r1", "supersedes": [], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Wave-44 predecessors glm2-dt1-full-pixel and glm2-dt1-pixel-tier are landed/terminal with no explicit wave-45 succession sentence, so no supersedes claim is recorded."},
    {"agent": "w45-dcc_tail", "wave": 45, "role": "resumable dirs!=1 DCC remainder tail (decoder production read-only)", "owned": ["docs/fleet/DCC_REMAINDER.md", "tests/glm_wave45/dcc_tail_test.py"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-dcc_tail-r1", "supersedes": ["glm2-dcc-remainder"], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Roster sentence: 'Resume existing DCC_REMAINDER pending tail with existing resumable driver/state.' Resumable state in gitignored build/glm2-dcc-remainder/."},
    {"agent": "w45-tbl_verify", "wave": 45, "role": "tbl.c verification vs real language tables + authored collision/Unicode cases (production read-only)", "owned": ["tests/glm_wave45/tbl_real_test.py", "docs/fleet/W45_TBL_VERIFY.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-tbl_verify-r1", "supersedes": [], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "runtime/src/tbl.c is read-only here and has no active wave-45 owner."},
    {"agent": "w45-resource_finish", "wave": 45, "role": "resource-header declaration consistency + narrow C/C++ link test (no other runtime writes)", "owned": ["runtime/include/d2r/kernel32_rsrc_adapters.h", "tests/glm_wave45/resource_header_test.c", "docs/fleet/W45_RESOURCE_FINISH.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-resource_finish-r1", "supersedes": [], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Gap W45-G1: the inherited dirty runtime/src/kernel32_rsrc_adapters.c is claimed by NO wave-45 owner; lane worker died on rate limits and ROOT completed the narrow check including a wrapper removal in the .c. Predecessor lineage landed/terminal, no wave-45 succession sentence."},
    {"agent": "w45-build_audit", "wave": 45, "role": "sole aggregate coordinator (frozen source closure, bounded serial make/test acceptance once)", "owned": ["docs/fleet/W45_BUILD_AUDIT.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-build_audit-r1", "supersedes": [], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Makefile/tools/check_all.sh have NO active wave-45 owner; registration changes reach this lane and root as proposals only."},
    {"agent": "w45-ownership", "wave": 45, "role": "wave-45 ownership reconciliation index (docs only; no tools/Makefile modifications)", "owned": ["docs/fleet/W45_OWNER_INDEX.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-ownership-r1", "supersedes": [], "source": "docs/fleet/FLEET_WAVE45.md", "notes": "Successor lane of w33-ownership-index -> w35-owner-refresh -> glm2-ship-manifest; no edit right over the tool is claimed."},
    {"agent": "w45-archive-recovery", "wave": 45, "role": "private reconstruction of the missing canonical generated archive with fresh provenance (no shared library writes, no boots)", "owned": ["docs/fleet/W45_ARCHIVE_RECOVERY.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-archive-recovery-r1", "supersedes": ["w45-boot_tail"], "source": "docs/fleet/W45_ARCHIVE_RECOVERY_TASK.md", "notes": "Root assignment outside FLEET_WAVE45.md. build/game/libgame114b.a is ABSENT; w45-boot_tail blocked pre-execution with zero boots."},
    {"agent": "w45-audio-cleanup-repair", "wave": 45, "role": "checked DirectSound shutdown + game-audio binding close after the runtime-review GAP reproduction", "owned": ["runtime/src/dsound_adapters.c", "runtime/include/d2r/dsound_adapters.h", "runtime/src/game_audio_binding.c", "runtime/include/d2r/game_audio_binding.h", "tests/astra_wave45/audio_cleanup_retry_test.c", "docs/fleet/W45_AUDIO_CLEANUP.md"], "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-audio-cleanup-repair-r1", "supersedes": [], "source": "docs/fleet/W45_AUDIO_CLEANUP_TASK.md", "notes": "Root assignment outside FLEET_WAVE45.md; task doc names bare filenames, dsound paths are the tracked locations (landed a29ae85), game_audio_binding paths pending root pin. Depends on w45-runtime_review's reproduced GAP."}
  ],
  "superseded": [
    {"agent": "w45-boot_tail", "task": "node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-boot_tail-r1", "source": "docs/fleet/FLEET_WAVE45.md", "superseded_by": "w45-archive-recovery"},
    {"agent": "glm2-callee-stubs", "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/fleet/FLEET_WAVE44.md", "superseded_by": "w45-difftest_recovery"},
    {"agent": "glm2-txtbin-compiler", "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/fleet/FLEET_WAVE44.md", "superseded_by": "w45-excel_compiler"},
    {"agent": "glm2-dcc-remainder", "task": "docs/FLEET_WAVE44.md (2026-10-08 root roster; native subagent)", "source": "docs/fleet/FLEET_WAVE44.md", "superseded_by": "w45-dcc_tail"}
  ]
}
```

## Presence snapshot (informational only — never liveness)

At index generation (~2026-10-08T06:52Z): **20 of 29 owned paths present,
9 absent** — absent were `tests/glm_wave45/tbl_real_test.py`,
`docs/fleet/W45_TBL_VERIFY.md`, `docs/fleet/W45_RESOURCE_FINISH.md`,
`docs/fleet/W45_BUILD_AUDIT.md`, this file,
`docs/fleet/W45_ARCHIVE_RECOVERY.md`, `runtime/src/game_audio_binding.c`,
`runtime/include/d2r/game_audio_binding.h`,
`docs/fleet/W45_AUDIO_CLEANUP.md`. Workers create their files during their
tasks; root task statuses are the only authority on who is running.

## Scope limits

- Owners absent from the wave-45 sources (all wave-44 lanes, the w34/w35
  retained owners such as `w34-build-media-lanes`,
  `w34-audio-contracts`, `w35-thread-membership`, `w34-gallery-bloodmoor`)
  are **not indexed** — a statement about this snapshot, never a claim
  that their paths are unowned or abandoned.
- This index records ownership and dependencies only. It answers nothing
  about who is running, nothing about verification state (see
  `w45-build_audit` for the only aggregate), and nothing about boot state
  (wave 45 has no active boot owner).
- No tools or Makefile files were modified by this lane; the index tool
  was invoked read-only.
