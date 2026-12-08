# outbox — glm2-d2direct3d-difftest (wave 44, bench, RELAUNCH r2)

FILES:
- tests/glm_wave2/d2direct3d_difftest_test.py (owned, new; 19 fast
  tests: selection recipe on synthetic fixtures incl. the one-ordinal
  collapse + the d2glide nonleaf 8->16 sizing note + the >=40-row bar
  + determinism, real export-directory facts incl. image base
  0x6f8a0000 and the ONE-slot/zero-named surface with ord 10000 ->
  0x6f8a1000, 1.14d provenance incl. a live patch.lst rescan via
  tools/intake.py, corpus artifacts with SKIP-not-fail, selection
  row/uniqueness shapes, prepared jsonl == selection, verdict table
  36/5/0/0 at `--prefix 20001`, the zero-unexplained-DIVERGED invariant
  (zero fail/flags/lift-trap at all) + the five named non-pass rows'
  seed pins, the complete-export-surface-verified pin (ord_leaf 1/1),
  static-CRT FunctionID name pins (_memset/_strlen/_strchr pass,
  _strncpy budget-edge), op coverage 38/38 over VERIFIED rows, rerun
  stability x2 (verdicts AND per-seed outcomes), probe budget stability
  with the two named UL->record placement drifts + producer identity,
  3144 -> 3185 delta)
- docs/fleet/D2DIRECT3D_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2direct3d-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2direct3d-difftest/ (regenerable;
  no game bytes tracked anywhere): sandbox reflink D2Direct3D.dll
  (sha256 `cb1437e7aa435748…` == priv, 110,651 B), d2direct3d_census.json,
  select_d2direct3d.py + d3r1_{ord_leaf,ord_call,small,medium,nonleaf}.txt
  + all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + PE/census/selection/prepared/run facts) +
  patch_lst_scan.py + patch_lst_scan.json, pe_facts.py, d3r1_pcode.json
  (filtered export, persistent project d2direct3d114b-b44), prepared
  d2direct3d/, d3r1-run{1,2,3}/ (runs), probe-seeds8/ (40-pair
  doubled-budget probe), d3r1_tables.md (scale.py report roll-up),
  run{1,2,3}.log, probe.log, census/pcode export logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 state
  (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259…`, lifter/runtime `a1eff3f044d9`)

VERIFY:
- python3 tests/glm_wave2/d2direct3d_difftest_test.py
  -> Ran 19 tests in 0.162s — OK
- corpus (d3r1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  36 pass / 5 untriaged-liveness / 0 record-artifact / 41 rows
  VERIFIED-IDENTICAL 36 (87.8%) / UNTRIAGED-LIVENESS 5 (named) /
  RECORD-ARTIFACT 0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum
  ord_leaf 1/1 (the COMPLETE export surface — the 2-insn dispatch body
  0x6f8a1000), small 10/12, medium 9/12, nonleaf 16/16; mean pass
  coverage 57.1% (10 rows at 100%); op-type coverage 100% (38/38
  distinct ops in VERIFIED rows); 29/41 run a seed to function end
- rerun stability x2: d3r1-run2 + d3r1-run3 (fresh workdirs) == run1 on
  all 41 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the 5 non-pass rows, ALL the budget-edge dead-flag class (LIFTER.md
  §11, stream identical, zero trace divergence): _strncpy 0x6f8afa10
  (medium; seeds 1/3), 0x6f8a6690 (medium; seed 0), 0x6f8a9420 (medium;
  seeds 0/2), 0x6f8a3390 (small; seed 3), 0x6f8ab210 (small; all 4
  seeds, a 2562-insn stream class). ZERO DIVERGED anywhere; zero
  row-level record-artifacts
- probe (40 seed pairs at --seeds 8 --prefix 40001): zero fail/flags/
  lift-trap; run1 seeds keep outcomes except TWO placement drifts
  (0x6f8a3390 seed 3, _strncpy seed 3: UL -> record between adjacent
  policy buckets, the d2cmp/d2gdi/d2gfx precedent), each record naming
  its SAME per-row producer (test @ 0x6f8a33a8; shr @ 0x6f8afa2d);
  _strncpy/0x6f8a6690 gain in-class UL seeds (4/5)
- delta vs the canonical combined corpus: 2838 (27-family refresh-3
  canonical) + 306 (landed post-refresh-3: d2sound-w1 86 + d2gfx-w1 71
  + d2ddraw-w1 54 + d2glide-w1 41 + bnclient-w1 54) = 3144 -> 3185 rows
  (3032 V / 47 VD / 72 UL / 30 RA / 2 classified D / 2 INC / 0 UO);
  D2Direct3D module corpus 0 -> 41; the corpus's 17th distinct PE
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2Direct3D.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 d2direct3d targets — the
  sandbox's 1.14b D2Direct3D.dll IS the D2Direct3D.dll a 1.14d install
  runs (base-install reuse, re-proven)
- module fact, documented: D2Direct3D.dll 1.14b exports exactly ONE
  slot — ordinal 10000 -> VA 0x6f8a1000, a 2-insn census leaf
  (COPY/LOAD/INT_ADD/RETURN), zero named exports (the
  GetProcAddress(10000) video-driver dispatch surface; the
  D2DDraw/D2Glide shape) — and it VERIFIES: the module's real export
  surface is in the corpus in full. The PE entry point 0x6f8ab318
  (73 insns) is census-backed but not band-picked — named widen2 pool.
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)
- note: run.py exits 1 on any non-pass verdict by design (untriaged-
  liveness counts as non-pass); all three runs and the probe alike

STATUS: done. Evidence bar met with honest numbers: 41 new D2Direct3D
rows (>= 40 required), 3 frozen strata + the exhaustive ordinal
surface, verdict table above, delta table vs the current 3144-row
combined corpus, rerun stable x2, ZERO unexplained DIVERGED (zero
DIVERGED at all; all 5 non-pass rows named with seed-level pins + a
doubled-budget probe). D2Direct3D functions did NOT resist the harness:
the complete export surface (1/1) and the entire nonleaf stratum (16/16)
verify; 38/38 distinct ops covered by VERIFIED rows. The mission's
"which D2Direct3D.dll bytes a 1.14d install loads" question is answered
by evidence, not assumption: no MANIFEST row, zero patch.lst targets —
base-install 1.14b bytes, sha256-pinned. Honest scope note: a first
stratum of a 245-function module (41 of 218 non-thunk bodies, 19%);
float-hinted bodies (24) await an fp80 stratum; the dispatch body
0x6f8a1000's target table is un-RE'd (same open question d2ddraw named).

PROPOSALS:
1. d2direct3d-widen2 (family continuation): the PE entry point
   0x6f8ab318 + the wide census pool (125 eligible non-leaves beyond
   the 16 banded picks), 24 float-hinted bodies (fp80 path,
   d2common-widen2 recipe), 5 over-400 bodies. select_d2direct3d.py +
   the frozen census reuse need no new tooling; a pure data run.
2. Dispatch-surface RE (mirrors d2ddraw PROPOSAL 2): what
   ord 10000's 2-insn body (0x6f8a1000: load-mem + add + ret) returns —
   likely a dispatch-table pointer anchoring the Direct3D driver ABI;
   render-wrappers.md already names the convention family-wide.
3. canonical roll-up succession: five families (d2sound/d2gfx/d2ddraw/
   d2glide/bnclient) landed after canonical-refresh-3 and are NOT in
   the canonical table; this lane makes six. Per the canonical-corpus-
   report convention, ONE owner-style suite edit should fold all six
   (+247 rows -> 34 families / 17 PEs / 3085 canonical rows) in a
   single refresh.
4. Static-CRT note for the corpus ledger: `_strncpy` is now
   budget-edge in FIVE modules (D2Win, Fog, D2Glide, D2Client-era
   _strncpy rows, D2Direct3D) while `_memset`/`_strlen`/`_strchr`
   verify here — consistent with the DEADFLAG lever's remaining
   budget-edge tail; no action needed beyond the ledger line.

NEXT: the one-ordinal render-wrapper quad is now fully covered
(D2DDraw + D2Glide + D2Direct3D, plus 4-slot D2Gdi) — the natural
successor is PROPOSALS 3's single six-family canonical refresh (stops
denominator drift), then d2direct3d-widen2 or the remaining families
(D2Lang, D2Launch, D2Multi, D2MCPClient, D2VidTst) on the same
zero-new-machinery path.

FLEET_COORDINATION: sibling module lanes landed while this r2 ran (their
docs/outboxes raced the same 2838 base) — my Ghidra project
d2direct3d114b-b44 and build dir were never touched by them; the delta
table above folds ALL SIX post-refresh-3 families explicitly so the
arithmetic reconciles regardless of landing order.

---

## ADDENDUM — duplicate-launch instance (verification pass), 2026-10-09

A further bench relaunch of this lane started AFTER the landing above
(commit `d3602c2`, late flush) — its brief predated the landing and said
"prior attempt died before writing anything". The instance found the
lane complete and STOOD DOWN from re-running the lane; per the
wav-stratum gate-read lesson it independently re-verified the landing
instead (nothing rewritten, no duplicate rows, doc untouched):

- Provenance re-pinned: sha256sum sandbox/priv both
  `cb1437e7aa435748842042f123398ba51152d9b7b879dad1afb877d16ce48fe8`
  (110,651 B; provenance.json 1.14d scan: 0 MANIFEST row, 0 patch.lst
  targets in both installers — re-read from disk).
- Suite re-run: `python3 tests/glm_wave2/d2direct3d_difftest_test.py`
  -> Ran 19 tests — OK.
- Landed reports re-read: run1/2/3 each 41 rows, 36 pass /
  5 untriaged-liveness, 0 mismatches across all three on verdicts AND
  per-seed outcomes; probe-seeds8 per-seed 'why' records present (the
  LIFTER.md §11 dead-flag class).
- INDEPENDENT fresh run `verify-r2/` (new workdir, frozen tool state
  re-hashed: run.py `20180a04…` compare.py `bc4146d6…` scale.py
  `3096995e…` pcodelift.py `fc227259…`): 36 pass / 5 UL,
  coverage mean 57.1% / 10 rows at 100% / 26 with a seed to end —
  == run1 on all 41 verdicts AND per-seed outcomes (asserted
  programmatically, 0 mismatches). Stability now x3 fresh workdirs +
  this independent instance.
- Gates: `make poc test runtime` exit 0;
  `python3 tools/repo_guard.py tree` -> clean.

STATUS (this instance): verification pass, stood down — the lane's
landed evidence stands; deliverables complete and green.
