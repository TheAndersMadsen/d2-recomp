# D2LAUNCH_MODULE_DIFFTEST — D2Launch.dll as the difftest corpus's seventeenth module

Lane glm2-d2launch-difftest (wave-44 bench): the module-agnostic differential
harness pointed at D2Launch.dll — the game-launcher module (process
management, splash screen, config loading; BOOT.md's "launcher run" stage) —
**41 new rows** (`d2launch-w1`), a first D2Launch stratum; real PE reflinked
under `build/glm2-d2launch-difftest/sandbox/` (sha256 `292ed20df036d6bb…` ==
priv, 176,185 B) — the corpus's **17th distinct PE** counting the five
concurrent families landed.
**1.14d provenance.** `priv/game/1.14d/` ships no D2Launch.dll (no MANIFEST
row) and both 1.14d patch installers carry zero D2Launch patch.lst targets
(tools/intake.py scan: classic 1153 + LoD 215 lines, 0 bad) — a 1.14d
install runs the base-install 1.14b PC-100x bytes verified here (carryover
finding).
**Selection (frozen pre-run; d2win-w1 recipe + the d2cmp/d2net no-float
extension + the d2glide sizing note).** D2Launch.dll 1.14b: image base
0x6fa70000, ordinal base 1, **exactly ONE export slot** — the named
`QueryInterface` (ord 1 → `0x6fa76330`, a 2-insn census leaf; the COM
IUnknown delegation stub), zero empty: the family's smallest export
surface, and the w1 selection IS the module's entire export surface (the
d2net statement, at the smallest possible size). Behind that shell the DLL
is the launcher: census 344 functions / **111 thunks** / 40 non-thunk
leaves; 3 float-hinted bodies excluded (no-float rule), 1 computed-jump,
8 over the 400-insn bound. Strata (41 unique bodies): ord_leaf = ALL 1
census-leaf code ordinal (verified 1/1); **ord_call EMPTY** — no non-leaf
code ordinal exists (the d2net inverse, where ord_leaf was the empty one);
small 12 / medium 12; **nonleaf 16** (the d2glide sizing note pushed one
slot: a 1-export module clears the ≥40-row bar only with a deeper census
stratum — 1+0+12+12+16). Prepared: 41 / 15,289 ops / 37 distinct ops; 1
BRANCHIND resolved; 251 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **36 (87.8%)** |
| UNTRIAGED-LIVENESS (named) | 4 |
| FAIL — budget-edge placement artifact (named, witnessed) | 1 |
| DIVERGED (unexplained) | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf 1/1, small 10/12, medium 10/12, nonleaf 15/16; mean
pass coverage 60.7% (9 rows at 100%), op coverage 37/37 distinct ops, 30/41
run a seed to function end. Static-CRT verified: `__aulldiv`/`__aullrem`/
`__allmul`/`_strlen`/`_strchr`/`_strncmp`. **The 5 non-pass rows.**
UNTRIAGED-LIVENESS (budget-edge dead-flag class, LIFTER.md §11):
`_strncpy 0x6fa85630` (medium; seeds 0/1/3 at the full 20001-prefix) and
`_memset 0x6fa89320` (small; seed 0, 24-insn prefix) — the static-CRT pair
now budget-edge FIVE modules wide; `0x6fa73380` (nonleaf; seeds 1/3,
18,710-insn prefix; seeds 0/2 RECORD-ARTIFACT: lifted `cmp` record after
`0x6fa733d4` UNSAT for its own CF/PF images — the FLAG_POLICY class,
stream identical); `0x6fa85600` (medium; seeds 0/2/3, 2,562-prefix; seed 1
RA: `cmp` at `0x6fa85601` UNSAT SF). The FAIL row `0x6fa858d0` (small;
seeds 0-2 pass, seed 3 `dec → SF` after `0x6fa858e3`) is a **budget-edge
placement artifact, witnessed**: seed 3's SF/PF dead-flag interval opens
exactly AT the 20001-instruction cut and the comparator's conservative rule
("an interval that OPENS at the last index has no overwrite witness") files
it `fail`; at prefix **20002** and **40001** the same seed classifies
UNTRIAGED-LIVENESS (the astra 20,000/20,001 boundary class;
d2client-widen2's placement-artifact precedent, inverted). Doubled-budget
probe (5 rows × 8 seeds × prefix 40001 = 40 pairs): ZERO
fail/flags/lift-trap anywhere; the placement row's fresh seeds 4-7 pass.
Reruns `d2l1-run2/-run3` == run 1 on all 41 verdicts AND per-seed outcomes
(the placement fail is deterministic — and named, not hidden).

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 27-family table (CANONICAL_CORPUS_REPORT.md, refresh-3) | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| d2glide-w1 (landed post-canonical) | +41 | +38 | 0 | +3 | 0 | 0 | 0 | 0 |
| combined before | 2879 | 2745 | 47 | 55 | 28 | 2 | 2 | 0 |
| d2launch-w1 (this lane) | +41 | +36 | 0 | +5 | 0 | 0 | 0 | 0 |
| combined after | **2920** | 2781 | 47 | 60 | 28 | 2 | 2 | 0 |

The concurrent d2sound-w1/d2gfx-w1/d2ddraw-w1/bnclient-w1 families (docs
pin 2924/2909/2828/2892) are NOT folded here; the six-family union
reconciles at **3185** = 2838+41+86+71+54+54+41 (distinct PEs, disjoint by
construction) for the next canonical refresh. This lane's category fold:
+36 V / +5 UL (the placement row's witnessed classification; the raw
`fail` stays pinned in run1 and the tracked suite pins both). Reproduce:
`build/glm2-d2launch-difftest/` — census (project `d2launch114b-b44`),
`select_d2launch.py` -> filtered export, `scale.py prepare --name
d2launch`, `run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix
20001` (runs 1-3), probes `--prefix 20002/40001` + `probe-seeds8`,
`scale.py report`. Limitations: isolated bodies under the harness stub
policy; a first stratum of a 344-function module behind a 1-export
surface. Gates: `make poc test runtime`, `python3 tools/repo_guard.py
tree` green.
