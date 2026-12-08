# Seeded-body differential acceptance (fresh sweep, 2026-10-07)

What this is: one **fresh** `tools/recomp/difftest` sweep of every function in
the canonical seeded 1.14b export (13,226 functions), run at baseline
`46312a0` with the stricter harness and source hash below. It supersedes the
"mixed generation" numbers in
`DIFFTEST.md` § Results as the acceptance record for the seeded bodies. It is
isolated-body agreement under stub doubles; it is **not** evidence that the
game boots (see "What this does not certify").

## Command and provenance

```sh
python3 tools/recomp/difftest/run.py --funcs all --seeds 2 --jobs 4 \
    --workdir build/claude-wave4/canonical_sweep        # 733.1 s wall
```

Defaults: `--pcode build/ghidra/game114b_pcode.jsonl`,
`--meta build/ghidra/game114b_meta.json`, `--pe priv/game/1.14b/PC/Game.exe`,
seed base 0, insn limit 200,000, prefix 20,000, `-O1`, per-function timeout
120 s. Unicorn 2.1.4 / capstone 5.0.7 in `build/venv`. Private artifacts (not
tracked): `build/claude-wave4/canonical_sweep/{report.json,report.md,run.log,
inputs_start.sha256,fn/,triage/,tools/}`.

Inputs (SHA256, recorded before the run and re-verified against the tree after
it; `report.json` has `inputs_stable: true`):

| input | sha256 |
|---|---|
| `build/ghidra/game114b_pcode.jsonl` (→ `game114b_seeded/pcode.jsonl`, 800,529,419 B) | `f133f878f15052616d725579c2db58d5c42a1b3c97f0568eaac97a1a518a6efc` |
| `build/ghidra/game114b_meta.json` (→ `game114b_seeded/meta.json`) | `e650b5b459fe630050dc89d113af949f3665e8d3acbb9730fe7e541b177b39f7` |
| `priv/game/1.14b/PC/Game.exe` | `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178` |
| `tools/recomp/pcodelift.py` | `cedb32a94ccce3a107ea59d8fae6668c69519832934e0557af4d2eb795ba4c0c` |
| `runtime/src/cpu.c` | `deceed7b2fe28788ea695a404c2fe8b957adb3630b885d6807ca03b813203c8c` |
| `runtime/include/d2r/cpu.h` | `856aa81a1b8dbe994cb4cf5169bdb517e4694e2c3346a23571b298acaecbbfad` |
| `runtime/src/address_space.c` / `runtime/include/d2r/address_space.h` (read from the tree after the run; `inputs_start.sha256` did not list them, but the harness hash that covers them is unchanged) | `d350a61a8218eb40e23c8c856405a72feacbdd54708e571457a3ba0eb9c975b8` / `cf38ffac188eac4179a89e7e3c83831f9140fbcc8afe9ac08064f8fff4bb903c` |
| `tools/recomp/difftest/compare.py` | `f387373eb6447977b26da75a26a5be25615e3b51f345fe37aeae3a3d5a2eb8ad` |
| `tools/recomp/difftest/emu.py` | `4145449f6cf356025861632e6b39c12aae72acee861e7d06db5f19827c4442de` |
| `tools/recomp/difftest/harness.c` | `128159b0d8f3152d482512a7163a79e33d57d42280b35b27a83300e20ec801ef` |
| `tools/recomp/difftest/run.py` | `0f72f36941f3133cf03ebfc98aab837d9009423add156cb2f3d59640e470f414` |
| `tools/recomp/difftest/lifted.py` | `b049bd2ea7c9912889e011c69b27c73d4d7e797330ae010d85b12cfdeb4abf1d` |
| `tools/recomp/difftest/state.py` | `5664c1fad2664b18934bafab6b13f28befc5e861968b222ecc97f8b0592a0f9d` |
| `tools/recomp/difftest/image.py` / `index.py` / `known.py` / `paths.py` | `a1e7b4a5…` / `ac523cad…` / `c4838f81…` / `0c85331f…` |

Lifter/runtime hash reported by the harness: **`753c27935e1c`** (the same value
was reported again by a single-function re-run after the sweep). HEAD at the
time: `46312a0`; `git status` showed no modified tracked file under `tools/`
or `runtime/` (other fleet members were adding untracked `runtime/` adapter
files while this ran; `lifted.build_runtime` compiles only `cpu.c`, `address_space.c` and
`harness.c`, all covered by the hash above, so those files are not part of the
measured tree).

The canonical seeded export is the one promoted on 2026-10-07 08:49
(`build/ghidra/game114b_seeded_promotion.json`: 13,353 metadata functions,
13,226 non-thunk, 3,582,720 P-code ops, `PCODEFAIL` 0). The sweep indexed
exactly 13,226 functions and the report has 13,226 entries.

## Result

| verdict | functions |
|---|---|
| pass | 13,120 |
| pass-prefix | 87 |
| fail | 3 |
| flags | 0 |
| lift-trap / lift-error / compile-error / driver-error / skipped | 0 |
| inconclusive | 16 |
| **total** | **13,226** |

Per seed-run (2 × 13,226 = 26,452): 26,016 pass, 367 pass-prefix, 65
inconclusive, 4 fail. The CLI exits nonzero for this run (3 fails + 16
inconclusive); that is the correct, un-papered-over outcome.

Coverage among the 13,120 *passing* functions bounds what "pass" means:
mean oracle instruction coverage 59.6 %; at least 99.9 % in 3,527 functions,
at least 90 % in 4,102; below 50 % in 5,620 and below 25 % in 2,946.
At least one seed ran to its end (ret, tail exit or noreturn call) in 9,962
passing functions; **3,158 passing functions had no seed reach such an end**.
Across all 13,226 functions, mean coverage is 59.5 %, with 3,528 in the
99.9 % bucket and 9,964 reaching an end in at least one seed. Coverage
ratios are reported rounded to three decimals; these buckets use those
rounded values, not exact unrounded thresholds. Random
states frequently take early error paths. Oracle stop statuses over all
seed-runs: ok 16,740, fault 9,137 (paired lifted `memtrap`), limit 413,
noreturn 92, invalid 32 (ud2), exc:0 14 (#DE), pages 10, fault-esp 9, exc:3 4,
uc:8 1. 59 functions had ≥ 1 seed end at a presumed-noreturn call (HL-001).

Static lifter traps: 19 functions, all intentional `CALLOTHER swi`: 16 `INT6`
(ud2) at `0x6aa3ea … 0x6aa811`, plus `INT3` at `0x4179e0`, `0x6970b9`,
`0x6b2cc0` (matches the "19 intentional INT3/UD2 traps" in the build). 187
functions contain float ops (183 pass, 3 pass-prefix, 1 fail = HL-004).
Forty functions contain `CALLOTHER`, including the 19 intentional-trap
functions; all 40 pass under the harness policy.

## Non-passing functions

### Fails (3)

| entry | id | seed | detail |
|---|---|---|---|
| `0x00584cd0` | HL-005 (known) | 0 | EAX differs; branch into the middle of a listed instruction (overlapping decode in the Ghidra body); first divergence at `jne` `0x00584d2c`. Seed 1: both fault, pass. |
| `0x0067d050` | HL-004 (known) | 0, 1 | `fistp` at `0x0067d0fc`: a callee's ST0 return value is not modelled by the stub; lifted run hits its limit. |
| `0x00429440` | **untriaged in frozen report; DT-013** | 1 | prefix divergence after a variable right shift at `0x0042951d`: OF expected 0, got 1. See below. |

**`0x00429440` triage (private probe `build/claude-wave4/canonical_sweep/tools/probe_shift.py`,
re-run under `--workdir …/triage`, reproduces deterministically).** At the
diverging instruction the pre-state is `ECX = 0` (so the masked count is 0) and
`EBX = 0xf120001e`. Unicorn preserves OF for effective count zero while
the export and lifted run set it to one. An independent probe of this
instruction also finds the count-one case wrong: the export clears OF,
whereas Unicorn sets it to the original operand's sign bit. These flags
are defined; `compare.undefined_flags()` correctly leaves them unmasked
for counts zero and one. Counts 32 and 33 exercise the same masked counts.
The wrong semantics originate in the export and are faithfully translated
by the lifter, but remain a native-execution correctness defect until the
export or lowering is corrected. This was tracked as **DT-013 (open at this
sweep)** in `DIFFTEST.md`; existing HL-006 already denotes exception pairing.
The frozen sweep's fail verdict and `untriaged` classification are retained.
Masking or reclassifying the discrepancy would not establish a fix.
Its effect on real game execution remains unmeasured. Ghidra's official
[change history](https://raw.githubusercontent.com/NationalSecurityAgency/ghidra/master/Ghidra/Configurations/Public_Release/src/global/docs/ChangeHistory.md)
lists a related OF correction (GP-6767), but that does not establish that
these saved semantics are correct.

### Inconclusive (16, all HL-003)

13 functions: both seeds end the traced prefix run at the budget (`limit`, two
at `pages`) with **unequal write/call log lengths at the prefix boundary**, so
there is no complete shared reference (new strict rule; the lifted side has no
completed run). 2 functions (`0x438030`, `0x554200`): the oracle faults on
`[ESP]` (`fault-esp`) at `0x00438093` / `0x0055436c` with the lifted side
`memtrap`ping, and the strict rules refuse to upgrade this to pass. 1 function
(`0x5bf650`): seed 0 log mismatch, seed 1 `fault-esp` at `0x005bf752`.

Entries: `0x688ec1 0x68cd9a 0x4f3d70 0x52b910 0x52aa70 0x472850 0x663be0
0x4c0ec0 0x5bf650 0x5288c0 0x438030 0x448390 0x554200 0x4515f0 0x4fb6d0
0x6301b0` (75 B – 4,970 B). Compared to the historical 2 stock HL-003
functions, 14 more functions moved from `pass-prefix` to `inconclusive`
(historical 93 + 8 = 101 pass-prefix → 87 now): consistent with the harness
having been made stricter, not with a lifter change.

### pass-prefix (87)

The oracle hit its 200k-instruction or 512-page budget and the lifted run
agrees on pre-states, stores and stub calls of a completed common prefix
within the 20,000-instruction trace budget, with equal log lengths. The
87 prefix functions retain between 25 and 19,999 common instructions;
across all 367 prefix seed results the range is 22 to 19,999. Exact lengths
are in each seed's `why` field. Nothing after that prefix is covered.

## Caveats (read before relying on this)

* **Export generation.** This run
  re-tests all 10,445 stock functions *on their seeded-export bodies* with the
  strict harness at one lifter hash. The historical split
  (stock 10,349 pass / 93 prefix / 1 HL-004 / 2 HL-003; seeded-only 2,772 pass
  / 8 prefix / 1 HL-005, with different lifter/harness generations) does
  **not** certify this tree and should not be quoted as such.
* **Two attempted seeds per function.** Any failing seed makes the function
  fail, but a passing seed outranks a prefix or inconclusive seed. Of the
  13,120 passing functions, 12,894 have two passing seeds, 196 have one
  passing and one prefix seed, and 30 have one passing and one inconclusive
  seed. Of the 87 prefix functions, 84 have two prefix seeds and three have
  one prefix and one inconclusive seed. These bounded observations do not
  prove equivalence or cover untested paths.
* **Matching fault stops.** The comparator accepts a paired oracle fault
  and lifted memory trap at the same instruction before comparing final
  registers, flags, memory or call logs. There are 9,137 such seed passes;
  2,996 passing functions have two fault-ending seeds. These establish
  matching stops, not complete final-state equivalence.
* **Doubles, not execution.** Every call/jump outside a body is a stub
  (deterministic EAX/ECX/EDX triples, zero cleanup unless a `ret imm16` is
  seen), imports are sentinels, FS points at a synthetic TEB, memory is lazily
  filled. External callee bodies, import side effects and real calling
  conventions are **not** exercised. Neither the real CRT startup nor the
  menu has been run by this evidence; **no claim of game boot is made or
  implied.**
* **Undefined-flag masking is capstone-dependent** (`build/venv` has capstone
  5.0.7 here). Without decoder detail the shift/rotate masks are disabled.
* **x87 and approximations.** The 183 float functions that pass do so under
  the harness's x87 control word `0x027F`; the documented x87 approximation
  gaps (`docs/reversing/X87_VERIFICATION.md`) are separate from this sweep.
* Oracle: Unicorn 2.1.4 on aarch64 Linux (QEMU flag behaviour); results are
  tied to it.
* The run used `--jobs 4`; wall time 733 s was dominated by the largest
  functions (slowest `0x526690`, 21 s).
* Stability: input hashes were identical before and after the run and the run
  completed normally (`run.log`, `report.json`). The surrounding *agent task* was
  cancelled once after the sweep finished and before this document was
  written; the artifacts above are from that completed run, not a partial one.

## Re-check commands

```sh
python3 tools/recomp/difftest/test_difftest.py     # 21 harness/CLI guards: OK
python3 tools/recomp/difftest/repros.py            # 18 checked, 18 pass
python3 tools/recomp/difftest/run.py --funcs 0x429440 --seeds 2 --jobs 1 -v \
    --workdir build/claude-wave4/canonical_sweep/triage
python3 tools/recomp/difftest/run.py \
    --only-failed build/claude-wave4/canonical_sweep/report.json \
    --verdicts fail,inconclusive --seeds 2 --jobs 4 \
    --workdir build/claude-wave4/canonical_sweep/recheck
```

## Actions identified by this sweep

1. DT-013 was subsequently corrected in the lifter, with independent
   instruction probes for masked counts zero and one and each affected
   operand width. Defined-flag comparisons are preserved. See
   [DIFFTEST.md](DIFFTEST.md#dt-013--shr-rewrites-a-defined-overflow-flag-corrected)
   for the separate regression and targeted recheck evidence.
2. A future `known.py` triage rule can label the failure DT-013 without
   changing its verdict. Classification alone is not acceptance.
3. HL-003: decide whether the 13 log-length-mismatch inconclusives deserve a
   larger `--prefix` budget or a per-function `--insn-limit` rerun before being
   accepted as harness limits; the 3 `fault-esp` cases need an oracle/lifter
   comparison at the first `[ESP]` access.
4. Recheck all affected functions after a semantic correction and record
   new source/export hashes separately from this frozen baseline.

## Wave13 bounded follow-up (historical acceptance unchanged)

The prefix comparator now checks the successor pre-state of its last claimed
completed instruction. Four authored negative cases previously falsely passed;
all are rejected after the correction. This strengthens future evidence and
makes no retroactive change to the counts above.

One constructed state at alternate entry `0x40be97` now returns normally with
GCC and Clang (77 instruction addresses, 12 external doubles); a changed EAX
is rejected. It is not a captured game state. The three-body check retains
HL-005 and flags a trace/local-flag-liveness integration question at `0x688ecd`.
The reduced-context HL-004 body's return does not resolve missing ST0 stub
returns or supersede its historical failure. See the wave13 section of
[DIFFTEST.md](DIFFTEST.md) and [handoff](../fleet/status/w13-difftest.md).
