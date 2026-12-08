# W53 bounded real x87 closure

STATUS: done for the four concrete W50 fixtures. GCC and Clang each compile
and execute the real three-body closure; the unchanged full-state comparator
returns PASS for all eight comparisons. The historical original 0x67a140 FAIL
remains unchanged. This is new bounded closure evidence, not baseline promotion
or general x87 architectural acceptance.

Read FLEET.md, fleet README, W50_X87_CHAIN, W47_DIFFTEST_X87 and the installed
`/srv/state/agents/codex/skills/ghidra-analysis/SKILL.md` before analysis.
The retained `build/ghidra/game114d_pcode.jsonl` supplied exactly the requested
caller 0x67a140 (564 ops) and callees 0x40b330 (47 ops), 0x40b350 (38 ops).
Only these records were extracted/lifted. No Ghidra export, new analysis,
canonical archive change, broad rebuild, production edit, or return pin was
needed. PE SHA-256 is
`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`.

## Private execution

Producer: `build/w53-x87-real-lift/run.py`; final evidence:
`build/w53-x87-real-lift/run-geux757b/`.
The existing `lifted.snapshot`, `lifted.lift(..., members=...)`, runtime build,
case writer and harness runner were used, selecting `fp80-standalone` for the
three functions through the existing FuncLifter option. The lifter, runtime
headers, CPU/address-space sources and standalone fp80 implementation were
frozen privately. Generated C and all original-derived records remain ignored.
GCC and Clang ran sequentially at nice 10 with the pipeline's C11/O1 flags.
Generated-TU compilation uses the existing pipeline's `-w`; no claim of a
warning-clean generated TU is made. Runtime compilation uses Wall/Wextra.

Both callees execute their actual bodies and read the original binary32 table
at 0x707800. There are no callee contracts, constant substitutes or external
stub calls in these executions. Both original and lifted traces contain 184
callee entries for each object. Every execution returns normally within the
20,000-instruction cap. All 77 coordinate pairs match, and the complete object
page matches the grounded W50 stores after excluding only the wrapper's
separate flag write at +0x34. Count at +0x28 is 77. Canary bytes also match.
The comparator itself receives the full unfiltered original/lifted dirty maps,
registers and flags with default arguments; the wrapper exclusion applies only
to the separate W50 fixture cross-check.

The closure starts directly at 0x67a140 with ECX pointing to the W50 object.
The wrapper is not a fourth lifted body. Oracle image mapping and page
provisioning use the existing differential pipeline; this does not reproduce
W50's custom restricted-page/read-hook policy. W50's four coordinates, type 14,
canaries and writable extent are retained. Both engines use the same seeded
register/stack context, independently of W50's wrapper register setup.

The final oracle starts with tags=0xffff and SW=0 explicitly, via initialization
of the Unicorn instance supplied to the unchanged Oracle. It ends with empty
tags and no TOP/stack-fault status bits. An earlier instrumentation attempt
exposed legacy default initial tags (final 0xd555); the final fixture corrected
initialization, without modifying oracle code or imitating empty-tag behavior.
Another initial setup attempt omitted the required `all_entries` argument.
These unsuccessful attempt directories are retained; only run-geux757b is the
complete instrumented evidence. The earlier run-1_9aijiv also compared equal
but did not establish initialized-tag evidence.

## Limits and regression

The tracked test is independently authored evidence-verification source, with
no original instruction bytes, P-code or generated implementation. It replays
the unchanged comparator over retained results, checks source hashes and all
four W50 object pages, and rejects deliberately corrupted output, ESP, and
return status. These negative controls mutate result records; they are not
executions of faulty machine-code callees. The test requires the private
artifacts and is not a redistributable game-free end-to-end fixture.

The original uncontracted FAIL is hash-pinned and asserted separately. W50's
constant-1 model remains a distinct negative result: 1,052 calls and 77/77
coordinate-pair differences. No historical result was promoted or replaced.

Independently, the retained W50 authored diagnostic records Unicorn 2.1.4
consuming a stale physical value from an empty-tagged slot without reporting
the architectural stack fault. It was not rerun or used as desired semantics
here. The comparator does not establish final lifted x87 tag equivalence;
full tag occupancy and masked/unmasked stack exceptions remain a separate
owner issue. These valid occupied-return executions justify no such repair.
No instruction/ABI blocker was encountered in this closure, so no production
repair or blocker reproducer is proposed.

## Verification and resource bounds

Commands actually executed (producer's long JSON is summarized):

```
nice -n 10 timeout 180 build/venv/bin/python -B build/w53-x87-real-lift/run.py
# run-geux757b: GCC 4/4 PASS; Clang 4/4 PASS
# each: oracle_status=ok lifted_status=ok native_callee_entries=184 different_pairs=0
# oracle_w50_objects_equal=4 oracle_final_tags=0xffff oracle_stack_fault_bits=0
# inputs_stable=true seconds=2.0908336930006044

nice -n 10 timeout 180 build/venv/bin/python -B tests/astra_wave53/x87_real_chain_test.py build/w53-x87-real-lift/run-geux757b
.....
Ran 5 tests in 0.331s
OK

python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`before.json` and `after.json` pin PE, metadata, three-body extract, producer,
comparator/oracle/harness sources, lifter/runtime and W50 fixtures plus the
historical FAIL report. `export-manifest.json` and `export-after.json` prove
the retained full export stayed unchanged. `artifacts.json` hashes final run
artifacts and authored test. The final private artifact measurement was
59,996,765 bytes (about 58 MiB), below 1 GiB. Extraction took under five seconds;
each producer attempt took under three seconds. All work stayed far below
600 seconds compute; no individual execution approached 180 seconds.
No aggregate gates, game boots, device operations, git writes, schedules,
installs or nested agents were performed.

NEXT: retain these bounded closure results for the owning integrator. Any
architectural x87 stack-fault repair needs its own assignment and independent
reference; this lane has no remaining closure blocker.
