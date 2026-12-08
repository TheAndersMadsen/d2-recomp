# Session completion verification — w25-session-check

Status: complete for the frozen portable implementation. No production regression
was observed in the tested invariants. The fixture rejects two deliberate private
regressions. This is Linux authored-callback evidence, not Apple or game execution.

## Test and ownership

`tests/astra_wave25/session_completion_test.c` exercises the real Apple coordinator,
frame session, lifecycle, USER32 input host, DirectSound output lifecycle, resource
preparer, PE loader and arena. It repeats four scenarios four times, alternating
completion-poll-first and explicit-join-first reaping:

- Natural completion preserves a positive callback result without stopping lifecycle.
- Two stop requests while the callback is held leave poll/join busy and destroy
  refused; release permits callback checkpoint to observe stop and return -37.
- Stop after the real worker publishes completion, but before reaping, preserves
  the negative callback result.
- Injected `pthread_create` EAGAIN rolls back input/output; retry on the same
  unstarted session succeeds. Successful sessions remain one-shot after join.

A mutex/condition-variable handshake holds the callback while main checks busy,
result-sentinel preservation, input attachment and refused destruction. A Linux
linker wrapper calls the actual frame worker and signals only after it returns,
so completed-state assertions do not depend on sleeps, iteration counts or elapsed
time. `pthread_join` still joins the real pthread. The external 30-second timeout
is a deadlock failure bound, never a success criterion. Callback wrong-thread
poll/join/destroy operations are rejected.

The worker publishes one authored pixel; main pumps the actual frame queue.
Output close asserts the guest was joined and the input, destination and arena
are still alive. Repeated polls/joins preserve results, close count and one actual
join. Session destruction releases the destination exactly once. The caller then
destroys the borrowed host/lifecycle, shuts down DirectSound, and destroys the
resource owner twice: the wrapper observes exactly one actual arena destruction.
There are 16 successful guest joins, 16 destination destructions and 16 arena
releases per mode; output closes once per successful lifetime plus four failed-
start rollback closes. Authored PE data remains readable through callback and
output close. Empty-listfile MPQs and the minimal PE follow the authored fixture
format in `platform/apple/checks/resources_test.c`; no proprietary bytes are used.

Resource teardown here is an explicit test-caller protocol. Session does not own
or automatically destroy `d2r_apple_resources`. This does not prove that arbitrary
callers obey the documented lifetime preconditions.

## Commands and results

Run from repository root. Frozen evidence directory:
`build/w25-session-check/run-716gutdv/`.

```sh
sh build/w25-session-check/run-716gutdv/verify.sh > build/w25-session-check/run-716gutdv/verify-final.log 2>&1
cat build/w25-session-check/run-716gutdv/verify-final.log
sh build/w25-session-check/run-716gutdv/negative.sh > build/w25-session-check/run-716gutdv/negative.log 2>&1
cat build/w25-session-check/run-716gutdv/negative.log
python3 build/w25-session-check/run-716gutdv/audit.py
python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave25/session_completion_test.c docs/fleet/SESSION_COMPLETION_RESULTS.md docs/fleet/status/w25-session-check.md outbox/w25-session-check.md
```

`verify.sh` creates unique output directories and sequentially configures/builds
only `session-completion`, using one `nice -n 10` compiler with `--parallel 1`.
GCC and Clang use C11, -O1 -g -Wall -Wextra -Werror, assertions enabled. Clang
ASan/UBSan adds `-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer`, with `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1`. No sanitizer diagnostics. Installed SDL3,
compression libraries and existing private CMake executable are used; no install
or download. The private parent CMake registers the test against the unmodified
frozen Apple subdirectory with shell checks enabled, existing resources enabled,
other checks and FFmpeg disabled. Shared CMake is read-only.

Actual final output (identical PASS line for each mode):

```text
MODE: gcc
session completion: PASS (16 lifetimes; natural/stop/late-stop/create-retry; poll/join idempotence; one join, output close, surface release and arena release per successful lifetime)
MODE: clang
session completion: PASS (16 lifetimes; natural/stop/late-stop/create-retry; poll/join idempotence; one join, output close, surface release and arena release per successful lifetime)
MODE: asan
session completion: PASS (16 lifetimes; natural/stop/late-stop/create-retry; poll/join idempotence; one join, output close, surface release and arena release per successful lifetime)
```

Final outputs: `verify-RAoXjg/{gcc,clang,asan}-{config,build,test}.log` and the
corresponding binaries. An initial private draft failed GCC because it omitted
`<SDL3/SDL.h>`; this was corrected before all three successful modes and before
publishing. No shared incomplete C was exposed.

`negative.sh` builds two private replacement session translation units against
the same GCC dependency archive, sequentially, without editing frozen sources.
Natural poll changed to request stop fails the lifecycle assertion; missing audio
close at join fails the result/join/close/detachment assertion. Both exit 134, not
timeout. Core files are disabled. Actual excerpts:

```text
Assertion `status.stopping == (mode == 1 || mode == 2)' failed.
negative-stop: expected assertion rejection (exit 134)
Assertion `result == f.result && joins == 1 && f.closes == f.opens && !f.input.host' failed.
negative-close: expected assertion rejection (exit 134)
Frozen input hashes: PASS (183 files)
Published test matches compiled fixture: PASS
Compiled frozen dependency files: 55
Live compiled dependency drift: runtime/include/d2r/address_space.h, runtime/src/address_space.c
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Scoped whitespace check: exit 0, no output. Negative-control script initially
needed an explicit CMake reconfigure to expose its newly added private targets;
that was corrected before the two successful rejection checks.

## Freeze and limitations

`source-hashes.json` records 183 copied source/config/header inputs;
`compiled-hashes.json` narrows this to 55 dependency files from compiler depfiles.
`published-hashes.json` binds the published fixture to the tested copy. Frozen
files remain byte-identical. Two live address-space inputs changed during the run
under their active owner; their later behavior is **not** covered by this result.
Key frozen SHA-256 values:

- `platform/apple/apple_session.c`: `d87d99d0476c784650b93542283a21d372aec1a4f2d97b81970b4e25c72f96f5`
- `platform/host/game_session.c`: `00dc7247084266d77f67b51aa33268a1833668a3f14cbe0e0852b8e681c8959b`
- `platform/apple/apple_resources.c`: `4bbecd929224659cace346402aec04183687366099975bf1ae584c8be737a9dc`
- `runtime/src/address_space.c`: `dd64685959b4d1781be34631ec596908498c003fc5a1bebd51966a6503e3656d`
- `runtime/include/d2r/address_space.h`: `48aebf399bb462e5fe060a06cea9d3d7c7e18e7f4769a81a88c9268b256b5e1c`

No Apple SDK/device, Objective-C, Metal, actual game startup, actual audio device,
threaded output callback backend, guest-child barrier, park/wake scheduling,
forced termination, exhaustive pthread failure injection or TSan claim. Authored
output callbacks synchronously call the real mixer render API with no buffers;
this verifies lifecycle ordering, not audio content. Existing w19/w21 evidence is
not rerun as an aggregate. No headers, runtime, shared CMake, canonical game
outputs, inherited dirty work, or git state were modified.

## Proposed registration / next

Build owner may register one Linux-only target linking `d2rapple_session` and
`d2rapple_resources`, with C11, assertions enabled and linker flags
`-Wl,--wrap=pthread_create -Wl,--wrap=pthread_join -Wl,--wrap=d2r_mem_destroy`.
Run it with a unique private existing directory argument and 30-second timeout.
The standalone private parent `CMakeLists.txt` is the exact tested recipe.
The test requires GNU-compatible linker wrapping; do not register it as a native
Apple test. No cross-language guard changes are proposed.

Next: accept/freeze the active address-space owner's completed implementation and
rerun this focused target on that combined closure before claiming current-tree
acceptance. Optional registration belongs to the build/CMake owners.
