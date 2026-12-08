# w20-seh-activation — terminal handoff (2026-10-07)

STATUS: done for bounded opt-in activation ownership prerequisite. Full guest
resume remains unsupported. No active compiler or child task. Read all required
fleet guidance and full w12/w13/w16/w18 SEH status/outbox, header, SEH notes and
integration review. Preserved inherited dirt. No git writes, installs,
delegation, schedules, CPU/lifter edits, boot/recovery, shared build outputs,
or aggregate gates. w19-world-target retains sole boot ownership and w18-build
retains aggregate ownership.

## FILES / READY TO COMMIT — exact paths

- runtime/src/seh_activation.c
- runtime/include/d2r/seh_activation.h
- tests/astra_wave20/seh_activation_test.c
- docs/reversing/SEH_ACTIVATION.md
- docs/fleet/status/w20-seh-activation.md
- docs/fleet/outbox/w20-seh-activation.md

All six are new owned files. Draft C stayed in the private build tree until
both compilers passed warning-clean, normally and with sanitizers. Publication
matches the tested snapshot exactly; no existing runtime source was edited.

## Behavior

Caller-owned, initialized-once registry binds CPU identity and guest-stack
bounds. Explicit parent entry produces unique generation tokens; validation
requires exact registry/CPU/live generation and saved-ESP bounds. Overlapping
and identical recursive intervals are allowed and cannot infer ownership.
Normal leave is top-only; invalidate retires the named owner and descendants.
Capacity and generation exhaustion fail without wrap or mutation. Emptying a
registry never resets generations. Selecting registration is not an API input.

The caller must capture the actual owner's token and keep CPU/registry storage
alive even for stale token copies. Serialization and actual native activation
lifetime remain integration responsibilities. The module checks declared
bookkeeping, not EIP targets, native pads or guest memory mappings. No host
longjmp, fake CPU restoration, guest resume, gameplay/Apple/device/multiplayer
claim. The current reported 335-byte save / 00464d65 -> 00464d6c boot boundary
is unaffected and was not executed by this agent.

## VERIFY — executed commands and actual output

```sh
nice -n 10 python3 build/w20-seh-activation/verify.py
```

Final output:

```text
gcc normal: seh activation: PASS (CPU/registry identity, nested/recursive generations, child context, bounds, leave/invalidate, exhaustion; no transfer)
gcc san: seh activation: PASS (CPU/registry identity, nested/recursive generations, child context, bounds, leave/invalidate, exhaustion; no transfer)
clang normal: seh activation: PASS (CPU/registry identity, nested/recursive generations, child context, bounds, leave/invalidate, exhaustion; no transfer)
clang san: seh activation: PASS (CPU/registry identity, nested/recursive generations, child context, bounds, leave/invalidate, exhaustion; no transfer)
foreign-cpu: rejected by assertion (expected)
reused-generation: rejected by assertion (expected)
retained-descendant: rejected by assertion (expected)
unchecked-upper-bound: rejected by assertion (expected)
published source drift: []
evidence: build/w20-seh-activation/verify-ef09p1h8
```

This is the final prepublication run. Its verification.json records every
compiler/run command, actual output, return code, and SHA256 source hash.
C11 -O1 -Wall -Wextra -Werror; sanitizers add -fsanitize=address,undefined
-fno-sanitize-recover=all -fno-omit-frame-pointer. One compiler at a time,
reduced priority, unique frozen inputs/output directories. Four controls are
intentional authored mutations, not predecessor failures. An intermediate
private verifier run stopped on an ambiguous mutation selector; that selector
was narrowed before the successful final run. The runtime module needed no
compiler-warning fixes. Retained draft is run-BiUr0P/snapshot.

Publication copy performed only after successful final verification:

```text
published: runtime/src/seh_activation.c, runtime/include/d2r/seh_activation.h, tests/astra_wave20/seh_activation_test.c
publication drift: []
```

Hashes and equality retained in build/w20-seh-activation/publication.json.
Re-run the verifier above to check live publication against the frozen sources;
the documentation also provides a portable frozen two-compiler rerun when
private build artifacts are unavailable. No seh/address_space dependencies.

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## PROPOSALS / NEXT

Own outbox proposes explicit focused-test registration to w18-build, since
this test is outside runtime auto-discovery. No Makefile/CI changes made.
Next: root reviews the bounded six-file package; a CPU/lifter/adapter owner
must separately connect real activation lifetime and saved context capture,
then prove live native pad, interior target, restored state and abandoned-call
nonexecution before any guest-resume claim. Invalidate performs no resource
cleanup and retires its target; it cannot itself preserve a transfer destination.
