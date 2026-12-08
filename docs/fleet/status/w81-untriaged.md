# w81-untriaged — status

Task: triage a bounded slice of the 217 UNTRIAGED rows in
docs/fleet/CANONICAL_CORPUS_REPORT.md (analysis only, no source edits).

## Current state

DONE. Slice = ALL 28 UNTRIAGED rows of **d2client-widen6** (the largest
single-family UNTRIAGED cluster), triaged first-hand:

- Re-ran the exact 28-row slice on the current toolchain (pcodelift
  `9fbe9f75…`, lifter hash `6dd67a113643`), recipe frozen from the cited
  family generation (`d2l6-run`, prefix 20001), 8 seeds, x2:
  - default-policy baseline `build/w81-untriaged/w81-base-1`: all 28 stay
    untriaged-liveness — **ZERO pass→X** (refresh precondition holds).
  - verified dead-flag policy (fleet wrapper
    `build/glm2-deadflag-comparator-rule/verify_deadflag.py`) x2 —
    **27/28 rows verify pass-deadflag, witness sets byte-identical x2
    (97 records each)**.
- Classifications: 27 VERIFIED-DEADFLAG, 1 RECORD-ARTIFACT (proven —
  `0x6fb84940` seed-1 xor @0x6fb84997 record UNSAT for its own CF/ZF
  images, stream identical; 7/8 seeds pass), 0 RESOLVED-VERIFIED,
  0 NEEDS-RERUN, **0 REAL-DIVERGENCE-SUSPECT**.
- Full table + evidence paths: docs/fleet/UNTRIAGED_TRIAGE_W81.md.

## Verified results (commands + key output)

    nice -n 10 bash build/w81-untriaged/run.sh   # 3 runs, ~80 s total
    grep -h "28/28" build/w81-untriaged/*.log
      [28/28] untriaged-liveness=28                        (w81-base-1)
      [28/28] pass-deadflag=27 record-artifact=1           (w81-ver-1)
      [28/28] pass-deadflag=27 record-artifact=1           (w81-ver-2)

x2 identity + witness check (pasted in UNTRIAGED_TRIAGE_W81.md context):
per-row verdict maps equal ver1==ver2, `witness sets identical x2: True`,
97 records, 28 distinct trace_pc0 values (one per row).

## READY TO COMMIT

Files (complete, green):
- docs/fleet/UNTRIAGED_TRIAGE_W81.md
- docs/fleet/status/w81-untriaged.md
- docs/fleet/outbox/w81-untriaged.md

Verify commands:
- python3 tools/repo_guard.py tree          # must stay clean
- nice -n 10 python3 tests/glm_wave2/canonical_corpus_report_test.py   # 38 tests OK, read-only

(Scratch/evidence under build/w81-untriaged/ is gitignored — not committed.)
