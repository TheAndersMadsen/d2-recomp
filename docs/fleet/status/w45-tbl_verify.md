# w45-tbl_verify status

Current task: DONE. Wave-45 verification of `runtime/src/tbl.c` against
real language tables + authored collision/Unicode cases. Full evidence:
`docs/fleet/W45_TBL_VERIFY.md`.

## Last verified results (2026-10-08, two consecutive green runs)

    nice -n 10 python3 tests/glm_wave45/tbl_real_test.py -v
    -> Ran 24 tests in ~14s ... OK   (x2 runs)
    python3 tools/repo_guard.py tree
    -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

- 6-file real sample (~1.65 MiB) extracted via existing `tools/mpq.py`
  only; all sha256-IDENTICAL to wave-44 run-001 manifest (no drift).
- 25,501 records: C reader (gcc + clang builds) byte-exact vs
  independent Python parser; gcc output == clang output.
- 24,238 named real keys through the sdbm path: 0 hits — wave-44
  verdict 2 re-confirmed and PINNED (hash still unidentified).
- NEW documented fact: wave-44's "stored HashValue < hash_size always"
  has exactly 1 counterexample (patch_d2 1.14d ENG patchstring.tbl,
  record 959, stored 1,966,795 >= 1,181); tbl.c unaffected (correction
  proposal for TBL_REAL_VERIFY.md verdict 2, not a code defect).
- Authored corpus: TRUE 32-bit sdbm collisions, wrap-around probe
  chains, probe-budget boundaries 0-4, duplicate-key first-wins,
  unsigned-char hash on high-byte keys, embedded-NUL/empty values,
  `#`-prefix precedence edges, broken Indices[], 8 malformed inputs
  failing closed. tbl.c needed NO changes.

## READY TO COMMIT

Files (complete and green):

- tests/glm_wave45/tbl_real_test.py  (new, owned)
- docs/fleet/W45_TBL_VERIFY.md       (new, owned)
- docs/fleet/status/w45-tbl_verify.md (this file)

Verify commands for the orchestrator:

    nice -n 10 python3 tests/glm_wave45/tbl_real_test.py
    python3 tools/repo_guard.py tree

Skips cleanly if MPQ sources or a C compiler are absent (none skipped
here). Runtime sources untouched — `make runtime` exposure is limited
to reading `runtime/src/tbl.c`, unchanged (sha256 885f7c2c...).
