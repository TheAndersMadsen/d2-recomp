# GAMEEXE_FLOAT_CORPUS — float-hinted Game.exe leaves, verified differentially

[GAMEEXE_CORPUS.md](GAMEEXE_CORPUS.md) rejected float-hinted leaves because
the lifter had no float path; [DIFFTEST_FLOAT.md](DIFFTEST_FLOAT.md) landed
one (`--x87 fp80-standalone`, exact software fp80). This corpus is the
payoff: float-hinted census leaves, a 5th disjoint corpus section.

## Result — 5-section roll-up

| module | functions | seeds | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED | DIVERGED-FLAGS | UNSUPPORTED-OPS |
|---|---|---|---|---|---|---|---|
| dsetup + storm + stormcrypto (prior 3) | 78 | 312 | 77 | 1 | 0 | 0 | 0 |
| gameexe114d (monolith, non-float) | 24 | 96 | 19 | 3 | 0 | 1 | 1 |
| **gameexe114dfloat (this lane)** | **26** | **104** | **22** | **3** | **1** | **0** | **0** |
| **total** | **128** | **512** | **118 (92.2%)** | 7 | 1 | 1 | 1 |

**128 fns / 118 verified across 5 sections; the new section alone: 26 fns /
22 verified, 0 lift-traps in the final table**; pass coverage mean 66.1%.

## Selection — float reservation + disjointness (scale.py select)

New `select` flags: `--float-count N` reserves N slots for float-hinted
census leaves, the remainder = non-float control rows; `--exclude FILE`
skips entries already in earlier corpora. Pool: 2,043 non-float + 42
float-hinted leaves; rejected 86 thunks, 10,832 non-leaf, 21 over the
200-insn bound. Picked 26 = 14 float-hinted + 12 controls; post-export 12
of 26 contain real float p-code ops; 2 hints (`__statusfp`, `__clearfp` —
fnstsw readers) lift with none.

## Verdicts — float vs control rows

| group | rows | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | DIVERGED |
|---|---|---|---|---|
| float-op rows (lifted fp80-standalone) | 12 | 11 (92%) | 0 | 1 |
| control rows (lifted binary64) | 14 | 11 (79%) | 3 | 0 |

Float rows verify at least as well as controls. The fp80 primary passed
7/12 outright; the per-function fallback (`run.py --only-failed --merge`
with the stock lifter; merged meta carries both lifter hashes) recovered 4
more: 3 FIST rows trapped only by the fp80-mode FIST dataflow recognizer
and `FUN_00604fe0` (diverged in fp80 at `fnstsw`) — all pass in binary64.

### Precision findings (the expected interesting failures)

1. **Exact fp80 arithmetic is bit-identical to the reference:** 7/12 float
   rows passed in pure software-fp80 mode, zero divergences on any seed.
2. **Exactness exposed — and then resolved — the status-word gap the
   binary64 approximation masked.** `FUN_00604fe0`: fp80's
   `d2r_x87_sw_exact` diverged from reference `fnstsw` on sticky/TOP bits
   (EAX 0x…3000 vs 0x…3002 = DE set; 0x2900 vs 0x2920). RESOLVED by
   glm2-sw-exact: the spurious DE/PE bits came from fp80's FLD-widen and
   inexact `faddp` paths; the reference fnstsw surfaces no DE/PE/OE/UE
   and no IE on any op — the bridge now promotes only {IE, ZE} to the
   sticky ledger (docs/fleet/SW_EXACT.md). Row now passes 4/4 seeds;
   **float rows 12/12 verified outright.**
3. **The one DIVERGED row, reduced:** `FUN_0069d0be` seeds 0/4/6, one
   instruction — `fistp dword [esp+0xc]` @ `0x0069d0cf`; ST0 there is fp80
   `0x4410_8000000000000000` = +2^1041 (beyond even binary64 range).
   Reference stores the x87 **integer indefinite** 0x80000000 (out-of-range
   FISTP, IE sticky); the lifted binary64 ROUND→TRUNC fold stores
   0xFFFFFFFF — fp80 has the indefinite rule but its FIST recognizer
   (since landed — fist-recognizer). **Deep reduction (Astra,
   FLOAT_REDUCE_ASTRA.md):** row 0x604fe0 = the reference-gap class
   (post-bridge harness passes 4/4 — DE/PE spurious, resolved by the
   {IE,ZE} policy). Row 0x4b7180 = comparator **prefix-boundary policy
   limitation**: 20,000 snapshots fail → 20,001 crosses to
   untriaged-liveness with the comparator unchanged; corpus owner reruns
   integer seed 1 with `--prefix 20001` (stays untriaged). No lifter bug
   in either row.
   rejects this body's shape, binary64 lifts but the fold has no
   out-of-range guard. Verdict DIVERGED (lifter-emit gap, both modes);
   comparators untouched. FIST bodies are the fp80 frontier: 4/12 float
   rows hit the recognizer gap, 3 verify via binary64.

## Corpus (f = float-op row; entry / ops)

VERIFIED-IDENTICAL (22): `0x004142a0`f 258, `0x0047cc90`f 218, `0x0047cd00`f 231,
`0x004b93a0`f 231, `0x004b9da0`f 297, `0x004e4160`f 91, `0x0050c760`f 986,
`0x00604fe0`f 504, `0x00683006`f 257, `0x006b5cf0`f 169, `0x006b80a0`f 1027,
`0x004694a0` 430, `0x004795f0` 317, `0x004ddfd0` 444, `0x00512a50` 1126,
`0x0055d670` 319, `0x0057d760` 391, `0x005a78a0` 426, `0x0064aa60` 1272,
`0x006c7130` 884, `0x006adca6` __statusfp (f-hint) 320, `0x006adfbe` __clearfp (f-hint) 481.

| entry | name | ops | verdict | note |
|---|---|---|---|---|
| `0x0042d460` | FUN_0042d460 | 1855 | untriaged-liveness | dead CF/PF/SF/ZF |
| `0x00607b90` | FUN_00607b90 | 1527 | untriaged-liveness | dead CF/OF/PF/SF/ZF |
| `0x0067b9f0` | FUN_0067b9f0 | 953 | untriaged-liveness | dead CF/OF/PF/SF/ZF |
| `0x0069d0be` f | FUN_0069d0be | 189 | **DIVERGED** | fistp indefinite edge, finding 3 |

## Reproduction (opt-in; filtered exports only, never whole-Game.exe)

```sh
D=build/glm2-gameexe-float; P=$D/gameexe114dfloat
python3 tools/recomp/difftest/scale.py select --census \
  build/glm2-gameexe-corpus/gameexe_census.json --count 26 --float-count 14 \
  --max-insns 200 --exclude build/glm2-gameexe-corpus/gameexe_entries.txt --out $D/float_entries.txt
python3 -c "import sys; sys.path.insert(0,'tests/glm_wave2'); import gameexe_float_corpus_test as t; from pathlib import Path; t.write_wrapper(Path('$D/pcodelift_fp80.py'))"
sh tools/ghidra/run_headless.sh -k floatcorpus priv/game/1.14d/Game.exe tools/ghidra/export_pcode.py \
  $D/float_b0_pcode.json $(cat $D/float_batch_00)      # + _b1.._b3 (project reused)
python3 tools/recomp/difftest/scale.py prepare --name gameexe114dfloat \
  --pe priv/game/1.14d/Game.exe --pcode-json $D/float_b{0,1,2,3}_pcode.json \
  --meta-json build/glm2-gameexe-corpus/gameexe_meta_raw.json --out $P
run() { python3 tools/recomp/difftest/run.py --pcode $P/gameexe114dfloat_pcode.jsonl \
  --meta $P/gameexe114dfloat_meta.json --pe $P/inputs/Game.exe --seeds 4 --jobs 3 --cache-dir "" "$@"; }
run --funcs leaf:all --workdir $D/float-run1 --lifter $D/pcodelift_fp80.py --report $D/float-run1/report.json
run --only-failed $D/float-run1/report.json --merge --workdir $D/float-run2-fallback --report $D/float-run2-fallback/report.json
```

## Provenance + limitations

Game.exe on disk `631066c1…` (the monolith lane's frozen copy; stale
`priv/manifest.json` entry already flagged there). Census `7f42b4c2…`;
batches b0–b3, 5 BRANCHIND all resolved; jsonl `173199957bc9…`. Primary
lifter = generated wrapper `pcodelift_fp80.py` (sha256 `3006113ef605…`,
snapshot `1e97f9159767`), fallback = stock snapshot `80b31ae068ee`; the
wrapper is regenerated from the owned test, so its source is tracked.
Artifacts stay under gitignored `build/glm2-gameexe-float/`; the throwaway
Ghidra project was removed at lane close. Honesty: leaf-only slice, 26 of
13,048 functions; not boot/gameplay evidence; no boot, `priv/` read-only.
Machinery: `tests/glm_wave2/gameexe_float_corpus_test.py` (12 fast tests).
