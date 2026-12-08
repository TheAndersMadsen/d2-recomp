# D2SOUND_WIDEN2 — the census-closing stratum: fp80 floats, re-created ordinals, full pools

Lane glm2-d2sound-widen2 (wave-44 bench), successor to
[D2SOUND_MODULE_DIFFTEST.md](D2SOUND_MODULE_DIFFTEST.md) (`d2sound-w1`,
86 rows / 95.3%): **172 new rows** (`d2sound-w2`) closing the ENTIRE
closable census of D2sound.dll 1.14b (sha256 `2c2625b5…` == priv): 
**252/252 non-thunk census bodies** covered by w1+w2 (86+166), **70/70
unique export code VAs** witnessed, 22 thunks out of scope by
convention. Selection FROZEN pre-run on w1's frozen census
(project `d2sound114b-b44`, reused; all 86 w1 entries excluded):
`float_ord` 10 float-hinted ordinals (w1's held-out fp80 stratum) +
`float_cen` 36 other float-hinted bodies; `cen_leaf` 15 remaining
no-float leaves; `cen_nonleaf` 105 remaining no-float non-leaves
(w1's 109-row pool minus its 8 picks, plus the 4 heavy >200-insn
bodies its bound excluded); `ord_missing` the 6 UNIQUE
census-missing ordinal VAs (7 rows, 10067/10068 alias one VA),
**bodies re-created via tools/ghidra/seed_functions.py in the
persistent Ghidra project before the export** (the storm ord-561
class; seed_failed empty; post-seed census 280 fns / 258 non-thunk /
71 leaves). One post-seed Ghidra export+prepare pass: 172 fns /
47,718 ops / **54 distinct ops** (w1: 38 — the float set is new) /
0 PCODEFAIL / 85 imports. Float functions lift with
`x87="fp80-standalone"` (exact software fp80), others binary64 — the
d2common-widen2 wrapper from the tracked `gameexe_float_corpus_test.py`
template.

## Result (seeds 0–3, jobs 3, `--prefix 20001`)

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **161 (93.6%)** |
| UNTRIAGED-LIVENESS (named) | 6 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 1 |
| UNSUPPORTED-OPS (documented fp80 gap, named) | **4** |
| DIVERGED / INCONCLUSIVE / fail / flags | **0** |

Per stratum: float_ord 8/10, float_cen 33/36, cen_leaf 12/15,
cen_nonleaf 103/105, **ord_missing 5/6** — the re-created ordinal
bodies verify. Coverage mean 70.7% (56 rows at 100%); 153/172 run a
seed to function end; op coverage 51/54 in VERIFIED rows (FLOAT_SQRT
lives only in a trap row, INT_DIV/INT_REM only in one UL row). **The
11 non-pass rows, all classified.** RECORD-ARTIFACT `0x6f9e3770`:
seed 2, `shr @ 0x6f9e37eb`, lifted record UNSAT for its own PF/ZF
images (the FLAG_POLICY.md class; 7/8 pass at 2x budget).
UNTRIAGED-LIVENESS (6; budget-edge dead-flag): `0x6f9e4580` (the
re-created ord 10029), `0x6f9e7f40`, `0x6f9e85c0`/`0x6f9e9f10`/
`0x6f9ea600`, `0x6f9ebabb`. UNSUPPORTED-OPS (4): the **documented
fp80 transcendental gap** (DIFFTEST_FLOAT.md) — CALLOTHER `log2` ×3
(`0x6f9e5b32`, `0x6f9e5200`, `0x6f9e4fe0`) + `f2xm1` ×1
(`0x6f9e6c50`); traps are seed-path dependent (`0x6f9e4fe0` passes
7/8). Reruns run2/run3 == run 1 on all 172 verdicts AND per-seed
outcomes — executed by BOTH same-lane instances independently,
identical. Probe (11 rows × 8 seeds × prefix 40001, 88 pairs):
**zero fail/flags/lift-error seeds**; `0x6f9e9cc0` (PASS 4/4) carries
two 0-target BRANCHIND records in the 40% of its body no seed reaches.

## Delta

Base 3239 = canonical refresh-3 (2838) + the 7 landed post-refresh
families (w1 86, d2gfx 71, d2glide 41, d2ddraw 54, bnclient 54,
fog-widen2 54, d2direct3d 41); this lane +172 → **3411 combined
after**. D2sound corpus 86 → 258 (census closed). Reproduce:
`build/glm2-d2sound-widen2/` — `missing_seeds.json` +
`seed_functions.py`, `select_widen2.py`, `d2w2_pcode.json`,
`scale.py prepare --name d2sound-w2`, wrapper `pcodelift_fp80.py`,
`run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`
(runs 1–3), `probe-seeds8/`, `provenance.json`. Limits: isolated
stub-policy bodies; thunks out of scope; the 4 fp80-gap rows need fp80
transcendental primitives (lifter succession). Gates: `make poc test
runtime`, `repo_guard tree`, lane suite 18/18 — green.
