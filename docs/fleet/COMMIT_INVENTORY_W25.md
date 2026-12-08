# COMMIT_INVENTORY_W25 — w25-commit-inventory (2026-10-07)

Read-only inventory for root's staging decisions. **Nothing was staged or
committed by this agent.** Method: READY TO COMMIT sections of
`docs/fleet/status/*.md`, `git status --porcelain=v1` (716 dirty/untracked
paths at inventory time), targeted `git diff` on group files (small docs/
header diffs only — no Blizzard-derived generated diffs were read), and
independent re-execution of each priority group's verify commands.

- Base commit: `80c922e556af` (branch `t3code/0a611284`)
- Companion evidence: `build/w25-commit-inventory/` (gitignored): header
  smoke sources + binaries, iocp fixture binaries, this file's hash log.
- Readiness claims below are the **owners' own** claims, re-verified where
  marked. Re-verification is not acceptance; root still decides.

---

## Priority group 1 — identity validator (w23-apple-identity)

Owner status: `docs/fleet/status/w23-apple-identity.md` (READY TO COMMIT,
"done"). Re-verified today by w25-commit-inventory: **PASS**.

| File | Git | sha256 (current) |
|---|---|---|
| `tools/check_apple_game_identity.py` | ?? new | `15b14676d193…dd43dd3` |
| `tests/test_apple_game_identity.py` | ?? new | `a838dac5ca33…6606709f8e1` |
| `docs/fleet/APPLE_IDENTITY_VALIDATION.md` | ?? new | `d5e3a24812cc…28cb150` |
| `docs/fleet/status/w23-apple-identity.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w23-apple-identity.md` | ?? new | (fleet bookkeeping) |

Independent verify (re-run here, actual output):

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/test_apple_game_identity.py
# → Ran 30 tests in 1.310s — OK
python3 tools/check_apple_game_identity.py --executable priv/game/1.14b/PC/Game.exe \
  --manifest build/w23-apple-identity/real-203727/game-114b-identity.json \
  --identity-header build/w23-apple-identity/real-203727/game_identity_114b.h; echo $?
# → apple game identity: OK … exit=0  (skip if priv/ absent)
python3 tools/repo_guard.py tree
# → clean — no Blizzard binaries/assets tracked (0 violations)
```

Conflicts / notes:
- **Pending, not blocking:** `python3 tools/check_test_registration.py
  --candidate tests/test_apple_game_identity.py` → `UNREGISTERED … ci=no`.
  The proposed `test-apple-identity` Makefile lane is **not present** in the
  current (dirty, w25-build-lanes-owned) Makefile, and the CMake integration
  is proposal-only — `platform/apple/cmake/*.cmake` contain no reference.
  Proposals live in the owner's outbox; successors are w25-build-lanes
  (Makefile) and w24-apple-identity-wire (CMake). Commit as-is is coherent;
  registration lands later.
- Real-image spot-check needs `priv/` plus gitignored fixtures under
  `build/w23-apple-identity/real-203727/` (both present now). The 30-case
  suite itself is synthetic-only and clean-checkout safe.

## Priority group 2 — C++ headers (w23-public-cpp)

Owner status: `docs/fleet/status/w23-public-cpp.md` ("done"). Re-verified
today by w25-commit-inventory: **PASS** (bounded smoke; full checker not
re-run — see conflict (b)).

| File | Git | sha256 (current) |
|---|---|---|
| `runtime/include/d2r/video_driver.h` | **M** | `07b435dd9a71…fca579070dd50bd56b` |
| `platform/apple/apple_session.h` | ?? new | `334a3931085f…f51e655d30d` |
| `runtime/include/d2r/seh_activation.h` | ?? new | `1ba92780d090…52ce9ce4` |
| `docs/fleet/status/w23-public-cpp.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w23-public-cpp.md` | ?? new | (fleet bookkeeping) |

Hunk audit: `git diff -- runtime/include/d2r/video_driver.h` is **100 % the
scoped D2R_RESTRICT change** (macro block + 5 prototype sites + scoped
`#undef`; 48 lines). No inherited hunks in this file.

Independent verify (re-run here; one nice-10 compiler, outputs in
`build/w25-commit-inventory/hdr-smoke-final/`):

```sh
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -I. -Iruntime/include \
  -Iplatform/apple -Iplatform/host -o "$RUN/hdr_smoke_c" \
  build/w25-commit-inventory/hdr_smoke.c runtime/src/seh_activation.c
"$RUN/hdr_smoke_c"    # init(NULL,…)→INVALID contract path
# → exit 0
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -Iruntime/include -c \
  runtime/src/seh_activation.c -o "$RUN/seh_activation.o"
nice -n 10 g++ -std=c++17 -Wall -Wextra -Werror -I. -Iruntime/include \
  -Iplatform/apple -Iplatform/host -c build/w25-commit-inventory/hdr_smoke.cpp \
  -o "$RUN/hdr_smoke_cpp.o"
nice -n 10 g++ -o "$RUN/hdr_smoke_cpp" "$RUN/hdr_smoke_cpp.o" "$RUN/seh_activation.o"
"$RUN/hdr_smoke_cpp"
# → exit 0  (all three headers include clean as C++; C++→C link+run OK)
```

Conflicts / notes:
- **(a) Inherited ride-along:** `apple_session.h` and `seh_activation.h` are
  untracked *new* files, so staging them publishes the whole file content —
  including inherited Apple-session/SEH-API declarations from earlier wave
  owners (w19-apple-completion / w20–w22 SEH lineage) that were never
  committed. The owner's status acknowledges this ("edits ride on it"). Root
  should treat these two headers as one intentional ride-along, not a scoped
  diff. `seh_activation.h` must land together with group 2; it is included by
  the smoke above and by `tests/astra_wave20/seh_activation_test.c`.
- **(b) Cross-owner verify dependency:** the owner's primary verify command
  `python3 tests/astra_wave21/public_header_verify.py` targets a file that is
  **untracked and owned by active w24-cpp-contract**. Running it also writes
  run dirs under `build/w21-header-check/`. Not re-run here; not part of this
  group unless root decides. The smoke above is the independent substitute.
- **(c) Known recorded mismatch:** the checker still records
  `contract_mismatch: true` for seh_activation/apple_session because its
  `expect_externc` is hardcoded `False` (proposal outboxed to w21-header-check,
  terminal). Expect that cosmetic red if root runs the checker; the contract
  itself is green per (verify) and the owner's full run.

## Priority group 3 — IOCP docs (w24-iocp-source-doc)

Owner status: `docs/fleet/status/w24-iocp-source-doc.md` ("done, docs only").
Re-verified today by w25-commit-inventory: **PASS** (fixtures re-run against
the current tree; recorded hashes confirmed current).

| File | Git | sha256 (current) |
|---|---|---|
| `docs/reversing/adapters/IOCP.md` | ?? new | `f1d81cd76275…1e787` |
| `docs/reversing/adapters/KERNEL32_FILES.md` | **M** | `c82823db3a69…e33dfbb` |
| `docs/fleet/status/w24-iocp-source-doc.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w24-iocp-source-doc.md` | ?? new | (fleet bookkeeping) |

Hash cross-checks (doc-recorded vs current tree — all match, no drift):
- `runtime/src/winshim.c` = `6aac1c533f4d…` (matches IOCP.md; **owned by
  active w23-bink-lifecycle**, further drift possible — doc pins scope, fine)
- `runtime/src/kernel32_files_adapters.c` = `f3d72aaa9fce…` (matches)
- `tests/astra_wave22/async_source_test.c` = `3ea5fec813b7…` (matches w22
  published hash)

Independent verify (re-run here, outputs in `build/w25-commit-inventory/`):

```sh
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -Iruntime/include \
  -o "$RUN/async_source_test" tests/astra_wave22/async_source_test.c \
  runtime/src/winshim.c runtime/src/address_space.c -pthread && "$RUN/async_source_test"
# → async_source_test: 522 checks, 0 failures
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -Iruntime/include \
  -o "$RUN/async_preflight_test" tests/astra_wave19/async_preflight_test.c \
  runtime/src/winshim.c runtime/src/address_space.c -pthread && "$RUN/async_preflight_test"
# → async_preflight_test: 320 checks, 0 failures
git diff --check -- docs/reversing/adapters/IOCP.md docs/reversing/adapters/KERNEL32_FILES.md
# → clean, exit 0
```

Conflicts / notes:
- **(a) Inherited hunks in KERNEL32_FILES.md:** the diff vs `80c922e556af`
  (60 changed lines) contains **three inherited hunks** — the guest-buffer
  `d2r_mem_can_access` preflight rewording (w17-file-preflight lineage), the
  matching coverage bullet, and the trailing "Preflight fixture integration
  (2026-10-07)" section (w18-file-fixture lineage) — plus **one scoped hunk**
  from w24 (the overlapped-routing bullet referencing IOCP.md). File-level
  staging publishes all four; hunk-level split (`git add -p`) is possible if
  root wants doc-only purity, at the cost of a temporarily dangling
  self-consistency (the w24 bullet and the inherited preflight text
  interlock). Inventory recommendation: commit whole-file, as the owner did.
- **(b) IOCP.md is itself inherited-plus-scoped:** new untracked file from
  the w19/w21 doc owners with w24's stale-claim fix applied. Same ride-along
  logic as group 2(a).
- **(c) Cross-reference exposure at commit time:** IOCP.md links
  `docs/fleet/status/w12-adapters.md`, `w19-async-preflight.md`,
  `w22-async-source.md`, `runtime/src/winshim*.c`,
  `tests/astra_wave19/async_preflight_test.c`,
  `tests/astra_wave22/async_source_test.c`; KERNEL32_FILES.md links
  `FILES_PREFLIGHT.md`. All of those are currently **untracked**. Links work
  in the working tree but dangle if only this group is ever committed alone.
  Fleet status/outbox docs are conventionally committed by these groups, so
  exposure is limited to the code/test paths.
- Fixtures compile the **dirty** `runtime/src/address_space.c`
  (`839d0efd7b72…`, active w24-memory-recovery owner, "READY TO COMMIT: none
  yet") and dirty `winshim.c`. Green on today's tree; re-run after those
  owners land.

## Priority group 4 — save bundle (w23-save-bundle)

Owner status: `docs/fleet/status/w23-save-bundle.md` ("done"). Re-verified
today by w25-commit-inventory: **PASS** (owner's published rerun command).

| File | Git | sha256 (current) |
|---|---|---|
| `tests/astra_wave23/save_bundle_test.c` | ?? new | `c5d025a48cf8…83ba82a93c` |
| `docs/reversing/D2S_BUNDLE_ACCEPTANCE.md` | ?? new | `f328e57269da…9ef5d32` |
| `docs/fleet/status/w23-save-bundle.md` | ?? new | (fleet bookkeeping) |
| `docs/fleet/outbox/w23-save-bundle.md` | ?? new | (fleet bookkeeping) |

Independent verify (re-run here; script writes only under gitignored
`build/w23-save-bundle/verify-136h_vtv/`):

```sh
nice -n 10 python3 build/w23-save-bundle/verify.py
# → Manifest target and tables: 6/6 size + SHA256 match
#   save_bundle: 659 items, 81921 checks, 0 failures   (×4 lanes: gcc/clang plain + ASan/UBSan)
#   Frozen input drift: 0; live source/manifest/target drift: 0
#   VERIFY: PASS (gcc/clang plain + ASan/UBSan)
python3 tools/repo_guard.py tree   # → clean (0 violations)
```

Conflicts / notes:
- **(a) Verify is not clean-checkout reproducible:** it needs the gitignored
  frozen inputs + runner under `build/w23-save-bundle/` (owner's own stated
  limitation). After commit, the durable evidence is the acceptance doc's
  recorded hashes + today's re-run. `git clean` on `build/` would destroy the
  reproduction path — do not clean before staging.
- **(b) Cross-reference exposure:** `D2S_BUNDLE_ACCEPTANCE.md` references
  `metadata/assets/d2s_114b_tables.json` (untracked; w20-manifest-roster
  lineage) and `runtime/src/d2s.c`, `runtime/src/d2s_itemdb.c`,
  `runtime/include/d2r/d2s.h`, `runtime/include/d2r/d2s_itemdb.h` (all
  untracked; w12-saves→w20-save-strict lineage). The live-drift check inside
  verify confirms those four sources **currently match** the frozen inputs,
  so the doc's hashes are accurate today. Committing only this group leaves
  the referenced paths absent at that revision (hashes still verifiable once
  the save-core groups land). Root may prefer to sequence this after/with the
  save-core groups — not decided here.
- **(c) Domain neighbor, no file overlap:** w23-bundle-guard
  (`tools/check_d2s_bundle.py`, `tests/test_d2s_bundle.py`, both untracked,
  own READY TO COMMIT) is a separate group; can stage independently.

---

## Other live READY TO COMMIT claims (wave 23/24; owner-verified, **not** re-run here)

| Group | Files | Owner verify command (from status) | Conflicts |
|---|---|---|---|
| w23-seh-integrate | `tests/astra_wave23/seh_integration_test.py`, `docs/reversing/SEH_INTEGRATION.md` + status/outbox | `nice -n 10 python3 tests/astra_wave23/seh_integration_test.py` | Explicitly excludes dirty `cpu.c`/`cpu.h`/`pcodelift.py`; objection "memory escape" is REPRODUCED-by-design (documented gap, not a failure) |
| w23-overlay-build | `tools/recomp/build_game.py` (M), `tools/recomp/test_build_game.py` (M), `docs/reversing/BUILD_GAME.md` (??) + status/outbox | `nice -n 10 python3 -B build/w23-overlay-build/run-t2mk2l3p/frozen/tools/recomp/test_build_game.py` (26 tests OK) | `--supplement-manifest` semantics; verify uses frozen copy under gitignored build; no overlap with w25-build-lanes files |
| w23-bundle-guard | `tools/check_d2s_bundle.py`, `tests/test_d2s_bundle.py` + status/outbox | `nice -n 10 python3 tests/test_d2s_bundle.py` | None; independent of group 4 files |
| w23-save-doccounts | `docs/reversing/D2S_ITEMDB.md`, `docs/fleet/SAVE_ITEMDB_VERIFICATION.md` + status/outbox | grep/hash re-derivation loop in status (no builds) | References d2s core paths (same exposure class as group 4b) |
| w24-map-original | `docs/reversing/DRLG_HARNESS.md` + status/outbox (docs only) | `PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py` (9 tests OK) | Code paths (drlg_harness.c, run_drlg.py) explicitly unchanged/not promoted |

Older-wave (≤w22) READY TO COMMIT sections exist in many status files, but
their file sets are entangled with the large inherited uncommitted mass and
with active wave 24/25 owners; they are **out of this inventory's priority
scope** and need per-file triage before staging.

## Active-owner dirty paths — excluded from all groups above

Respect these owners; do not stage their files with the priority groups:

- w25-build-lanes: `Makefile`, `tools/check_all.sh`, `docs/BUILD.md`,
  `docs/fleet/FLEET_STATUS.md` (inherits w21-aggregate dirt)
- w25-ci-lanes: `.github/workflows/ci.yml`
- w23-bink-lifecycle (active): `runtime/src/winshim.c`, `winshim.h`,
  `runtime/src/audio_stub_adapters.*` and related docs dirt
- w24-memory-recovery (active, "READY TO COMMIT: none yet"):
  `runtime/src/address_space.c`, `runtime/include/d2r/address_space.h`
- w24-cpp-contract (active): `tests/astra_wave21/public_header_verify.py`
- w24-apple-identity-wire (active): `platform/apple/CMakeLists.txt`
- w24-test-catalogue (active): `tools/check_test_registration.py`,
  `tests/test_test_registration.py`
- w24-world-play (sole boot/canonical owner): no commit claims while evidence
  in progress; canonical game/boot outputs untouched by this inventory
- w24-initial-save / w24-bink-frames / w24-overlay-manifest / w25-audio-check
  / w25-dispatch-check / w25-save-boundaries / w25-session-check /
  w25-progress-gallery: own paths per FLEET_WAVE24/25; no READY TO COMMIT
  published yet

## Suggested staging order (root decides)

1. Group 1 (identity validator) — self-contained, no ride-along, green.
2. Group 2 (C++ headers) — whole-file ride-along on the two new headers,
   acknowledged; land with its smoke evidence.
3. Group 3 (IOCP docs) — whole-file KERNEL32_FILES.md with inherited doc
   hunks (flagged above).
4. Group 4 (save bundle) — optionally after the save-core groups to close
   cross-references; verify needs `build/w23-save-bundle/` retained.

## Limitations of this inventory

- Did not read any Blizzard-derived generated diffs; hash + status only for
  large generated/derived paths.
- Did not re-run groups in the "other live" table (owner evidence quoted;
  bounded scope per brief).
- Did not run `make poc test runtime` aggregates (w25-build-lanes owns the
  current aggregate baseline; registry target set already audited by
  `check_test_registration.py` output above: 99 make targets, 12 CI
  invocations).
- Readiness = owner's READY TO COMMIT + today's bounded re-verification;
  **not** acceptance. `git add`/`commit` deliberately not executed.
- Snapshot is valid at base `80c922e556af`; active owners (esp. Bink/
  Winshim, address-space, Makefile, ci.yml) may legitimately drift paths
  after this snapshot — re-hash before staging if they report.
