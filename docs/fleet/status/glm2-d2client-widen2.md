# status — glm2-d2client-widen2 (wave-44 bench #62b)

Lane: extend the D2Client.dll difftest corpus per d2client-difftest's
NEXT — the wide non-leaf census band, same recipe + gates.

## State: LANDED (complete, gates green)

- 64 NEW rows (`d2client-widen2`): 12 leaf + 52 non-leaf, all <= 200
  insns, no float / computed jump, chained --exclude over the 64 w1
  entries (zero overlap; >= 48 required, 64 delivered).
- Result (d2l2-run1, seeds 0-3, --prefix 20001): **59 VERIFIED-IDENTICAL
  (92.2%) / 5 UNTRIAGED-LIVENESS (named) / 0 RECORD-ARTIFACT /
  0 DIVERGED / 0 UNSUPPORTED-OPS**; leaf 12/12, nonleaf 47/52; mean pass
  coverage 51.6%; 52/64 rows run a seed to its sentinel.
- Rerun stability x2: d2l2-run2 + d2l2-run3 == run1 on all 64 verdicts
  AND per-seed outcomes (suite-asserted).
- All five non-pass rows classified and named in
  docs/fleet/D2CLIENT_WIDEN2.md: four standard budget-edge elided
  dead-flag prefixes (LIFTER.md §11) + `0x6fb83e70` whose run1 s1/s2
  are the documented HL-003 log-length boundary class (d2game-widen2
  `0x6fc680b0` flavor; d2win fault-esp sibling) — named, not
  re-litigated; resolves to pure UL at doubled budget (8/8 seeds).
- Probe honesty: the doubled-budget probe surfaced one fail
  (`0x6fadc940` s5, PF @ `0x6fadc956`); boundary probes 40000/40002
  prove a prefix-PLACEMENT artifact (astra `0x4b7180` pattern — the
  fail exists only at exactly 40001, flips move to s3-fail/s1-RA at
  40002, and ALL 8 seeds are {pass, UL} under the landed 20001 policy).
  run1's zero-DIVERGED stands; nothing unexplained.
- Delta vs the combined corpus: canonical 2349 (21 families) +
  d2win-widen2 NEW 157 + d2cmp-w1 67 = 2573 before; + 64 here = **2637
  unique rows** (suite-asserted arithmetic).
- Reuse honored: w1 census read-only; no shared tool touched
  (scale/run/compare/pcodelift/export_pcode all read-only; the frozen
  wave-44 tool state recorded in provenance.json). The wiped /tmp
  Ghidra project forced one 88 s re-analysis into `d2client114b-w2`.

## Gates

- `python3 tests/glm_wave2/d2client_widen2_test.py` — 15 tests OK
- `make poc test runtime` — exit 0 (no C touched)
- `python3 tools/repo_guard.py tree` — clean
- `python3 tools/recomp/difftest/test_difftest.py` — 23 tests OK
  (harness regression, untouched)

## NEXT

1. `d2client-widen3`: the remaining census surface — 238 qualifying
   leaves <= 200 (270 pool - 12 taken - w1's small/medium overlap) and
   the non-leaf pool's 400-insn band (scale.py --max-insns 400), or
   the float strata via --float-count/--nonleaf-float (7 float-hinted
   leaves + non-leaf-float pool; d2common-w2 recipe, ~10 s/row emu wall).
2. Canonical roll-up: canonical-refresh-2 (already queued by root as
   this lane's sibling launch) folds d2cmp/d2win-widen2/this lane;
   2637 is the citable combined number meanwhile.
3. Lifter owners (pcodelift.py): `0x6fadc940`'s first-cmp PF-bit site
   (`0x6fadc956`, `INT_EQUAL(INT_AND(x,1),0)`) is a clean WITNESS for
   boundary-placement probing — the fail class flips with the prefix
   boundary while every stable boundary classifies it UL/RA. Pair it
   with astra's `0x4b7180` when hardening the prefix judge.
