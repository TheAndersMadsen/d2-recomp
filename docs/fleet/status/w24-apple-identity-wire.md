# w24-apple-identity-wire status

Current task: wave-28 follow-up complete — (1) test artifact retention fixed so
a failing run keeps its logs/caches and prints the path instead of destroying
evidence, with inline cmake output tails in all configure assertions;
(2) 21:06 `test_stale_generated_header_rejected` configure failure diagnosed to
the extent possible (transient fleet-aggregate contention; exact layer was
unrecoverable because the old cleanup deleted the run tree — not reproducible
in 5 green runs incl. under a simulated aggregate; no assertion weakened);
(3) manifest `@D2R_GAME_IMAGE@` verbatim-JSON bug fixed with proper escaping
(`@D2R_GAME_IMAGE_JSON@`, backslash-then-quote) plus a new quote/space-path
suite case. w22 resource gates, join wrappers, fatal game gate and the
source/archive dependency check all preserved and re-verified.

## What changed this session (delta on top of the wave-24 state)

- `tests/astra_wave24/test_apple_identity_wire.py` — result-aware retention
  (failure ⇒ keep run tree + print path; success ⇒ self-clean; KEEP=1 honored;
  non-script runners keep the old always-clean fallback), inline output tails
  in configure_source/configure_archive failure messages, new
  `test_manifest_json_escapes_quote_path_characters` (quote+space dir →
  configure + identity check OK, manifest parses, path/sha256/size exact).
  Now 8 cases.
- `platform/apple/CMakeLists.txt` — inside the existing identity block only:
  `D2R_GAME_IMAGE_JSON` = image path escaped for JSON (backslash first, then
  double-quote). Other control characters remain unrepresentable, but the
  validator fails closed (exit 1) on unparseable JSON, so the gate holds.
- `platform/apple/game_identity.json.in` — `"path": "@D2R_GAME_IMAGE_JSON@"`.
  Everything else (target wiring, dependencies, gates) byte-identical.

## Key diagnosis facts (full notes: build/w24-apple-identity-wire/evidence-20261007-fix1/DIAGNOSIS.md)

- The 21:06 failure (src-stale configure, proc1) left no evidence; old
  tearDownClass always deleted. Retention is proven fixed in both failure
  shapes (setUpClass error; mid-class failure) — tree retained, message
  printed, exit 1; green runs clean.
- Same-code green runs: 7/7 at 20:50 gcc+clang; 8/8 now ×5 (gcc, clang, quiet
  and under 3-lane nice-10 load simulation). Failure not reproducible; fleet
  lanes were demonstrably active in the incident window (build/ mtimes).
- cmake layer probes: untyped `-D` preserves quotes+backslashes; typed
  `:FILEPATH` and the project's `CACHE FILEPATH` declaration strip backslashes
  (TranslatedGame.cmake layer, not owned) — backslash paths fail closed at its
  EXISTS check standalone; quote/space paths flow through and are now escaped.

## Last verified results (this worktree, this session, evidence-20261007-fix1/)

- `PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave24/test_apple_identity_wire.py`
  → `Ran 8 tests ... OK` (gcc, 4.8 s); `D2R_IDENTITY_WIRE_CC=clang ...` →
  `Ran 8 tests ... OK` (7.0 s).
- Real-image readonly lane (private `build/w24-apple-identity-wire/real-json-esc/`,
  real `priv/game/1.14b/PC/Game.exe` copied in, priv/ untouched): configure +
  `--target d2r-apple-identity-check` → `apple game identity: OK (... matches
  the recorded identity, identity header matches)`; manifest sha256/size match
  the real bytes; post-configure mutation → build fails rc 2 with sha256+size
  mismatch findings.
- `PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/test_apple_game_identity.py`
  → 30 tests OK (w23 tool untouched).
- `python3 platform/apple/checks/validate.py` → PASS (62 CMake paths).
- `sh build/w22-apple-cmake/verify_cmake.sh` → VERIFY OK (A–F incl. gcc+clang
  join-wrap lanes).
- `python3 tools/repo_guard.py tree` → clean; `git diff --check` on owned
  files → clean.
- Still pending (unchanged): `check_test_registration.py` UNREGISTERED until
  w21-aggregate lands the proposed `test-apple-identity-wire` lane (outbox
  entry stands).

## READY TO COMMIT

Files (all owned, all complete and green):

- platform/apple/CMakeLists.txt
- platform/apple/game_identity.json.in
- tests/astra_wave24/test_apple_identity_wire.py
- docs/fleet/status/w24-apple-identity-wire.md
- docs/fleet/outbox/w24-apple-identity-wire.md

Private evidence (gitignored, do not commit):
`build/w24-apple-identity-wire/evidence-20261007-fix1/` (suite logs gcc+clang,
w23 suite, validate, w22 verify, repo guard, DIAGNOSIS.md),
`build/w24-apple-identity-wire/real-json-esc/` (real-image lane), kept
`real-XsMRLN/` (prior wave evidence); suite run trees self-remove.

Verify commands for the orchestrator:

- `PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave24/test_apple_identity_wire.py`  (expect: OK, 8 tests)
- `D2R_IDENTITY_WIRE_CC=clang PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave24/test_apple_identity_wire.py`  (expect: OK, 8 tests)
- `python3 platform/apple/checks/validate.py`  (expect: PASS)
- `python3 tools/repo_guard.py tree`  (expect: clean)
- `sh build/w22-apple-cmake/verify_cmake.sh`  (expect: VERIFY OK)
- `make poc test runtime`  (expect: unchanged green)

## Honest limits

- The exact failing cmake layer of the 21:06 run is NOT identified: the old
  cleanup destroyed the evidence before the retention fix existed. What is
  proven: not deterministic in the suite (argument-identical to the passing
  src-ok configure), not the JSON/escaping layer (plain paths, untyped -D),
  not reproducible across 5 green runs including under load; concurrent fleet
  lanes were active in the window. If it recurs, logs/caches are retained and
  the console shows the failing layer.
- Linux-only configuration evidence (private cmake 3.31.6 venv, GCC 16.1.1,
  Clang 22.1.8): no Apple SDK/Xcode/macOS/iOS configure, signing, Metal or
  device run; the fatal `D2R_APPLE_GAME` launch gate is preserved by source
  and stays closed — no Apple launch claim.
- Real translated-game linkage (`D2R_APPLE_GAME=ON` with real generated
  shards) not exercised; needs private generated shards and stays with the
  boot/canonical owners. The real-image lane uses synthetic shards purely to
  drive the CMake path.
- Archive mode: the recheck runs via `d2r-game-link-check` (checks on) or an
  explicit `--target d2r-apple-identity-check`; an IMPORTED target is never
  itself built. Without checks, nothing in this directory builds the imported
  archive anyway.
- Backslash-containing image paths: not deliverable standalone through the
  cmake cache layer (typed-FILEPATH semantics in TranslatedGame.cmake, not an
  owned file) — they fail closed at its EXISTS check. The JSON escaping for
  backslashes is correct by construction and for add_subdirectory
  normal-variable callers, but has no standalone end-to-end test.
- JSON control characters other than backslash/quote cannot be escaped with
  string(REPLACE); such a manifest would fail the validator's JSON parse
  (exit 1) — the gate still fails closed.
- Hash identity is not authenticity (w23's limitation carries over unchanged).
