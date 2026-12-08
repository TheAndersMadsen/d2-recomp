# D2CLIENT_MODULE_DIFFTEST — D2Client.dll as the difftest corpus's sixth module

Lane glm2-d2client-difftest (wave-44 bench #47): the module-agnostic
differential harness pointed at D2Client.dll — the client-side
render/input module — beyond Game.exe, DSETUP (40), Storm (179),
D2Game (114) and D2Common (280): **64 new rows** (`d2client-w1`), a
first D2Client stratum; sandbox reflink (sha256 `f9cb265e6bda…` == priv).

**1.14d provenance.** `priv/game/1.14d/` ships no D2Client.dll (no
MANIFEST row) and both 1.14d patch installers carry zero D2Client
patch.lst targets (tools/intake.py scan: 1153 + 215 lines, 0 bad) — a
1.14d install runs the base-install 1.14b bytes verified here (the
storm/d2game/d2common finding, now four DLLs wide).

**Selection (frozen pre-run; the d2common-w1 recipe, band sized to the
module).** D2Client.dll 1.14b: image base 0x6fad0000, ordinal base
10001, 4 export slots — ALL code-bearing, 1 named export
("QueryInterface"), zero empty slots; census 2,845 functions / 874
thunks / 327 leaves. Only 4 ordinal slots exist, so census leaves carry
the corpus: ord_leaf = ALL 2 leaf ordinals, ord_call = ALL 2 non-leaf
ordinals, small/medium/leafwide/nonleaf = 12+12+24 leaves ≤48/≤200/≤400
+ 12 non-leaves ≤200 (no float, no computed jump). Prepared: 64 bodies
/ 24,333 ops / 39 distinct ops; 1,146 imports validated; 35 BRANCHIND
resolved (157 targets, 5 functions).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **62 (96.9%)** |
| UNTRIAGED-LIVENESS (named) | 2 |
| RECORD-ARTIFACT | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **2/2**, ord_call **2/2**, small **12/12**,
medium **12/12**, leafwide **22/24**, nonleaf **12/12**; mean pass
coverage 64.5% (14 rows at 100%), op coverage 39/39 distinct ops, 57/64
rows run a seed to end. Static-CRT `_strncpy`+`_strchr` verified;
biggest row `FUN_6fba09bf` (1,840 ops) verified.

**The two budget-edge rows, named.** Both leafwide, both the standard
prefix dead-flag class (LIFTER.md §11 elisions; zero pc/register/write/
call differences — prefix agrees except flag images): `0x6fb9af70` (a
16-site switch dispatcher; seed 2 folds a CF/PF/SF/ZF dead-write
prefix, 3 seeds complete clean) and `0x6fb9e740` (seeds 0/3 fold
CF/OF/PF/SF/ZF and PF/SF/ZF, 2 seeds complete clean). Doubled-budget
probe (`--seeds 8 --prefix 40001`): ALL 16 seeds stay pass /
untriaged-liveness; none exits the classified classes. Reruns
run2/run3 == run1 (64/64 verdicts AND per-seed outcomes).

## Delta vs the combined corpus

| scope | rows | VERIFIED | VD | UNTRI | RA | DIV | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (17 families) | 958 | 892 | 22 | 31 | 11 | 1 | 1 | 0 |
| d2common-w1 (post-canonical) | +280 | +273 | 0 | +4 | +2 | +1 | 0 | 0 |
| d2client-w1 (this lane) | +64 | +62 | 0 | +2 | 0 | 0 | 0 | 0 |
| combined after | **1302** | 1227 | 22 | 37 | 13 | 2 | 1 | 0 |

Zero overlap possible: every family is a distinct module/selection; the
canonical snapshot does not yet fold d2common-w1 (refresh = its NEXT).

Reproduce: `build/glm2-d2client-difftest/` — census (project
`d2client114b-b44`), `select_d2client.py` -> filtered export,
`scale.py prepare --name d2client`, `run.py --funcs all --seeds 4 --jobs
3 --cache-dir "" --prefix 20001` (runs 1-3), `probe-seeds8`, `scale.py
report`. Isolated bodies under the harness stub policy; a first stratum
of a 2,845-function module, not a whole-module claim. Gates: suite (16
tests) + `make poc test runtime` + `repo_guard tree` — all green.
