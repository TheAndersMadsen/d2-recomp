# status — glm2-dcc-full-sweep (wave 44)

Lane: exhaustive DCC pixel-tier sweep — the 16-file spot-check
protocol run over ALL census-OK DCCs. 2026-10-08.

## State: DONE (679/679 files agree, 0 disagreements)

- Population: 679 census-OK DCCs from
  `build/glm2-asset-census/run-001/census.json`, all resolved onto the
  census extract, all re-hashed with 0 sha256 drift vs census records.
- Machinery reused UNMODIFIED from the predecessor lane: the generated
  C helper (dcc.c + d2pal.c + address_space.c, gcc and clang clean at
  `-Wall -Wextra -Werror`) + `tools/celview.py`'s independent Python
  decoder. dcc_spotcheck_test.py, dcc.c, celview.py all untouched.
- Per file: frame-count equality (C == Python == header == census),
  full-pixel-blob byte-identical, per-frame dims + FNV, streams_exact
  == 1, every sub-stream read == declared, endpad in [0,8) and
  C == Python. 6456 frames total; agreement 100.000%.
- Headline: 679 files / 6456 frames / 679/679 agree / 0 disagreements.
  No minimal reproducer was ever needed (nothing to reduce).
- Budget: fresh sweep 3.2 s (cap 10 min, ~210x under); resumable
  sha-keyed state file exercised — rerun skips 679/679, same result.
- Deliverables: docs/fleet/DCC_FULL_SWEEP.md (method, per-family
  rollups over 26 families, budget, honesty notes); driver + report +
  state under gitignored build/glm2-dcc-sweep/ (hashes/counts only).
- Build green: `make poc test runtime` rc=0 after the lane;
  `python3 tools/repo_guard.py tree` clean.

## Not done / next

- The sweep driver lives under build/ (lane ownership allows only the
  three docs); PROPOSAL: promote sweep.py to
  tests/glm_wave2/dcc_full_sweep_test.py so the exhaustive tier is a
  tracked, reproducible test (it is fast enough for `make test`).
- The 2 dirs=16 files and the dirs=16 path generally are thin
  (spot-check quotas cover them); a wider multi-direction corpus from
  the big-data MPQs (glm2-asset-sweep-full) would deepen coverage.
