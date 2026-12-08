# outbox — glm2-d2client-widen3 (wave 44, scale-D2Client)

FILES:
- tests/glm_wave2/d2client_widen3_test.py (owned, new; 15 fast tests:
  widen3 selection recipe on synthetic census fixtures via
  scale.select_candidates (24 leaf + 88 nonleaf shapes, the 400-insn
  deep-band bound + leaf <= 200 census rule, bounds, chained-exclude
  disjointness from a landed set, determinism), real export-directory
  facts on this lane's reflink sandbox (sha256 == priv, base
  0x6fad0000, ordinals 10001-10004 all code-bearing,
  "QueryInterface"), 1.14d provenance (MANIFEST negative + live
  patch.lst rescan, zero d2client targets), corpus artifacts
  SKIP-not-fail: selection shapes + disjointness from ALL landed
  D2Client rows (64 w1 + 64 widen2 + 6 gated, gated read from the
  canonical report), prepared jsonl == selection, verdict table 111/1
  at `--prefix 20001` (`--seed-base 0` pinned), zero-DIVERGED
  invariant + the one named row's frozen per-seed pins + deep-band
  membership, probe evidence (doubled-budget record-artifact upgrade
  with the exact UNSAT PF witness string; landed-policy x8 stability),
  op coverage 39/39 inside VERIFIED rows (widen2's INT_DIV/INT_REM gap
  closed), rerun stability x2 (verdicts AND per-seed outcomes), delta
  arithmetic 5924+112=6036 with the canonical partition sum-checked)
- docs/fleet/D2CLIENT_WIDEN3.md (owned, new; 70 lines)
- docs/fleet/status/glm2-d2client-widen3.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2client-widen3/: sandbox reflink
  D2Client.dll (sha256 `f9cb265e6bda…` == priv, cp --reflink=always
  via the widen2 sandbox), select_widen3.py + d2l3_leaf.txt/
  d2l3_nonleaf.txt/gated_entries.txt + all_entries.txt + selection.json
  (frozen pre-run), d2l3_pcode.json (filtered export from the REUSED
  persistent project d2client114b-w2 — 10 s wall, no re-analysis),
  prepared d2client/ (meta reused from widen2's prepared tree),
  d2l3-run/ + d2l3-run2/ (the two runs), probe-seeds8/ + probe-seeds8-
  pfx20001/ (0x6fb09500 probes), d2l3_tables.md, provenance.json,
  run logs + probe logs + export log + gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane; w1 + widen2 lane dirs
  read-only (census, all_entries, meta, gated report reused frozen)

VERIFY:
- python3 tests/glm_wave2/d2client_widen3_test.py
  -> Ran 15 tests in 0.562s — OK
- corpus (d2l3-run, 112 funcs, seeds 0-3, jobs 3, cache off, prefix
  20001): TOTAL 111 0 0 1 0 0 0 0 0 0 0 0 ->
  VERIFIED-IDENTICAL 111 (99.1%) / UNTRIAGED-LIVENESS 1 (named) /
  RECORD-ARTIFACT 0 / DIVERGED 0 / UNSUPPORTED-OPS 0; leaf 24/24,
  nonleaf 87/88, deep 201-400 band 55/56; mean pass coverage 47.1%
  (12 rows at 100%); 91/112 rows run a seed to its sentinel; biggest
  verified FUN_6fad4e40 (2,299 ops); run.py wall 11.2 s (exits
  non-zero by design while a non-pass verdict exists, both runs alike)
- rerun stability x2: d2l3-run2 (fresh workdir) == run on all 112
  verdicts AND per-seed outcomes (python-verified True; suite-pinned)
- the one non-pass row, named + classified (zero unexplained):
  `0x6fb09500` (216 insns — a deep-band body), run1 s0 §11 dead-flag
  elision UL (CF/PF/SF/ZF; pc/register/write/call identical, images
  constant to re-convergence), s1-3 pass; doubled-budget probe
  (`--seeds 8 --prefix 40001`) upgrades s0 to a PROVEN RECORD-ARTIFACT
  — "lifted flag record after 0x6fb09531 (add) is UNSAT for its own
  operand images: PF: image requires 0, record claims 1" (FLAG_POLICY.md),
  s1-7 pass; landed-policy x8 probe (`--prefix 20001`): ALL 8 seeds
  {pass, UL}. Zero fail at any seed, any prefix tried.
- op coverage 39/39 distinct ops inside VERIFIED rows — widen2's
  INT_DIV/INT_REM gap closed by this slice's CRT helpers (`__aullrem`
  `0x6fb9f7c0`, `_strlen`, `_strcmp`, `__aullshr` siblings verify)
- delta vs the canonical corpus (CANONICAL_TOTALS, refresh-26
  generation): 5924 unique rows (V 5643 / VD 70 / OR 8 / UL 169 /
  RA 31 / D 0 / INC 3 / UO 0) +112 here (V 111, UL 1) -> **6036
  unique rows** (V 5754 / UL 170; every other column unchanged);
  COVERAGE_MAP's 5,924 apportionment note (163/37 vs 169/31) is the
  older split — totals identical, canonical test partition is the
  machine truth. D2Client: 134 -> 246 rows, verified 127 -> 238 =
  12.08% of the 1,971-body census (from 6.44%). Zero overlap
  possible: this lane excludes all 134 landed D2Client entries.
- selection reuse honored: frozen w1 census + both all_entries.txt
  files + the gated report consumed read-only via
  scale.select_candidates; persistent Ghidra project d2client114b-w2
  reused (export 10 s wall — widen2's forced re-analysis was 88 s);
  frozen selection written pre-run (selection.json, 24+88, pools 258
  leaves / 23 non-leaf-float / 134 excluded / 56 deep)
- make poc -> exit 0; make test -> exit 0; make runtime -> exit 0 at
  report time (no C touched by this lane). Mid-lane make runtime went
  red from the concurrent rsrc lane's in-flight
  kernel32_rsrc_adapters work (their binary segfaulted 7/8 standalone
  runs at 14:26, module FAIL under make); they landed a fix before
  this report (5805 checks, 0 failed; full `make runtime` rerun
  exit 0). NOT this lane's breakage at any point — zero C files
  touched here; evidence: build/glm2-d2client-widen3/gate_*.log
- python3 tools/repo_guard.py tree -> clean (0 violations)

STATUS: done for the lane's own scope; the shared `make runtime` gate
is red from a concurrent lane's WIP file (named above, reproducible,
not mine to fix — FLEET rules 1/6). Everything this lane owns is
green: 112 new rows (>= 24 required, 4.7x), rerun stable x2, zero
unexplained DIVERGED (zero fail rows at any seed/prefix), every
non-pass row named + classified, delta table arithmetic suite-pinned.

PROPOSALS:
1. rsrc lane (owns kernel32_rsrc_adapters*): your WIP test binary
   segfaults (SIGSEGV, 7/8 standalone runs at 14:26) and makes
   `make runtime` red fleet-wide — FLEET rule 6 (draft under build/
   until it compiles). Evidence: build/glm2-d2client-widen3/
   gate_runtime_retry.log line 286; the segfault reproduces with
   ./build/kernel32_rsrc_adapters_test.
2. canonical owner: fold `d2client-widen3` into FAMILIES
   (build/glm2-d2client-widen3/d2l3-run/report.json, 112 rows) —
   6036 is the citable combined number meanwhile; D2Client row moves
   to 246 rows / 238 verified / 12.08%.
3. FLAG_POLICY owners: `0x6fb09500` witnesses "a deeper prefix window
   upgrades a §11 UL to a proven RA (record UNSAT for its own operand
   images) with zero pc/register/write/call difference". A probe rule
   ("UL rows: one doubled-budget probe; UL->RA upgrade is mechanical")
   would turn the widen2/widen3 probe discipline into policy. No
   comparator change made by this lane.

NEXT: d2client-widen4 — the float strata (`--float-count 7`,
`--nonleaf-float 16..23` with `--stub` pins; the only untried clean
D2Client strata) or deep-band round 2 (1,436 clean non-leaf bodies
remain at 400 insns); the persistent d2client114b-w2 project keeps
exports at ~10 s. Alternatively fold this family into the queued
canonical refresh.
