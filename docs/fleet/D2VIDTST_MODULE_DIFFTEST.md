# D2VIDTST_MODULE_DIFFTEST — the video-test module as the difftest corpus's sixteenth module

Lane glm2-d2vidtst-difftest (wave-44 bench): the module-agnostic
differential harness pointed at the video-test module (display-mode
testing / renderer validation helpers) — **44 new rows** (`d2vidtst-w1`),
the corpus's **22nd distinct PE** (sandbox reflink sha256
`4143fef1a244eee8…` == priv).

**Provenance headline: there is NO D2VidTst.dll.** The 1.14b PC-100x
base install ships the module as **D2VidTst.exe** (163,840 B) — an EXE
(characteristics DLL bit CLEAR), image base 0x400000, entrypoint
`0x406c4e`, importing Storm/Fog/DDRAW/USER32/GDI32/KERNEL32/ADVAPI32.
`priv/game/1.14d/` lists no D2VidTst anything in its MANIFEST and both
1.14d patch installers carry zero vidtst patch.lst targets
(tools/intake.py scan: 1153 + 215 lines, 0 bad) — a 1.14d install runs
the unpatched base-install 1.14b bytes verified here (carryover x15).

**The module shape (family-first extreme).** D2VidTst.exe has **no
export directory at all** (export RVA 0; Ghidra's sole external entry
is the PE entry itself) — the recipe's first ZERO-ordinal module.
Census 262 functions / 12 thunks / 51 leaves (29 float/computed-jump/
over-400 bodies excluded, no-float w1 rule).
**Selection (frozen pre-run; d2glide-w1 recipe minus ordinals).** Both
ordinal strata EMPTY by construction; the census strata alone clear the
≥40-row bar: small 12 (leaves ≤48) / medium 12 (leaves ≤200) /
**nonleaf 20** (raised 16→20; 0+0+12+12+20 = 44).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **41 (93.2%)** |
| UNTRIAGED-LIVENESS (named) | 3 |
| RECORD-ARTIFACT (FLAG_POLICY) | 0 (1 RA seed inside a UL row) |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: small 12/12, nonleaf 18/20, medium 11/12; mean pass
coverage 65.2% (9 rows at 100%), op coverage 39/39 distinct ops, 37/44
run a seed to function end; static-CRT `_strcmp`/`_strlen`/
`__aulldiv`/`__aullrem` verified. **The 3 non-pass rows** (budget-edge
dead-flag class, LIFTER.md §11, stream identical): `_strncpy
0x406b50` (medium; seed 2, full 20001-insn prefix) and `_memset
0x40a890` (medium; seeds 0/1, 24/37-insn windows) — **the recurring
CRT pair, budget-edge fifth module wide** (D2Win, Fog, D2Glide, D2Net,
now D2VidTst) — plus `FUN_0040e15a` (nonleaf; seed 1 the FLAG_POLICY
UNSAT-`sub`-record class after `0x40e15d`; seed 2 a 19054-insn prefix;
seeds 0/3 pass). Reruns `d2v1-run2/-run3` == run 1 on all 44 verdicts
AND per-seed outcomes. Probe (24 seed-pairs, `--seeds 8 --prefix
40001`, deterministic ×2): zero flags/lift-trap; one honest finding —
`_strncpy` seed 2 **exits its class**, a PF-image divergence right
after `0x406b76` (the D2Glide PF-flip shape); `_memset` gains 4 UL
seeds.

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 40-family table (CANONICAL_CORPUS_REPORT.md, refresh-4) | 3760 | 3564 | 48 | 93 | 38 | 11 | 2 | 4 |
| d2vidtst-w1 (this lane) | +44 | +41 | 0 | +3 | 0 | 0 | 0 | 0 |
| combined after | **3804** | 3605 | 48 | 96 | 38 | 11 | 2 | 4 |

Post-refresh same-PE widenings (d2glide-w2, d2net-w2, d2gdi-w2) are NOT
folded (canonical refresh lanes' job). Reproduce in
`build/glm2-d2vidtst-difftest/`: census (project `d2vidtst114b-b44`) ->
`select_d2vidtst.py` -> `scale.py prepare --name d2vidtst` -> `run.py
--funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1-3)
-> `scale.py report`; probe `--seeds 8 --prefix 40001` (+ `probe-r2`).
Isolated bodies; first stratum. Gates: `make poc test runtime` +
`python3 tools/repo_guard.py tree` green.
