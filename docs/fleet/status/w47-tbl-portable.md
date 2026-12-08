# w47-tbl-portable status

Current task: DONE. Portable asset-free focused invocation of the
authored portions of `tests/glm_wave45/tbl_real_test.py` (GCC + Clang,
real mode optional, missing corpus explicit and never green). Full
evidence: `docs/fleet/W47_TBL_PORTABLE.md`.

## Last verified results (2026-10-08, final code, two consecutive green runs)

    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py
    -> Ran 26 tests ... OK (x2)
      authored suite : PASS — ran 26, failures 0, errors 0, skipped 0
        gcc:   9/9 focused corpora, 153 harness commands
        clang: 9/9 focused corpora, 153 harness commands
      REAL COVERAGE  : NONE (portable mode: real suite not loaded)
      EXIT 0 (green: authored-only)

    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
    -> authored 26/26 OK; real suite 7/7 OK;
       6 frozen files, 25,491 records, sha256 identity 6/6
      REAL COVERAGE  : PASS   EXIT 0

    D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT=1 \
      nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
    -> REAL COVERAGE: UNAVAILABLE, EXIT 3 (never green; verified)

    python3 tools/repo_guard.py tree
    -> repo_guard: clean — no Blizzard binaries/assets tracked
       (0 violations)

- No edits to `tests/glm_wave45/tbl_real_test.py`, runtime sources or
  Makefile; wave-45 module imported read-only, its `RUN` redirected to
  `build/w47-tbl-portable/run-<utc>-<pid>/` (unique per run).
- No extraction in any mode; MPQs never touched; real mode reads the
  wave-45 frozen six-table sample in place.
- Authored collision / probe-budget (0,1,2,3,4,16) / index cases
  execute under BOTH gcc and clang with reference-checked results.
- Note: the wave-45 file changed under this lane mid-work (09:37,
  tbl_hash recovery, `docs/fleet/W47_TBL_HASH.md`); first run failed
  against the mid-edit state, all reported results are against the
  stable post-edit file (sha256 fc8ab4ed…), pinned per run in
  `portable-manifest.json`.

## READY TO COMMIT

Files (complete and green):

- tests/glm_wave47/tbl_portable_test.py   (new, owned)
- docs/fleet/W47_TBL_PORTABLE.md          (new, owned)
- docs/fleet/status/w47-tbl-portable.md   (this file)
- docs/fleet/outbox/w47-tbl-portable.md   (owned, no open requests)

(`build/w47-tbl-portable/` is gitignored run evidence — not committed.)

Verify commands for the orchestrator:

    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py
    D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT=1 \
      nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
    python3 tools/repo_guard.py tree
