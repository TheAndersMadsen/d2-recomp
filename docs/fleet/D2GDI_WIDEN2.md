# D2GDI_WIDEN2 — the D2Gdi corpus enters the census-body pool

Lane glm2-d2gdi-widen2: same-lane successor to the landed twelfth-module
corpus (D2GDI_MODULE_DIFFTEST.md, `d2gdi-w1`, 42 rows — export surface
4/4 exhaustive). Widen round: the chained `--exclude` over ALL 42 w1
entries leaves exactly **72 non-thunk census bodies**, and this lane
takes ALL of them (`d2gdi-w2`) — **the module's non-thunk census CLOSES
at 114/114** when the families are unioned. The 18 census thunks stay
excluded by design (1-insn import jmp stubs; the fog-w3 /
d2sound-widen2 convention). Real PE reflinked under
`build/glm2-d2gdi-widen2/sandbox/` (sha256 `8a63072935d74b4a…` == priv,
53,302 B); 1.14d carryover re-proven live (MANIFEST no D2Gdi.dll;
patch installers 1153+215 lines, 0 bad, zero D2Gdi targets).
**Selection (frozen pre-run; three exhaustive remainder strata):**
float_cen = ALL remaining float-hinted census bodies (2: `0x6f89453b`
143-insn non-leaf, `0x6f894765` 17-insn leaf); cen_leaf = ALL remaining
non-float census leaves (3 — including the two 231-insn leaves w1's
≤200-insn bound excluded); cen_nonleaf = ALL remaining non-float
census non-leaves (67; 3..275 insns, including the two >200 tail
bodies). Fresh census (project `d2gdi114b-w2`) reproduces the w1
module facts exactly: 132 functions / 18 thunks / 30 non-thunk leaves.
Prepared: 72 / 17,160 ops / 36 distinct ops; 34 BRANCHIND, 32 resolved
(both unresolved in `0x6f8946e8`, a PASS row); 95 imports validated.

## Result
| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **70 (97.2%)** |
| UNTRIAGED-LIVENESS (named) | 2 |
| RECORD-ARTIFACT (function-level) | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: float_cen **2/2**, cen_nonleaf **67/67**, cen_leaf 1/3;
mean pass coverage 70.4% (26 rows at 100%), op coverage 36/36 distinct
ops, 63/72 rows run a seed to function end; biggest verified
`0x6f8950c2` (1,844 ops) and `0x6f8953eb` (1,737) — both over-200 tail
bodies PASS. The float question CLOSES conclusive: zero FLOAT_\*
p-code ops module-wide (w2 and w1 alike) — the census hint is
mnemonic-conservative (x87 control/status class), the fp80 path is
exercised trivially; both hinted rows verify byte-identical on all 4
seeds (`0x6f894765` at 100% coverage).
**The two non-pass rows** (census-leaf 231-insn bodies; budget-edge
dead-flag class, zero trace divergence, both carry passing seeds):
`0x6f894930` (seeds 0/3 untriaged — agreeing prefixes of 21/19
instructions except PF/SF/ZF and CF/OF/SF/ZF images elided as dead
flag writes, LIFTER.md §11; seeds 1/2 pass), `0x6f8967f0` (seed 0
untriaged — 19-instruction prefix except CF/OF/PF/SF/ZF; seeds 1-3
pass). Reruns run2/run3 == run 1 on all 72 verdicts AND per-seed
outcomes. Probe (both rows, 8 seeds, `--prefix 40001`): zero seeds on
a semantic-divergence class; run-1 seeds 0-3 byte-stable; `0x6f8967f0`
gains seeds 4/7 in the SAME class — placement, not semantics (d2cmp
precedent).

## Delta vs the canonical combined corpus
| scope | rows | V | VD | UNTRI | RA | D | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (40 families / 21 PEs) | 3760 | 3564 | 48 | 93 | 38 | 11 | 2 | 4 |
| d2gdi-w2 (this lane) | +72 | +70 | 0 | +2 | 0 | 0 | 0 | 0 |
| combined after | **3832** | 3634 | 48 | 95 | 38 | 11 | 2 | 4 |

D2Gdi module corpus 42 → **114** (non-thunk census complete; thunks out-of-scope by design, named).

Reproduce: `build/glm2-d2gdi-widen2/` — census (project
`d2gdi114b-w2`), `select_d2gdi_w2.py`, `scale.py prepare --name
d2gdiw2`, `run.py --funcs all --seeds 4 --jobs 3 --cache-dir ""
--prefix 20001` (runs 1-3), `probe-seeds8`, `d2w2_tables.md`. Isolated
bodies under the stub policy; whole-module claim = the w1+w2 union:
114/114 non-thunk census bodies carry rows — 109 VERIFIED / 5 named
budget-edge / 0 DIVERGED. Gates: suite + `make poc test runtime` + `repo_guard.py tree` green.
