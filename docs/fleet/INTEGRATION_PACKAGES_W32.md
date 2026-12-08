# INTEGRATION_PACKAGES_W32 — w32-integration-packages (2026-10-07T19:47Z)

Read-only packaging of **terminal wave-28/29/31** work for root's staging
decisions. **No git writes, no compilers run, no aggregate run, nothing
staged.** This file supersedes nothing; it complements
`COMMIT_INVENTORY_W28.md` (which covered the W25-era groups) by packaging the
wave-28/29/31 terminal owners that inventory did not cover. Wave-32 owners
are out of scope (they package themselves via their own READY lists).

Snapshot: branch `t3code/0a611284`, base `80c922e556af` (**unchanged** since
the W25/W28 inventories), **386 dirty/untracked paths** at snapshot
(was 351 at W28 refresh 19:14Z — tree still moving; re-hash immediately
before `git add`).

Method: READY sections of `docs/fleet/status/w28|w29|w31-*.md`, root notes
(`outbox/root-wave32.md`), read-only `git status`/`git diff`, live sha256 of
every packaged file, frozen-run hash manifests under `build/<owner>/`, and
cheap stdlib verify re-runs (python suites only; no C compilers — see the
one documented exception under "Verify commands executed here").

Evidence labels: **OWNER** = terminal owner's own frozen run (not re-run);
**REVIEWED** = an independent wave-32 reviewer re-verified the package
domain read-only; **THIS-RUN** = cheap check I executed now (hash, python
suite, registration audit). THIS-RUN proves byte presence and stdlib-green,
never correctness or acceptance. Root alone stages.

---

## 0. Shared `privatebuild` status overwrite issue (read before staging IP1/IP4)

`docs/fleet/status/privatebuild.md` and `outbox/privatebuild.md` were used
as the shared bookkeeping files by several T3-owned successor tasks
dispatched through the same provider slot (w29-docref-fix, w29-gameplay-scripts,
w31-milestone-doc). Fleet convention says "overwrite this file whenever your
state changes" — so each task **overwrote the previous task's READY TO
COMMIT list**:

- Evidence: `outbox/privatebuild.md` entries "TO root — three doc-reference
  fixes … (2026-10-07T19:22Z)" and "TO root — wave-29 deliverable ready …
  (2026-10-07T19:32Z)" both say "READY TO COMMIT list in
  `docs/fleet/status/privatebuild.md`" — but the current status file
  (w31-milestone-doc state) lists only `VERIFIED_MILESTONES.md` + its own
  bookkeeping. The wave-29 gameplay-plans READY list survives only in
  outbox prose/history, not in any current status file.
- Impact for staging: w29-gameplay-scripts' three content files
  (in **IP1** below) have no owner status file of their own. They are
  owner-verified (outbox entry quotes `Ran 19 tests … OK` + byte-identical
  regeneration; THIS-RUN re-confirmed 19→ current suite green) but root must
  take the READY claim from the **outbox history**, not the status file.
- Rule respected here and by root per `outbox/root-wave32.md` ("generic
  privatebuild paths are shared historical collisions and must not be
  overwritten"): **nobody may restore or overwrite
  `status/privatebuild.md`/`outbox/privatebuild.md`** — not me, not root, not
  a successor. They are historical records now. New tasks (including this
  one) write status under their exact task name only.
- Proposal for root: treat outbox entries as the authoritative READY archive
  for overwritten periods, and stage `status/privatebuild.md` exactly once,
  with `VERIFIED_MILESTONES.md` (it is w31-milestone-doc's terminal state),
  or leave both as acknowledged-historical if preferred — but do not attempt
  to reconstruct intermediate states into them.

---

## IP1 — Fleet evidence & planning generators (standalone, stdlib-only, no runtime deps)

Three terminal owners, file-disjoint, one theme: pure-stdlib tools + their
synthetic suites + docs. Fully reviewable without any production source;
suites re-ran green here (THIS-RUN). Most standalone package in this file —
stage first if ordering by independence.

| File | Git | sha256 (live, THIS-RUN) | Owner |
|---|---|---|---|
| `tools/fleet_acceptance_index.py` | ?? new | `52908bf846270c518cb3a5168ebab81773bdef2933141a234a76f1aba3b9095f` | w29-acceptance-index |
| `tests/astra_wave29/test_fleet_acceptance_index.py` | ?? new | `8794c3b7f985ae945f3cade8e0d19e203ffa0159024ace3434072d79cef1f7d7` | w29-acceptance-index |
| `docs/fleet/ACCEPTANCE_INDEX.md` | ?? new | `bc0cfe849a81d1103b71e667995bcba0148778a44025e53e0aa6c51587d1955e` | w29-acceptance-index |
| `tools/fleet_progress_gallery.py` | ?? new | `07ae88f3ef75c50a92f9e610cf2e78896b701bf2c8bcb93c110337a9a494c726` | w28-gallery-reload |
| `tests/test_fleet_progress_gallery.py` | ?? new | `afd363122129d98305e41bbf6cea87542019b7922ba06cbd31c9cf90cdfff184` | w28-gallery-reload |
| `docs/fleet/PROGRESS_IMAGES.md` | ?? new | `62123560ef185a962835675cd46b28c6b17456e2be41587e3598e1190dc1075c` | w28-gallery-reload |
| `tools/recomp/make_gameplay_input_plan.py` | ?? new | `837b20e22a9ae76f61297f664f5a0375866c326f5a066fce0b72565496450e25` | w29-gameplay-scripts (privatebuild) |
| `tests/astra_wave29/test_gameplay_input_plan.py` | ?? new | `8717fcbc9f2035cf6ae40e467ada8624488ed3de3a82c54c07759578fd2f5920` | w29-gameplay-scripts (privatebuild) |
| `docs/fleet/GAMEPLAY_INPUT_PLANS.md` | ?? new | `d0dc74be985cee886e698a86da245a8411fb8f36418591fb019701fb9964a84a` | w29-gameplay-scripts (privatebuild) |

Bookkeeping: `status/outbox w29-acceptance-index`, `status/outbox
w28-gallery-reload` ride normally. **w29-gameplay-scripts has no own
status/outbox — its bookkeeping is the overwritten shared privatebuild pair
(§0); stage only the three content files and cite the 19:32Z outbox entry.**

Owner evidence (OWNER): acceptance-index `Ran 27 tests ... OK` + 5-entry
index; gallery `Ran 36 tests` + 105/105 input-hash check;
gameplay-plans `Ran 19 tests … OK` + frozen byte-identical plan regeneration
`build/privatebuild/gameplay-input-plans/run-f6q8aqir/`.

Prerequisites / caveats:
- Gallery suite exercises real sealed w20/w17/w22/w24 artifacts under
  gitignored `build/` — needs those dirs retained (no `git clean build/`
  before re-verify).
- Minor drift note: acceptance-index suite now reports **28** tests vs "27"
  in its status (file grew after the status was written; THIS-RUN green).
  Cosmetic; owner is terminal.
- Gameplay-plans generator writes determinism outputs under
  `build/privatebuild/input_plan_determinism_<unique>/` when its suite runs
  (gitignored, unique suffix — observed THIS-RUN).

## IP2 — Cine helper lineage w28→w29→w31 (new-file dominant; one shared-header closure)

Four terminal owners, one coherent pipeline: frame copy → frame session →
decoder header/demuxer metadata+rate. All new files except the
`cine.h`/`cine_ffmpeg.c` pair (untracked-new vs base; whole-file publish).
The shared pair is claimed by two owners — **resolved: live bytes
byte-identical to w31-cine-rate's frozen hashes; stage once, with w31's
provenance.** w28-cine-metadata-query's frozen pins are the older state
(see caveat).

| File | Git | sha256 (live, THIS-RUN) | Owner |
|---|---|---|---|
| `platform/host/cine_frame_copy.c` | ?? new | `c2cb96484d3315fd0fc297ec0b88e2037115eb0db4f6fd0fabb32c853606ca64` | w28-cine-copy |
| `platform/host/cine_frame_copy.h` | ?? new | `ecd024eec4ee30430cc7e5de4d913e18ce629da1c0ac21bc42726e59aa5b09ed` | w28-cine-copy |
| `tests/astra_wave28/cine_frame_copy_test.c` | ?? new | `2110838b3de4f9dc467e270a371fe7319615d399c029462735eca3b108fa2619` | w28-cine-copy |
| `docs/fleet/CINE_FRAME_COPY.md` | ?? new | `b8e516e6ce6a0f91096d6e3fea805887365976ea27da2ee37645ae0eb2bd19de` | w28-cine-copy |
| `platform/host/cine_frame_session.c` | ?? new | `15c79844c396ffd89e20246e66b5355a16e0b256bd45bbb011e855216a49c309` | w29-cine-sequence |
| `platform/host/cine_frame_session.h` | ?? new | `1b072d7c86c0556dcde90a1bb5ef4289e85f782658c11066d3bced75b15408c7` | w29-cine-sequence |
| `tests/astra_wave29/cine_frame_session_test.c` | ?? new | `886e8ec7b4c6c7bdc82ddc5ecd328fcace1ca9b76d12ff59d31109c84387f509` | w29-cine-sequence |
| `docs/fleet/CINE_FRAME_SESSION.md` | ?? new | `42190d0f9a62dbd8315053bb5a0e736055f395097b57b905d134c8aec624c7cb` | w29-cine-sequence |
| `platform/host/cine.h` | ?? new | `7ad850b762715d61aaf81bf8223b144ac5c2ce4b26fa110c451f525c8f4640d9` | w28-cine-metadata-query → **w31-cine-rate (live bytes)** |
| `platform/host/cine_ffmpeg.c` | ?? new | `520baf8bcf26df5241bd808ba41ee57e9d69ee566d665b8d9186f16a8f8cd974` | w28-cine-metadata-query → **w31-cine-rate (live bytes)** |
| `tests/astra_wave28/cine_metadata_query_test.c` | ?? new | `5732c420397364378e7986055d34702fe8b0b6829d858e7bbcca2fd66e1a3001` | w28-cine-metadata-query |
| `docs/fleet/CINE_METADATA_QUERY.md` | ?? new | `73fd5a9a85336830798b0bfa3eb1c4f8cd48565d0ee42e22d1b7b3d8503fff28` | w28-cine-metadata-query |
| `tests/astra_wave31/cine_rate_test.c` | ?? new | `89379d0ddc6f3bd9a60bf128942dfd503bd232d7d2b496267b69fc47030fe00b` | w31-cine-rate |
| `docs/fleet/CINE_RATE.md` | ?? new | `fa9c18d0c4e1b485144a94af3d9df456e0328c8baf5002ff59729f815cef24cc` | w31-cine-rate |

Bookkeeping: `status/outbox` ×4 (w28-cine-copy, w29-cine-sequence,
w28-cine-metadata-query, w31-cine-rate) ride by convention.

Evidence: owner frozen runs (OWNER): copy `verify-qywsj43k` 208 checks ×3
compilers; session `verify-vkh5s3js` 243 checks ×3; metadata-query
`verify-hhdv14yw`; rate `verify-gvo1zijv`. **REVIEWED**: w32-cine-rate-review
("no material correctness issue", its own package is separate) validated the
current rate/timebase bytes read-only. Shared-pair resolution THIS-RUN:
live `cine.h`/`cine_ffmpeg.c` == `build/w31-cine-rate/verify-gvo1zijv/hashes.json`
exactly; w28-cine-metadata-query's frozen pins differ
(`01ce270d…`/`9925364e…`) — its run proved its historical state; **its
verify.py will report source drift against the live tree** (expected, not a
defect — w31-cine-rate legitimately extended the same files afterwards).

Prerequisites / caveats:
- copy/session tests include only their own headers — no runtime includes;
  standalone C11 (owner recipes in their docs).
- metadata-query/rate tests `#include` untracked
  `tests/astra_wave23/bink_lifecycle_test.c` (w23-bink-lifecycle lineage) and
  compile `cine_ffmpeg.c` against **system FFmpeg dev libs**; also need
  local Bink media for the real-media lanes (private, optional).
- Deliberately **excluded**: `platform/host/cine_decoder_bridge.*` + its
  test/doc (w31-cine-bridge — named existing owner; complete per its own
  status, root can stage it from there) and any cine_binding/game_session
  files (other lineages).
- None of these files is registered in Makefile/CI (THIS-RUN audit:
  UNREGISTERED, ci=no — expected; optional-lane registration belongs to the
  build-rules owner).

## IP3 — SDL host input fix + window-level validation

Two terminal owners, one theme: the w26 input-path bug fix plus its
independent window/event-pump validation. The only tracked-modified file in
any package here is `sdl_input.c`, and its diff is **exactly one scoped
hunk** (11 insertions, 6 deletions, bounds-before-scaling; audited THIS-RUN,
`git diff --check` clean) — no inherited hunks.

| File | Git | sha256 (live, THIS-RUN) | Owner |
|---|---|---|---|
| `platform/host/sdl_input.c` | **M** (1 hunk) | `aa4490b51c847a8520d150e8b7fda33937a03df178c51a5393876fa2614a6e87` | w28-input-fix |
| `tests/astra_wave26/game_input_path_test.c` | ?? new | `a55303c3149a98553f29a29bdec651641ff4a4dffd18e97988b1f5dc7ed3a563` | w28-input-fix |
| `docs/fleet/GAME_INPUT_PATH.md` | ?? new | `0ad166421e5c1590e4975ab1bf5defdad1808ee154f73a47b78ca64752a162c9` | w28-input-fix |
| `tests/astra_wave29/sdl_window_input_test.c` | ?? new | `ed2b0c0b2f5dd53ae136bf4fa6ee9709f3fe6d6d744873b29fbaadbf45def370` | w29-sdl-window |
| `docs/fleet/SDL_WINDOW_INPUT.md` | ?? new | `9119db74a7ab0084b6d1b5f8374de0e2cdff0ce57d60c3944aad9119e7f2a473` | w29-sdl-window |

Bookkeeping: `status/outbox` ×2 (w28-input-fix, w29-sdl-window).

Evidence: owner frozen runs (OWNER): input-fix before/after
`run-e65f__oc` (4 contract failures) → `run-v5inln0w`/`run-y3x3ncv0`
(2091 checks, 0 failures ×3 compilers); sdl-window `run-w6fs71gc` 276
checks ×6 configs. **REVIEWED**-adjacent: w29-current-runtime's frozen
acceptance manifest pins `sdl_input.c` at exactly the live hash (THIS-RUN
cross-check), i.e. the bytes root would stage are the bytes its frozen
multi-component run validated.

Prerequisites / caveats:
- `game_input_path_test.c` portable build recipe (exact link set) is
  published in `GAME_INPUT_PATH.md`; window test needs SDL (dummy/offscreen
  backend) at run time.
- `sdl_input.c` is also consumed by the apple_session checker closure and
  w29-current-runtime's manifest — no conflict: no active owner edits it
  (w32-apple-input-wiring touches `platform/apple/apple_input_sdl.c`, a
  different file).

## IP4 — Read-only evidence, research & contract documents (+ 2 standalone suites)

Six terminal owners whose deliverables are documents/derived-fact data plus
two pure-python suites — **zero production source edits** in the whole
package. This is a docs/data group, not an all-tree group: every file is
listed, and root can split per owner at staging without breaking anything.

| File | Git | sha256 (live, THIS-RUN) | Owner |
|---|---|---|---|
| `docs/reversing/GAME_AUDIO_IMPORT_ABI.md` | ?? new | `4a99a5e7f0efeba71c5ff56f90c594add39c55fc0586cdeb9209c95e60c413ab` | w28-audio-abi |
| `metadata/abi/game_audio_imports_verified.json` | ?? new | `c56a4a871b1ff0b8a4c817e85c2145d0c8d87a73141f025737fecc138474b62c` | w28-audio-abi |
| `docs/reversing/COLLISION_TEMPORAL_SEMANTICS.md` | ?? new | `4bfc7e80679a296204053ed936cd7edd2f7592570b221792ebb8e5927f08d27b` | w28-collision-oracle |
| `tests/astra_wave28/test_collision_temporal_model.py` | ?? new | `fe53ac1b65af6b125404f083a49a70362c8f1994bf8a9b04fdc55545f3c47002` | w28-collision-oracle |
| `docs/reversing/BUILD_GAME.md` | ?? new | `00532c14b72bae708ff50c9de442e6e4bd6b72ce8af1ca5ba477243de286c830` | w28-manifest-doc |
| `docs/fleet/PRODUCT_CLEANUP_CONTRACT.md` | ?? new | `62914ca5af833fae167ca8019291d38433294c8eda2e40626134b3ea1b8b3800` | w31-product-cleanup |
| `docs/fleet/VERIFIED_MILESTONES.md` | ?? new | `0da5dfb60c39a34d74701781bfb4ac8bdcecc73539633d508a7c627d8259a214` | w31-milestone-doc (privatebuild) |
| `docs/fleet/REAL_SAVE_PARSE.md` | ?? new | `2a34f636c63d50dcb9206dec34321ea3f6bc7826500067fe7b503eaf6e2802bb` | w28-real-save |
| `tests/astra_wave28/real_save_probe.c` | ?? new | `25ce5ed176b9848704e296f8511d0434a815730eaf51baea92030eb2724924e6` | w28-real-save |

Bookkeeping: `status/outbox` ×5 (w28-audio-abi, w28-collision-oracle,
w28-manifest-doc, w31-product-cleanup, w28-real-save) ride normally;
**w31-milestone-doc's bookkeeping is the shared privatebuild pair (§0) —
stage `VERIFIED_MILESTONES.md` with the §0 caveat, no privatebuild restore.**

Evidence: OWNER frozen runs quoted in each status (audio-abi 35 frozen
hashes PASS; collision-oracle 12 authored examples + oracle-audit; real-save
gcc+clang 12/12 roundtrips, drift 0). **REVIEWED**: w32-save-roundtrip-review
independently re-proved the real-save domain today ("No concrete runtime
defect … drift: 0"). THIS-RUN: collision python suite `Ran 12 tests … OK`;
`repo_guard` clean (metadata JSON is derived facts, no Blizzard bytes).

Prerequisites / caveats:
- `real_save_probe.c` builds only against **untracked** save-core mass
  (`runtime/src/d2s.c`, `runtime/src/d2s_itemdb.c`) + untracked
  `metadata/assets/d2s_114b_tables.json` — prerequisites, not part of this
  package; docs reference them by hash (verified current twice: W28
  inventory + w32 reviewer).
- `PRODUCT_CLEANUP_CONTRACT.md` is an honest proposal doc ("done via
  authorized source-backed proposal fallback") — commits as a contract, not
  as working code; its successor design is w32-product-runtime-contract's
  separate package.
- Milestone doc links 16 gitignored `build/…` evidence paths (owner verified
  all 16 exist; they dangle after `git clean`).

## IP5 — Authored integration fixtures (test + doc only, zero production edits)

Three terminal owners, one theme: authored fixture suites that prove
production behavior through public APIs without editing any production
file. Committing them changes no runtime behavior — lowest-risk package.

| File | Git | sha256 (live, THIS-RUN) | Owner |
|---|---|---|---|
| `tests/astra_wave31/apple_controls_test.c` | ?? new | `1287900fbe45d397f99a71e38a3129d981d5af3f4cf42999bf6b2a40fef15c91` | w31-apple-controls |
| `docs/fleet/APPLE_CONTROLS.md` | ?? new | `763f29ff6db2797641a3f00db71c37c9e73d8e13c4cfba383258ee39db5d3205` | w31-apple-controls |
| `tests/astra_wave31/audio_async_lifecycle_test.c` | ?? new | `922d60ce3b66f8af0a01ff011686f4196945371162ea14aa3feba853e95d8eb4` | w31-audio-async |
| `docs/fleet/AUDIO_ASYNC_LIFECYCLE.md` | ?? new | `355b67ad60082dc1b0e53a8d5d95bd35efa52d8519ce21a7edb23c43ca8f8278` | w31-audio-async |
| `tests/astra_wave29/audio_composition_test.c` | ?? new | `a29fcb10f0e4ee26d5e604ebaefdb2e5e42d4190e1ce82a74bf02f5385891461` | w29-audio-composition |
| `docs/fleet/AUDIO_COMPOSITION.md` | ?? new | `abb360176c12b60090b6b345d3b7b503d1cc00b73e750ded4a49e7e90fa53393` | w29-audio-composition |

Bookkeeping: `status/outbox` ×3 (w31-apple-controls, w31-audio-async,
w29-audio-composition).

Evidence: owner frozen runs (OWNER): controls `run-6jhpaal4` 115 checks ×3
compilers + negative control exit 1; audio-async `run-i7t_0nvr` positive ×2
compilers + both skip-close controls exit 1; composition `run-o32xfy9p`
374 checks ASan/UBSan + wrong-base negative exit 1. THIS-RUN: inherited
`platform/apple/apple_controls.c/.h` hashes byte-identical to the doc's
recorded values (`8888f76e…`/`73b5196e…`) — dependency drift 0.

Prerequisites / caveats:
- controls test links inherited (untracked) `apple_controls.c/.h` +
  SDL; audio-async links the real audio/mixer/session production closure;
  composition links dispatch/audio/gfx closure — exact recipes published in
  each doc. All runtime/platform sources are prerequisites at build time,
  not staged files.
- All three UNREGISTERED in Makefile/CI (THIS-RUN audit, expected — optional
  lanes are the build-rules owner's decision; every owner outboxed that
  request to w29-build-register already).

---

## Active ownership respected — exclusions (nothing above touches these)

Per my brief plus `outbox/root-wave32.md` succession notes:

| Owner | Excluded paths (do not stage with my packages) |
|---|---|
| w31-town-exit → **w32-bridge-exit** (boot/canonical, IN PROGRESS) | `platform/host/boot_probe.c`, `tools/recomp/run_boot.py`, `tests/astra_wave26/test_registry_roundtrip.py`, canonical state & seals |
| w31-cine-bridge (complete, own READY list) | `platform/host/cine_decoder_bridge.c/.h`, `tests/astra_wave31/cine_decoder_bridge_test.c`, `docs/fleet/CINE_DECODER_BRIDGE.md` |
| w28-identity-repair (Apple CMake, no status found) | `platform/apple/CMakeLists.txt`, cmake/ identity template & suite |
| w29-build-register → **w32-build-finish** (terminal; succession in flight) | `Makefile`, `tools/check_all.sh`, `docs/BUILD.md`, `docs/fleet/FLEET_STATUS.md` — no published READY status file found for it (its wave-29 state was overwritten in privatebuild history, §0); aggregate belongs to the successor |
| w31-fixture-extension (under root review: initial-save duplicate main) | `tools/run_fleet_fixture.py`, `tests/astra_wave26/test_run_fleet_fixture.py`, `docs/fleet/FOCUSED_FIXTURES.md` |
| w31-headers-next (active per brief, no status found) | `tests/astra_wave21/public_header_verify.py`, `docs/fleet/PUBLIC_HEADER_VERIFICATION.md` |
| wave-32 owners/reviewers (out of scope, package themselves) | their own status/outbox + `docs/fleet/APPLE_INPUT_WIRING.md`, `CINE_RATE_REVIEW.md`, `PRODUCT_RUNTIME_STARTUP.md`, `SAVE_ROUNDTRIP_REVIEW.md`, `GAME_AUDIO_EXPORT_EVIDENCE.md`, `tests/astra_wave32/*`, registry-portable files |

## Deferred terminal candidates (not packaged here, with reasons)

- **w28-counter-bench** (`tests/astra_wave28/dispatch_counter_bench.c`,
  `docs/fleet/DISPATCH_COUNTER_MEASUREMENT.md`) — clean and ready, but
  measurement-report only; packagable any time as a sixth group.
- **w28-ci-next** (`.github/workflows/ci.yml`,
  `tests/astra_wave25/test_ci_lane_contract.py`) — READY, but CI references
  Makefile lanes owned by the in-flight build-rules succession; stage with
  or after the build owner to avoid a dangling revision.
- **w28-inventory-refresh** (`docs/fleet/COMMIT_INVENTORY_W28.md`) —
  historical snapshot; partly superseded by this file for wave-28/29/31
  staging (still a valid commit as a record).
- **w29-current-runtime** (`docs/fleet/CURRENT_RUNTIME_ACCEPTANCE.md`,
  `tests/astra_wave29/test_runtime_acceptance_manifest.py`) — READY; its
  frozen manifest pins check out against live bytes for `sdl_input.c`
  (THIS-RUN) but the package is a *baseline snapshot* whose other pins I
  did not fully re-verify within scope; cheap to package later.
- **w29-world-gameplay** — bookkeeping-only READY (status/outbox); boot
  lineage now owned by w32-bridge-exit; ride with boot-owner staging.
- **w31-cine-bridge** — complete with clean READY list (24758-check authored
  + 345M-check real run), but named an existing owner in my brief; root can
  lift its package verbatim from `status/w31-cine-bridge.md`.

Suggested staging order: IP1 → IP4 → IP5 → IP3 → IP2 (standalone-first;
IP2 last among these because it carries the shared-header supersession
note), each package internally splittable per owner. All five are
file-disjoint from each other and from every excluded path above.

## Verify commands executed here (read-only; no C compilers run by me)

```sh
git rev-parse HEAD                    # 80c922e556af47c3f89ddbc313fd67c1938c060f (unchanged)
git status --porcelain=v1 | wc -l     # 386 at snapshot
sha256sum <every packaged file>       # tables above
git diff -- platform/host/sdl_input.c # exactly 1 hunk, 11+/6−, bounds fix
git diff --check -- platform/host/sdl_input.c   # clean (rc=0)
python3 tools/repo_guard.py tree      # clean — 0 violations
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave29/test_fleet_acceptance_index.py
# → Ran 28 tests ... OK
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/test_fleet_progress_gallery.py
# → Ran 36 tests in 2.109s ... OK
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B tests/astra_wave29/test_gameplay_input_plan.py
# → OK (determinism outputs under build/privatebuild/input_plan_determinism_<unique>/)
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave28/test_collision_temporal_model.py
# → Ran 12 tests ... OK
python3 tools/check_test_registration.py --candidate <each packaged C test>
# → UNREGISTERED ci=no for all 7 audited (expected; build-owner decision)
# cross-checks: build/w31-cine-rate/verify-gvo1zijv/hashes.json vs live cine pair == equal;
# build/w28-cine-metadata-query frozen pins == older bytes (superseded, expected);
# apple_controls.c/.h vs APPLE_CONTROLS.md recorded hashes == equal;
# CURRENT_RUNTIME_ACCEPTANCE.md sdl_input pin == live hash == equal
```

One documented exception: I invoked w32-save-roundtrip-review's published
verifier (`python3 tests/astra_wave32/save_roundtrip_review.py`) to
corroborate IP4's real-save package; that script itself compiles its own
frozen probe copy (single file, nice-10) and printed
`PASS clang: 2/2 … PASS original/live/frozen drift: 0`. No make/aggregate
lane was touched.

## Limitations

- Hash/ownership/stdlib verification only: owner C fixtures were NOT
  rebuilt by me (no-compilers constraint); their frozen runs are quoted as
  OWNER evidence. Re-run each package's published verify script at staging
  time if root wants fresh lanes — every recipe is in the package docs.
- Snapshot valid at base `80c922e556af`, 2026-10-07T19:47Z, 386 dirty paths
  and moving; re-hash immediately before `git add`.
- Nothing staged, committed, or cleaned; `build/<owner>/` frozen-evidence
  dirs must survive (no `git clean build/`).
- I did not modify, restore, or overwrite any `privatebuild` file (§0), and
  I hold no proposal to do so.
