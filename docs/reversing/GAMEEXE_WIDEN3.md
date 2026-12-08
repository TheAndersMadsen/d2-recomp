# GAMEEXE_WIDEN3 — widen round 3: +96 bodies, first non-leaf-float rows

[GAMEEXE_WIDEN2.md](GAMEEXE_WIDEN2.md) round 3 (wave-44 succession brief;
same harness, seeds 0–3, jobs 3, no cache) — new: the
**fixed comparator** (glm2-compare-fixes) and the **astra `--prefix 20001`
recipe** (20,000-snapshot prefix checks hit record artifacts; 20,001
re-classifies). Wrapper `5fa09b369c29` (fp80-standalone / binary64
per function; sha256 `3006113ef605…`) + stock `760a5363fb8f` fallback. No
boot, no git writes, `priv/` read-only; artifacts under gitignored
`build/glm2-gameexe-widen3/`.

## Stratified selection (frozen census, chained --exclude over ALL priors)

Census `7f42b4c2596a` (13,048 fns); chained `--exclude` of every prior
gameexe corpus (24 + 96 + 26 + 96 = **220 unique priors**), four
deterministic invocations, each also excluding earlier round-3 strata:

| stratum | select flags | shape |
|---|---|---|
| float | `--count 32 --float-count 32 --max-insns 600` | **3 float-hinted (bound raised 200→600 to reach the last hints: `__ld12cvt`/`__ld12tod`×2, 517–518 insns — pool now exhausts to TRUE zero) + 29 controls** |
| small | `--count 24 --max-insns 48` | 24 leaves, 2–48 insns |
| medium | `--count 32 --max-insns 200` | 32 leaves ≤200 insns |
| non-leaf | `--count 0 --nonleaf 6 --nonleaf-float 2 --max-insns 200` | 6 stubbed-call bodies + **2 NON-LEAF FLOAT-HINTED** (first use of the callee-stubs knob; pool 139) |

Exports: 4 entry-filtered batches of 24 off ONE Ghidra project (110 s
analysis; batches 1–3 re-ran in 3–5 s; removed at lane close); prepared
96 fns / 88 leaves / 56,918 ops / **48 distinct ops** / 371 import slots.

## Result — verdict × stratum (merged: fp80 primary + binary64 fallback)

| stratum | rows | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED | UNSUPPORTED-OPS |
|---|---|---|---|---|---|
| float (2 fp80 + 30 binary64 controls) | 32 | 28 | 2 | 2 | 0 |
| small | 24 | 24 | 0 | 0 | 0 |
| medium | 32 | 29 | 2 | 1 | 0 |
| non-leaf (incl. 2 float-hinted) | 8 | 7 | 1 | 0 | 0 |
| **round-3 total** | **96** | **88 (91.7%)** | **5** | **3** | **0** |

Primary run: 88 pass / 3 fail / 5 untriaged (coverage mean 51.4%). Only
2 rows carry real float p-code: the 3 deep hinted leaves lift binary64
and pass (hint mnemonic only) — the float frontier moved NON-LEAF:
`0x00473470` (fp80) VERIFIED-IDENTICAL under seeded stubs **and** the
pin=0 regime (8/8 seeds each; first non-leaf-float evidence on the
monolith); `0x00604df0` (100 float ops) ran a 16,873-snapshot budget
prefix with zero arithmetic divergence → untriaged-liveness. Fallback: no
recovery (all 3 binary64 rows); non-leaf 7/8 (19/24 across rounds).
Cumulative gameexe (rows; 316 unique entries — the 22 widen1∩float
overlaps carry two verdict sets; the corpus row quotes the
compare-fixes rerun):

| section | rows | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED | UNSUPPORTED-OPS |
|---|---|---|---|---|---|
| gameexe114d (corpus 24, fixed comparator) | 24 | 21 | 3 | 0 | 0 |
| gameexe114dfloat | 26 | 22 | 3 | 1 | 0 |
| gameexe114d-widen (round 1) | 96 | 84 | 6 | 2 | 4 |
| gameexe114d-widen2 (round 2) | 96 | 89 | 4 | 3 | 0 |
| gameexe114d-widen3 (round 3) | 96 | 88 | 5 | 3 | 0 |
| **total** | **338** | **304 (89.9%)** | **21** | **9** | **4** |

## The 3 DIVERGED rows, reduced + classified (no comparator change)

All three repeat the **comparator-suspect record-artifact** class (widen1
`0x4b7180`, widen2 `0x6082e0`): budget-cut seeds, pure-function flag
images; moving the prefix budget moves *which* seeds fail:

- `0x0047f8c0` (float control) seed 0: `xor esi,esi` @ `0x47f8c4` —
  lifted record CF1/PF0/ZF0/OF1 after a self-forced zero (its own ZF
  image is `ESI==0` post-XOR: UNSAT for ANY input); at `--prefix 40001`
  the seed crosses to untriaged-liveness — the astra class verbatim.
- `0x00607480` (medium) seed 1: entry-prologue `sub esp,0x14` @ `0x607483`
  — lifted record CF1/ZF1/OF1 (ZF=1 ⇒ ESP=0x14 ⇒ CF=OF=0: UNSAT); sweep
  0–7: s1 fails at 20001, s5 at 40001; 1/8 each budget.
- `0x004f7850` (float control) seeds 2+6: `shl eax,cl` @ `0x4f786c` —
  PF/ZF/SF pure functions of the result; records mutually exclusive;
  s2 resolves at 40001, s6 appears; 2/8 → 1/8 seeds.

Extended seeds 4–7 (evidence only): `0x006b0d90`, `0x0064cc30` all-pass;
`_strncpy 0x00687330` 2 pass + 2 untriaged; `0x006c8c80` (all-untriaged at
0–3) a seed-5 same-class artifact (`sub esp,0x8` @ `0x6c8c83`, PF flip);
`0x00604df0` s7 inconclusive (budget cut in-window); the carried widen1
prefix_check/first_divergence audit covers these.

## Reproduction (explicit opt-in; filtered exports only)

```sh
O=build/glm2-gameexe-widen3  # 4x scale.py select per the stratum table; each --exclude-chains gameexe_entries.txt + widen/float/widen2 all_entries.txt
$GHIDRA_VENV/bin/pyghidra --project-path /tmp/opencode/ghidra-proj/widen3 --project-name d2r --verbose priv/game/1.14d/Game.exe tools/ghidra/export_pcode.py $O/gameexe_widen3_b0_pcode.json $(cat $O/widen3_batch_0)  # + b1..b3 (project reused)
python3 tools/recomp/difftest/scale.py prepare --name gameexe114d-widen3 --pe priv/game/1.14d/Game.exe --meta-json build/glm2-gameexe-corpus/gameexe_meta_raw.json --pcode-json $O/gameexe_widen3_b{0,1,2,3}_pcode.json --out $O/gameexe114d-widen3
R() { python3 tools/recomp/difftest/run.py --pcode $O/gameexe114d-widen3/gameexe114d-widen3_pcode.jsonl --meta $O/gameexe114d-widen3/gameexe114d-widen3_meta.json --pe $O/gameexe114d-widen3/inputs/Game.exe --funcs leaf:all,nonleaf:all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001 "$@"; }
R --workdir $O/widen3-run1 --lifter $O/pcodelift_fp80.py --report $O/widen3-run1/report.json
R --workdir $O/widen3-run2-fallback --only-failed $O/widen3-run1/report.json --merge
# probes: --funcs 0x004f7850,0x00607480,0x0047f8c0 --seeds 8 --prefix {20001,40001}; --funcs 0x00473470 --stub 0x40b330=0 … (6 pins) --seeds 8
python3 tools/recomp/difftest/scale.py report gameexe114d=build/glm2-compare-fixes/gameexe-run1/report.json gameexe114dfloat=build/glm2-gameexe-float/float-run2-fallback/report.json gameexe114d-widen=build/glm2-gameexe-widen/widen-merged-fp80/report.json gameexe114d-widen2=build/glm2-gameexe-widen2/widen2-run2-fallback/report.json gameexe114d-widen3=$O/widen3-run2-fallback/report.json --md $O/widen3_tables.md
```

## Tests + honesty

`tests/glm_wave2/gameexe_widen3_test.py` (11 fast tests): raised-bound
hint sweep + true-zero exhaustion, chained-exclude disjointness,
nonleaf+nonleaf-float composition, determinism, 4×24 batches, wrapper
mode routing, + SKIP-not-fail artifact checks (disjointness from all
FOUR priors, stratum shapes incl. the 2 nonleaf-float slots, jsonl↔
selection with real-float rows {0x473470, 0x604df0}, merged verdict
counts + the `--prefix 20001` policy pin; probe reruns). Honesty: 316 of
13,048 gameexe functions covered across rounds (leaves + isolated
non-leaf bodies, callees stubbed/pinned; not boot evidence); the float
hint is a mnemonic heuristic — the leaf hint picks carry NO float
p-code, so round 3's fp80 evidence is the 2 nonleaf-float rows; the
roll-up double-counts the 22 overlap entries; the 20001-prefix policy is
the headline — the 40001 probe is evidence only.
