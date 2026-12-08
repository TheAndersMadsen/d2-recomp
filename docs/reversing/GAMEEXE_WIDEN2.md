# GAMEEXE_WIDEN2 — widen round 2: +96 leaves, the float leaf pool exhausted

[GAMEEXE_WIDEN.md](GAMEEXE_WIDEN.md) round 2, per the wave-44 succession
brief. Same harness, seeds 0–3, jobs 3, `--cache-dir ""`; lifter/runtime
wrapper snapshot `1e97f9159767` (per-function x87: fp80-standalone for
float-op rows, binary64 otherwise — the float lane's generated wrapper)
+ stock `7b4f2857b122` fallback. No boot, no git writes, `priv/` read-only;
artifacts stay under gitignored `build/glm2-gameexe-widen2/`.

## Stratified selection (frozen census, chained --exclude over ALL priors)

Census `7f42b4c2596a` (13,048 fns). Chained `--exclude` of every prior
gameexe corpus: 24 + 96 + 26 entries = **124 unique priors** (round-1
widen and float overlap on 22 entries — both lanes selected concurrently;
the union is excluded, so round 2 is disjoint from everything). Four
deterministic invocations, each also excluding earlier round-2 strata:

| stratum | select flags | picks | shape |
|---|---|---|---|
| float | `--count 32 --float-count 32 --max-insns 200` | 32 | **27 float-hinted (pool exhausted — every remaining hinted leaf ≤200 insns) + 5 controls** |
| small | `--count 24 --max-insns 48` | 24 | leaves 2–48 insns |
| medium | `--count 32 --max-insns 200` | 32 | leaves ≤200 insns |
| non-leaf | `--count 0 --nonleaf 8 --max-insns 200` | 8 | stubbed-call bodies, no computed jumps |

Exports: 4 entry-filtered batches of 24 (ONE Ghidra project
`/tmp/opencode/ghidra-proj/widen2` paid the analysis once; removed at lane
close). Prepared: 96 fns / 88 leaves / 29,587 ops / **52 distinct ops**
(round 1: 49 — three op types first exercised here) / 371 import slots /
1 BRANCHIND (resolved); the IJL11.DLL name-vs-ordinal meta note reproduces
(cosmetic, carried proposal).

## Result — verdict × stratum (merged: fp80 primary + binary64 fallback)

| stratum | rows | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED | UNSUPPORTED-OPS |
|---|---|---|---|---|---|
| float (22 fp80 + 10 binary64 controls) | 32 | 31 | 0 | 1 | 0 |
| small | 24 | 24 | 0 | 0 | 0 |
| medium | 32 | 29 | 2 | 1 | 0 |
| non-leaf | 8 | 5 | 2 | 1 | 0 |
| **round-2 total** | **96** | **89 (92.7%)** | **4** | **3** | **0** |

Primary (fp80 on float-op rows): 84 pass / 7 fail / 4 untriaged / 1
lift-trap, coverage mean 64.9%; `run.py --only-failed --merge` re-lifted
the 8 non-untriaged rows binary64 and recovered **all 5 float-hurt rows**
(4 fnstsw DT-010 + 1 fp80 static trap) → merged 89 pass, coverage mean
66.9%, 28 fns at 100%. Float-op rows: fp80 exact arithmetic passed 17/22
outright — 0 arithmetic divergences again; all 22 pass after fallback.
Controls: 67/74 pass (all 7 non-pass rows are control rows). Non-leaf 5/8
(12/16 across both rounds). Cumulative gameexe (rows; 220 unique entries —
the 22 widen1∩float entries carry two verdict sets each: 14 pass/pass,
3 pass only binary64, `0x69d0be` fails only in float, `0x4b7180` fails
only in widen1, 3 untriaged twice):

| section | rows | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED (fail+flags) | UNSUPPORTED-OPS |
|---|---|---|---|---|---|
| gameexe114d (corpus 24) | 24 | 19 | 3 | 2 | 1 |
| gameexe114dfloat | 26 | 22 | 3 | 1 | 0 |
| gameexe114d-widen (round 1) | 96 | 84 | 6 | 2 | 4 |
| gameexe114d-widen2 (round 2) | 96 | 89 | 4 | 3 | 0 |
| **total** | **242** | **214 (88.4%)** | **16** | **8** | **5** |

## The 7 non-pass rows, root-caused

DIVERGED (3 — all the round-1 `0x4b7180` class: entry-prologue
`sub esp,imm` record artifacts; CF/SF/ZF/OF/PF of `sub` are pure functions
of the agreed operands, so any expected≠got pair is a record artifact):
- `0x006082e0` (float-stratum control) seed 2 only: lifted-side record
  PF0/ZF1/OF1 is internally UNSATISFIABLE (ZF=1 ⇒ result 0 ⇒ PF=1); the
  oracle record matches the true flags of 0x8fffc−0x14. Seeds 4–7 pass.
  **Comparator-suspect** (lifted-side record).
- `0x00674920` (non-leaf) seed 2 only: single PF flip; truth (0xd4, four
  ones = even → PF=1) sides with the lifted record; the oracle-side record
  contradicts its own operands. Seeds 4–7 pass. **Comparator-suspect**.
- `0x00512930` (medium) seeds 0+5: mutually inconsistent records (seed 0:
  lifted PF1/ZF1/OF1 — OF=1 impossible for a `sub` with ZF=1; seed 5:
  CF1/SF1 vs truth CF0/SF0 at 0x8fff4); 4 further seeds budget-untriaged.
  **Comparator-suspect** (noisiest row, 2/8 seeds fail). No compare.py
  change made or proposed; the carried round-1 prefix_check/
  first_divergence audit proposal covers this path.

UNTRIAGED-LIVENESS (4; the landed policy's own count — budget-bound seeds
whose prefix agrees except liveness-elided dead-flag images): medium
`0x00606e40`, `0x00474a70`; non-leaf `0x005212d0`, `0x004a0320`.

UNSUPPORTED-OPS (0 merged): the one fp80 static trap, `0x00698750` —
`f2xm1` (CALLOTHER 105) on a 10-byte operand, the DOCUMENTED fp80
transcendental gap (binary64 fallback passes); not a FIST row.

## Reproduction (explicit opt-in; filtered exports only)

```sh
O=build/glm2-gameexe-widen2  # 4x scale.py select per the stratum table; each invocation
  # chains --exclude of gameexe_entries.txt, widen all_entries.txt, float_entries.txt
$GHIDRA_VENV/bin/pyghidra --project-path /tmp/opencode/ghidra-proj/widen2 --project-name d2r --verbose \
  priv/game/1.14d/Game.exe tools/ghidra/export_pcode.py $O/gameexe_widen2_b0_pcode.json $(cat $O/widen2_batch_0)  # + b1..b3
python3 tools/recomp/difftest/scale.py prepare --name gameexe114d-widen2 --pe priv/game/1.14d/Game.exe \
  --meta-json build/glm2-gameexe-corpus/gameexe_meta_raw.json \
  --pcode-json $O/gameexe_widen2_b{0,1,2,3}_pcode.json --out $O/gameexe114d-widen2
python3 -c "import sys; sys.path.insert(0,'tests/glm_wave2'); import gameexe_float_corpus_test as t; \
  from pathlib import Path; t.write_wrapper(Path('$O/pcodelift_fp80.py'))"
R() { python3 tools/recomp/difftest/run.py --pcode $O/gameexe114d-widen2/gameexe114d-widen2_pcode.jsonl \
  --meta $O/gameexe114d-widen2/gameexe114d-widen2_meta.json --pe $O/gameexe114d-widen2/inputs/Game.exe \
  --funcs leaf:all,nonleaf:all --seeds 4 --jobs 3 --cache-dir "" "$@"; }
R --workdir $O/widen2-run1 --lifter $O/pcodelift_fp80.py --report $O/widen2-run1/report.json
R --workdir $O/widen2-run2-fallback --only-failed $O/widen2-run1/report.json --merge  # merged report
python3 tools/recomp/difftest/scale.py report gameexe114d=build/glm2-gameexe-corpus/gameexe-run1/report.json \
  gameexe114dfloat=build/glm2-gameexe-float/float-run2-fallback/report.json \
  gameexe114d-widen=build/glm2-gameexe-widen/widen-merged-fp80/report.json \
  gameexe114d-widen2=$O/widen2-run2-fallback/report.json --md $O/widen2_tables.md
```

## Tests + honesty

`tests/glm_wave2/gameexe_widen2_test.py` (10 fast tests): float-pool
exhaustion spilling to controls, chained-exclude stratum disjointness,
non-leaf rules under excludes, determinism, 4×24 batch partition, wrapper
mode routing, + SKIP-not-fail artifact checks (disjointness from all three
priors, stratum shapes, jsonl↔selection, merged verdicts). Honesty: 220 of
13,048 gameexe functions covered (leaves + isolated non-leaf bodies, callees
stubbed; not boot/gameplay evidence); the float hint is a mnemonic heuristic
(27 hinted rows selected, 22 contain real float p-code); seeds 4–7 are
evidence only on the 3 DIVERGED rows; the 242-row roll-up double-counts the
22 overlap entries (kept as independent evidence, breakdown above); the
fp80 headline is the pre-registered per-function policy, not best-of-per-row.
