# status — glm2-canonical-corpus-report (wave 44, bench #39)

Lane: ONE canonical difftest corpus roll-up over ALL landed families —
stops the dual roll-up drift storm-widen3 named (storm-track 749 vs
d2game-track 784 double-counting the shared 670-row base). scale.py
invoked read-only; no shared file touched. LANDED.

1. **Canonical denominator: 958 unique rows over 17 families** =
   892 VERIFIED-IDENTICAL + 22 VERIFIED-DEADFLAG + 31
   UNTRIAGED-LIVENESS + 11 RECORD-ARTIFACT + 1 classified DIVERGED
   (storm-widen1 ord 492 `0x6ffcd5a0`, flag-record emit defect) + 1
   INCONCLUSIVE (d2game-widen2 `0x6fc680b0`, HL-003) + 0
   UNSUPPORTED. Table lives in
   `docs/fleet/CANONICAL_CORPUS_REPORT.md` (70 lines).
2. **Reconciliation asserted in the suite**: family rows sum == 958 ==
   the deduped (module, entry) union. Landed reports sum to 981 with
   exactly TWO overlaps, both owned by the first verifier: widen1∩float
   22 rows (verdicts agree row-for-row; ROUND6's 626 admitted the double
   count) and storm∩stormcrypto 1 row (`0x6ffcd9b0`, documented in
   DIFFTEST_SCALE.md). Hence widen1 shows 74 (not 96), stormcrypto 17
   (not 18).
3. **Drift explained and pinned**: storm-track 749 and d2game-track 784
   both roll up the same 670-row shared base → union through widen3 is
   749+784-670 = 863; DEADFLAG_VERIFY_ALL's 959 = 863 + widen6 96
   predates animdata-w1 and keeps both overlaps; canonical 958 = 981 −
   22 − 1 over all 17 families with refreshed verdict sets. The drift
   arithmetic is a permanent suite test, not prose.
4. **Verdict generation made explicit**: each family contributes its
   NEWEST full rerun — flag-policy reruns (gameexe corpus + widen1-3),
   deadflag-verify-all verified reruns (widen5/6, storm-widen1/2,
   d2game-w1/widen2 → the 22 VD), fist-recognizer rerun (float;
   `0x69d0be` passes). Under these the frozen 9-10 DIVERGED reduce to
   the ONE classified row; old widen1/2 lift-traps pass under the fp80
   wrapper (UNSUPPORTED column 0).
5. **Tool provenance recorded**: scale.py `3096995e…`, run.py
   `20180a04…`, compare.py `bc4146d6…`, pcodelift.py `fc227259…` — the
   frozen wave-44 state every family rerun ran under; suite asserts the
   prefixes against the live files.
6. **Rerun stable x2**: two full suite runs produce byte-identical
   artifacts (`canonical_table.md`, `canonical_report.json`,
   `scale_report_all_families.md` under
   `build/glm2-canonical-corpus-report/`, sha256-checked across runs).

Gates: `python3 tests/glm_wave2/canonical_corpus_report_test.py` — 15
tests OK; `make poc test runtime` exit 0; `python3 tools/repo_guard.py
tree` clean. SKIP-not-fail if build/ evidence is pruned (provenance in
the family docs).
