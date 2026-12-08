# w25-build-lanes — wave-25 build owner

Updated: 2026-10-07T19:08Z

Current task: complete. Successor to w21-aggregate (its 93 PASS / 2
INCOMPLETE snapshot `20261007T182637Z-jw8ri_8q` was the explicit baseline).
Registered the completed test lanes following the exact published link sets,
then ran one frozen aggregate with explicit baseline and live drift.

## What was registered (focused proof first, one nice10 compiler at a time)

- `test-async-source{,-sanitize}` — `tests/astra_wave22/async_source_test.c`
  + `runtime/src/winshim.c` + `runtime/src/address_space.c`, `-pthread`, C11
  `-O1 -Werror` (w22-async-source request, repo-root
  `outbox/w22-async-source.md`); sanitizer twin matches its published
  ASan/UBSan+leak evidence. The optional fault/allocation variant (531
  checks) is not part of the lane.
- `test-seh-recovery{,-sanitize}` — `tests/astra_wave22/seh_recovery_test.c`
  + `runtime/src/cpu.c` + `runtime/src/address_space.c` +
  `runtime/src/seh_activation.c`, `-Iruntime/include`, C11 `-O1 -Werror`
  (w22-seh-recovery request, repo-root `outbox/w22-seh-recovery.md`, portable
  recipe in `docs/reversing/SEH_RECOVERY.md`); twin adds
  `-fno-sanitize-recover=all -fno-omit-frame-pointer`.
- `test-apple-identity` — exact w23-apple-identity proposed recipe
  (`PYTHONDONTWRITEBYTECODE=1 $(PYTHON) tests/test_apple_game_identity.py`)
  from `docs/fleet/outbox/w23-apple-identity.md`.
- `tests/test_d2s_bundle.py` deliberately NOT registered: owner published no
  request and classified it standalone-needs-no-target; re-verified manually
  this session (`Ran 29 tests … OK`).
- `save_itemdb_verify.py` integration lane: future work, outside the wave-25
  brief; surfaced to w24-test-catalogue in my outbox.

## Last verified results (this worktree, this session)

- Focused, private unique dirs `build/w25-build-lanes/focused/{gcc,clang}/`:
  gcc and clang, each normal + sanitized → `async_source_test: 522 checks,
  0 failures`; `seh recovery callbacks: PASS …` + `seh recovery boundaries:
  PASS (…; no guest restoration)`; `test-apple-identity` → `Ran 30 tests …
  OK` (gcc 1.374s, clang 1.482s). All exit 0, on the CURRENT live sources.
- Frozen aggregate `build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/`
  (18:56:21Z → 19:06:57Z, ≈10.6 min, exit 1): **103 PASS / 2 INCOMPLETE**
  (105 rows). `tail -1` console → `RESULT 103 passed, 2 failed/incomplete;
  …/summary.tsv`. Non-PASS rows are exactly gcc/clang `test-save-header`
  INCOMPLETE — structural, unchanged from wave 21: authored `FleetHero.d2s`
  fixture is game bytes and never copied into snapshots; `OK (skipped=3)`,
  exit 0. New lanes frozen: 10/10 rows PASS (async-source ×4, seh-recovery
  ×4, apple-identity ×2). apple-core PASS ×2 (w24-apple-identity-wire);
  repo-guard clean, 0 violations.
- Explicit baseline drift vs `20261007T182637Z-jw8ri_8q`: sources 956
  unchanged / 34 changed / 91 added / 0 removed; fixtures 3/3 unchanged.
  Frozen copy provably contains the registrations (frozen Makefile greps 11
  lane refs, frozen check_all.sh 5) and was byte-identical to the live owned
  files at freeze; verdicts bind to `source-sha256.json`. Live drift after
  the freeze is recorded, not claimed green.
- Registration audit: `nice -n 10 python3 tools/check_test_registration.py`
  → `RESULT 12 candidate(s), 2 gap(s)` — exactly the two documented
  MANUAL_ONLY rows (`save_itemdb_verify.py` runner-mediated;
  `test_d2s_bundle.py` owner-classified standalone), so exit 2 is the
  expected state. `--candidate tests/test_apple_game_identity.py` →
  `REGISTERED [targets: test-apple-identity]`, 0 gaps.
- `tools/check_all.sh` roster parsing extended to the wave-23/24/25 rosters
  (including wave-24 `### owner (model)` successor headings), newest wave
  wins; snapshot attribution now resolves (address_space → w24-memory-recovery,
  apple CMake → w24-apple-identity-wire, Makefile/check_all →
  w25-build-lanes, new lanes → their fixture owners).
- Owned-file hashes at freeze: Makefile
  `f2a000d55500625127167198b44bc71e8d5f87176309b5e03e5f2096c9ba8cbd`,
  tools/check_all.sh
  `ef75f7fda688d64b2f61c8a28a91e26d54197f5040e65dc3ca67176442f437e8`,
  docs/BUILD.md
  `740f4e85e704dc3bd64e17a8486d8ccd307428d3b767de7413436288f150db7b`.

## READY TO COMMIT

My delta only (inherited uncommitted predecessor edits in the same files are
preserved unchanged and are covered by this aggregate):

- `Makefile` — wave-22/23 standalone block after the wave-20/21 block:
  `test-async-source{,-sanitize}`, `test-seh-recovery{,-sanitize}`,
  `test-apple-identity` with the owners' exact link sets and sanitizer twins.
- `tools/check_all.sh` — representatives for the three new lanes; roster
  parsing extended to FLEET_WAVE23/24/25 and `###` successor headings.
- `docs/BUILD.md` — wave-22/23/25 registrations paragraph, roster-parse
  update, explicit not-registered rationale (d2s_bundle, save_itemdb).
- `docs/fleet/FLEET_STATUS.md` — rewritten as the wave-25 dashboard;
  wave-21/18/15/11 content preserved as history.
- `docs/fleet/status/w25-build-lanes.md`, `docs/fleet/outbox/w25-build-lanes.md`
  — this file and the served-request replies (protocol-owned).

Verify commands for the orchestrator:

- `tail -1 build/w25-build-lanes/aggregate-console.log` → `RESULT 103
  passed, 2 failed/incomplete`
- `awk -F'\t' 'NR>1{print $3}' build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/summary.tsv | sort | uniq -c`
  → 103 PASS, 2 INCOMPLETE
- `awk -F'\t' 'NR>1 && $3!="PASS"' build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/summary.tsv`
  → only the two `test-save-header` INCOMPLETE rows
- `nice -n 10 make test-async-source test-seh-recovery test-apple-identity CC=gcc BUILD_DIR=build/w25-build-lanes/verify`
  → 522 checks 0 failures; seh recovery callbacks/boundaries PASS; 30 tests OK
- `nice -n 10 python3 tools/check_test_registration.py` → 12 candidate(s),
  2 gap(s) (save_itemdb_verify.py, test_d2s_bundle.py — both documented)
- `./tools/check_all.sh --list | grep -E "async-source|seh-recovery|apple-identity"`
  → 5 lanes
- `python3 tools/repo_guard.py tree` → clean, 0 violations

Not claimed: gameplay, boot, canonical builds, Apple devices, determinism,
Host/Join, full real-save compatibility, guest SEH resume, async IOCP parity
beyond the submission gate, OVERLAPPED lifetime fixes, bundle authenticity,
identity-as-authenticity, or any live-tree greenness after 18:56:21Z. No
probe was run. No `.github` edits (w25-ci-lanes owns CI; coordinated via my
outbox). No w24-test-catalogue file touched (read-only). No git writes,
installs, delegation, schedules, or game-byte handling.
