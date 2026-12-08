# W50 TBL portable review — independent re-run of the W47 lane after f743ae4

Lane: wave 50 `w50-tbl-portable-review` (flash, review). Scope: re-run the
finished `tests/glm_wave47/tbl_portable_test.py` (default portable,
opt-in `--real`, forced-missing-corpus) against the tree as of HEAD
`e8efe46` (includes `f743ae4` "Fix TBL named lookup with verified
original-engine hashing"), freeze input hashes, establish or report the
record-count discrepancy (W47 live 25,491 vs W45 prose 25,501), and
close out uncommitted-candidate readiness. Review only: no production,
test, or Makefile edits, no extraction, no boots, no aggregate.

## Frozen inputs (before any run; `build/w50-tbl-portable-review/frozen/`)

    HEAD            e8efe4616f5ef7f64f4f063b7c79f688257ef1bf
    f743ae4         Fix TBL named lookup with verified original-engine hashing
    runtime/src/tbl.c                       3d2a1a4d258128d9…  (committed clean)
    runtime/include/d2r/tbl.h               6a91892dc79d340d…  (committed clean)
    tests/glm_wave45/tbl_real_test.py       fc8ab4ed49bb001d…  (committed clean)
    tests/glm_wave47/tbl_portable_test.py   22d2be64ed17ee68…  (UNTRACKED)
    tools/mpq.py                            76ef4f0b4cd56eae…  (committed clean)

Frozen real corpus (read in place, never copied/extracted) — all six
sha256 match the suite's `WANT` run-001 pins exactly
(`frozen/frozen-corpus-sha256.txt`):

    build/w45-tbl_verify/run-20261008-090916-337425/real/*.tbl
    d6b177f4… eng\string.tbl  eb738f86… eng\beta\string.tbl
    5153387f… deu\string.tbl  f7aac76a… jpn\string.tbl
    eb532e9a… eng\expansionstring.tbl  66532d27… eng\patchstring.tbl

Post-run drift check: all five suite inputs re-hashed IDENTICAL
(`DRIFT CHECK: IDENTICAL — all 5 suite inputs unchanged pre/post
runs`); the w45 `tearDownModule` in-run drift assertion also passed in
every run.

## Re-run results (2026-10-08, logs in `build/w50-tbl-portable-review/logs/`)

1. Default portable — `nice -n 10 python3
   tests/glm_wave47/tbl_portable_test.py` → **EXIT 0**:
   authored suite PASS, ran 26, failures 0, errors 0, skipped 0;
   gcc 9/9 focused corpora 153 harness commands, clang 9/9 / 153;
   REAL COVERAGE: NONE (portable mode; corpus untouched). Matches the
   W47 documented verdict line for line.
2. `--real` → **EXIT 0**: authored 26/26 OK; real suite 7/7 OK;
   REAL COVERAGE: PASS — 6 files, **25,491 records**, sha256 identity
   vs run-001 6/6. Per-file (run manifest
   `evidence/run2-w45-manifest.json`): 5,391 / 5,390 / 5,322 / 5,391 /
   2,818 / 1,179, all active, hash_size 5,393/5,393/5,323/5,393/
   2,819/1,181. Named path after f743ae4: **24,238 / 24,238 hits**
   (pre-f743ae4 sdbm: 0 hits). Stored-HashValue bound: exactly 1
   violation (patchstring.tbl record 959, 1,966,795 ≥ 1,181). 1,159
   high-byte records; 1,716,906 bytes total (≈1.65 MiB, budget-capped).
3. `D2R_TBL_PORTABLE_FORCE_CORPUS_ABSENT=1 … --real` → **EXIT 3**:
   authored 26/26 OK; real suite NOT loaded; REAL COVERAGE: UNAVAILABLE
   (forced) listing all six absent paths. The never-green contract
   holds.

Focused-fixture coverage re-verified: 9 authored corpora (collision,
chain0–4, chain16, index_mismatch, broken_indices) × gcc AND clang =
153 harness commands per compiler (14 + 6×20 + 8 + 11), every lookup
byte-checked against the independent Python reference; harness.c
byte-identical to the wave-45 authored `HARNESS_C` (contract test).
Real side: per compiler, `at n` + `lookup #n` for all 25,491 nodes of
all six tables, C output == Python parse byte-for-byte and gcc ==
clang.

## Record-count discrepancy: ESTABLISHED — W45 prose arithmetic slip, no data drift

The W45 evidence (`docs/fleet/W45_TBL_VERIFY.md` headline, its status
and outbox) says "25,501 records". Established facts:

- The per-file table in W45_TBL_VERIFY.md itself sums to
  5,391+5,390+5,322+5,391+2,818+1,179 = **25,491** — the headline
  mis-sums its own table.
- The live re-run over the sha256-pinned (run-001-identical) corpus
  yields exactly those six per-file counts and total 25,491. The
  underlying bytes cannot have changed (identity 6/6 verified pre-run
  against `WANT` pins and in-run by the suite), so 25,491 is the true
  total and 25,501 was never a measurement.
- Mechanism (most plausible, exact): a single mis-keyed beta row —
  5,400 instead of the table's 5,390 — reproduces 25,501 exactly. No
  combination of authored fixtures explains it either (authored
  records total 58: 13+4+2+3+6×6), so "real + authored" is ruled out.
- The slip propagated to `docs/fleet/status/w45-tbl_verify.md` ("25,501
  records"), `docs/fleet/outbox/w45-tbl_verify.md` (×2, including "the
  ONLY violation in 25,501 records"), and W45_TBL_VERIFY.md findings
  1/3 ("node.Index == record position on all 25,501", "ONLY violation
  in 25,501 records"). Everything else in the W45 prose checks out
  live (24,238 named keys — then 0 sdbm hits, now 24,238/24,238 after
  f743ae4; 1,159 high-byte; 1 violation; 1.65 MiB).

Conclusion: report-and-propose; not a production or test defect; the
W47 lane's 25,491 is correct. I edited none of the W45 files (not
mine).

## Uncommitted candidate closure (proposal only)

- `tests/glm_wave47/tbl_portable_test.py` is **untracked**; its lane
  docs `docs/fleet/W47_TBL_PORTABLE.md`,
  `docs/fleet/status/w47-tbl-portable.md`,
  `docs/fleet/outbox/w47-tbl-portable.md` are likewise untracked. The
  test is verified green by this review after f743ae4 (all three
  verdicts above) — ready to commit as-is.
- `docs/fleet/TBL_REAL_VERIFY.md` carries an uncommitted modification
  implementing W45's stored-hash correction (verdict 2 scope note,
  record 959 counterexample) — consistent with my re-run evidence
  (exactly 1 violation); ready to commit alongside.
- `tests/glm_wave47/public_header_test.py` shows as modified
  (w50-excel-header's active lane) — out of my scope, not reviewed.

## Tree hygiene

    python3 tools/repo_guard.py tree
    → repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

## Artifacts (private, gitignored)

    build/w50-tbl-portable-review/
      frozen/input-hashes.txt          pre-run HEAD + 5 input hashes + status
      frozen/frozen-corpus-sha256.txt  6 frozen real-table sha256
      logs/run1-portable.log           full default-run output (EXIT 0)
      logs/run2-real.log               full --real output (EXIT 0)
      logs/run3-forced-absent.log      full forced-absent output (EXIT 3)
      evidence/run1-portable-manifest.json
      evidence/run2-real-manifest.json
      evidence/run2-w45-manifest.json  per-file records/active/hash_size,
                                       identity, violations, hash-path stats
      evidence/run3-forced-absent-manifest.json

Suite run dirs (unmodified, owned by the w47 lane's code):
`build/w47-tbl-portable/run-20261008-095150-418781/`,
`run-20261008-095202-418931/`, `run-20261008-095210-419099/` (unique
per-run, no shared-artifact races).

## Status

DONE. All three brief verdicts independently reproduced after
f743ae4; discrepancy established as a documentation arithmetic slip
(25,491 correct); no input drift; corpus untouched; no extraction; no
edits outside my owned files.
