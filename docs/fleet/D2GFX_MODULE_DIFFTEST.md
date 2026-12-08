# D2GFX_MODULE_DIFFTEST — D2gfx.dll as the difftest corpus's fourteenth module

Lane glm2-d2gfx-difftest (wave-44 bench): the module-agnostic differential
harness pointed at D2gfx.dll — the graphics module (cel rendering, palette,
drawing primitives, directly adjacent to the landed render vertical) —
the FOURTEENTH family beyond Game.exe, DSETUP.dll, Storm, D2Game,
D2Common, D2Win, D2Client, D2CMP, D2Gdi, D2Net and Fog: **71 new rows**
(`d2gfx-w1`), a first D2gfx stratum; real PE reflinked under
`build/glm2-d2gfx-difftest/sandbox/` (sha256 `e0368aa137784da3…` ==
priv, 81,974 B) — the corpus's **12th PE**.
**1.14d provenance.** `priv/game/1.14d/` ships no D2gfx.dll (no MANIFEST
row) and both 1.14d patch installers carry zero D2gfx patch.lst targets
(tools/intake.py scan: classic 1153 + LoD 215 lines, 0 bad) — a 1.14d
install runs the base-install 1.14b PC-100x bytes verified here
(carryover finding). **Selection (frozen pre-run; d2win-w1 recipe + the
d2cmp/d2net/fog no-float extension).** Image base 0x6faa0000, ordinal
base 10000, 83 export slots — ALL code-bearing, zero named, zero empty;
82 unique code VAs (1 intra-table alias, deduped to the lowest ordinal);
ordinals 10030/10033 lack a Ghidra function entry (the storm ord-561
class); 1 float-hinted + 9 computed-jump ordinals excluded; zero over
400 insns. Census 286 functions / 8 thunks / 67 non-thunk leaves.
Strata (71 unique bodies): ord_leaf = ALL 24 census-leaf ordinals;
ord_call = 15 banded non-leaf; small/medium/nonleaf = 12+12+8.
Prepared: 71 / 16,025 ops / 38 distinct ops; 3 BRANCHIND resolved, 92
imports validated.

## Result
| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **68 (95.8%)** |
| UNTRIAGED-LIVENESS (named) | 2 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 1 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |
Per stratum: ord_leaf **24/24**, ord_call **15/15** — the module's entire
census-eligible 39-ordinal export surface verified; small 11/12, medium
11/12, nonleaf 7/8; mean pass coverage 74.9% (28 rows at 100%), op-type
coverage 38/38, 58/71 run a seed to function end; static-CRT
`_strcmp`/`_strlen`/`_strchr`/`_strncmp`/`_strncpy`/`__aullrem` verified
(`_strncpy` was budget-edge in D2Win). **The three non-pass rows.**
RECORD-ARTIFACT `0x6faa2570` (nonleaf): ALL 4 seeds carry a lifted flag
record after the `sub` @ `0x6faa2570` (the function's OWN entry, the
d2common/fog shape) UNSAT for its own operand images, stream identical —
FLAG_POLICY.md class. UNTRIAGED-LIVENESS (budget-edge dead-flag
prefixes, LIFTER.md §11): `_memset 0x6faaac30` (small; all 4 seeds,
24/29-insn prefix — the SAME static-CRT class D2Win saw budget-edge),
`0x6faa1720` (medium; seeds 0/1, 20,001-insn prefix — seeds 2/3 pass).
Probe (24 seed-pairs, `--seeds 8 --prefix 40001`): zero seeds land on a
semantic-divergence class; `0x6faa2570` resolves ALL 8 seeds into the
prefix class (record → untriaged placement drift, the d2cmp/d2gdi
precedent) and `0x6faa1720`'s new seed 5 lands a record naming a
different producer (`xor` @ `0x6faa1736`). Reruns `d2f1-run2/-run3` ==
run 1 on all 71 verdicts AND per-seed outcomes. Zero DIVERGED anywhere.
## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 25-family table | 2678 | 2565 | 47 | 36 | 27 | 2 | 1 | 0 |
| fog-w1 + d2client-widen2 (post-canonical) | +160 | +142 | 0 | +16 | +1 | 0 | +1 | 0 |
| combined before | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| d2gfx-w1 (this lane) | +71 | +68 | 0 | +2 | +1 | 0 | 0 | 0 |
| combined after | **2909** | 2775 | 47 | 54 | 29 | 2 | 2 | 0 |

The two DIVERGED stay the classified pair (d2common-w3 and
canonical-refresh-3 in flight, NOT folded). Reproduce:
`build/glm2-d2gfx-difftest/` — census (project `d2gfx114b-b44`),
`select_d2gfx.py`, `scale.py prepare --name d2gfx`, `run.py --funcs all
--seeds 4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1-3),
`probe-seeds8`, `scale.py report`; isolated stub-policy bodies — a first
stratum, 71 of 278 non-thunk bodies (26%); gates `make poc test runtime`
+ `repo_guard tree` green.