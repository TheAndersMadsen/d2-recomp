# FLAG_POLICY — record-time flag self-consistency (difftest, wave 44)

A difftest trace record is `(pc, (regs8, flags7))`: the PRE-state of one
instruction, so the flag image in record i is the RESULT of the
instruction before it (record i-1's pc), and record i's GPR image carries
that instruction's writes. Both sides record at the same hook (emu.py
`on_trace` / harness.c `dt_step`), but the lifter elides architecturally
DEAD flag writes (LIFTER.md §11): lifted flag slots then hold stale
images that can be UNSATISFIABLE for the producing instruction's own
operand images (`xor esi,esi` claiming ZF=0; `sub esp,0x14` claiming
CF=1/ZF=1/OF=1 — ZF=1 forces CF=OF=0).

**Rule** (run.py `flag_artifact`, hooked at both traced-seed sites): for
a traced seed pair whose observable stream — pc sequence, every GPR
pre-state, every write, every stub call — is IDENTICAL on both sides,
judge the FIRST differing flag image against each record's own operand
images. Lifted UNSAT + oracle SAT => the seed classifies
`record-artifact`, never DIVERGED. Every later flag-image difference of
a stream-identical prefix is necessarily unconsumed: a consumed stale
flag must surface as a pc/register/write/call difference — there is none.
Conservatism — the class fires only on an ISA theorem. Covered:
zero-forcing `xor/sub/cmp r,r` (result 0: CF=0 PF=1 ZF=1 SF=0 OF=0);
`and/or/xor/test` reg forms, `add`, `sub/cmp reg,imm|reg` (image from
the record's operands, result cross-checked); `shl/sal/shr/sar` with a
decoded count (ZF/SF/PF pure in the recorded result, CF = last bit out,
OF only at count 1). Everything else — memory forms, sub-register
destinations, unknown classes, missing capstone — is `uncovered`: the
policy is inert, never wrong. Guards: any observable difference keeps
the plain fail; an uncovered producer at the first divergence keeps it;
the oracle record must be SAT (a validator bug cannot mask a real
divergence); index-0 differences are the seeds, never judged.
RANK 2.5 — between pass (2) and untriaged-liveness (2.8): the row stays
visible as its own count, never folded away by passing seeds, never
counted VERIFIED-*. Evidence lands in `<workdir>/artifact-log.jsonl`
plus per-row `artifacts` in report.json.

## Evidence — all seven flag-class DIVERGED reductions

| module | entry | seed | producer | proven-UNSAT lifted images |
|---|---|---|---|---|
| widen1 | `0x004b7180` | 1 | `sub` @ `0x4b7183` | OF/PF/SF require 0, claim 1 |
| widen2 | `0x006082e0` | 2 | `sub` @ `0x6082e3` | OF/ZF claim 1; PF claims 0 |
| widen2 | `0x00674920` | 2 | `sub` @ `0x674943` | PF requires 0, claims 1 |
| widen2 | `0x00512930` | 0 | `sub` @ `0x512933` | OF/ZF claim 1; PF claims 0 |
| widen3 | `0x0047f8c0` | 0 | `xor` @ `0x47f8c4` | CF/OF claim 1; ZF claims 0; PF flip |
| widen3 | `0x004f7850` | 2 | `shl` @ `0x4f786c` | PF claims 0; SF/ZF flip |
| widen3 | `0x00607480` | 1 | `sub` @ `0x607483` | CF/OF claim 1; ZF claims 0 |

## Roll-up — same frozen inputs + wrappers, only run.py differs

Fresh control (pristine run.py): 309 VERIFIED / 21 UNTRIAGED-LIVENESS /
**8 DIVERGED** / 338. After (this policy): 309 VERIFIED / 24
UNTRIAGED-LIVENESS / **4 RECORD-ARTIFACT** / **1 DIVERGED** / 338.
Verified unchanged — no comparator weakening. Of the 8 fresh DIVERGED
rows: 4 -> record-artifact (widen1 `0x4b7180`, widen2 `0x674920`, widen3
`0x47f8c0` + `0x4f7850`); 3 -> untriaged-liveness (widen2 `0x6082e0` +
`0x512930`, widen3 `0x607480` — one proven-artifact seed each plus
liveness-witnessed seeds; the fold follows the pre-existing RANK); and
float `0x0069d0be` STAYS a real fail (fistp STORE divergence — not a
flag-record artifact). widen1 `0x00604fe0` (the frozen 9th DIVERGED row,
DT-010) passes today under the fresh fp80 wrapper — the upstream
sw-exact fix, independent of this lane. Frozen 9 DIVERGED -> 1.

## Reproduction (documented round flows; unique dirs)

```sh
B=build/glm2-flag-policy
sh $B/rerun.sh base   # pristine run.py control  (before)
sh $B/rerun.sh flag   # patched run.py            (after)
python3 $B/rollup.py base; python3 $B/rollup.py flag   # verdict roll-ups
# scale.py report works too; its fixed column order lacks RECORD-ARTIFACT
# (PROPOSAL to the scale lane: add "RECORD-ARTIFACT" to scale.py `order`)
```

Tests: `tests/glm_wave2/flag_policy_test.py` (19 fast tests: checker
theorems; UNSAT-xor/UNSAT-sub/SAT-mov/`--prefix`-boundary fixtures;
guards; flag_spec glue; plumbing); all twelve difftest-adjacent suites
stay green.
