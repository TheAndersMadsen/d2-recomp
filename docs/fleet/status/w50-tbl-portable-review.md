# w50-tbl-portable-review status

Current task: DONE. Independent re-run of the finished
`tests/glm_wave47/tbl_portable_test.py` at HEAD e8efe46 (after
f743ae4): default, `--real`, and forced-missing-corpus all reproduce
their documented verdicts; the 25,491-vs-25,501 record-count
discrepancy is ESTABLISHED as a W45 prose arithmetic slip (no data
drift). Full evidence: `docs/fleet/W50_TBL_PORTABLE_REVIEW.md`.

## Last verified results (2026-10-08)

    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py
    -> authored 26/26 OK; gcc 9/9 + clang 9/9 focused corpora,
       153 harness commands each; REAL COVERAGE: NONE; EXIT 0

    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
    -> authored 26/26 OK; real suite 7/7 OK;
       6 files, 25,491 records, sha256 identity vs run-001 6/6;
       named path 24,238/24,238 hits (post-f743ae4); EXIT 0

    D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT=1 \
      nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
    -> REAL COVERAGE: UNAVAILABLE (forced); EXIT 3 — never green

    python3 tools/repo_guard.py tree
    -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

- Inputs frozen pre-run, identical post-run (tbl.c 3d2a1a4d…, tbl.h
  6a91892d…, w45 fc8ab4ed…, w47 22d2be64…, mpq.py 76ef4f0b…); six
  frozen corpus files match WANT run-001 pins; no extraction; no
  boots; no Makefile/production/test edits.
- Discrepancy: W45_TBL_VERIFY.md headline "25,501 records" mis-sums
  its own per-file table (which totals 25,491, == live re-run). Likely
  mechanism: beta row read 5,400 instead of 5,390. Proposal only —
  W45 docs are not mine (see outbox).

## READY TO COMMIT

Files (complete and green):

- docs/fleet/W50_TBL_PORTABLE_REVIEW.md          (new, owned)
- docs/fleet/status/w50-tbl-portable-review.md   (this file)
- docs/fleet/outbox/w50-tbl-portable-review.md   (owned, proposals inside)

(`build/w50-tbl-portable-review/` is gitignored review evidence.)

Verify commands for the orchestrator:

    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py
    nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
    D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT=1 \
      nice -n 10 python3 tests/glm_wave47/tbl_portable_test.py --real
    python3 tools/repo_guard.py tree

Proposals (files I do not own — root decides):

1. Commit the untracked W47 candidate set
   (`tests/glm_wave47/tbl_portable_test.py`, `docs/fleet/W47_TBL_PORTABLE.md`,
   `docs/fleet/status/w47-tbl-portable.md`,
   `docs/fleet/outbox/w47-tbl-portable.md`) — verified green by this
   review after f743ae4.
2. Correct "25,501" → "25,491" in `docs/fleet/W45_TBL_VERIFY.md`
   (headline + findings 1 and 3), `docs/fleet/status/w45-tbl_verify.md`,
   `docs/fleet/outbox/w45-tbl_verify.md` (×2).
3. The uncommitted `docs/fleet/TBL_REAL_VERIFY.md` stored-hash
   correction is consistent with this re-run's evidence — ready to
   commit alongside.
