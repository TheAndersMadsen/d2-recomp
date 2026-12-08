# outbox — glm2-gameexe-corpus (wave 44)

FILES:
- tools/ghidra/export_pcode.py (edit right: new `--census` mode —
  per-function FACTS only, no P-code: entry/size/insns, call-flow facts,
  float hint, cheap leaf rule; lets a 13k-function monolith be selected
  without any whole-binary export)
- tools/recomp/difftest/scale.py (edit right: new `select` subcommand —
  census -> bounded leaf candidates, equal-width entry-range bands,
  biggest-per-band, rest-fill, rejection-count rationale; `prepare`
  --pcode-json now repeats to merge batched filtered exports, duplicate
  entries rejected, provenance covers every batch)
- tests/glm_wave2/gameexe_corpus_test.py (new, owned; 12 fast synthetic
  tests: selection filters/banding/determinism, batch merge + dup
  rejection + provenance shape, 4-module report roll-up)
- docs/reversing/GAMEEXE_CORPUS.md (new, owned, 120 lines)
- docs/fleet/status/glm2-gameexe-corpus.md, this outbox (owned)

VERIFY:
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.400s — OK
- python3 tests/glm_wave2/difftest_scale_test.py
  -> Ran 6 tests in 0.010s — OK
- python3 tests/glm_wave2/difftest_recover_test.py
  -> Ran 12 tests in 0.008s — OK
- python3 tests/glm_wave2/gameexe_corpus_test.py
  -> Ran 12 tests in 0.011s — OK
- corpus (scale.py report, 4-module roll-up):
  | dsetup | 39 | 1 | 0 | 0 | 40 |
  | gameexe114d | 19 | 3 | 1 | 1 | 24 |
  | storm | 20 | 0 | 0 | 0 | 20 |
  | stormcrypto | 18 | 0 | 0 | 0 | 18 |
  | **total** | **96** | **4** | **1** | **1** | **102** |
  4-module roll-up line: 102 fns / 96 verified-identical / 4
  untriaged-liveness / 1 diverged-flags / 1 unsupported-ops / 0 DIVERGED;
  op-type coverage 100% x 4 modules (gameexe: 35/35 distinct ops,
  18,497 ops exported); run wall 3.6 s (seeds 0-3, jobs 3, leaf:all)
- python3 tools/repo_guard.py tree -> clean (0 violations)
- make poc test runtime -> green (rc=0; Python-only lane, no C touched)

STATUS: done. The actual recomp target (1.14d Game.exe, on-disk sha256
631066c1..., agrees with priv/game/1.14d/MANIFEST.txt) is now a verified
4th corpus module: census (13,048 fns / 86 thunks / 2,130 leaves) ->
select 24 leaves <= 200 insns, spread 0x413f30-0x6c8da0 (bands 24/24) ->
3 batched filtered exports (11 BRANCHIND, all resolved) -> prepare
(24/24 p-code leaves, 371 IAT slots recomputed) -> verify. Ghidra import
+ auto-analysis ran ONCE into a throwaway project
(/tmp/opencode/ghidra-keep/gameexe114d-g44, ~80 s analysis, removed at
lane close); every export was entry-filtered. All five non-verified rows
are root-caused in GAMEEXE_CORPUS.md (two are comparator-policy cases
with proposed one-string/one-rule fixes; extended-seed runs seeds 4-7
support both diagnoses). No boot, no git writes, priv/ read-only,
Python stdlib only, unique dirs under build/glm2-gameexe-corpus/.

PROPOSALS:
1. compare.py (difftest-recover owners): the `#DE <-> INT_DIV/REM by
   zero` pairing never runs for FUN_006c8da0 because the earlier
   `ls == "trap" and "by zero" not in lr.status_detail` branch greps
   "by zero" while the runtime emits "divide-by-zero" (hyphenated) —
   oracle exc:0 and lifted trap sit at the SAME pc 0x6c8df3; one-string
   fix turns this row UNSUPPORTED-OPS -> pass.
2. compare.py (same): `undef_only` requires `culprit is None`, so a
   benign liveness-elided flag-image divergence early in the trace
   (FUN_0061bee0 entry add) blocks the imul-undefined-SF clearance at
   exit. Let the lockstep walk continue past flag-image-only differences
   (or re-walk carrying masks) so undefined-flag finals can be excused
   on completed seeds too.
3. priv/manifest.json owner: `game/1.14d/Game.exe` entry records
   sha256 f860b412... but the on-disk bytes (3,618,792 B) hash
   631066c1..., matching the tree's own MANIFEST.txt — entry looks
   stale; reconcile.
4. scale.py prepare (self, if the fleet wants it): meta import
   cross-validation labels IJL11.DLL ordinals 2/3/5 as ijlInit/ijlFree/
   ijlWrite (Ghidra resolution) vs the PE's Ordinal_N — cosmetic note
   only; slot VAs agree 371/371. Could be normalized in a follow-up.

NEXT: the machinery now scales to any module: (a) widen gameexe114d with
the remaining ~2,000 census leaves (per-band slots are a --count flag),
(b) non-leaf coverage via chain/bootchain selectors once adapter coverage
catches up, (c) land the two compare.py fixes above and re-run — both
non-verified gameexe rows are expected to flip to verified.
