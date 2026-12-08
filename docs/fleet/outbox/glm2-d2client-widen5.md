# outbox — glm2-d2client-widen5 (wave 44, scale-D2Client)

FILES:
- tests/glm_wave2/d2client_widen5_test.py (owned, new; 18 fast tests:
  the widen5 selection recipe on synthetic census fixtures — the
  leaf-drain via scale.select_candidates with the count over the pool,
  the deterministic remaining deep-band set (201-400), the 400-insn
  bound, computed-jump/thunk exclusion, the EXHAUSTED float strata
  never coming back, pairwise disjointness, chained-exclude
  disjointness from a landed set, determinism — real export-directory
  facts on this lane's reflink sandbox (sha256 == priv, base
  0x6fad0000, ordinals 10001-10004 all code-bearing, "QueryInterface"),
  1.14d provenance (MANIFEST negative + live patch.lst rescan, zero
  d2client targets), the lifter wrapper (regenerated from the tracked
  gameexe-float template, byte-identical to the proven d2common-w2
  artifact; per-function fp80 mode picker exercised), corpus artifacts
  SKIP-not-fail: selection shapes (217+36=253) + disjointness from ALL
  landed D2Client rows (375 w1/widen2/widen3/widen4 entries + 6 gated,
  gated read from the canonical report), prepared jsonl == selection,
  verdict table 246/5/1/1 at `--prefix 20001` (`--seed-base 0`,
  `--funcs all` pinned), zero-DIVERGED invariant + all seven non-pass
  rows classified with frozen per-seed pins, both RA witnesses with
  exact UNSAT flag text + artifact-log identity, float exhaustion
  (zero float-class ops, the exact 39-op integer set, all covered
  inside VERIFIED rows), probe evidence (landed-policy x8 zero-fail
  with both RA witnesses persisting; doubled-budget x8 @40001 with the
  frozen memory-form-sub fail line + triage suspects), rerun stability
  x2 (verdicts AND per-seed outcomes), delta arithmetic
  6294+253=6547 with the canonical partition sum-checked)
- docs/fleet/D2CLIENT_WIDEN5.md (owned, new; 70 lines)
- docs/fleet/status/glm2-d2client-widen5.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2client-widen5/: sandbox reflink
  D2Client.dll (sha256 `f9cb265e6bda…` == priv, cp --reflink=always),
  select_widen5.py + d2l5_leaf.txt/d2l5_deep.txt/gated_entries.txt +
  all_entries.txt + selection.json (frozen pre-run), d2l5_pcode.json
  (filtered export from the REUSED persistent project d2client114b-w2
  — 5 s wall, no re-analysis), prepared d2client/ (scale.py prepare;
  meta imports recomputed from the PE), pcodelift_fp80.py (private
  lifter wrapper, byte-identical to the proven d2common-w2 artifact),
  d2l5-run/ + d2l5-run2/ (the two runs), probe-nonpass/ +
  probe-seeds8/ + probe-seeds8-pfx20001/ + probe-6fb86df0-triage/
  (the probes), d2l5_tables.md, provenance.json, run logs + probe
  logs + export log + gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane; w1 + widen2 + widen3 +
  widen4 lane dirs read-only (census, all_entries, gated report
  reused frozen)

VERIFY:
- python3 tests/glm_wave2/d2client_widen5_test.py
  -> Ran 18 tests in ~0.3s — OK
- corpus (d2l5-run, 253 funcs, --funcs all, seeds 0-3, jobs 3, cache
  off, prefix 20001, --lifter pcodelift_fp80.py): TOTAL 246 0 1 5 0 0
  0 0 1 0 0 0
  -> VERIFIED-IDENTICAL 246 (97.2%) / UNTRIAGED-LIVENESS 5 (named) /
  RECORD-ARTIFACT 1 (named) / INCONCLUSIVE 1 (named, HL-003) /
  DIVERGED 0 / UNSUPPORTED-OPS 0; leaf 215/217, deep 201-400 band
  31/36; mean pass coverage 79.3% (155 rows at 100%); 223/246 passing
  rows run a seed to its sentinel; run.py wall 11.2 s (exits non-zero
  by design while a non-pass verdict exists, both runs alike)
- rerun stability x2: d2l5-run2 (fresh workdir) == run on all 253
  verdicts AND per-seed outcomes (python-verified True; suite-pinned)
- the seven non-pass rows, named + classified (zero unexplained):
  RA `0x6fad5540` s3 — lifted flag record after `0x6fad5540` (sub,
  the entry insn) UNSAT for its own operand images: ZF requires 0,
  claims 1 (FLAG_POLICY.md), s0/s1/s2 pass, stable x8 @20001;
  RA-seed `0x6fb56920` s2 — record after `0x6fb56986` (xor) UNSAT:
  PF requires 1 claims 0, ZF requires 1 claims 0, stable x8 at BOTH
  prefixes (row verdict UL: s1/s3 §11, s0 pass; verdict follows the
  first non-pass seed); UL `0x6fb22280` s1/s2/s3 (§11; s0
  inconclusive: unequal write/call log lengths at the 20001-prefix
  boundary); UL `0x6fb86df0` s3 (§11 at the landed policy); UL
  `0x6fb65f80` s2 (§11; s1 log-lengths inconclusive, s0/s3 pass);
  UL `0x6fb9af30` (17-insn leaf) s0/s2/s3 (§11; s1 pass); INC
  `0x6fb21640` (1-insn leaf: one flag-setting `sub esp,0x808`) at
  every seed/budget/policy — HL-003: the ORACLE dies (fault-esp @
  `0x6fb21646`) before a usable reference
- probe evidence: doubled-budget x8 @40001 surfaces ONE fail —
  `0x6fb86df0` s3, "prefix divergence: after `0x6fb86e4b`: PF:
  expected 0 got 1; SF: expected 0 got 1" — producer a MEMORY-form
  `sub ecx,[esp+0x2c]` (triage suspects INT_AND/INT_EQUAL POPCOUNT
  parity chain + INT_SLESS), an UNCOVERED class in FLAG_POLICY.md
  ("the policy is inert, never wrong"): the guard keeps the plain
  fail; 7/8 seeds pass; the `0x6fb56920` s2 RA witness PERSISTS;
  `0x6fad5540` s3 degrades RA->UL at 40001 (budget-bound window);
  landed-policy x8 @20001: all 56 seeds {pass, UL, RA, inconclusive}
  — zero fail at any seed at the landed policy
- op coverage 39/39 distinct ops inside VERIFIED rows — the complete
  integer set (widen3's 39-op set exactly; INT_DIV/INT_REM/INT_SREM/
  INT_SDIV present; ZERO float-class ops; has_float 0/253 — the
  p-code-confirmed completion of the D2Client float story)
- delta vs the canonical corpus (CANONICAL_TOTALS, refresh-39
  generation): 6294 unique rows (V 5997 / VD 70 / OR 8 / UL 184 /
  RA 32 / D 0 / INC 3 / UO 0) +253 here (V 246, UL 5, RA 1, INC 1)
  -> **6547 unique rows** (V 6243 / UL 189 / RA 33 / INC 4; every
  other column unchanged). D2Client: 381 -> 634 rows, verified
  364 -> 610 = 30.95% of the 1,971-body census (from 18.47%). Zero
  overlap possible: this lane excludes all 381 landed D2Client
  entries.
- selection reuse honored: frozen w1 census + all four predecessor
  all_entries.txt files + the gated report consumed read-only;
  persistent Ghidra project d2client114b-w2 reused (export 5 s wall);
  frozen selection written pre-run (selection.json, 217 leaf + 36
  deep, pools 217 leaves / 0 float / 381 excluded / 78 bands; 1,280
  shallow non-leaf bodies 0-200 insns remain)
- make poc -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched by this lane; logs: build/glm2-d2client-widen5/
  gate_*.log)
- python3 tools/repo_guard.py tree -> clean (0 violations)

STATUS: done for the lane's own scope. Everything this lane owns is
green: 253 new rows (>= 24 required, 10.5x), BOTH named successor
strata DRAINED (the wider leaf band 217/217 taken; deep-band round 3
36/36 taken), rerun stable x2, zero unexplained DIVERGED (zero fail
rows at the landed policy at any seed or prefix; the one doubled-
budget probe fail is classified to its exact producer + policy
guard), every non-pass row named + classified, delta table arithmetic
suite-pinned.

PROPOSALS:
1. FLAG_POLICY owners: the first MEMORY-FORM case is now witnessed —
   `0x6fb86df0` s3 fails at the doubled budget (PF/SF after a
   `sub ecx,[esp+0x2c]`) where the landed policy is §11 UL. The
   record-artifact rule covers `sub reg,imm|reg` only; a memory-form
   operand image is cross-checkable from the write log. Extending the
   covered producer classes to memory forms would let such probe
   fails classify mechanically (RA or stay fail) instead of relying
   on the uncovered-class guard. No comparator change made by this
   lane.
2. run.py UX: `--only-failed` re-tests only fail/flags/lift-trap/...
   by default; the widen lanes always need
   `--verdicts record-artifact,untriaged-liveness,inconclusive` for
   the non-pass probes. A `--verdicts non-pass` alias would remove
   the footgun (this lane hit it once; probe-nonpass initially
   selected zero functions).
3. canonical owner: fold `d2client-widen5` into FAMILIES
   (build/glm2-d2client-widen5/d2l5-run/report.json, 253 rows) —
   6547 is the citable combined number meanwhile; D2Client row moves
   to 634 rows / 610 verified / 30.95%.

NEXT: d2client-widen6 — the remaining shallow non-leaf stratum
(1,280 bodies at 0-200 insns, same no-float no-computed-jump rule) is
the only clean D2Client stratum left; leaf + deep bands are DRAINED.
The persistent d2client114b-w2 project keeps exports at ~5 s.
Alternatively fold this family into the queued canonical refresh.
