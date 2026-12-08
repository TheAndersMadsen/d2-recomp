# outbox — glm2-d2client-widen6 (wave 44, scale-D2Client)

FILES:
- tests/glm_wave2/d2client_widen6_test.py (owned, new; 18 fast tests:
  the widen6 selection recipe on synthetic census fixtures — the
  shallow non-leaf drain via scale.select_candidates with the NONLEAF
  count over the pool, the 200-insn bound, computed-jump/thunk/float
  exclusion, chained-exclude disjointness from a landed set,
  determinism — real export-directory facts on this lane's reflink
  sandbox (sha256 == priv, base 0x6fad0000, ordinals 10001-10004 all
  code-bearing, "QueryInterface"), 1.14d provenance (MANIFEST negative
  + live patch.lst rescan, zero d2client targets), the lifter wrapper
  (regenerated from the tracked gameexe-float template, byte-identical
  to the proven d2common-w2 artifact; per-function fp80 mode picker
  exercised), corpus artifacts SKIP-not-fail: selection shapes
  (1,280 = the one shallow stratum) + disjointness from ALL landed
  D2Client rows (628 w1/widen2/widen3/widen4/widen5 entries + 6 gated,
  gated read from the canonical report), prepared jsonl == selection,
  verdict table 1249/28/2/1 at `--prefix 20001` (`--seed-base 0`,
  `--funcs all` pinned), the ONE DIVERGED row explained (a dec, an
  UNCOVERED FLAG_POLICY producer — exact divergence line + exact seed,
  other seeds pass) + all 31 non-pass rows classified with frozen
  per-seed pins, the five RA witnesses with exact UNSAT flag text +
  artifact-log identity, float exhaustion (zero float-class ops, the
  exact 40-op set = widen3's 39 + CALLOTHER, all covered inside
  VERIFIED rows; the CALLOTHER carriers and the unresolved-BRANCHIND
  body pinned VERIFIED), probe evidence (landed-policy x8 with the dec
  fail stable + the covered-sub s4 fail named; doubled-budget x8
  @40001 with the neg + memory-form-cmp uncovered fails frozen and the
  dec seed re-converged), rerun stability x2 (verdicts AND per-seed
  outcomes), delta arithmetic 6547+1280=7827 with the canonical
  partition sum-checked)
- docs/fleet/D2CLIENT_WIDEN6.md (owned, new; 70 lines)
- docs/fleet/status/glm2-d2client-widen6.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2client-widen6/: sandbox reflink
  D2Client.dll (sha256 `f9cb265e6bda…` == priv, cp --reflink=always),
  select_widen6.py + d2l6_shallow.txt/gated_entries.txt +
  all_entries.txt + selection.json (frozen pre-run), d2l6_pcode.json
  (filtered export from the REUSED persistent project d2client114b-w2
  — copied to /srv/dev/tmp-opencode/ghidra-keep/ because /tmp was 100%
  FULL; 17 s wall, no re-analysis), prepared d2client/ (scale.py
  prepare; meta byte-identical to widen5's), pcodelift_fp80.py
  (private lifter wrapper, byte-identical to the proven d2common-w2
  artifact), d2l6-run/ + d2l6-run2/ (the two runs), probe-seeds8/ +
  probe-seeds8-pfx20001/ (the probes), d2l6_tables.md,
  provenance.json, run logs + probe logs + export log + gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py/run_headless.sh all read-only this lane; w1 +
  widen2 + widen3 + widen4 + widen5 lane dirs read-only (census,
  all_entries, gated report reused frozen); the Ghidra project COPY is
  lane-private scratch, the /tmp original left untouched

VERIFY:
- python3 tests/glm_wave2/d2client_widen6_test.py
  -> Ran 18 tests in ~1.8s — OK
- corpus (d2l6-run, 1,280 funcs, --funcs all, seeds 0-3, jobs 3, prefix
  20001, --lifter pcodelift_fp80.py): TOTAL 1249 0 2 28 1 0 0 0 0 0 0 0
  -> VERIFIED-IDENTICAL 1249 (97.6%) / UNTRIAGED-LIVENESS 28 (named) /
  RECORD-ARTIFACT 2 (named) / DIVERGED 1 (named, classified) /
  UNSUPPORTED-OPS 0; mean pass coverage 69.7% (418 rows at 100%);
  1,152/1,280 rows run a seed to its sentinel; run.py wall 55.0 s
  (exits non-zero by design while a non-pass verdict exists)
- rerun stability x2: d2l6-run2 (fresh workdir) == run on all 1,280
  verdicts AND per-seed outcomes (python-verified True; suite-pinned)
- the 31 non-pass rows, named + classified (zero unexplained): 28 UL
  (the standard §11 dead-flag elision; several seeds prefix-boundary
  inconclusive — unequal write/call log lengths); RA `0x6fb280d0`
  s0/s1/s2 (test @ `0x6fb280f1` / `0x6fb280e9`, PF [+SF s2]; s3 pass);
  RA `0x6faeb0c0` s1 (xor @ `0x6faeb130`, ZF; s0/s3 log-lengths
  inconclusive); RA-seed `0x6fb84940` s1 (xor @ `0x6fb84997`, CF+ZF;
  row verdict UL — s3 §11 outranks the s1 RA);
  DIVERGED `0x6fb9d08d` s2 — "prefix divergence: after `0x6fb9d094`:
  PF: expected 0 got 1; OF: expected 0 got 1" — producer `dec ebx`
  (INT_SUB reg,1 + INT_SBORROW->OF), an UNCOVERED class in
  FLAG_POLICY.md ("the policy is inert, never wrong"): the guard keeps
  the plain fail; s0/s1/s3 pass
- probe evidence: landed-policy x8 @20001 — the dec fail STABLE (the
  exact run line); `0x6fb280d0` s4 (beyond the landed 4 seeds) fails
  once on the COVERED `sub eax,esi` @ `0x6fb28101` (lifted record SAT
  -> not an artifact; @40001 that seed is §11 UL); 8 RA seeds across
  the 3 bodies (the run's five + xor @ `0x6faeb0f3` s5, test re-hits
  s6/s7); 4 prefix-boundary inconclusives; 1 pass-prefix
  (`0x6fb996a9` s7). Doubled-budget x8 @40001 — the dec seed
  RE-CONVERGES (§11 UL); TWO UNCOVERED-producer fails surface:
  `0x6fb9aea8` s2 "prefix divergence: after `0x6fb9aec1`: SF: expected
  1 got 0" after `neg ebx` (INT_2COMP), `0x6fb99f76` s2 "prefix
  divergence: after `0x6fb99f7c`: CF: expected 0 got 1" after the
  MEMORY-form `cmp [ebp+0xc],0` — both bodies §11 UL at the landed
  policy; zero other fails anywhere
- op coverage 40/40 distinct ops inside VERIFIED rows — widen3's
  complete 39-op integer set + CALLOTHER (`swi` x1 in `0x6fad1220`,
  `LOCK` x12 in `0x6fb9a2f0`/`0x6fba3c40`; all three carriers
  VERIFIED; `0x6fad1220` carries the slice's only static-trap NOTE,
  INT3-swi, and still verifies x2); ZERO float-class ops; has_float
  0/1280; the 2-unresolved-jumptable body `0x6fba2b2f` VERIFIES
  outright (d2r_dispatch resolves; refresh-18 re-witnessed)
- delta vs the canonical corpus (post-widen5 refresh-40 generation):
  6547 unique rows (V 6243 / VD 70 / OR 8 / UL 189 / RA 33 / D 0 /
  INC 4 / UO 0) +1280 here (V 1249, UL 28, RA 2, D 1) -> **7827 unique
  rows** (V 7492 / UL 217 / RA 35 / D 1; every other column
  unchanged). D2Client: 634 -> 1,914 rows landed (97.1% of the
  1,971-body census), verified 610 -> 1,859 = 94.32% (from 30.95%).
  Zero overlap possible: this lane excludes all 634 landed D2Client
  entries.
- selection reuse honored: frozen w1 census + all five predecessor
  all_entries.txt files + the gated report consumed read-only;
  persistent Ghidra project d2client114b-w2 reused via a lane-private
  /srv/dev copy (17 s export wall — /tmp was full); frozen selection
  written pre-run (selection.json, 1,280 shallow non-leaves, pools
  1280 drained / 0 float / 634 excluded / 556 bands; 57 D2Client
  bodies remain — all >400 insns or float)
- make poc -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched by this lane; logs: build/glm2-d2client-widen6/
  gate_*.log)
- python3 tools/repo_guard.py tree -> clean (0 violations)

STATUS: done for the lane's own scope. Everything this lane owns is
green: 1,280 new rows (>= 24 required, 53x), the shallow non-leaf
stratum DRAINED (1,280/1,280 taken; the last clean D2Client stratum —
the 0-400 census is now closed), rerun stable x2, zero UNEXPLAINED
DIVERGED (the single fail classified to its exact producer + the
policy guard; named at both budgets), every non-pass row named +
classified, delta table arithmetic suite-pinned.

PROPOSALS:
1. FLAG_POLICY owners (third witnessing): uncovered producer classes
   keep yielding plain fails that behave like stale-image artifacts —
   `dec` (`0x6fb9d08d` s2, stable x8 @20001, re-converges §11 by
   40001), `neg` (@ `0x6fb9aec1`) and a MEMORY-form `cmp` (@
   `0x6fb99f7c`) at the doubled budget. `dec`/`inc`/`neg` are
   p-code-shaped like covered classes (result-derived flags from
   INT_SUB reg,1 / INT_2COMP); memory forms are cross-checkable from
   the write log (widen5's standing proposal). Extending the covered
   set would classify these mechanically. No comparator change made by
   this lane.
2. Fleet infra: /tmp (32G tmpfs) filled to 100% by other lanes' active
   logs mid-wave (the export initially could not lock or open ANY
   Ghidra project). This lane worked around it by copying the
   persistent project + redirecting java.io.tmpdir to /srv/dev (all
   lane-private). A fleet-coordinator note or a rotator for
   /tmp/opencode/*.log (the 23G fiotrace log alone) would prevent the
   next lane from tripping over it. No other lane's files touched.
3. canonical owner: fold `d2client-widen6` into FAMILIES
   (build/glm2-d2client-widen6/d2l6-run/report.json, 1,280 rows) —
   7827 is the citable combined number meanwhile; the D2Client row
   moves to 1,914 rows / 1,859 verified / 94.32%.

NEXT: the 0-400 strata are CLOSED — 57 D2Client bodies remain (55
non-float non-computed-jump non-leaves 401-2,544 insns + 2
float-hinted 665-750). A `d2client-widen7` at a deeper bound (the
deep-band recipe, budget scales with body size) + the 2 float rows
would close the whole census; otherwise fold this family into the
queued canonical refresh.
