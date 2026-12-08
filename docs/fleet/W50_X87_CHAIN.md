# W50 x87 original chain — 0x0067a140

STATUS: bounded original-chain research complete; full original-versus-lifted
chain comparison remains partial. The original 0x67a140 FAIL is preserved.
The real callees are now executed, not replaced by integer pins or constant
x87 contracts. No production/comparator changes, exports, relifts, compilation,
boots, installs, git writes, or nested agents were performed.

## Grounding and concrete preconditions

Read docs/FLEET.md, docs/fleet/README.md, FLEET_WAVE50, W47_DIFFTEST_X87,
W45_NONLEAF_TRIAGE and the installed ghidra-analysis skill. Ghidra's existing
`/Game.exe-af0ea9` has analysis and both indexes complete. Its retained metadata
matches the executed 1.14d PE SHA-256
`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`.
All disassembly, object outputs and game-derived evidence remain private under
build/w50-x87-chain. The tracked test contains independently authored x86 only.

The actual callees at 0x40b330 / 0x40b350 are leaf float-table lookups, not
integer conversion helpers. They read a 512-entry binary32 table at 0x707800,
using nine-bit indices; the first has a 128-entry phase offset. Each loads one
x87 result and cleans four argument bytes. Results vary across the chain.
No constant-return assumption is used in the original execution.

The sole Ghidra caller reference to 0x67a140 is 0x649799 in 0x649760. Its
type-14 branch forwards its object from EAX to ECX, invokes 0x67a140, sets
flag 0x20 at object+0x34, and returns the count at object+0x28. This wrapper
was also executed, grounding the object precondition rather than guessing
the entry register. Other type branches were not executed.

For this branch, the fixture supplies readable coordinate dwords at offsets
0/4, type 14 at 0x3c, writable count at 0x28 and flags at 0x34, and storage
for 77 two-coordinate pairs at 0x9c through 0x1cf (minimum extent 0x1d0).
The original accesses no other object fields in these runs. The explicit
coordinate pairs are zero/zero, 100/200 in 16.16 units, -1/1 in 16.16 units,
and a signed-boundary pair. This validates this function's concrete memory
and dispatch requirements; it does not establish a complete live game object
or acceptance of all coordinate bit patterns.

The runner maps only four private image pages (caller, wrapper, callees,
table), one object page, bounded stack and return sentinel. Image pages are
read-only, with execution enabled only for code pages. An instruction hook
rejects execution outside inspected instruction addresses; object reads and
writes are checked against the observed field contract. There is no lazy
random page mapping or external-call stub. The object starts with canaries;
all untouched bytes remain unchanged. Each execution has a 20,000-instruction
cap. Initial x87 CW=0x037f, SW=0 and tags=0xffff are explicit.

## Executed results and limits

All four original runs return through the wrapper in 5,676 instructions,
92 iterations and 184 actual callee invocations. Every callee return cleans
its argument and provides an occupied x87 top. Maximum live x87 depth is one;
every arithmetic conversion consumes an occupied slot. Each run writes exactly
154 coordinate words (77 pairs), returns count 77, restores EBX/ESI/EDI/EBP,
and finishes with ESP advanced only by the outer return address, tags 0xffff,
SW=0 and CW=0x037f. Per-call arguments, physical returned values, table reads,
object stores and output hashes are private in original-5k_uwzrl/case-*.json.

A retained W47 exact-fp80 caller executable was available, but a read-only
search of retained C artifacts found neither real callee body. No full native
lifted chain is therefore claimed. Under the no-relift constraint, the bounded
comparison reuses the unchanged W47 caller executable and constant-1 contract
file, with the zero-coordinate object above. The unchanged comparator reports
PASS against its matching constant-1 oracle; both executions return. That
modeled run makes **1,052 calls**, whereas the real original chain makes 184.
**All 77 output pairs differ**, starting at pair zero. This is a concrete
negative result for substituting the model for the actual callee computation,
not a new verdict on a real-callee lift. No comparator relaxation or baseline
promotion was made. Wrapper-only flag writes are excluded from the pair
comparison; the compared coordinate region is identical in scope.

The first comparison attempt exhausted its 20,000-instruction budget because
the constant model takes longer. A subsequent budget-edit attempt failed
during fixture setup due to an invalid address range; it executed no target.
The corrected run uses a bounded 100,000-instruction allowance and fresh
retained-74hb0rn9 outputs. Failed attempts' private directories remain present.

## Missing return, tags and stack faults

The missing return is precisely an omitted occupied x87 push at each callee
boundary, separate from four-byte argument cleanup. With the actual callees,
the caller's float temporary and result pops are balanced; the empty-slot
behavior responsible for the old divergence is never reached in these cases.
The original missing-cleanup failure and two separate liveness rows stay intact.

The authored regression executes twelve real synthetic callees which return
integer 7 through x87 and clean their own argument, retaining an older 1 below
the returns. It checks outputs, call ESP, final ESP, old-value preservation,
TOP, tags and status. A cleanup-only negative callee causes eleven empty-slot
consumptions despite balanced ESP, and fails the valid-output expectation.

A separate authored diagnostic leaves physical 1 behind after an x87 pop,
then selects that empty-tagged physical slot for a second integer store.
Unicorn 2.1.4 stores 1 and leaves SW=0, tags=0xffff. Thus empty tags do not
prevent stale physical value consumption or trigger a reported stack fault
in this observed case. The diagnostic records this without asserting it is
architecturally correct. No independent hardware/architectural reference was
run on this aarch64 host. The lifter's logical stack shifts and incomplete
tag tracking must not be changed merely to imitate that observation.
Full tag occupancy, stack-underflow/overflow and masked/unmasked exception
behavior remain an independent fp80/oracle-owner issue.

## Verification

All executions ran serial at nice 10. No compiler was needed. Frozen input
hashes were written before original/model runs and checked afterwards; the
read-only verification below rechecks both successful manifests including
the original baseline report and retained model report. Unicorn version is
recorded; package/library files themselves are not included in those manifests.

```
nice -n 10 build/venv/bin/python -B build/w50-x87-chain/probe.py
PASS original: four cases, each insns=5676 iterations=92 calls=184 pairs=77
              max_x87_depth=1 final_tags=0xffff final_sw=0x0 esp_delta=4
PASS input hashes unchanged; evidence=build/w50-x87-chain/original-5k_uwzrl

nice -n 10 build/venv/bin/python -B build/w50-x87-chain/compare_retained.py
{"model_vs_model_comparator": ["pass", ""], "model_oracle_status": "ok", "retained_lift_status": "ok", "modeled_calls": 1052, "real_calls": 184, "different_output_pairs": 77, "first_different_pair": 0, "full_real_lift_comparison": "unavailable: retained callee C bodies absent; no relift permitted", "inputs_stable": true}

nice -n 10 build/venv/bin/python -B tests/astra_wave50/x87_chain_test.py
OBSERVATION empty-stack {"empty_tag_before": "0xffff", "retained_physical_value": 1, "stored_i32": 1, "status_after": 0, "tags_after": 65535, "architectural_acceptance": false}
Ran 3 tests in 0.002s
OK
inputs_stable=True; evidence=build/w50-x87-chain/authored-7u_r8vzb

python3 -B build/w50-x87-chain/verify.py
PASS: 4 original chains, 184 real calls each, 77 pairs, balanced stack/tags
PASS: retained model comparator pass; all 77 pairs differ from real chain
PASS: frozen input hashes unchanged; original FAIL preserved

python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The first original command's four long JSON lines are summarized above;
the complete records and hashes are in the private summary/case files.
All producer scripts allocate fresh directories on rerun. verify.py is read-only.
No gameplay, device, full corpus or architectural x87 acceptance follows from
these focused checks.

NEXT: authorize the owner to produce a bounded three-body lift using the real
callees/table, then compare against these concrete preconditions and original
outputs with the unchanged comparator. Separately obtain an independent x87
stack-fault reference before changing tag/physical-slot semantics. No production
repair solely from the old prologue flag mismatch is justified.
