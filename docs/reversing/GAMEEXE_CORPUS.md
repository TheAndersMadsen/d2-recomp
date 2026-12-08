# GAMEEXE_CORPUS — the 1.14d Game.exe monolith as the 4th differential module

[DIFFTEST_SCALE.md](DIFFTEST_SCALE.md) (DSETUP, Storm, stormcrypto) is
extended with the actual recompilation target: the 1.14d `Game.exe`
monolith (`gameexe114d`; PE32, base `0x400000`, entry `0x282985`). Same
harness, seeds, categories; lifter/oracle unchanged.

## Result — 4-module roll-up

| module | functions | seeds | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED-FLAGS | UNSUPPORTED-OPS |
|---|---|---|---|---|---|---|
| dsetup + storm + stormcrypto (prior 3 modules) | 78 | 312 | 77 | 1 | 0 | 0 |
| **gameexe114d (Game.exe 1.14d)** | **24** | **96** | **19** | **3** | **1** | **1** |
| **total** | **102** | **408** | **96 (94.1%)** | **4** | **1** | **1** |

**102 functions / 96 verified-identical across 4 modules; 0 DIVERGED.**
Per module: dsetup 39/1, storm 20/0, stormcrypto 18/0, gameexe114d
19/3/1/1 in the column order above. Op-type coverage stays 100% per module:
all 35 distinct P-code ops the gameexe export emits occur in at least one
VERIFIED-IDENTICAL function (18,497 p-code ops exported); mean oracle insn
coverage of the 19 passing functions 48.8%.

## Selection (new: census mode + banding; never a whole-binary export)

The monolith has 13,048 recovered functions (86 thunks); its full P-code
is off-limits (gigabytes). Two additions keep every export
function-filtered: `export_pcode.py --census` emits per-function FACTS
only (entry, size, insn count, call-flow facts, float hint, cheap leaf
rule; no P-code), and `scale.py select` reduces a census to candidates:
non-thunk, census-leaf, <= 200 insns, no float hint; the entry range is
banded into `--count` equal-width bands, each contributing its BIGGEST
candidate (op coverage scales with body size; entry breaks ties),
unfilled bands rest-fill biggest-first; deterministic. Rationale: pool
2,067 qualifying leaves; bands 24/24 (spread `0x413f30`–`0x6c8da0`,
35–200 insns); rejected 86 thunks, 10,832 non-leaf, 21 over the insn
bound, 42 float-hinted; index.py's p-code leaf rule confirms 24/24
leaves after prepare.

## Corpus (verdicts per function; 4 seeds each, seeds 0–3)

VERIFIED-IDENTICAL (19; oracle insn coverage 7–98%, mean 48.8%):

| entry | ops | entry | ops | entry | ops | entry | ops |
|---|---|---|---|---|---|---|---|
| `0x00413f30` | 2445 | `0x004502a0` | 292 | `0x00474c00` | 912 | `0x0047e8b0` | 337 |
| `0x004b2250` | 70 | `0x004bea50` | 402 | `0x004e0370` | 204 | `0x004f7580` | 810 |
| `0x00524540` | 1290 | `0x00533a70` | 623 | `0x0054e2a0` | 379 | `0x0056c8e0` | 497 |
| `0x005a0930` | 380 | `0x005be020` | 638 | `0x005bfda0` | 508 | `0x005e0390` | 165 |
| `0x0063b340` | 682 | `0x006540c0` | 601 | `0x006735f0` | 1167 | | |

Classified (5):

| entry | ops | verdict | note |
|---|---|---|---|
| `0x0042d700` | 2302 | untriaged-liveness | dead flags CF/PF/SF/ZF |
| `0x00607060` | 1532 | untriaged-liveness | dead flags CF/OF/PF/SF/ZF |
| `0x0061bee0` | 335 | flags (DIVERGED-FLAGS) | imul undefined SF, below |
| `0x006ab0f7` `__RoundMan` | 800 | untriaged-liveness | dead flags CF/OF/PF/SF/ZF |
| `0x006c8da0` | 1126 | lift-trap (UNSUPPORTED-OPS) | #DE pairing gap, below |

## The five non-verified rows, root-caused

- **3 x UNTRIAGED-LIVENESS** (`__chkstk` family): budget-bound seeds
  whose prefix agrees except liveness-elided dead flag images; completed
  seeds pass. Seeds 4–7: `__RoundMan`/`0x0042d700` gain passes only; `0x00607060`
  seed 7 cuts off on an unwitnessed live CF/ZF boundary.
- **FUN_006c8da0 — UNSUPPORTED-OPS, a comparator string gap, not a lift
  defect**: seed 2 hits a real `div` by zero — oracle `exc:0` (#DE) at
  `0x006c8df3`, lifted divide-by-zero trap at the SAME pc; the pairing
  rule never runs because an earlier `classify` branch greps `"by zero"`
  while the runtime emits `divide-by-zero` (2 of 8 seeds). One-string fix in compare.py — PROPOSAL (difftest-recover's file).
- **FUN_0061bee0 — DIVERGED-FLAGS, imul-undefined SF behind a benign
  elision**: seed 2 completes ok/ok (registers, memory equal) with final
  SF differing. Lockstep: (a) the entry `add [eax+0x8],1`'s ZF/SF writes
  are elided as dead (LIFTER.md §11) — transient images nothing
  consumes; (b) the `imul` at `0x0061bfb3` leaves SF/ZF/PF undefined
  (p-code: only CF/OF; the oracle's model writes SF=1). `undef_only`
  cannot fire: `first_divergence` breaks at (a) and never re-masks (b).
  Seeds 4–7 all pass — seed artifact of undefined-flag modelling. Proposal: walk
  past flag-image-only differences so `undef_only` survives benign elisions.

## Reproduction (explicit opt-in; filtered exports only, never whole-Game.exe)

```sh
sh tools/ghidra/run_headless.sh -k gameexe114d-g44 priv/game/1.14d/Game.exe tools/ghidra/export_pcode.py \
  --census build/glm2-gameexe-corpus/gameexe_census.json   # 1. census: first run = import+analysis (~80 s)
python3 tools/recomp/difftest/scale.py select --census build/glm2-gameexe-corpus/gameexe_census.json \
  --count 24 --max-insns 200 --out build/glm2-gameexe-corpus/gameexe_entries.txt
sh tools/ghidra/run_headless.sh -k gameexe114d-g44 priv/game/1.14d/Game.exe tools/ghidra/export_pcode.py \
  build/glm2-gameexe-corpus/gameexe_b0_pcode.json $(cat build/glm2-gameexe-corpus/gameexe_batch_00)  # + _b1/_b2
python3 tools/recomp/difftest/scale.py prepare --name gameexe114d --pe priv/game/1.14d/Game.exe \
  --pcode-json build/glm2-gameexe-corpus/gameexe_b{0,1,2}_pcode.json \
  --meta-json build/glm2-gameexe-corpus/gameexe_meta_raw.json --out build/glm2-gameexe-corpus/gameexe114d
python3 tools/recomp/difftest/run.py --pcode build/glm2-gameexe-corpus/gameexe114d/gameexe114d_pcode.jsonl \
  --meta build/glm2-gameexe-corpus/gameexe114d/gameexe114d_meta.json \
  --pe build/glm2-gameexe-corpus/gameexe114d/inputs/Game.exe \
  --funcs leaf:all --seeds 4 --jobs 3 --cache-dir "" --workdir build/glm2-gameexe-corpus/gameexe-run1
python3 tools/recomp/difftest/scale.py report dsetup=build/glm2-difftest-recover/dsetup-recover-run{1,2}/report.json \
  storm=build/glm2-difftest-recover/storm-recover-run1/report.json \
  stormcrypto=build/glm2-difftest-recover/stormcrypto-run1/report.json \
  gameexe114d=build/glm2-gameexe-corpus/gameexe-run1/report.json --md build/glm2-gameexe-corpus/corpus_tables.md
```

## Provenance + limitations

Game.exe on disk 3,618,792 B `631066c1649c4ea9…` (agrees with
`priv/game/1.14d/MANIFEST.txt`; `priv/manifest.json` records `f860b412…`
at the same size — stale entry, flagged to its owner; this corpus used the
on-disk bytes). census.json `7f42b4c2596a72ff…`; batches
`a26545a2…`/`57bbf51d…`/`4396f533…` (11 BRANCHIND, all resolved); jsonl
`4f68d5b2652a51a3…`; lifter/runtime hash `38449c85fd63`. IAT labels:
368/371 agree (3 IJL11.DLL name-vs-ordinal differences; VAs agree).
Honesty: leaf-only slice — 24 of 2,067 qualifying leaves (24 of 13,048
functions); the non-leaf majority (10,832 + 86 thunks) is future work.
Isolated bodies under the harness's stub policy; not boot/gameplay
evidence — no boot was run, `priv/` stayed read-only. The float hint is
a mnemonic heuristic: 42 float-hinted leaves excluded, not verified; the
200-insn bound excludes 21 leaves. Blizzard-derived artifacts stay under
gitignored `build/glm2-gameexe-corpus/` (+ throwaway Ghidra project
`/tmp/opencode/ghidra-keep/gameexe114d-g44`, removed at lane close).
