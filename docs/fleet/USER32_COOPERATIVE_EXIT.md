# USER32 cooperative callback unwind

Owner: `w40-user32-exit`. Bounded implementation over the completed
[cooperative core](COOPERATIVE_EXIT.md), with authored callbacks and actual
USER32 adapters/shims. No live activation, gameplay completion, whole-session
certification, thread retirement or shutdown acceptance is claimed.

## Behavior and admission

`d2r_call_guest_wndproc` now calls `d2r_call_guest_ex`, consumes its explicit
STOPPED outcome, and decrements callback depth on either ordinary outcome.
Already-stopped admission increments the refused counter without incrementing
depth, writing the guest stack, or entering guest code. The core restores ESP
and current CPU; every USER32 lock acquisition surrounding an ordinary stopped
callback releases its own recursive-lock level during return.

The shim's internal `d2r_user32_guest_stopped` hook queries the current CPU via
the adapter's strong definition. Standalone shim builds retain a weak false
implementation, matching their existing weak WndProc hook model. A zero EAX
result is never interpreted as stop. All adapter entries reject a stopped CPU
before evaluating their argument expression; callback-bearing shim entries
also reject stopped admission, including direct native calls in guest context.

Default `d2r_register_user32` and extras registration remain ordinary,
uncertified registration. This does not opt production imports into the core
capability allowlist. Session binding, certified guest bodies and a separately
reviewed host import-registration policy remain prerequisites. The fixture
enters an explicitly certified authored guest driver and calls actual adapter
table bodies while that CPU is current. It does not claim cooperative synthetic
IAT/resolver coverage; existing legacy IAT tests cover unchanged registration.

## Complete callback caller audit

Audit command: `rg -n 'd2r_call_guest_wndproc|send_internal\(' runtime/src/user32shim.c`.

Update 2026-12-07: every callback below now goes through `guest_wndproc`,
which releases the shim lock while the guest runs and takes it back before the
checks described here, so `d2r_call_guest_wndproc` itself appears once in that
audit. The stop checks and their order are unchanged, and
`make test-user32-cooperative-exit` and its sanitizer twin pass.

- `send_internal`: refuses stopped or quarantined window admission. Its callers
  are CreateWindowExA, DestroyWindow, ShowWindow, apply_window_rect and SetFocus.
- CreateWindowExA: checks stop before interpreting WM_CREATE's result. Interrupted
  creation quarantines its new subtree, releases the lock and returns. Backend
  title/size operations before WM_CREATE are not rolled back.
- DestroyWindow: checks immediately after WM_DESTROY, after each recursive child
  destruction, and after WM_NCDESTROY. No later child/sibling/NCDESTROY callback
  occurs following an observed stop. Each active recursive frame releases its lock.
- ShowWindow: checks after WM_ACTIVATE before backend resize and WM_SIZE. Its
  final WM_SIZE has only unlock/return afterward. Visibility/focus changes made
  before WM_ACTIVATE are retained.
- apply_window_rect (SetWindowPos/MoveWindow): checks WINDOWPOSCHANGED before
  WM_SIZE. Final WM_SIZE has only unlock/return afterward. Geometry and backend
  work performed before WINDOWPOSCHANGED are retained.
- SetFocus: checks KILLFOCUS before focus assignment and SETFOCUS. Final SETFOCUS
  has only unlock/return afterward.
- dispatch_fields (SendMessageA/DispatchMessageA): one callback, then unlock and
  return only. No callback result interpretation.
- DispatchMessageA TIMERPROC branch: one callback, then return only.
- CallWindowProcA: tail callback or DefWindowProcA. DefWindowProcA's SYSCOMMAND
  and CLOSE paths call SendMessageA/DestroyWindow and then return only.

These are cooperative checkpoints. Concurrent publication can race work
between checkpoints; zero host instructions after wall-clock publication is
not promised. Fatal diagnostics, pthread cancellation and legacy nonlocal exit
are not converted into ordinary cooperative return by this change.

## Interrupted destruction is terminal

Quarantine runs under the existing recursive lock and performs only bounded
native table operations. It marks the interrupted window and its remaining
subtree terminal/destroying, removes their timers and clears matching main,
active and focus references. `win_get` and FindWindowA reject terminal records.
Slots remain used, so they cannot be reused and their class cannot be
unregistered prematurely. Successful child destruction already completed before
a later stop remains completed. No WM_NCDESTROY compensation, guest-memory
access, backend call, guest callback or allocation occurs during quarantine.

There is no resume/retry-destruction path for terminal records. The host retains
arena/backend/session ownership until all users are quiescent, then uses the
existing `d2r_user32_reset` to clear retained tables. Quarantine is not resource
retirement or a substitute for draining queued messages and external owners.

## Verification

Accepted local frozen run:
`build/w40-user32-exit/frozen-d9d363bw`.

Actual command: `python3 build/w40-user32-exit/verify.py`.
The retained ignored runner freezes six runtime sources, all runtime headers,
three test sources, contract-emission dependencies and the ABI catalogue. It
runs one nice-10 compiler at a time, GCC then Clang, C11/O1 with
`-Wall -Wextra -Werror`. `commands.json` and `log-*.txt` retain exact commands
and output; `manifest.json` records SHA-256 inputs. Final `DRIFT: []`.

Both compilers printed:

```text
PASS: 11 normal + 11 stopped + 11 legacy cases; nested ShowWindow/DestroyWindow; lock/depth recovery
user32shim_test: all checks passed
user32_adapter_test: all 2288 checks passed
```

The new fixture covers stop in a WndProc callee, ShowWindow, parent/child/NC
DestroyWindow, geometry, SendMessageA, WM_CREATE, TIMERPROC, DispatchMessageA,
CallWindowProcA and focus transition. Normal zero callback results continue.
Stopped EAX output remains untouched; ESP/current CPU recover. Stopped admission
leaves callback/backend counts unchanged. Destroyed subtrees reject access and
lose timers. Every scenario probes the mutex from a different pthread; an alarm
bounds deadlocks. Fresh normal callbacks after nested stops prove depth recovery.

A standalone reproducible focused build (run from root, output stays ignored):

```sh
run=$(mktemp -d build/w40-user32-exit/recheck-XXXXXXXX)
cp -R runtime/include "$run/include"
cp runtime/src/{user32_adapters,user32shim,dispatch,cpu,pe_image,address_space}.c "$run/"
cp tests/astra_wave40/user32_cooperative_exit_test.c "$run/"
sha256sum "$run"/*.c "$run"/include/d2r/*.h > "$run/manifest.sha256"
for compiler in gcc clang; do
  nice -n 10 "$compiler" -std=c11 -O1 -g -Wall -Wextra -Werror \
    -I"$run/include" "$run"/*.c -pthread -o "$run/$compiler-test" && \
    "$run/$compiler-test" || exit 1
done
sha256sum -c "$run/manifest.sha256"
```

The copied snapshot is the evidence; compare its inputs to live paths before
claiming worktree equivalence. Earlier failed snapshots retain fixture setup
errors (missing copied Python dependency, wrong CPU helper names, class name
below the Win32 atom threshold); they are not acceptance runs.

`python3 tools/repo_guard.py tree` printed
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Owned-source `git diff --check` exited zero. Shared aggregates and canonical
game rebuilds were not run. Inherited GetAsyncKeyState edits were preserved.

Final handoff recheck: `SNAPSHOT INTEGRITY: PASS`; live source drift is
`runtime/include/d2r/crt_native.h` only (concurrent CRT owner edit after the
accepted run). This header is in the broad header snapshot but is not included
by the USER32 test closure. Acceptance remains bound to frozen-d9d363bw.
