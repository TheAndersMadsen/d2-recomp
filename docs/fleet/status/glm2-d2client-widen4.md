# status — glm2-d2client-widen4 (wave-44 scale-D2Client)

Lane: extend the D2Client.dll difftest corpus per d2client-widen3's
NEXT — BOTH named successor strata in one frozen selection (the float
strata via the d2common-w2 fp80-standalone recipe + deep-band round 2),
same recipe + gates otherwise.

## State: LANDED (complete, gates green)

- 135 NEW rows (`d2client-widen4`): 17 leaf + 7 leaf-float + 88
  non-leaf + 23 non-leaf-float, no computed jump, 41 deep-band bodies
  (201-400 insns), chained --exclude over ALL landed D2Client rows —
  64 w1 + 64 widen2 + 112 widen3 + 6 canonical gated = 246 excluded
  (zero overlap; >= 24 required, 135 delivered).
- The FLOAT strata — the only untried clean D2Client strata — verifies
  **30/30** (7/7 leaf-float + 23/23 non-leaf-float) with ZERO --stub
  pins: the default seeded stubbing carried every float body. Lifted
  via a private wrapper (byte-identical to the proven d2common-w2
  artifact): float-op fns fp80-standalone, everything else binary64.
- Result (d2l4-run, seeds 0-3, --seed-base 0, --prefix 20001):
  **126 VERIFIED-IDENTICAL (93.3%) / 8 UNTRIAGED-LIVENESS (named) /
  1 RECORD-ARTIFACT (named) / 0 DIVERGED / 0 UNSUPPORTED-OPS**;
  mean pass coverage 50.8% (19 rows at 100%); 110/135 run a seed to
  its sentinel; op coverage **51/51 inside VERIFIED rows** — all 12
  float-class ops verified (FLOAT_MULT/INT2FLOAT/FLOAT_NAN/
  FLOAT2FLOAT/...), completing widen3's 39-op integer set.
- Rerun stability x2: d2l4-run2 == run on all 135 verdicts AND
  per-seed outcomes (suite-asserted).
- All nine non-pass rows classified, zero unexplained: 8 UL are the
  standard §11 dead-flag elision; the RA `0x6fae72e0` (s2) has the
  exact 5-flag UNSAT witness pinned; `0x6fadc0a0` UPGRADES UL ->
  proven RA at doubled budget (x8 @40001: s0+s5, record after
  `0x6fadc0b5` sub UNSAT — OF image 0 vs record 1), mechanically
  confirming widen3 PROPOSALS 3; landed-policy x8 probe: all 64 seeds
  {pass, UL, inconclusive}, zero fail at any seed/prefix.
- Delta vs the canonical corpus (CANONICAL_TOTALS, refresh-37):
  6099 -> **6234 unique rows** (V 5813 -> 5939, UL 174 -> 182,
  RA 31 -> 32; VD 70 / OR 8 / D 0 / INC 3 / UO 0 unchanged);
  suite-asserted arithmetic. D2Client: 246 -> 381 rows, verified
  238 -> 364 = 18.47% of the 1,971-body census (from 12.08%).
- Reuse honored: w1 census read-only; the persistent Ghidra project
  `d2client114b-w2` reused for the filtered export (8 s wall — no
  re-analysis); no shared tool touched.

## Gates

- `python3 tests/glm_wave2/d2client_widen4_test.py` — 18 tests OK
- `make poc` — exit 0; `make test` — exit 0; `make runtime` — exit 0
  (no C touched by this lane; logs:
  build/glm2-d2client-widen4/gate_*.log)
- `python3 tools/repo_guard.py tree` — clean (0 violations)

## NEXT

1. `d2client-widen5`: deep-band round 3 (~1.35k clean non-leaf bodies
   remain at 400 insns) and/or widen the leaf band (234 qualifying
   leaves remain); the float strata is EXHAUSTED (7 + 23 = all clean
   float bodies, 30/30 verified this round).
2. Canonical roll-up: fold `d2client-widen4` into the canonical
   FAMILIES table (root owns it; 6234 is the citable combined number
   meanwhile; D2Client row: 381 rows / 364 verified / 18.47%).
3. FLAG_POLICY owners: widen3's proposal is now witnessed TWICE
   (widen3 `0x6fb09500`, widen4 `0x6fadc0a0` s0+s5): a deeper prefix
   window upgrades a §11 UL to a proven RA without any pc/register/
   write/call difference. The "probe the UL rows at doubled budget
   once" rule would make the upgrade mechanical — this lane ran it as
   a probe and changed no comparator.
