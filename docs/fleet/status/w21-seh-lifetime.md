# w21-seh-lifetime — terminal handoff (2026-10-07)

STATUS: blocked for CPU/lifter lifetime integration by demonstrated nonlocal
callback exits; done for the requested exact-objection fallback with executable
evidence. No active compiler. No production integration or default enablement.
Read fleet/wave21 guidance, full w20 activation status/outbox, w18 status/outbox,
and retained w12/w13/w16 objections and independent review. No git writes,
installs, delegation, schedules, boot or shared build outputs. Inherited dirt
preserved; CPU source/header and pcodelift.py were read-only throughout.

## FILES / READY TO COMMIT — exact report/test package

- tests/astra_wave21/seh_lifetime_test.py
- docs/reversing/SEH_LIFETIME.md
- docs/fleet/status/w21-seh-lifetime.md
- docs/fleet/outbox/w21-seh-lifetime.md

READY TO COMMIT applies only to these four completed authored test/report files.
Do not include runtime/src/cpu.c, runtime/include/d2r/cpu.h or
 tools/recomp/pcodelift.py in this agent's package. No partial integration was
published. Generated candidate C exists only under ignored private build/.

## VERIFY — exact commands and actual outputs

```sh
nice -n 10 python3 tests/astra_wave21/seh_lifetime_test.py
```

```text
gcc normal: controls: PASS (return, nested, recursive, returning trap early exit, capacity cleanup)
objection: REPRODUCED (nested trap escape: 2 abandoned owners still validate)
objection: REPRODUCED (unresolved adapter escape: abandoned owner still validates)
gcc san: controls: PASS (return, nested, recursive, returning trap early exit, capacity cleanup)
objection: REPRODUCED (nested trap escape: 2 abandoned owners still validate)
objection: REPRODUCED (unresolved adapter escape: abandoned owner still validates)
clang normal: controls: PASS (return, nested, recursive, returning trap early exit, capacity cleanup)
objection: REPRODUCED (nested trap escape: 2 abandoned owners still validate)
objection: REPRODUCED (unresolved adapter escape: abandoned owner still validates)
clang san: controls: PASS (return, nested, recursive, returning trap early exit, capacity cleanup)
objection: REPRODUCED (nested trap escape: 2 abandoned owners still validate)
objection: REPRODUCED (unresolved adapter escape: abandoned owner still validates)
input drift: []
evidence: build/w21-seh-lifetime/verify-ig_8jhf9
```

C11 O1 Wall/Wextra/Werror; ASan/UBSan with no sanitizer recovery. One nice10
compiler at a time; unique frozen dependencies, hashes/commands/results in
verification.json. The real frozen lifter emits authored P-code bodies; private
candidate wrappers surround these bodies with registry enter/leave. Nested
trap and unresolved-adapter escapes bypass leave and leave tokens validating
as live after C frame abandonment. Static test state and live host recovery
avoid automatic-object indeterminacy. Test-only invalidation cleans up after
the failed lifetime assertion condition is observed. No production longjmp,
CPUregistry storage, saved context, or resume adapter is implemented.

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Whitespace diff check on the new test/doc/outbox exited zero without output;
these are untracked files, so this is not substantive acceptance evidence.
No broad make gate duplicated: wave21 reserves aggregate work to build owner.

## PROPOSALS

Own outbox requests an explicit CPU/dispatch/memory/host recovery protocol or
an enforceable restricted execution mode before publishing opt-in lifetime
integration. Returning callbacks retain owners; recovery retires only abandoned
owners, with destination preservation and host cleanup. A wrapper epilogue
alone cannot cover existing nonlocal recovery. Optional test registration must
label this a counterexample gate, not successful SEH integration.

## NEXT / scoped limitations

Root coordinates recovery-boundary ownership. Then implement CPUregistry and
wrapper integration and prove both ordinary and abandoned native lifetimes.
All w18 exact-context ownership, live-pad/interior-target, stable context,
CPU/FS/stack restoration and abandoned-call nonexecution requirements remain
open. Dynamic tests are bounded and do not cover every alternate/CRT/jumptable
exit or memory/signal escape. No global impossibility claim: restricted modes
could be designed, but existing callbacks do not enforce one.

FISTTP real463 work, CRT fallback route and standalone mainfix are preserved
in untouched inherited source; no new claim from rerunning their tests. No
boot/canonical edits or world-frame/Apple-launch/multiplayer proof. Reported
menu/hero/save, D2LNG and first missing branch fixes are context only; current
00464e42 -> 00464e58 remains assigned to w20-world-state2.
