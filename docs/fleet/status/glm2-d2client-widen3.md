# status — glm2-d2client-widen3 (wave-44 scale-D2Client)

Lane: extend the D2Client.dll difftest corpus per d2client-widen2's
NEXT — the largest clean slice of the remainder by the strata rules,
deeper non-leaf band, same recipe + gates.

## State: LANDED (complete, gates green)

- 112 NEW rows (`d2client-widen3`): 24 leaf + 88 non-leaf, no float /
  computed jump, 56 bodies in the NEW 201-400 insn depth band
  (`--max-insns 400`; leaves stay <= 200 by census rule), chained
  --exclude over ALL landed D2Client rows — 64 w1 + 64 widen2 +
  6 canonical gated = 134 excluded (zero overlap; >= 24 required,
  112 delivered).
- Result (d2l3-run, seeds 0-3, --seed-base 0, --prefix 20001):
  **111 VERIFIED-IDENTICAL (99.1%) / 1 UNTRIAGED-LIVENESS (named) /
  0 RECORD-ARTIFACT / 0 DIVERGED / 0 UNSUPPORTED-OPS**; leaf 24/24,
  nonleaf 87/88, deep band 55/56; mean pass coverage 47.1% (12 rows at
  100%); 91/112 rows run a seed to its sentinel.
- Rerun stability x2: d2l3-run2 == run on all 112 verdicts AND
  per-seed outcomes (suite-asserted).
- The one non-pass row (`0x6fb09500`, 216 insns — a deep-band body) is
  classified with probe evidence: run1 s0 = §11 dead-flag elision UL;
  the doubled-budget probe (@40001 x8) upgrades s0 to a PROVEN
  RECORD-ARTIFACT (record after `0x6fb09531` UNSAT for its own operand
  images — PF: image requires 0, record claims 1; FLAG_POLICY.md);
  the landed-policy x8 probe (@20001) keeps ALL 8 seeds in
  {pass, UL}. Zero fail anywhere; nothing unexplained.
- Op coverage **39/39 inside VERIFIED rows** — widen2's INT_DIV/
  INT_REM gap closed by this slice's CRT helpers (`__aullrem`
  `0x6fb9f7c0` et al. verify outright).
- Delta vs the canonical corpus (CANONICAL_TOTALS, refresh-26):
  5924 -> **6036 unique rows** (V 5643 -> 5754, UL 169 -> 170, VD 70 /
  OR 8 / RA 31 / D 0 / INC 3 unchanged); suite-asserted arithmetic.
  D2Client: 134 -> 246 rows, verified 127 -> 238 = 12.08% of the
  1,971-body census (from 6.44%).
- Reuse honored: w1 census read-only; the persistent Ghidra project
  `d2client114b-w2` reused for the filtered export (10 s wall — no
  re-analysis); widen2's prepared meta reused; no shared tool touched.

## Gates

- `python3 tests/glm_wave2/d2client_widen3_test.py` — 15 tests OK
- `make poc` — exit 0; `make test` — exit 0; `make runtime` —
  exit 0 (mid-lane it went red from the concurrent rsrc lane's
  in-flight kernel32_rsrc_adapters work — their binary segfaulted
  7/8 standalone runs at 14:26 — and they landed a fix before this
  report: 5805 checks pass; zero C touched by this lane; logs:
  build/glm2-d2client-widen3/gate_*.log)
- `python3 tools/repo_guard.py tree` — clean (0 violations)

## NEXT

1. `d2client-widen4`: the float strata via `--float-count 7` /
   `--nonleaf-float 16..23` (d2common-w2 recipe, `--stub` pins on
   callees) — the only untried clean D2Client strata; or the 400-insn
   band round 2 (1,436 clean non-leaf bodies remain at 400).
2. Canonical roll-up: fold `d2client-widen3` into the canonical
   FAMILIES table (root owns it; 6036 is the citable combined number
   meanwhile; D2Client row: 246 rows / 238 verified / 12.08%).
3. FLAG_POLICY owners: `0x6fb09500` is a clean witness that a deeper
   prefix window upgrades a §11 UL to a proven RA (record UNSAT for
   its own images) without any pc/register/write/call difference —
   a "probe the UL rows at doubled budget once" rule would make the
   upgrade mechanical. No comparator change made by this lane.
