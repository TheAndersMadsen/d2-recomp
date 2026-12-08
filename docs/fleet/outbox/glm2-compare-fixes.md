# outbox — glm2-compare-fixes (wave 44)

FILES:
- tools/recomp/difftest/compare.py (edit right: (1) `_div_zero()` —
  separator-normalised `by zero` / `divide-by-zero` matching so the
  `exc:0` <-> trap-same-pc pairing fires for both producer spellings, in
  classify() and prefix_check(); (2) `first_divergence` walks completed
  seeds (ok/ok or noreturn-same-pc on both sides) past flag-image-ONLY
  differences — witnessed dead by the identical pc/register/write/call
  stream — while control/register divergences, memory-write divergences,
  stub-call differences and the strict undefined-flags final gate stay
  exactly as before; new `tri["elided"]` report key + fallback that names
  the first elided image when the final state is not excused)
- tests/glm_wave2/compare_fixes_test.py (new, owned; 18 fast synthetic
  tests: both div-zero spellings + separator variants + same-pc/trap-only
  conditions + quotient-overflow stays lift-trap + prefix_check parity;
  the 0x61bee0 shape — imul-undefined SF behind a benign entry-add
  elision classifies `undef_only`, register/control/write divergences and
  defined-final-flag stays DIVERGED-FLAGS with the elision named,
  re-converging elisions benign, budget prefixes and entry-prestate diffs
  never walked past, noreturn pairs walk, mismatched stops don't)
- docs/fleet/status/glm2-compare-fixes.md, this outbox (owned)

VERIFY:
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.411s — OK
- python3 tests/glm_wave2/difftest_scale_test.py
  -> Ran 6 tests in 0.007s — OK
- python3 tests/glm_wave2/difftest_recover_test.py
  -> Ran 12 tests in 0.007s — OK
- python3 tests/glm_wave2/gameexe_corpus_test.py
  -> Ran 12 tests in 0.009s — OK
- python3 tests/glm_wave2/compare_fixes_test.py
  -> Ran 18 tests in 0.001s — OK
- corpus rerun (frozen gameexe114d jsonl/meta/PE, no Ghidra, no re-export):
  `run.py --pcode .../gameexe114d_pcode.jsonl --meta .../gameexe114d_meta.json
  --pe .../inputs/Game.exe --funcs leaf:all --seeds 4 --jobs 3 --cache-dir ""
  --workdir build/glm2-compare-fixes/gameexe-run1`
  -> `[24/24] pass=21 untriaged-liveness=3` (was pass=19 / untriaged=3 /
  flags=1 / lift-trap=1); 0x006c8da0 seed 2: `pass emu=exc:0 lifted=trap`
  (#DE <-> divide-by-zero, same pc 0x6c8df3); 0x0061bee0 seed 2: `pass —
  only architecturally undefined results differ: flag SF: expected 1 got
  0`. Wall 3.8 s, lifter hash 80b31ae068ee (includes the compare fix).
- 4-module roll-up (scale.py report, inputs reused read-only):
  | dsetup | 39 | 1 | 0 | 0 | 40 |
  | gameexe114d | 21 | 3 | 0 | 0 | 24 |
  | storm | 20 | 0 | 0 | 0 | 20 |
  | stormcrypto | 18 | 0 | 0 | 0 | 18 |
  | **total** | **98** | **4** | **0** | **0** | **102** |
  102 fns / 98 verified-identical / 4 untriaged-liveness / 0
  diverged-flags / 0 unsupported-ops / 0 DIVERGED; op-type coverage 100%
  x 4 modules (gameexe: 35/35 distinct ops across the 21 passing fns,
  18,497 ops exported); gameexe mean pass coverage 48.5%. Tables:
  build/glm2-compare-fixes/corpus_tables.md
- python3 tools/repo_guard.py tree -> clean (0 violations)
- make poc test runtime -> rc=0 (log
  build/glm2-compare-fixes/make_poc_test_runtime.log; Python-only lane,
  no C touched)

STATUS: done. Both non-verified gameexe rows flipped to VERIFIED-
IDENTICAL exactly as the corpus lane predicted; the 3 __chkstk-family
UNTRIAGED-LIVENESS rows are untouched and still counted separately (the
budget-prefix policy is deliberately NOT relaxed — pinned by
difftest_recover_test and by compare_fixes_test). No new verdict kind,
no run.py/scale.py changes needed, no boot, no git writes, priv/
read-only, Python stdlib only, outputs under build/glm2-compare-fixes/.

PROPOSALS:
1. docs/reversing/GAMEEXE_CORPUS.md (glm2-gameexe-corpus's file) —
   record the new roll-up. Exact edits:
   a) Result table: gameexe114d row `19/3/1/1` -> `21/3/0/0`; total
      `96 (94.1%) | 4 | 1 | 1` -> `98 (96.1%) | 4 | 0 | 0`; summary line
      -> "**102 functions / 98 verified-identical across 4 modules; 0
      DIVERGED.**"; per-module text `gameexe114d 19/3/1/1` -> `21/3/0/0`;
      "the 19 passing functions 48.8%" -> "the 21 passing functions
      48.5%".
   b) Corpus: move `0x0061bee0` (335 ops) and `0x006c8da0` (1126 ops)
      into the VERIFIED-IDENTICAL grid (19 -> 21; coverage range stays
      7–98%), leaving Classified (3): `0x0042d700`, `0x00607060`,
      `0x006ab0f7` (all untriaged-liveness).
   c) Section "The five non-verified rows, root-caused" -> "The three
      non-verified rows, root-caused": keep the UNTRIAGED-LIVENESS
      bullet; replace the 0x6c8da0 + 0x61bee0 bullets with a resolved
      note — "both fixed by the wave-44 compare fixes (glm2-compare-
      fixes): 0x6c8da0 seed 2 exc:0 pairs with the lifted divide-by-zero
      trap at the same pc (compare._div_zero, both spellings); 0x61bee0
      seed 2 passes undef_only after the completed-seed walk passes the
      benign elided ZF/SF images to the imul-undefined SF/ZF/PF gate".
   d) Reproduction: the verify command's gameexe report path is now
      build/glm2-compare-fixes/gameexe-run1/report.json (the fixed
      comparator; lifter hash 80b31ae068ee).
2. None for run.py or scale.py — no changes were needed there; the
   verdict registration, RANK folding and report categories already
   handle both flips.
3. (carried, not mine) priv/manifest.json `game/1.14d/Game.exe` stale
   sha256 (f860b412… vs on-disk 631066c1…) — still open, see
   glm2-gameexe-corpus outbox PROPOSALS 3.

NEXT: GAMEEXE_CORPUS.md owner folds the proposal above into the doc;
then the corpus can grow — the remaining ~2,000 census leaves
(--count), and non-leaf coverage via chain/bootchain once adapter
coverage catches up. If a lifted `divide-quotient-overflow` (also a
real x86 #DE) ever shows up in a corpus, the same same-pc pairing could
be extended to it deliberately (compare_fixes_test pins it as a
lift-trap today) — one-line change, needs its own root-cause first.
