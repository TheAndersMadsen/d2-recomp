# D2SOUND_MODULE_DIFFTEST — D2sound.dll as the difftest corpus's fourteenth module

Lane glm2-d2sound-difftest (wave-44 bench): the module-agnostic differential
harness pointed at D2sound.dll — the sound/audio module (mixer, channel,
volume helpers), the corpus's 12th distinct PE beyond Game.exe, DSETUP,
Storm, D2Game, D2Common, D2Win, D2Client, D2CMP, D2Net, D2Gdi and Fog —
**86 new rows** (`d2sound-w1`), a first D2sound stratum; real PE reflinked under
`build/glm2-d2sound-difftest/sandbox/` (sha256 `2c2625b5371f9f2c…` == priv, 90,168 B;
the smallest ordinal-bearing module family so far). **1.14d provenance:** `priv/game/1.14d/`
ships no D2sound.dll (no MANIFEST row) and both 1.14d patch installers carry zero
D2sound patch.lst targets (tools/intake.py scan: classic 1153 + LoD 215 lines, 0
bad) — a 1.14d install runs the base-install 1.14b PC-100x bytes verified here
(the carryover finding, now twelve PEs wide).

**Selection (frozen pre-run; the d2win-w1 recipe + two landed extensions).**
D2sound.dll 1.14b: image base 0x6f9e0000, ordinal base 10000, 71 export
slots — ALL code-bearing inside .text (RVA window 0x1000..0xd080), zero
named exports, zero empty; 70 unique code VAs (1 surplus row is an
intra-table alias); 7 census-missing ordinals (10017..10068 scattered, the
storm ord-561 class); 10 float-hinted ordinal rows; zero thunks, computed
jumps or over-400 bodies among the ordinals. Census 274 functions / 22
thunks / 70 leaves (Ghidra persistent project `d2sound114b-b44`). Strata
(86 unique bodies): ord_leaf = ALL 15 census-leaf ordinal rows; ord_call =
the ENTIRE 39-row non-leaf pool (d2net complete-surface rule — 15+39
covers every census-backed no-float export VA); small/medium/nonleaf =
12+12+8. Prepared: 86 / 19,802 ops / 38 distinct ops; zero BRANCHIND; 85 imports. ## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **82 (95.3%)** |
| UNTRIAGED-LIVENESS (named) | 3 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 1 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **15/15**, ord_call **39/39 — the entire eligible
export surface verified**, small 11/12, medium 11/12, nonleaf 6/8; mean
pass coverage 68.5% (33 rows at 100%), op-type coverage 38/38 distinct
ops, 73/86 run a seed to function end. Static-CRT `_strrchr`/`_strlen`/
`_strchr`/`_strncmp` verified. **The four non-pass rows.** RECORD-ARTIFACT
`0x6f9e3470` (nonleaf): seed 2's lifted `sub` record AT the function's own
entry is UNSAT for its own operand images (CF/PF/SF/ZF), stream identical
— the FLAG_POLICY.md class, same shape as d2win's `0x6f90c380`; seeds
0/1/3 pass and the probe reproduces the SAME seed at doubled budget.
UNTRIAGED-LIVENESS (budget-edge dead-flag images, LIFTER.md §11): `_memset
0x6f9e8560` (small; seeds 0/3), `_strncpy 0x6f9eb530` (medium; seeds 1/3),
`0x6f9ecaca` (nonleaf; seed 0) — the SAME static-CRT budget-edge pair
D2Win/Fog saw, third module wide. Probe (32 seed pairs, `--seeds 8
--prefix 40001`): zero fail/flags/lift-trap; no seed exits its class;
`0x6f9eb530`/`0x6f9e8560` gain seeds 5 / 4+7 inside the same class.
Reruns `d2s1-run2/-run3` == run 1 on all 86 verdicts AND per-seed outcomes.

## Delta vs the canonical combined corpus
| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 25-family table (CANONICAL_CORPUS_REPORT.md) | 2678 | 2565 | 47 | 36 | 27 | 2 | 1 | 0 |
| fog-w1 + d2client-widen2 (post-canonical; refreshed `canonical_2838` pin) | +160 | +142 | 0 | +16 | +1 | 0 | +1 | 0 |
| combined before | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| d2sound-w1 (this lane) | +86 | +82 | 0 | +3 | +1 | 0 | 0 | 0 |
| combined after | **2924** | 2789 | 47 | 55 | 29 | 2 | 2 | 0 |

The two DIVERGED stay the classified pair (storm ord 492, d2common ord
10621). The d2gfx/d2ddraw/d2glide/bnclient lanes were in flight at lane
time and are NOT folded. Reproduce: `build/glm2-d2sound-difftest/` — census
(project `d2sound114b-b44`), `select_d2sound.py` -> filtered export,
`scale.py prepare --name d2sound`, `run.py --funcs all --seeds 4 --jobs 3
--cache-dir "" --prefix 20001` (runs 1-3), `probe-seeds8`, `scale.py
report`. Limitations: isolated stub-policy bodies, a first stratum of a
274-function module (10 float-hinted ordinals await an fp80 stratum).
Gates: `make poc test runtime`, `python3 tools/repo_guard.py tree` green.
