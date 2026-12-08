# w34-guest-thread-lifetime

STATUS: done within read-only production scope; detached-live-child reset hole
confirmed. Production fix and product startup remain unimplemented/gated.

READY TO COMMIT (only these four authored files):
- docs/fleet/GUEST_THREAD_LIFETIME.md
- tests/astra_wave34/guest_thread_lifetime_test.c
- docs/fleet/status/w34-guest-thread-lifetime.md
- docs/fleet/outbox/w34-guest-thread-lifetime.md

VERIFY (repository root, sequential; one nice-10 compiler at a time):

```bash
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -Ibuild/w34-guest-thread-lifetime/probe-jjsxqipf/source/runtime/include build/w34-guest-thread-lifetime/probe-jjsxqipf/source/tests/astra_wave34/guest_thread_lifetime_test.c build/w34-guest-thread-lifetime/probe-jjsxqipf/source/runtime/src/{address_space,winshim,cpu,pe_image,dispatch}.c -Wl,--wrap=pthread_create -lm -o build/w34-guest-thread-lifetime/probe-jjsxqipf/gcc-test
timeout 15s build/w34-guest-thread-lifetime/probe-jjsxqipf/gcc-test return
timeout 15s build/w34-guest-thread-lifetime/probe-jjsxqipf/gcc-test exit
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -Ibuild/w34-guest-thread-lifetime/probe-jjsxqipf/source/runtime/include build/w34-guest-thread-lifetime/probe-jjsxqipf/source/tests/astra_wave34/guest_thread_lifetime_test.c build/w34-guest-thread-lifetime/probe-jjsxqipf/source/runtime/src/{address_space,winshim,cpu,pe_image,dispatch}.c -Wl,--wrap=pthread_create -lm -o build/w34-guest-thread-lifetime/probe-jjsxqipf/clang-test
timeout 15s build/w34-guest-thread-lifetime/probe-jjsxqipf/clang-test return
timeout 15s build/w34-guest-thread-lifetime/probe-jjsxqipf/clang-test exit
python3 tools/repo_guard.py tree
git check-ignore build/w34-guest-thread-lifetime/probe-jjsxqipf/inputs.json
```

Actual output (each compiler exited 0 without diagnostics; each fixture exited 0):

```text
CONFIRMED: reset returned with detached child held live; TEB/stack mapped
PASS: return cleanup unbound TEB, unmapped stack/TEB, restored CPU
CONFIRMED: reset returned with detached child held live; TEB/stack mapped
PASS: exit cleanup unbound TEB, unmapped stack/TEB, restored CPU
CONFIRMED: reset returned with detached child held live; TEB/stack mapped
PASS: return cleanup unbound TEB, unmapped stack/TEB, restored CPU
CONFIRMED: reset returned with detached child held live; TEB/stack mapped
PASS: exit cleanup unbound TEB, unmapped stack/TEB, restored CPU
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
build/w34-guest-thread-lifetime/probe-jjsxqipf/inputs.json
```

Exact drift verification command (also checks owned test equals frozen test):

```bash
python3 - <<'PY'
import pathlib, hashlib, json
p = pathlib.Path('build/w34-guest-thread-lifetime/probe-jjsxqipf')
h = json.loads((p / 'inputs.json').read_text())
d = [s for s, v in h.items() if hashlib.sha256(pathlib.Path(s).read_bytes()).hexdigest() != v]
print(f'Frozen inputs: {len(h)}; live drift: {len(d)}')
for s in d:
    print(s)
assert not d
PY
```

Actual output: `Frozen inputs: 56; live drift: 0`.

Re-run instructions use the existing immutable source snapshot. For a new
review, freeze current inputs into a new unique directory under
build/w34-guest-thread-lifetime and change the prefix; do not refresh the old
source snapshot or use canonical output. This fixture needs GNU-compatible
linker --wrap and pthreads; it is not registered with any shared runner.

LIMITATIONS: outer cleanup observation is not native join; keep arena/dispatch
alive until isolated fixture process teardown. No lifted CRT execution, import
marshalling, process-exit hook, restart, sanitizer or Apple validation. No
production file changed. Broad/global tests forbidden by brief were not run.
No test-only membership implementation. No game-derived bytes introduced.

PROPOSALS: independent retained guest execution membership; atomic admission
closure; exactly-one native join ownership; cooperative stop for running
workers/waits; retained cleanup failures; same-thread structured exit boundaries
with dispatch and callback cleanup. USER32 currently holds recursive locks across
guest callbacks, precluding a blind longjmp hook. See detailed implementation
proposal and evidence in docs/fleet/GUEST_THREAD_LIFETIME.md.

NEXT: assign winshim/dispatch/exit/callback production ownership, implement the
membership barrier first, and have boot owner verify the actual lifted
_beginthreadex route before any guest-wide quiescence claim.
