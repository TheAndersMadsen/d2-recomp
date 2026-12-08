# GAMEEXE_WIDEN4 — widen round 4: +96 bodies, the first DIVERGED-free round

[GAMEEXE_WIDEN3.md](GAMEEXE_WIDEN3.md) round 4 (wave-44 succession brief;
same harness, seeds 0–3, jobs 3, no cache) — first round under **all
landed policies**: fixed comparator (glm2-compare-fixes), astra
`--prefix 20001`, and the flag-policy record-time flag self-consistency
check (UNSAT lifted flag records → `record-artifact`, a proof — not a
weakening). Wrapper sha256 `3006113ef605…` (identical to round 3);
lifter/runtime snapshot `c5632f10a423` + `c72faea927e2` (fallback). No
boot, no git writes, `priv/` read-only; artifacts under gitignored `build/`.

## Stratified selection (frozen census, chained --exclude over ALL priors)

Census `7f42b4c2596a` (13,048 fns); chained `--exclude` of every prior
gameexe corpus (24 + 96 + 26 + 96 + 96 = **316 unique priors** — widen1∩
float overlap 22), four deterministic invocations chaining earlier
round-4 strata. Exports: 4 filtered batches of 24 off ONE Ghidra project
(113 s analysis; removed at lane close); prepared 96 fns / 88 leaves /
35,468 ops / **42 distinct ops** / 371 import slots / 7 BRANCHIND
resolved; the IJL11.DLL meta note reproduces (cosmetic).

| stratum | select flags | shape |
|---|---|---|
| float | `--count 32 --float-count 32 --max-insns 600` | **float pool TRUE zero at both bounds (round 3 exhausted it) → `float-reserved 0 of 0`; all 32 controls** |
| small | `--count 24 --max-insns 48` | 24 leaves, 2–48 insns |
| medium | `--count 32 --max-insns 200` | 32 leaves ≤200 insns |
| non-leaf | `--count 0 --nonleaf 6 --nonleaf-float 2 --max-insns 200` | 6 stubbed-call bodies + **2 NON-LEAF FLOAT-HINTED** (pool 139) |

## Result — verdict × stratum (merged: fp80 primary + binary64 fallback)

| stratum | rows | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | RECORD-ARTIFACT | DIVERGED |
|---|---|---|---|---|---|
| float (32 binary64 controls) | 32 | 28 | 3 | 1 | 0 |
| small | 24 | 21 | 3 | 0 | 0 |
| medium | 32 | 30 | 2 | 0 | 0 |
| non-leaf (incl. 2 float-hinted) | 8 | 7 | 1 | 0 | 0 |
| **round-4 total** | **96** | **86 (89.6%)** | **9** | **1** | **0** |

Primary run: 86 pass / 0 fail / 9 untriaged-liveness / 1 record-artifact
(wall 8.7 s; coverage mean 55.6%); fallback `--only-failed --merge` (10
rows re-tested binary64): no recovery. The leaf float hint carries no
evidence (pool 0/0) — the float frontier is again NON-LEAF: `0x0050a9a0`
(55 real float ops) lifted fp80-standalone, **passed 4/4 seeds**;
`0x006af315` `___mtold12` untriaged-liveness (seed-2 UNSAT record folded
under). Cumulative gameexe (rows; **frozen** verdict sets):

| section | rows | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED | UNSUPPORTED-OPS |
|---|---|---|---|---|---|
| gameexe114d (corpus 24, fixed cmp) | 24 | 21 | 3 | 0 | 0 |
| gameexe114dfloat | 26 | 22 | 3 | 1 | 0 |
| gameexe114d-widen (round 1) | 96 | 84 | 6 | 2 | 4 |
| gameexe114d-widen2 (round 2) | 96 | 89 | 4 | 3 | 0 |
| gameexe114d-widen3 (round 3) | 96 | 88 | 5 | 3 | 0 |
| gameexe114d-widen4 (this round) | 96 | 86 | 9 | 0 | 0 |
| **total** | **434** | **390 (89.9%)** | **30** | **9** | **4** |

(+1 round-4 RECORD-ARTIFACT — `scale.py report`'s summary header does not
list the new category yet (flag-policy PROPOSALS 1 carried), its detail
table does.) Frozen verdicts kept deliberately: per the flag-policy
lane's rerun, 8 of the 9 frozen DIVERGED are record-artifact class fresh;
widen1 `0x604fe0` now passes (fail=1: `0x69d0be`).

## The 10 non-pass rows, classified (0 DIVERGED; nothing to weaken)

- `0x00666e00` (float control) — **record-artifact**, seed 1 only:
  lifted record after `sub` @ `0x666e03` is UNSAT for its own operand
  images (CF/PF/SF required 0, record claims 1); seeds 0–7: 7 pass, s1
  artifact; at `--prefix 40001` the row crosses to untriaged-liveness —
  the astra boundary class verbatim. Classified by proof.
- 9 × **untriaged-liveness**: budget-bound seeds whose 20,001-snapshot
  prefix agrees except liveness-elided dead-flag images — leaves
  `0x004f71a0`, `0x006c72f0`, `0x006077c0`, `0x00607f60`, `0x004744b0`,
  `0x00605280`, `0x00605210` (exactly 20,000 — budget edge), `0x0044f930`
  (PF only, cov 100%), non-leaf `0x006af315`; three carry one
  proven-artifact seed folded underneath (artifact-log.jsonl: `0x006af315`
  s2, `0x00607f60` s0, `0x00605280` s1 — entry-prologue `sub` records).

## Reproduction (explicit opt-in; filtered exports only — as WIDEN3, with)

```sh
O=build/glm2-gameexe-widen4  # 4x scale.py select per the stratum table; each --exclude-chains
  # prior_all_entries.txt (the 316-entry union) + earlier round-4 strata; ONE Ghidra project
G=/tmp/opencode/ghidra-proj/widen4  # venv/install/jdk under $HOME/.local/share/ghidra-agent
GHIDRA_INSTALL_DIR=$G/ghidra_12.1.4_PUBLIC JAVA_HOME=$G/jdk $G/venv/bin/pyghidra \
  --project-path /tmp/opencode/ghidra-proj/widen4 --project-name d2r --verbose priv/game/1.14d/Game.exe \
  tools/ghidra/export_pcode.py $O/gameexe_widen4_b0_pcode.json $(cat $O/widen4_batch_0)  # + b1..b3
python3 tools/recomp/difftest/scale.py prepare --name gameexe114d-widen4 --pe priv/game/1.14d/Game.exe \
  --meta-json build/glm2-gameexe-corpus/gameexe_meta_raw.json \
  --pcode-json $O/gameexe_widen4_b{0,1,2,3}_pcode.json --out $O/gameexe114d-widen4
# wrapper: gameexe_float_corpus_test.write_wrapper; R() = run.py --funcs leaf:all,nonleaf:all
#   --seeds 4 --jobs 3 --cache-dir "" --prefix 20001 …
R --workdir $O/widen4-run1 --lifter $O/pcodelift_fp80.py --report $O/widen4-run1/report.json
R --workdir $O/widen4-run2-fallback --only-failed $O/widen4-run1/report.json \
  --verdicts fail,flags,lift-trap,lift-error,compile-error,driver-error,record-artifact,untriaged-liveness \
  --merge --report $O/widen4-run2-fallback/report.json   # probes: 0x00666e00 --seeds 8; --prefix 40001
# roll-up: scale.py report over all SIX report.json paths (as round 3 + widen4) -> $O/widen4_tables.md
```
## Tests + honesty

`tests/glm_wave2/gameexe_widen4_test.py` (12 fast tests): true-zero
float-pool spilling, chained-exclude disjointness, nonleaf+nonleaf-float
composition, determinism, 4×24 batch partition, wrapper mode routing, +
SKIP-not-fail artifact checks (disjointness from all FIVE priors,
stratum shapes incl. the 2 nonleaf-float slots and the zero-hint float
stratum, jsonl↔selection with real-float rows exactly {0x50a9a0},
merged verdicts 86/9/1/0 + the `--prefix 20001` policy pin, probes).
Honesty: 412 of 13,048 gameexe functions covered across rounds (leaves +
isolated non-leaf bodies; not boot evidence); the roll-up double-counts
the 22 widen1∩float overlaps; the leaf float frontier is closed — future
float evidence lives in the 137-candidate nonleaf-float pool.
