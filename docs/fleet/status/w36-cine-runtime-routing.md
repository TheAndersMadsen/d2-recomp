# w36-cine-runtime-routing

STATUS: done for isolated callback routing; production activation blocked on a
trusted host surface resolver/provider. READY TO COMMIT (owned files only;
preserve the pre-existing lifecycle changes).

FILES:
- runtime/src/audio_stub_adapters.c
- runtime/include/d2r/audio_stub_adapters.h
- tests/astra_wave36/cine_routing_test.c
- docs/fleet/CINE_RUNTIME_ROUTING.md
- docs/fleet/status/w36-cine-runtime-routing.md
- outbox/w36-cine-runtime-routing.md

VERIFY: exact commands and full compiler script in CINE_RUNTIME_ROUTING.md.

```sh
bash build/w36-cine-runtime-routing/verify-dsc1fcu2/verify.sh > build/w36-cine-runtime-routing/verify-dsc1fcu2/results.log 2>&1
cat build/w36-cine-runtime-routing/verify-dsc1fcu2/results.log
python3 tools/repo_guard.py tree
```

Actual output:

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

The exact manifest drift command is in CINE_RUNTIME_ROUTING.md and was run;
all frozen inputs matched the worktree. GCC/Clang -Wall -Wextra -Werror normal
routing/lifecycle; GCC/Clang ASan+UBSan routing; GCC unchanged audio suite.
Initial run verify-6jqvu_hi also passed; final run adds table-copy and signed
maximum checks plus GCC sanitizers and the complete audio regression.
No aggregate/canonical build, git write, installation, nested agent or schedule.

PROPOSALS: a separate host integration owner supplies a fallible monotonic
clock and a trusted live allocation/lock resolver, wraps cine_binding callbacks,
and verifies real routed decoding/copy. No activation until that exists.
Provider compliance is contractual; the adapter cannot inspect opaque context.
Existing playback docs/header saying routing is unavailable can be updated by
their owner to distinguish available isolated routing from blocked activation.

NEXT: review this interface and assign the trusted surface provider. Detailed
ABI, fatal-error policy, teardown and test limitations are in the owned doc.
