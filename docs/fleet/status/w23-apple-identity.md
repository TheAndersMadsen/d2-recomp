# w23-apple-identity status

Current task: wave-23 brief complete — bounded readonly buildtime exact-PE-hash
identity validator for Apple resource preparation, delivered as a new tool +
synthetic test suite + acceptance doc; CMake integration published as an exact
proposal to w22-apple-cmake (launch gate untouched/closed).

## What exists

- `tools/check_apple_game_identity.py` — stdlib-only CLI; explicit
  `--executable` + `--manifest` required, optional `--identity-header`
  and `--json`; read-only; distinct exits 0 ok / 1 operational / 2 missing /
  3 mismatched / 4 stale (STALE > MISMATCHED > MISSING precedence, every
  finding reported); content-addressed identity (no filename/version
  inference); bounded fixed-offset PE header fact checks only when the
  manifest records `image_base`/`machine`; no pre-existing validator
  covered this contract (validate.py = source/plist; verify_pe = runtime
  ObjC; summarize_boot_report.py = tree manifests).
- `tests/test_apple_game_identity.py` — 30 unittest cases, synthetic
  PE/manifest/header fixtures in per-run tempdirs; no priv/ access; covers
  every exit class, precedence, no-filename-inference both directions,
  PE32+ offsets, unconfigured-template header, ambiguous defines,
  duplicate JSON keys, --json metadata-only shape, never-writes purity.
- `docs/fleet/APPLE_IDENTITY_VALIDATION.md` — contract, conventions
  (game_identity.h + build_game manifest precedents), evidence, exact
  CMake proposal for w22-apple-cmake, Makefile lane for w21-aggregate,
  limitations (identity != authenticity; no launch/Apple-launch claims).

## Last verified results (this worktree, this session)

- `PYTHONDONTWRITEBYTECODE=1 python3 tests/test_apple_game_identity.py`
  → `Ran 30 tests in 1.316s` — `OK`
- Real readonly spot-check (manifests authored under gitignored
  `build/w23-apple-identity/real-203727/`): 1.14b image vs recorded
  identity+header → `exit=0` OK; 1.14d `Game.exe` (same filename) vs 1.14b
  manifest → `exit=3` mismatched (sha256+size findings); 1.14d-generated
  header vs 1.14b manifest → `exit=4` stale. Recorded hash matches the
  independently published RE-A fact (`build/rea/original-game-identity-check.json`).
- `python3 tools/repo_guard.py tree` → clean (0 violations)
- `nice -n 10 make poc` → PASS; `nice -n 10 make -j3 test` → 24 tests OK;
  `nice -n 10 make -j3 runtime` → all modules PASS
- Known pending: `check_test_registration.py --candidate
  tests/test_apple_game_identity.py` = UNREGISTERED until w21-aggregate
  adds the proposed `test-apple-identity` Makefile lane (outbox entry
  filed; registration checker's own suite is fixture-based and green).

## READY TO COMMIT

Files (all owned, all complete and green):

- tools/check_apple_game_identity.py
- tests/test_apple_game_identity.py
- docs/fleet/APPLE_IDENTITY_VALIDATION.md
- docs/fleet/outbox/w23-apple-identity.md
- docs/fleet/status/w23-apple-identity.md

Verify commands for the orchestrator:

- `PYTHONDONTWRITEBYTECODE=1 python3 tests/test_apple_game_identity.py`  (expect: OK, 30 tests)
- `python3 tools/check_apple_game_identity.py --executable priv/game/1.14b/PC/Game.exe --manifest build/w23-apple-identity/real-203727/game-114b-identity.json --identity-header build/w23-apple-identity/real-203727/game_identity_114b.h; echo $?`  (expect: OK line, exit 0; skip if priv/ absent)
- `python3 tools/repo_guard.py tree`  (expect: clean)
- `make poc test runtime`  (expect: unchanged green)

Not included by design: no runtime C/CMake/boot edits, no Makefile/CI edits
(proposals in outbox instead), no new dependencies, nothing wired into the
Apple launch path; the launch gate stays closed.
