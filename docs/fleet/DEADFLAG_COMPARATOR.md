# DEADFLAG_COMPARATOR — liveness-elided dead-flag images are not divergence

The difftest comparator rule (bench #29, difftest-lane succession): a
budget-bound traced prefix whose ONLY differences are arithmetic-flag
pre-state images the lifted TU provably elides as dead (LIFTER.md §11,
HL-003/w13) verifies — identical pc stream, GPR pre-states, writes and
calls prove the live state never diverged (compare.py `DEADFLAG_POLICIES`
+ `dead_flag_data`; scale.py `VERIFIED-DEADFLAG`).

## Policies (frozen as data)

`"untriaged"` (default, historical): the prefix stays `untriaged-liveness`,
never verified — every pre-existing verdict byte-for-byte unchanged.
`"verified"`: the witnessed prefix returns `pass-deadflag`, the witness
frozen as data on its triage (flag image offsets + bits, interval indices,
constant images, prefix/write/call counts). RANK: pass (2) <
**pass-deadflag (2.25)** < record-artifact (2.5) < untriaged-liveness (2.8)
— FLAG_POLICY.md's visibility principle: a classified outcome stays its
own count, never folded away by passing seeds; a row mixing pass +
pass-deadflag seeds reports the weaker link (VERIFIED-DEADFLAG).

## The witness — why the rule cannot mask real divergence

`dead_flag_prefix(er, lr)` holds only when, at EVERY traced step: pc equal,
all 8 GPR pre-states equal, every write equal, every stub call equal; and
each differing flag image is CONSTANT from where its interval opens until
both sides re-converge. An interval open at the last compared pre-state is
accepted only when it opened earlier. Consuming a stale flag (branch,
cmovcc, adc) must surface as a pc/register/write/call difference; there is
none. Guards: unequal write/call log lengths refuse; a trace-index-0
difference is a SEED-image difference, never upgraded (`first_index`); AF
never compared (SLEIGH does not model it). Property tests (authored
fixtures, stdlib-only): a genuine ALU-result difference (EAX + its DEFINED
ZF image), register-only, control, mid-interval rewrite, write/call, or
last-index interval opening stays a plain `fail` under BOTH policies; only
the witnessed class upgrades.

## Evidence — the 11 cumulative budget-edge rows, live-state equality shown

Recipe (round-identical): seeds 0-3, jobs 3, cache off, `--prefix 20001`,
`leaf:all,nonleaf:all`; sandbox PE sha256 `631066c1649c…`, fp80 wrapper
`3006113ef605…`. Default-policy controls reproduce BOTH frozen rounds
per-seed 96/96 (r5: 89 pass + 7 untriaged; r6: 92 + 4; coverage ==
round docs). Verified policy: `89+7` and `92+4` pass-deadflag — every
other row's per-seed outcomes identical; reruns stable x2. Witness per row
(`dead_flag_data`; image offsets CF=0x200/0, PF=0x202/2, ZF=0x206/6,
SF=0x207/7, OF=0x20b/11; AF=0x204 never compared); ws = witness seeds:

| entry | rnd | ws | prefix insns | first idx | writes | calls | elided images |
|---|---|---|---|---|---|---|---|
| `0x00410c40` | 5 | 1 | 20001 | 5 | 2859 | 0 | CF/OF/PF/SF/ZF |
| `0x0042be10` | 5 | 2 | 20001 | 3 | 5091/5134 | 0 | CF/OF/PF/SF/ZF |
| `0x0042c6a0` | 5 | 1 | 20001 | 3 | 4747 | 0 | CF/OF/PF/SF/ZF |
| `0x005452c0` | 5 | 1 | 20001 | 3 | 1 | 0 | CF/OF/PF/SF |
| `0x006072f0` | 5 | 2 | 20001 | 10 | 1255/3793 | 0 | CF/OF/PF/SF/ZF |
| `0x00607680` | 5 | 1 | 20001 | 9 | 6 | 0 | CF/PF/SF/ZF |
| `0x006b1e30` | 5 | 1 | 20001 | 13 | 2862 | 0 | OF/PF/SF |
| `0x0042b660` | 6 | 2 | 20001 | 8 | 6 | 0 | CF/OF/PF/SF/ZF |
| `0x004be0b0` | 6 | 1 | 1871 | 2 | 1021 | 0 | CF/OF/PF/SF/ZF |
| `0x00607e20` | 6 | 1 | 20001 | 9 | 6 | 0 | CF/OF/PF/SF/ZF |
| `0x006b1dc0` | 6 | 2 | 20001 | 12/22 | 4004 | 0 | CF/OF/PF/SF/ZF |

Every witness: `first_index` > 0 (no seed-image difference), pc/GPR/write/
call equality over the whole prefix, constant images until re-convergence;
15 records frozen in `build/glm2-deadflag-comparator-rule/
run-r{5,6}-verified-{1,2}/witness_data.jsonl`. Verify:
`python3 tests/glm_wave2/deadflag_comparator_test.py` (SKIP-not-fail if
build/ pruned; rerun recipe in the lane outbox). run.py untouched — the
policy is a runtime argument its comparator accepts.
