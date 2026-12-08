# D2MULTI_MODULE_DIFFTEST — D2Multi.dll, the multiplayer module, in the difftest corpus

Lane glm2-d2multi-difftest (wave-44 bench; r2 finalize after a doc-only first
instance): the difftest harness pointed at D2Multi.dll — the multiplayer module
(session/realm-list/chat helpers behind a COM-style export shell) — adds
**41 new rows** (`d2multi-w1`), a first D2Multi stratum; real PE reflinked under
`build/glm2-d2multi-difftest/sandbox/` (sha256 `a5d7baf947a9ae47…` == priv,
151,608 B) — the corpus's 19th distinct PE at this fold scope. **1.14d
provenance:** no MANIFEST row and zero D2Multi patch.lst targets in both 1.14d
installers (intake.py scan: 1153 + 215 lines, 0 bad) — a 1.14d install runs the
base-install 1.14b PC-100x bytes verified here.

**The module shape (new extreme for the family recipe).** D2Multi.dll 1.14b:
image base 0x6fa00000, **ordinal base 1 — not the family-typical 10000**: ONE
export slot, the named export `QueryInterface` (ord 1 → `0x6fa0e7b0`, a 2-insn
census leaf — `mov eax,imm32; ret`, the COM passthrough), zero empty slots or
aliases — exhaustive at 1 row. Census 324 fns / 122 import thunks / 31
non-thunk leaves (the calls-heavy D2Net shape); 2 float-hinted bodies excluded
(no-float rule), 0 computed jumps. Imports: 202 — D2Win 78, KERNEL32 60,
D2MCPClient 28, Fog 14, D2Lang/D2Sound/Storm 5 each: the module orchestrates
D2Win + D2MCPClient **by ordinal** (121 `Ordinal_*` thunks). **Selection
(frozen pre-run; the d2gdi/d2glide exhaustive-ordinal recipe + sizing
extension):** ord_leaf = the 1 ordinal (it is a leaf); ord_call empty; small 12
/ medium 12 census leaves; nonleaf **raised 8 → 16** — a 1-ordinal module
clears the ≥40-row bar only with a deeper census stratum (1+0+12+12+16).
Prepared 41 / 16,159 ops / 37 distinct ops; 1 BRANCHIND, resolved; 213 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **39 (95.1%)** |
| UNTRIAGED-LIVENESS (named) | 2 |
| RECORD-ARTIFACT (row-level) | 0 — one RA-class seed named below |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **1/1 — the module's entire export surface verified**,
small 10/12, medium 12/12, nonleaf 16/16; mean pass coverage 62.6% (8 rows at
100%), op coverage 37/37, 32/41 run a seed to end. Static-CRT verified
(`_strncat`/`_strncpy`/`_strrchr`/`_strchr`/`__aulldiv`/`__aullrem`/`_strlen`/
`_strncmp`); `_strncpy`, budget-edge in five other modules, verifies clean.
**The 2 non-pass rows.** `_memset 0x6fa16310` (small; seeds 0/2, 37/33-insn
dead-flag prefixes) — the static-CRT `_memset` budget-edge class (LIFTER.md
§11), now eight modules wide. `FUN_6fa12ce0` (small; row UL): seed 0
RECORD-ARTIFACT — the lifted `cmp` record after its own entry `0x6fa12ce1` is
UNSAT for its own PF/SF images, stream identical (FLAG_POLICY.md class); seed 1
the 2,562-insn prefix; seeds 2/3 pass. Probe (16 pairs, prefix 40001): zero
fail/flags/lift-trap; record seeds (0/4) name the SAME producer. Reruns
run2/run3 == run 1 (verdicts + per-seed); fresh `d2mu1-run4` == run 1.

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 27-family table (refresh-3) | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| seven post-refresh-3 w1 families | +388 | +361 | 0 | +25 | +2 | 0 | 0 | 0 |
| combined before | 3226 | 3068 | 47 | 77 | 30 | 2 | 2 | 0 |
| d2multi-w1 (this lane) | +41 | +39 | 0 | +2 | 0 | 0 | 0 | 0 |
| combined after | **3267** | 3107 | 47 | 79 | 30 | 2 | 2 | 0 |

The seven: d2sound 86 / d2gfx 71 / d2glide 41 / d2ddraw 54 / d2direct3d 41 /
d2launch 41 / bnclient 54; d2launch's placement row folds per its own doc's
witnessed classification (+5 UL; raw `fail` pinned in its run1 + suite);
d2lang/d2mcpclient (later landings) NOT folded. Reproduce:
`build/glm2-d2multi-difftest/` — census (`d2multi114b-b44`),
`select_d2multi.py` (rerun byte-identical), prepare, `run.py --funcs all --seeds
4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1-3, + run4), `probe-seeds8`,
`scale.py report`; isolated stub-policy bodies; 41/324 fns, 100% of the export
surface. Gates: `make poc test runtime` exit 0; `repo_guard.py tree` clean.
