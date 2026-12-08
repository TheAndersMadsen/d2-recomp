# Isolated cine runtime routing (w36)

Implemented an opt-in version-1 `d2r_bink_playback` provider in the audio
adapter. No production installation or build integration was added. The
existing three-field lifecycle interface and inherited edits are preserved.

## Installation and ownership

The setter validates version and all six callbacks before replacing either
lifecycle or frame routing. Rejected tables leave the old owner intact. NULL
removes both. A successful legacy lifecycle setter clears frame routing;
invalid legacy tables leave the current installation intact. Tables are copied.
Context and callbacks remain host-owned, and all callbacks use the embedded
lifecycle context. Installation is all-or-none under externally enforced guest
quiescence, not a concurrent atomic publication mechanism.

Neither setter registers imports, destroys context, closes sessions nor resets
the binding. Close/reset owned sessions, uninstall, then destroy provider
context. Dispatcher reset does not uninstall these callbacks. Callback calls
must be externally serialized and must not reenter adapter setup.

## Guest ABI and errors

The authority is `metadata/abi/cine_frames_verified.json`, restricted to the
reviewed exact 1.14b imports. No metadata facts were changed.

| Import | stdcall bytes | Provider status | Guest EAX |
| --- | ---: | --- | --- |
| DoFrame | 4 | 0 OK | 0 |
| Wait | 4 | 0 ready / 1 early | 0 / 1 |
| CopyToBuffer | 28 | 0 OK | 1 |
| NextFrame | 4 | 0 advanced / 1 held END | incoming EAX |

Copy receives object, destination, signed pitch, movie-height argument, x, y,
flags in that order. Signed pitch conversion handles the full 32-bit range
without implementation-defined unsigned-to-signed conversion. Open/Close
retain their lifecycle behavior, including incoming EAX preservation on Close.
Uninstalled imports retain their old zero returns. Counters include every
entry, including failed callbacks.

Negative or unexpected positive host statuses call `d2r_trap` with an
import-specific message and synthetic PC `0xfffffff4`. If the diagnostic hook
returns, the adapter aborts. This prevents guest continuation after a failure,
including false-ready Wait and leaking host errors into vendor return values.
The provider must finish local cleanup before returning an error. A host trap
handler that unwinds remains responsible for its normal fatal-run teardown.

## Provider contract and activation blocker

This runtime interface intentionally has no dependency on the host decoder.
Providers MUST inject a fallible monotonic nanosecond clock into their context.
DoFrame/Wait wrappers reject clock failure/reversal and map binding results to
the documented host statuses. The adapter cannot inspect opaque provider
context or prove provider compliance.

Copy wrappers MUST resolve destination/pitch against a live host-owned surface
lock that supplies address, capacity, visible dimensions and signed pitch. The
lock must stay live through `d2r_cine_binding_copy`. Never compute capacity or
allocation height from the guest movie-height word. Missing/invalid lock facts
return -1; there is no fallback successful copy. Binding wrappers should map
only COPY_OK to 0; DoFrame only SESSION_OK to 0; Next SESSION_OK/END to 0/1;
other results to -1. Wait forwards its documented 0/1/-1 status.

A production trusted resolver and wrapper are still unavailable in this task.
Do not activate from boot. A separate host integration owner must implement the
provider using `cine_binding` and actual surface allocation/lock ownership,
then verify routed decoding/copy and teardown before considering activation.
Sound, presentation, pixel parity, vendor wrap and timer overflow parity remain
outside the implemented routing contract. No changes were made to binding,
bridge, winshim, boot, build rules, contracts or canonical artifacts.

## Verification and limits

`tests/astra_wave36/cine_routing_test.c` reuses the independently authored PE
fixture from `tests/claude_wave4/audio_stub_test.c`; real PE loader, dispatcher,
CPU, argument extraction and adapter bodies execute. The authored provider
checks context/arena/object, all seven Copy words, signed boundary pitches,
clock failure/reversal and live-lock rejection. Its destination capacity is
host-established while the guest height is UINT32_MAX. It does not decode or
write pixels, and does not claim real surface-provider correctness.

Checks include EAX, stdcall balance, 0/1 statuses, errors and unexpected statuses
for all four operations, no continuation even with a returning diagnostic
hook, empty/missing/partial/version-invalid tables, replacement/copy/uninstall,
legacy setter interactions, counters, stale closed objects and explicit
teardown. Fatal cases run in child processes with core dumps disabled.

Final frozen run: `build/w36-cine-runtime-routing/verify-dsc1fcu2`.
`manifest.json` hashes the copied closure (runtime headers, cine headers,
adapter/CPU/dispatcher/PE/arena/winshim sources, lifecycle binding/test, routing
and audio fixture tests, ABI evidence). No derived game bytes are used.
One nice-10 compiler ran at a time; no aggregate/canonical build was run.
GCC and Clang normal routing and unchanged lifecycle tests passed; both
compilers' ASan/UBSan routing tests passed with leak detection; the unchanged
full GCC legacy audio test passed. Input drift was empty.

Exact frozen rerun command:

```sh
bash build/w36-cine-runtime-routing/verify-dsc1fcu2/verify.sh > build/w36-cine-runtime-routing/verify-dsc1fcu2/results.log 2>&1
cat build/w36-cine-runtime-routing/verify-dsc1fcu2/results.log
python3 tools/repo_guard.py tree
```

The retained script contains these compiler/run commands (paths refer only to
the frozen closure). To create a new run, copy the same manifest paths from the
worktree into a new unique directory's `src`, hash each copied file, and save
this script as that directory's `verify.sh` before running it.

```sh
#!/bin/bash
set -euo pipefail
out=$(cd "$(dirname "$0")" && pwd)
src="$out/src"
for cc in gcc clang; do
 nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g -I"$src/runtime/include" "$src/tests/astra_wave36/cine_routing_test.c" "$src/runtime/src/audio_stub_adapters.c" "$src/runtime/src/dispatch.c" "$src/runtime/src/cpu.c" "$src/runtime/src/pe_image.c" "$src/runtime/src/address_space.c" -pthread -lm -o "$out/routing-$cc"
 nice -n 10 "$out/routing-$cc"
 nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g -I"$src/runtime/include" -I"$src/platform/host" "$src/tests/astra_wave23/bink_lifecycle_test.c" "$src/platform/host/cine_binding.c" "$src/runtime/src/audio_stub_adapters.c" "$src/runtime/src/winshim.c" "$src/runtime/src/address_space.c" -pthread -lm -o "$out/lifecycle-$cc"
 nice -n 10 "$out/lifecycle-$cc"
done
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I"$src/runtime/include" "$src/tests/astra_wave36/cine_routing_test.c" "$src/runtime/src/audio_stub_adapters.c" "$src/runtime/src/dispatch.c" "$src/runtime/src/cpu.c" "$src/runtime/src/pe_image.c" "$src/runtime/src/address_space.c" -pthread -lm -o "$out/routing-san"
ASAN_OPTIONS=detect_leaks=1 nice -n 10 "$out/routing-san"

nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I"$src/runtime/include" "$src/tests/astra_wave36/cine_routing_test.c" "$src/runtime/src/audio_stub_adapters.c" "$src/runtime/src/dispatch.c" "$src/runtime/src/cpu.c" "$src/runtime/src/pe_image.c" "$src/runtime/src/address_space.c" -pthread -lm -o "$out/routing-gcc-san"
ASAN_OPTIONS=detect_leaks=1 nice -n 10 "$out/routing-gcc-san"
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g -I"$src/runtime/include" "$src/tests/claude_wave4/audio_stub_test.c" "$src/runtime/src/audio_stub_adapters.c" "$src/runtime/src/dispatch.c" "$src/runtime/src/cpu.c" "$src/runtime/src/pe_image.c" "$src/runtime/src/address_space.c" -pthread -lm -o "$out/audio-legacy"
nice -n 10 "$out/audio-legacy"
```

Actual final stdout:

```text
cine routing: PASS (real IAT/stdcall/EAX, provider, clock/lock failures, tables, counters, teardown)
bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
cine routing: PASS (real IAT/stdcall/EAX, provider, clock/lock failures, tables, counters, teardown)
bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
cine routing: PASS (real IAT/stdcall/EAX, provider, clock/lock failures, tables, counters, teardown)
cine routing: PASS (real IAT/stdcall/EAX, provider, clock/lock failures, tables, counters, teardown)
  (expected) trap: import ijl11.dll!#5 (thunk 0xfff00150) has no registered shim; called from f_00401000
  (expected) trap: import DSOUND.dll!#2 (thunk 0xfff00030) contract is stdcall/8 bytes but the shim is registered stdcall/3 dwords; called from f_00401000
audio stubs: PASS
input drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Drift check run after verification:

```sh
python3 - <<'PYDRIFT'
import hashlib, json
from pathlib import Path
out = Path('build/w36-cine-runtime-routing/verify-dsc1fcu2')
m = json.loads((out / 'manifest.json').read_text())
drift = [p for p, h in m.items()
         if hashlib.sha256(Path(p).read_bytes()).hexdigest() != h]
print('input drift:', drift)
assert not drift
PYDRIFT
```
