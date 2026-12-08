# status — glm2-dt1-v41 (wave 44)

Lane: decoder support for the six classic v4.1 DT1 tilesets that failed
the full sweep (2026-10-08).

## State: DONE

- Root cause proven: v4.1 files have a 28-byte header with NO fields at
  0x114/0x118 (v7.6 count/body live there; in v4.1 the body starts
  earlier, so those reads yield garbage). Derivation + full layout:
  docs/fleet/DT1_V41.md (evidence: 6/6 files, 4,266/4,266 blocks).
- `runtime/src/dt1.c`: version-gated `parse_v41()` — count-from-body
  (pointer-array extent), file-wide block offset table, per-block
  `[u32 len][RLE][3 pad]` streams, out-of-line 25 B subtile flag tables,
  44-byte tile records (current + gargtrap legacy sub-variant), all
  bounds-checked, no header/ABI changes, 7.6 path byte-identical.
- Bonus bug fix found on the way: `d2r_dt1_decode_tile`'s RLE path
  ignored `block.x` (only the iso path honored it) — contradicted the
  dt1.h contract; stock files never trigger it (RLE x is always 0).
- `runtime/src/dt1_test.c`: +4 cases — hand-encoded v4.1 fixtures
  (standard + legacy) with exact pixel expectations, garbage
  0x114/0x118 regression, v4.1 truncation/garble sweeps, and the six
  real files (SKIP-with-message when the sweep extract is absent).
- Acceptance: harness recount 301/301 unique DT1s OK (was 295/301);
  fresh d2data sweep run: 7912 OK / 0 FAIL (was 7904/8).

## Verify (all green, 2026-10-08)

- gcc + clang `-std=c11 -Wall -Wextra -Werror` clean; ASan/UBSan
  (detect_leaks, halt_on_error) clean incl. all fuzz sweeps.
- `make poc test runtime` rc=0. `python3 tools/repo_guard.py tree` clean.
- Six real files: barracks 34 tiles 18 decoded, gargtrap 1/1,
  Catacombs 22/16, Cathedrl 65/51, Court 76/44, Outdoor1 54/46
  (decoded < tiles = documented shared-graphics tail, verdict OK).
