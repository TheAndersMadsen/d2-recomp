# w19-crt-regression — bounded delivery (2026-10-07)

STATUS: done for the assigned check. The w16 CRT route regression is intact on
top of the w18 FISTTP-emitter additions, verified against a frozen unique
dependency closure with separate GCC/Clang outputs and zero drift. No lifter
or runtime source change, no broad suite, no default enablement, no canonical
build, no boot/game-execution claim. Preserved inherited dirt; no git writes,
delegation, installations or schedules.

## FILES / READY TO COMMIT

Exact READY list (root reviews and commits):

- tests/astra_wave19/crt_verify.py
- docs/fleet/CRT_POST_LIFTER_VERIFICATION.md
- docs/fleet/status/w19-crt-regression.md
- docs/fleet/outbox/w19-crt-regression.md

Ignored evidence: build/w19-crt-regression/run-20261007T175205Z-332613/
(manifest.json carries the 80-file evidence sha256 map). No other files
created or modified.

## What was done

1. Read FLEET, fleet README, WAVE19, terminal w16-crt-routing and
   w18-fp80-lifter status/outbox in full. Inbox grep for this agent: empty.
2. Froze the exact dependency closure first: the runner copies the suite's
   13-file INPUTS list (pcodelift.py, crt_match.py, pe.py, the CRT suite,
   cpu/address_space/crt_native sources, cpu/address_space/crt_native/fp80
   headers, metadata/crt/overrides.json + crt_functions.toml) into the run's
   private snapshot before anything executes, and re-hashes the live tree
   after the run. The frozen pcodelift.py
   (eea5e06e366608facfaefdfb8bb1030ad7022bb206d02c879411a68ee06ad629)
   demonstrably contains the w18 FISTTP additions (x87_fisttp_width and the
   fp80-unrecognized-FISTTP-dataflow traps), so the routes were checked
   against the post-lifter emitter. The runner exits 2 if the INPUTS contract
   list itself changes, so the freeze cannot silently rot.
3. Ran only the focused CRT suite, one nice10 compiler at a time, strict C11
   -Wall -Wextra -Werror + UBSan, GCC and Clang with fully separate executables
   and logs in a unique run directory. build/w16-crt-routing/ untouched.

## VERIFY (real outputs)

```sh
nice -n 10 python3 tests/astra_wave19/crt_verify.py
python3 tools/repo_guard.py tree
```

Verbatim key output (full text in docs/fleet/CRT_POST_LIFTER_VERIFICATION.md
and run/verify.log):

```text
CRT gates: PASS (identity, base, architecture, ABI, metadata, service, fallback, selection)
gcc whole CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
gcc chunk CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
clang whole CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
clang chunk CRT routing: PASS (16 authored routes; real predicates; cdecl frames; preserved GPRs)
checks: {"child_exit_zero": true, "live_dependency_drift_empty": true, "pinned_pass_lines": true, "four_executables_built": true, "gcc_clang_binaries_differ": true}
live_dependency_drift: []
verdict: PASS
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Contracts exercised: direct call, indirect CALLIND, BRANCH/BRANCHIND tail
calls, d2r_dispatch service entries, unsupported-%f fallback to original
l_X bodies, alternate-entry bypass, exported originals, disabled bsearch
non-routing, all eight rejection gates, subset selection, CLI whole/chunk
plumbing. Emitted wrapper shape confirmed verbatim:
`void f_00684f6a(d2r_cpu *c) { if (!d2r_crtn_sprintf(c)) l_00684f6a(c); }`.

Toolchains: gcc 16.1.1, clang 22.1.8, Python 3.14.7, aarch64 Linux.

## Limits

Bounded authored fixtures (16 route executions per compiler/mode), not real
game CRT sites; fp80 numeric suites belong to w18-fp80-lifter and were not
re-run; no aggregate make gate; evidence is timestamped — if
w19-fisttp-decoded rewrites the emitter after 2026-10-07 the runner must be
re-run (it then reports live_dependency_drift instead of silently passing).
No game execution, world launch, Apple/device or multiplayer claim.

NEXT: root may commit this four-file package; after w19-fisttp-decoded lands
any emitter change, one more runner invocation re-freezes and re-proves the
routes against the new bytes.
