# w15-save-fixture status

Current task: complete. Built a synthetic, independent header/checksum
verifier for boot-created initial 335-byte version-96 saves
(`tests/astra_wave15/save_header_test.py`, Python stdlib only) and pinned the
byte-level facts of the existing FleetHero artifacts in
`docs/fleet/SAVE_CREATION_EVIDENCE.md`. Existing saves were only ever read.

## Verified (2026-10-07)

- `python3 tests/astra_wave15/save_header_test.py` →
  `Ran 16 tests ... OK` (checksum dual-formulation + C known-answer
  `0x0bcf72cf`; 2680/2680 single-bit flips detected; repair/size/magic/
  version/truncation regressions; read-only FleetHero checks with a SHA256-
  pinned frozen file → checksum `0xe952c478`, matching w12-boot's records).
- CLI: intact frozen FleetHero → `ok: true`, exit 0; corrupted private copy
  (bit flip @0x40) → `stored 0xe952c478 != computed 0xe9530478`, exit 1.
- Repeat-run drift: frozen vs candidate FleetHero differ only at
  `0x0C, 0x0F, 0x2C, 0x2D, 0x30, 0x31` (checksum + timestamp fields).
- C cross-check on a frozen snapshot (`d2s.c`
  `67a2a35e...`, `d2s.h` `c4386bf0...`; one `nice -n 10` gcc
  `-std=c11 -Wall -Wextra -Werror` compile): `d2r_d2s_checksum` agrees with
  Python on all three inputs (`e952c478` / `0952c46a` / `0785e72d`);
  `d2r_d2s_verify` returns `ERR_ARG` for every 335-byte file (needs ≥765
  bytes) — documented honest gap this verifier fills.
- `python3 tools/repo_guard.py tree` → `clean — 0 violations`.

No boot/canonical-build/game execution run (w15-world's lane); no full-save
parse/load/reload/gameplay claims; no user saves touched. Synthetic fixtures
only; game bytes stay under ignored `build/`.

## READY TO COMMIT

Files:

- tests/astra_wave15/save_header_test.py      (new: verifier + 16 checks + CLI)
- docs/fleet/SAVE_CREATION_EVIDENCE.md        (new: facts, hashes, evidence)
- docs/fleet/status/w15-save-fixture.md
- docs/fleet/outbox/w15-save-fixture.md

Verify (re-run):

    python3 tests/astra_wave15/save_header_test.py
    # -> Ran 16 tests ... OK
    python3 tests/astra_wave15/save_header_test.py \
      "build/w12-boot/frozen/build/create-world/sandbox/entry/Diablo II/Save/FleetHero.d2s"
    # -> "ok": true ... exit 0
    python3 tools/repo_guard.py tree
    # -> clean — 0 violations

## Blockers / remaining

- None blocking this package.
