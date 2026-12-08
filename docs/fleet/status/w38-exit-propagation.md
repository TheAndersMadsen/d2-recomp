# w38-exit-propagation — bounded core complete; activation blocked

READY TO COMMIT: owned bounded implementation/test/docs are ready for root review.
Root alone commits. Existing unrelated dirty changes in owned source files were
preserved; the full HEAD diff is not solely this task's work.

Implemented: opt-in CPU-bound shared sticky session, atomic first-code publication,
explicit STOPPED native outcome, ESP/current cleanup before stop/sentinel handling,
resolver RET suppression, process opt-in with legacy behavior preserved, actual
lifter immediate call/prologue/CRT wrapper guards, and versioned per-body/native
capability admission. No automatic live activation. USER32/production CRT remain
unchanged/ineligible; all CALLOTHER certification is conservatively rejected.

FILES (exact owned tracked deliverables):

- tools/recomp/pcodelift.py
- runtime/include/d2r/cpu.h
- runtime/src/cpu.c
- runtime/include/d2r/dispatch.h
- runtime/src/dispatch.c
- runtime/include/d2r/kernel32_process_adapters.h
- runtime/src/kernel32_process_adapters.c
- tests/astra_wave38/test_cooperative_exit.py
- docs/fleet/COOPERATIVE_EXIT.md
- docs/fleet/status/w38-exit-propagation.md
- docs/fleet/outbox/w38-exit-propagation.md

VERIFY:

`python3 tests/astra_wave38/test_cooperative_exit.py > build/w38-exit-propagation/final-run.log 2>&1`

Observed exit 0. Frozen run: `build/w38-exit-propagation/frozen-ve_phm2_`.
Full compile/run commands: its `commands.txt`. Actual output excerpts:

```text
CODEGEN_GATES PASS: CRT and CALLOTHER/LOCK rejected
PASS: 12 generated controls + 12 zero-continuation stops; read/arithmetic/flags/call canaries; alt/fallthrough; CRT guards; IAT stdcall/cdecl; first-code/session isolation; capability rejection; legacy/sentinel diagnostics
gcc legacy-dispatch: runtime dispatch: PASS
gcc legacy-process: kernel32_process: PASS
PASS: 12 generated controls + 12 zero-continuation stops; read/arithmetic/flags/call canaries; alt/fallthrough; CRT guards; IAT stdcall/cdecl; first-code/session isolation; capability rejection; legacy/sentinel diagnostics
clang legacy-dispatch: runtime dispatch: PASS
clang legacy-process: kernel32_process: PASS
EVIDENCE_HASH_CHECK PASS
FROZEN_HASH_CHECK PASS
MANIFEST_SHA256 858adf3d4fad728aa83988f410706fdd2d0065afac116df772ec83166e18f5d6
LIVE_DRIFT []
```

Both compilers ran sequentially at nice 10 with C11 `-O1 -Wall -Wextra -Werror`.
Expected legacy diagnostic lines are retained in the respective logs.

`python3 tests/astra_wave38/test_cooperative_exit.py --check-snapshot build/w38-exit-propagation/frozen-ve_phm2_`

Observed exit 0 at 2026-10-07T20:49:09Z:

```text
EVIDENCE_HASH_CHECK PASS
FROZEN_HASH_CHECK PASS
MANIFEST_SHA256 858adf3d4fad728aa83988f410706fdd2d0065afac116df772ec83166e18f5d6
LIVE_DRIFT []
```

`python3 tools/repo_guard.py tree`

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check -- tools/recomp/pcodelift.py runtime/include/d2r/cpu.h runtime/src/cpu.c runtime/include/d2r/dispatch.h runtime/src/dispatch.c runtime/include/d2r/kernel32_process_adapters.h runtime/src/kernel32_process_adapters.c tests/astra_wave38/test_cooperative_exit.py docs/fleet/COOPERATIVE_EXIT.md`

Observed exit 0, no output.

STATUS: done for a coherent opt-in core; partial for the broader implementation
contract. Activation blockers: USER32 callback/outcome/lock/window-state closure;
CRT comparator/native replacements; LOCK control-flow audit; production build
certificate assembly and rebuild of CPU users; session/worker adoption and
admission closure; joins, blocked-worker incomplete status, media/callback
quiescence and resource retirement. Native certificates are trusted host audit
declarations. Session bind/unbind/destroy require external quiescence. A pure
computation loop need not observe stop. This does not claim complete shutdown
or game completion. No game translation, boot, global aggregate, sanitizer run,
installation, git write, nested agent or accepted-seal modification occurred.

Earlier failed fixture attempts remain under the owned ignored directory, not
accepted evidence. Only the final run above is the final implementation proof.

PROPOSALS: exact cross-owner work is in the owned outbox and COOPERATIVE_EXIT.md.

NEXT: root review/commit the bounded group, then assign USER32 callback cleanup
and CRT comparator audits before any broader cooperative activation work.
