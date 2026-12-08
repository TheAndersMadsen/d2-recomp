# status — glm2-d2client-widen5 (wave-44 scale-D2Client)

Lane: extend the D2Client.dll difftest corpus per d2client-widen4's
NEXT — BOTH named successor strata in one frozen selection, each
DRAINED to its pool (the wider leaf band + deep-band round 3), same
recipe + gates otherwise.

## State: LANDED (complete, gates green)

- 253 NEW rows (`d2client-widen5`): 217 leaf (the wider band DRAINED —
  every remaining qualifying census leaf <= 400 insns) + 36 deep-band
  round 3 (every remaining no-float no-computed-jump non-leaf body in
  the 201-400 band), chained --exclude over ALL landed D2Client rows —
  64 w1 + 64 widen2 + 112 widen3 + 135 widen4 + 6 canonical gated =
  381 excluded (zero overlap; >= 24 required, 10.5x delivered).
  1,280 shallow non-leaf bodies (0-200 insns) remain for a future
  round; the FLOAT strata is EXHAUSTED (widen4).
- Result (d2l5-run, --funcs all, seeds 0-3, --seed-base 0, --prefix
  20001): **246 VERIFIED-IDENTICAL (97.2%) / 5 UNTRIAGED-LIVENESS
  (named) / 1 RECORD-ARTIFACT (named) / 1 INCONCLUSIVE (named,
  HL-003) / 0 DIVERGED / 0 UNSUPPORTED-OPS**; leaf 215/217, deep band
  31/36; mean pass coverage 79.3% (155 rows at 100%); 223/246 passing
  rows run a seed to its sentinel; op coverage **39/39 distinct ops
  inside VERIFIED rows** — the complete integer set (widen3's set
  exactly; ZERO float-class ops, has_float 0/253: p-code-confirmation
  that the float strata exhaustion is total).
- Rerun stability x2: d2l5-run2 == run on all 253 verdicts AND
  per-seed outcomes (suite-asserted).
- All seven non-pass rows classified, zero unexplained: two PROVEN
  RECORD-ARTIFACT seeds with exact UNSAT witnesses (FLAG_POLICY.md) —
  `0x6fad5540` s3 (record after the entry `sub`: ZF requires 0,
  claims 1; stable x8 @20001) and `0x6fb56920` s2 (record after
  `0x6fb56986` xor: PF requires 1 claims 0, ZF requires 1 claims 0;
  stable x8 at BOTH prefixes; its row verdict is UL — verdict follows
  the first non-pass seed). The five UL rows are the standard §11
  dead-flag elision (two seeds prefix-boundary inconclusives).
  `0x6fb21640` (1-insn leaf: one flag-setting `sub esp,0x808`) is INC
  at every seed/budget/policy — HL-003: the ORACLE dies (fault-esp)
  before a usable reference; no lift-side disagreement witnessed.
- Probe finding (doubled budget, x8 @40001): **one fail** —
  `0x6fb86df0` s3, "prefix divergence: after `0x6fb86e4b`: PF:
  expected 0 got 1; SF: expected 0 got 1" — producer is a MEMORY-form
  `sub ecx,[esp+0x2c]`, an UNCOVERED class in FLAG_POLICY.md ("the
  policy is inert, never wrong"): the guard keeps the plain fail. At
  the landed policy the same seed is §11 UL — the stale-image window
  that re-converged within 20001 insns stops re-converging by 40001.
  Landed-policy x8 probe: all 56 seeds across the 7 rows in {pass,
  UL, RA, inconclusive} — ZERO fail at any seed at the landed policy.
- Delta vs the canonical corpus (CANONICAL_TOTALS, refresh-39):
  6294 -> **6547 unique rows** (V 5997 -> 6243, UL 184 -> 189,
  RA 32 -> 33, INC 3 -> 4; VD 70 / OR 8 / D 0 / UO 0 unchanged);
  suite-asserted arithmetic. D2Client: 381 -> 634 rows, verified
  364 -> 610 = **30.95%** of the 1,971-body census (from 18.47%).
- Reuse honored: w1 census read-only; all four predecessor
  all_entries.txt files + the gated report consumed read-only via
  scale.select_candidates + the deterministic deep set; the persistent
  Ghidra project `d2client114b-w2` reused for the filtered export
  (5 s wall — no re-analysis); no shared tool touched.

## Gates

- `python3 tests/glm_wave2/d2client_widen5_test.py` — 18 tests OK
- `make poc` — exit 0; `make test` — exit 0; `make runtime` — exit 0
  (no C touched by this lane; logs:
  build/glm2-d2client-widen5/gate_*.log)
- `python3 tools/repo_guard.py tree` — clean (0 violations)

## NEXT

1. `d2client-widen6`: the remaining shallow non-leaf stratum (1,280
   bodies at 0-200 insns, the same no-float no-computed-jump rule) is
   the only clean D2Client stratum left; leaf + deep bands are
   DRAINED. A `--nonleaf` selection with a LOWER max-insns bound
   (e.g. 200) drains it in one or two rounds.
2. FLAG_POLICY owners: the doubled-budget probe surfaced the first
   memory-form case — `0x6fb86df0` s3 fails @40001 (PF/SF after a
   `sub ecx,[esp+0x2c]`) where the landed policy is §11 UL. The
   record-artifact rule covers `sub reg,imm|reg` only; a memory-form
   operand image is cross-checkable from the write log. Extending the
   covered classes to memory forms would let this probe fail classify
   (RA or stay fail) mechanically.
3. Canonical roll-up: fold `d2client-widen5` into the canonical
   FAMILIES table (root owns it; 6547 is the citable combined number
   meanwhile; D2Client row: 634 rows / 610 verified / 30.95%).
