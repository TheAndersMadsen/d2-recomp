# COMMIT_INVENTORY_W28 — w28-inventory-refresh (2026-10-07T19:14Z)

Read-only refresh of `COMMIT_INVENTORY_W25.md` for root's staging decisions.
**Nothing was staged or committed by this agent; no git writes of any kind.**

Method: READY TO COMMIT sections of `docs/fleet/status/*.md`, root evidence
records (`docs/fleet/outbox/root-*.md`, `docs/fleet/FLEET_STATUS.md`),
read-only `git status`/`git diff`, and re-hashing of every group file plus
every doc-recorded dependency hash. **No suites or compilers were re-run** —
per brief, root already verified the 81921-check suite and the multi-compiler
runs; this refresh re-establishes that the exact bytes those runs covered are
still the bytes in the tree.

- Base commit: `80c922e556af` (branch `t3code/0a611284`) — **unchanged** since
  the W25 inventory; nothing new has been committed by root yet.
- Working-tree churn: 351 dirty/untracked paths at snapshot (was 716 at W25
  snapshot; active wave-26/28 owners are editing — re-hash before staging).
- **Drift result: zero.** All 10 content files of the four W25 priority
  groups hash byte-identical to the values recorded in
  `COMMIT_INVENTORY_W25.md`, and all 11 doc-recorded dependency hashes
  re-verified current (tables below).
- Evidence labels: **ROOT-VERIFIED** = a root/orchestrator record exists
  (cited). **AGGREGATE** = build-owner frozen snapshot on the root dashboard
  (`FLEET_STATUS.md`). **OWNER** = terminal owner's own published run, not
  re-run here. **THIS-REFRESH** = cheap read-only check executed for this
  inventory (hashes, status, registration audit; no compilers).

---

## Group 1 — identity validator (w23-apple-identity, terminal)

Owner status: `docs/fleet/status/w23-apple-identity.md` (READY TO COMMIT,
"done") — unchanged since W25.

| File | Git | sha256 (current, THIS-REFRESH) |
|---|---|---|
| `tools/check_apple_game_identity.py` | ?? new | `15b14676d1935fb6a8de11bf0f5d4ee69d787d013b7cdfd9deeb6e0f8dd43dd3` |
| `tests/test_apple_game_identity.py` | ?? new | `a838dac5ca333af5d59c1d52bbbd76be47736cf3e4147599168526606709f8e1` |
| `docs/fleet/APPLE_IDENTITY_VALIDATION.md` | ?? new | `d5e3a24812ccca5da5dc24add58bff30d1badbfaa99535833c27bbbe428cb150` |
| `docs/fleet/status/w23-apple-identity.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w23-apple-identity.md` | ?? new | (fleet bookkeeping) |

All three content hashes byte-identical to the W25 inventory. No drift.

Evidence: owner 30-test run (OWNER, terminal); **W25 pending note is now
RESOLVED** — the `test-apple-identity` lane exists in the current (dirty,
build-owner lineage) `Makefile` (targets 603/639-640), and THIS-REFRESH:
`check_test_registration.py --candidate tests/test_apple_game_identity.py`
→ `REGISTERED [targets: test-apple-identity] ci=yes`, 0 gaps. **AGGREGATE**
evidence: wave-25 frozen snapshot ran the focused suite `Ran 30 tests … OK`
on gcc and clang, frozen rows PASS ×2, attributed to w23-apple-identity
(`FLEET_STATUS.md` §New lanes). Registration audit totals at snapshot: 104
make targets / 18 CI invocations (was 99/12 at W25).

Conflicts / notes:
- Sequencing only: the REGISTERED verdict is computed against the **dirty**
  Makefile. If group 1 is committed before the build-rules owner's Makefile
  lands, the suite is standalone-green but the make lane dangles at that
  revision (audit would report UNREGISTERED there). Cosmetic; root decides
  order. `ci.yml` registration (`ci=yes`) rides on the CI owner lineage.
- CMake integration remains proposal-only (`platform/apple/CMakeLists.txt`
  has no reference; active owner w24-apple-identity-wire) — unchanged from
  W25, non-blocking.

## Group 2 — C++ headers (w23-public-cpp, terminal)

Owner status: `docs/fleet/status/w23-public-cpp.md` ("done") — unchanged.

| File | Git | sha256 (current, THIS-REFRESH) |
|---|---|---|
| `runtime/include/d2r/video_driver.h` | **M** | `07b435dd9a714943b5aebb6d8de872b695e9e19c218214fca579070dd50bd56b` |
| `platform/apple/apple_session.h` | ?? new | `334a3931085f95d7c8bc02c4157a95c4c11aac33ba73e6b6e6573f51e655d30d` |
| `runtime/include/d2r/seh_activation.h` | ?? new | `1ba92780d090c9c7c4a2f5657597687132bcf41506ef95adaf0701de52ce9ce4` |
| `docs/fleet/status/w23-public-cpp.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w23-public-cpp.md` | ?? new | (fleet bookkeeping) |

All three content hashes byte-identical to W25. Hunk audit (THIS-REFRESH):
`git diff -- runtime/include/d2r/video_driver.h` is still exactly the scoped
`D2R_RESTRICT` change (48 lines: macro block + 5 prototype sites + scoped
`#undef`). No inherited hunks, no drift.

Evidence: owner smoke + C++→C link runs (OWNER, terminal); the
w25-build-lanes frozen aggregate compiled these headers inside its snapshot
sources (AGGREGATE, frozen). **W25 conflict (c) is RESOLVED**: the cosmetic
`contract_mismatch` red (hardcoded `expect_externc: False`) is gone —
w25-cpp-fail-closed owns the checker now and records `externC=True … PASS`
for all four modules (see group 6); w23-public-cpp's outboxed proposals (a)
externC expectation and (b) impl closures were both served by that fix.

Conflicts / notes (unchanged in substance):
- **Ride-along:** `apple_session.h` and `seh_activation.h` are untracked-new;
  staging publishes whole inherited file content (w19-apple-completion /
  w20–w22 SEH lineage). One intentional ride-along, acknowledged by owner.
  `seh_activation.h` must land together with this group (included by the
  smoke, the checker, and `tests/astra_wave20/seh_activation_test.c`).
- Cross-owner dependency from W25 (b) is superseded: the checker is now
  fail-closed with real impl closures (group 6); running it is no longer a
  foreign-owned write-into-`build/w21-header-check` side effect (output dir
  moved to gitignored `build/w25-cpp-fail-closed/`).

## Group 3 — IOCP docs (w24-iocp-source-doc, terminal)

Owner status: `docs/fleet/status/w24-iocp-source-doc.md` ("done, docs only")
— unchanged.

| File | Git | sha256 (current, THIS-REFRESH) |
|---|---|---|
| `docs/reversing/adapters/IOCP.md` | ?? new | `f1d81cd762755c0b1c429b0da7c4797987d3e65e5af623a93cb959396071e787` |
| `docs/reversing/adapters/KERNEL32_FILES.md` | **M** | `c82823db3a69970f157cb03e52abd64fca8d212a8c86bf62c5eb94d9de33dfbb` |
| `docs/fleet/status/w24-iocp-source-doc.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w24-iocp-source-doc.md` | ?? new | (fleet bookkeeping) |

Hashes byte-identical to W25. Hunk audit (THIS-REFRESH): KERNEL32_FILES.md
diff is still exactly 4 hunks / 60 changed lines — the same three inherited
hunks (w17 preflight rewording, coverage bullet, w18 fixture-integration
section) plus the one w24 scoped overlapped bullet. IOCP.md pins re-verified
current (THIS-REFRESH, all match — no drift):

- `runtime/src/winshim.c` = `6aac1c533f4d…4ba4c` (dirty; w23-bink-lifecycle
  has its own READY claim including winshim.c — if that lands first the doc
  hash pins a superseded state; doc pins scope, acceptable per W25)
- `runtime/src/kernel32_files_adapters.c` = `f3d72aaa9fce…4203`
- `tests/astra_wave22/async_source_test.c` = `3ea5fec813b7…1f6c`
- `tests/astra_wave19/async_preflight_test.c` = `8689b7a9a23d…2545`

Evidence: owner fixture runs 522 + 320 checks 0 failures (OWNER, terminal);
**AGGREGATE**: `test-async-source{,-sanitize}` frozen rows PASS ×4 in the
wave-25 snapshot; root's registration-audit rerun confirms
`async_source` and `seh_recovery` are REGISTERED (`ci=no`)
(`outbox/root-registration-audit.md` — ROOT-VERIFIED).

Conflicts / notes: same class as W25 — whole-file KERNEL32_FILES.md publishes
the inherited hunks; IOCP.md is inherited-plus-scoped; both docs link
untracked status/test/src paths (dangling at a docs-only revision). Fixtures
compile the dirty `winshim.c` and `address_space.c` (active
w24-memory-recovery); re-run after those owners land.

## Group 4 — save bundle (w23-save-bundle, terminal)

Owner status: `docs/fleet/status/w23-save-bundle.md` ("done") — unchanged.

| File | Git | sha256 (current, THIS-REFRESH) |
|---|---|---|
| `tests/astra_wave23/save_bundle_test.c` | ?? new | `c5d025a48cf8d449918ea787907ea6904a9b86cfa768a97d7f84f583ba82a93c` |
| `docs/reversing/D2S_BUNDLE_ACCEPTANCE.md` | ?? new | `f328e57269dabc7a5e3b31822945a8f2dddff2f3daaecdf7cd1d72d4a9ef5d32` |
| `docs/fleet/status/w23-save-bundle.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w23-save-bundle.md` | ?? new | (fleet bookkeeping) |

Hashes byte-identical to W25. **The heavy verify (4 lanes × 81921 checks) was
NOT re-run here** — root-verified per brief; the owner's terminal run and the
recorded drift checks stand. THIS-REFRESH instead re-proved the acceptance
doc's recorded dependency hashes byte-identical (live drift = 0):

- `metadata/assets/d2s_114b_tables.json` = `bd0466c70685…51d1` (untracked,
  w20-manifest-roster lineage)
- `runtime/src/d2s.c` = `4f58604dfbb8…1894`
- `runtime/src/d2s_itemdb.c` = `7bf23d3f8d61…a728`
- `runtime/include/d2r/d2s.h` = `d194ab8a0a6f…ebf2`
- `runtime/include/d2r/d2s_itemdb.h` = `7c6e5a76c48b…08ac`

Conflicts / notes: unchanged from W25 — verify is not clean-checkout
reproducible (needs gitignored `build/w23-save-bundle/`; **do not `git clean`
`build/` before staging**); doc references uncommitted save-core paths
(hashes verified current twice now); `test_d2s_bundle.py` stays deliberately
unregistered (ROOT-VERIFIED: root's registration-audit rerun declares the
two MANUAL_ONLY gaps the expected state).

## Group 5 — initial save inspector (w24-initial-save, terminal) — NEW

Owner status: `docs/fleet/status/w24-initial-save.md` ("done; READY TO
COMMIT for initial/incomplete header inspection only"). Added per brief.

| File | Git | sha256 (current, THIS-REFRESH) |
|---|---|---|
| `runtime/src/d2s_initial.c` | ?? new | `dd4e43d54f22d1fc62547d656a523491ff5f086e5c7c25738191c1c5c31e38af` |
| `runtime/include/d2r/d2s_initial.h` | ?? new | `35228e3f2aba51d0c9fae8499575e6437d9bc53fabcf6b5102ed892cebf22b8c` |
| `tests/astra_wave24/d2s_initial_test.c` | ?? new | `4c02b8eca3ea2007f0825b1f40596125196dfb1405900e174c6f1f16d30dd938` |
| `docs/reversing/D2S_INITIAL.md` | ?? new | `c9ed7f38c6064da3c469413278dfa1b374f5e89210dec1d6fc8b4916e3f3c4f4` |
| `docs/fleet/status/w24-initial-save.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w24-initial-save.md` | ?? new | (fleet bookkeeping) |

Evidence: **ROOT-VERIFIED** — `outbox/root-initial-save-acceptance.md`:
"Root independently reran `build/w24-initial-save/run-zuw3jddl/verify.py`
successfully. GCC/Clang plain and sanitizer: 5897 inspector checks and 199
existing core checks per configuration. Published source is additive; core
parser unchanged." Plus the owner's own 6-configuration run (OWNER) and the
documented fresh-freeze synthetic recheck. Explicit limits: inspection of a
335-byte initial/incomplete header is **not** full-save acceptance;
`D2R_D2S_OK` ≠ usable character.

Conflicts / notes:
- **Still unregistered (expected, non-blocking):** THIS-REFRESH
  `check_test_registration.py --candidate tests/astra_wave24/d2s_initial_test.c`
  → `UNREGISTERED … ci=no`, 1 gap. Root's acceptance note asks the build
  owner to register it (linked with `d2s_initial.c` + `d2s.c`); that request
  now belongs to **w26-build-finish** (Makefile), not w25-build-lanes.
- Prerequisite untracked references: the test links `runtime/src/d2s.c`
  (untracked save-core mass, no READY group) and compiles against dirty
  `runtime/src/address_space.c` (active w24-memory-recovery). The doc's three
  FleetHero observations point at gitignored `build/w12-boot|w17-world/`
  artifacts (hashes recorded in the doc; not reproducible after `git clean`).

## Group 6 — public checker fail-closed fix (w25-cpp-fail-closed, terminal) — NEW

Owner status: `docs/fleet/status/w25-cpp-fail-closed.md` ("done"). Added per
brief. **The checker has no active owner**: predecessor w24-cpp-contract is
terminal (no status file remains), w25-cpp-fail-closed is terminal — nothing
in wave 26/27/28 rosters claims `tests/astra_wave21/public_header_verify.py`.

| File | Git | sha256 (current, THIS-REFRESH) |
|---|---|---|
| `tests/astra_wave21/public_header_verify.py` | ?? new* | `9a4e6daca5a62cb188a9ae26bf7761b822fb15379867cbbb0f0ae74c15e5886e` |
| `docs/fleet/PUBLIC_HEADER_VERIFICATION.md` | ?? new | `2dcb8275d044f277643670fc7c6ba73d403cc3d6a6ecdedd317b6d0ef3b7dcb1` |
| `docs/fleet/status/w25-cpp-fail-closed.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w25-cpp-fail-closed.md` | ?? new | (fleet bookkeeping) |

\* git shows `??` because the file was never committed; the owner's "modified"
is relative to the w24-cpp-contract-era working-tree copy.

Evidence: **OWNER only** — positive run overall PASS (4 modules, C11 gcc+clang,
C++ g++/clang++ with genuine C++→C link+runs) and 4/4 authored negative
controls caught, all in gitignored `build/w25-cpp-fail-closed/`. No root
re-run record exists for this group — treat as owner-claim until root reruns
(it is cheap: one command, ~bounded compile of the impl closures).
THIS-REFRESH confirmed the owner's pinned frozen hashes still match the live
tree: `seh_activation.c 07a7cae0…`, `seh_activation.h 1ba92780…`,
`apple_session.h 334a3931…`, `video_driver.h 07b435dd…`,
`d2s_itemdb.h 7c6e5a76…`, `apple_resources.h 0854e2de…` — all ✓.

Conflicts / notes:
- **NEW fail-closed prerequisite (the key change vs W25):** the fix makes a
  missing/uncompilable impl of a REQUIRED module a hard FAIL. Required
  modules: `d2s_itemdb` (impls `runtime/src/d2s_itemdb.c`, `runtime/src/d2s.c`),
  `seh_activation` (`runtime/src/seh_activation.c`), `apple_session`
  (15-source closure incl. `sdl_input.c`, `cpu.c`, `address_space.c`,
  `winshim.c`, `dispatch.c`, `pe_image.c`); only `apple_resources` is
  optional (SKIP). All required impls are **untracked/dirty, owned by no
  READY group** (save-core mass, w22-seh-recovery lineage, apple lineage).
  Committed alone (even with group 2's headers), the checker is red at that
  revision **by design**. Root should either stage this group together
  with/after the impl-closure sources or accept the deliberate red.
- Live-tree caveat: the apple_session closure includes files actively owned
  right now (`platform/host/sdl_input.c` — w28-input-fix;
  `address_space.c` — w24-memory-recovery; `winshim.c` — w23-bink-lifecycle
  READY claim). A root rerun during that churn may differ from the owner's
  frozen run; drift pins are clean as of this snapshot.

---

## Root-verified vs owner-claimed (summary)

| Group | ROOT-VERIFIED | AGGREGATE (root dashboard) | OWNER (terminal, not re-run) |
|---|---|---|---|
| 1 identity | registration audit green vs dirty Makefile | 30 tests OK ×2 compilers, frozen PASS ×2 | real-image spot-check |
| 2 headers | — | headers inside frozen snapshot sources | smoke + C++→C link/run |
| 3 IOCP docs | async_source/seh_recovery registration | test-async-source PASS ×4 frozen | 522+320 checks fixtures |
| 4 save bundle | (brief: root verified 81921 suite — not re-run here) | — | 4×81921 + drift 0 |
| 5 initial save | **verify.py rerun (root-initial-save-acceptance.md)** | — | 6-config run + fresh-freeze |
| 6 checker fix | none found | — | positive + 4/4 controls |

Re-verification is not acceptance; root still decides.

## Active ownership respected (nothing below belongs to any group above)

Per FLEET_WAVE26/27/28 preambles and current status files:

- **w26-registry-reload** — sole boot/canonical owner, IN PROGRESS, "READY TO
  COMMIT: none until bounded replay review" (`boot_probe.c`, necessary
  `run_boot.py`, `tests/astra_wave26/test_registry_roundtrip.py`). Active.
- **w26-build-finish** — build rules: `Makefile`, `tools/check_all.sh`,
  `docs/BUILD.md`, `docs/fleet/FLEET_STATUS.md` (successor to terminal
  w25-build-lanes). Active; owns the pending registrations (groups 1/5).
- **w28-input-fix (astra)** — `platform/host/sdl_input.c`,
  `tests/astra_wave26/game_input_path_test.c`, `docs/fleet/GAME_INPUT_PATH.md`.
  Active bug fix (1px-outside-top/left at2x scaling); do not stage.
- **w24-apple-identity-wire** — `platform/apple/CMakeLists.txt` (+ identity
  template/suite). Active ("CMake active").
- **w24-memory-recovery** — `runtime/src/address_space.c`,
  `runtime/include/d2r/address_space.h`. Active.
- **w23-bink-lifecycle** — own READY claim for `winshim.c/.h`,
  `audio_stub_adapters.*`, `cine_binding.*`, `bink_lifecycle_test.c`,
  `CINE_BINDING.md` + bookkeeping (out of this inventory's priority scope;
  separate committable group, owner-verified).
- **w25-bink-packing** (pixels) and **w27-bink-metadata** (CINE_METADATA_ABI
  + `metadata/abi/cine_metadata_verified.json` + test) — active paths.
- **w28 gallery-reload / manifest-doc / ci-next** — `tools/fleet_progress_gallery.py`
  + test + `PROGRESS_IMAGES.md`; `docs/reversing/BUILD_GAME.md`;
  `.github/workflows/ci.yml` + `tests/astra_wave25/test_ci_lane_contract.py`.
- **w28-inventory-refresh (this agent)** — only
  `docs/fleet/COMMIT_INVENTORY_W28.md` + own status/outbox.

## Minimal independent committable groups (root decides)

All six groups are **file-disjoint** from each other and from every
active-owner path above; any subset can stage in any order without overlap.
Exact contents = the tables above; bookkeeping status/outbox files ride with
their group by fleet convention.

1. **G1 identity** — fully self-contained; no ride-along. Only sequencing
   note: Makefile lane / ci.yml land with their own owners.
2. **G2 headers** — whole-file ride-along on 2 untracked-new headers
   (acknowledged); `seh_activation.h` inseparable.
3. **G3 IOCP docs** — whole-file KERNEL32_FILES.md carries 3 inherited hunks
   (flagged since W25); docs link untracked paths (dangle if committed alone).
4. **G4 save bundle** — independent; verify reproduction needs
   `build/w23-save-bundle/` retained (no `git clean` first).
5. **G5 initial save** — independent; registration gap expected; test link
   needs untracked `d2s.c` at build time (not at commit time).
6. **G6 checker fix** — independent file-wise; **semantically gated** on the
   required impl-closure sources existing at the revision (fail-closed red
   otherwise, by design). Suggest last, or with the impl mass.

Suggested order (refined from W25): G1 → G2 → G3 → G4 → G5 → G6, with G6
either held until the impl-closure owners land or explicitly accepted red at
its revision. Groups 5 and 6 are new and independent of 1–4.

## Verify commands executed for this refresh (all read-only, no compilers)

```sh
git rev-parse HEAD                 # 80c922e556af47c3f89ddbc313fd67c1938c060f
git status --porcelain=v1 | wc -l  # 351 at snapshot
sha256sum <every group + dependency file>   # tables above, zero drift
git diff -- runtime/include/d2r/video_driver.h        # 48-line scoped change only
git diff -- docs/reversing/adapters/KERNEL32_FILES.md # same 4 hunks as W25
git diff --check -- <group docs>   # clean
python3 tools/repo_guard.py tree   # clean — 0 violations
python3 tools/check_test_registration.py --candidate tests/test_apple_game_identity.py
# → REGISTERED [targets: test-apple-identity] ci=yes — 0 gaps
python3 tools/check_test_registration.py --candidate tests/astra_wave24/d2s_initial_test.c
# → UNREGISTERED ci=no — 1 gap (expected; pending build-owner registration)
```

## Limitations

- Hash + ownership snapshot only: no suites, no compiler runs, no checker
  re-run, no game-binary diffs read (per brief). Evidence labels distinguish
  what root/aggregate verified from terminal-owner claims.
- Snapshot valid at base `80c922e556af`, 2026-10-07T19:14Z; the tree is under
  active concurrent edit (351 dirty paths and moving) — re-hash any file
  immediately before `git add` if its owner reports new work.
- Nothing staged, committed, or cleaned by this agent; `build/` evidence
  dirs (w23-save-bundle, w24-initial-save, w25-cpp-fail-closed) must survive
  for the recorded reproduction paths.
