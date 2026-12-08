# w23-bundle-guard status

Current task: read-only stdlib validator for the explicit five-table hash
bundle manifest `metadata/assets/d2s_114b_tables.json` — done, all green.

Delivered:

- `tools/check_d2s_bundle.py`: argparse/stdlib validator. Reads the manifest
  (schema_version 1 structural checks: object, non-empty tables list, unique
  names/members, non-negative int size, 64-hex sha256, target block shape).
  Table sources are caller-provided only (`--table-dir` by member basename,
  and/or repeatable `--file NAME=PATH` by name/member/basename; explicit wins;
  no auto-discovery). Case-variant filename collisions in a table dir are an
  AMBIGUOUS failure, never a silent pick. `--target PATH` validates the
  target exe (size+sha256); `--require-target` makes `--target` mandatory.
  Read-only end to end (binary reads only, 1 MiB streaming, writes nothing);
  output contains hashes/sizes/names only, never table bytes. Exit codes:
  0 ok, 1 usage/manifest error, 2 MISSING, 3 CHANGED, 4 AMBIGUOUS
  (precedence AMBIGUOUS > MISSING > CHANGED; every item still reported).
  `--json` emits a metadata-only summary.
- `tests/test_d2s_bundle.py`: 29 unittest cases on authored tiny fixtures
  (tmpdirs, deterministic fake tables with a planted marker token): intact
  pass, equal-size tamper => CHANGED, truncation => CHANGED size+sha256,
  missing => MISSING (distinct code, outranks CHANGED), uncovered table =>
  MISSING, case-variant pair => AMBIGUOUS, single case-insensitive match OK,
  explicit mapping override/unknown-key/ambiguous-key/missing-path, target
  optional/provided/required/missing/tampered, 6 manifest-schema rejects,
  input immutability (size+mtime+sha256 snapshot), no byte leakage to
  stdout/stderr/JSON, plus the real-bundle tests (skip when inaccessible):
  real manifest+tables+target read-only pass, and a tampered private copy
  detected as CHANGED with the other four OK.

Verified (exact commands + output):

- `nice -n 10 python3 tests/test_d2s_bundle.py` -> `Ran 29 tests ... OK`
- `python3 tools/check_d2s_bundle.py --table-dir
  build/naming/ext/libd2/packages/data/src/excel --target
  priv/game/1.14b/PC/Game.exe --require-target` -> `RESULT: pass
  ok=6 missing=0 changed=0 ambiguous=0`, exit 0 (the one actual read-only
  bundle check; table files at that private path hash-match all five
  manifest entries and the target exe matches its manifest block)
- Exit-code demo on private copies under `build/w23-bundle-guard/` (cleaned
  up): equal-size tampered Weapons -> `CHANGED (changed:sha256)`, deleted
  Misc -> `MISSING (absent)`, Armor.txt+armor.txt decoys ->
  `AMBIGUOUS (multiple case variants)`, exit 4; intact copy set -> exit 0.
- `python3 tools/repo_guard.py tree` -> clean, 0 violations
- `python3 tools/check_test_registration.py` -> 6 candidates, 0 gaps
  (standalone test needs no make target)
- Manifest untouched: sha256
  `e1568a975fabf6eb0d729267f9af5fa21934af06a4febf1707405ab20d817a17`.

READY TO COMMIT — exact files:

- tools/check_d2s_bundle.py
- tests/test_d2s_bundle.py
- docs/fleet/status/w23-bundle-guard.md
- docs/fleet/outbox/w23-bundle-guard.md

Verify commands for the orchestrator:

    nice -n 10 python3 tests/test_d2s_bundle.py
    python3 tools/check_d2s_bundle.py --table-dir build/naming/ext/libd2/packages/data/src/excel --target priv/game/1.14b/PC/Game.exe --require-target
    python3 tools/repo_guard.py tree

Limitations: validation only — no extraction, no repair, no 1.14d
substitution, no downloading, no runtime enforcement of the manifest; the
real check covers the libd2 mirror copy, not bytes read straight out of the
installer MPQ (the w22 frozen-reader audit already binds those); no claim of
retail authenticity, runtime save acceptance, world-frame, Apple launch or
multiplayer.
