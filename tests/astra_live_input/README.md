# Live probe input tests

The harness includes the actual `platform/host/boot_probe.c` parser and pump,
renames its program entry, and invokes `input_stream_open`, `input_load` and
`input_peek` directly. No copied parser, game assets, PE, lifted archive or guest
execution is involved. Fake tick/present functions supply deterministic timing;
unrelated frame-memory/import dependencies abort if unexpectedly called. ASan
retains the probe trampoline table, requiring four additional fail-fast stubs.
Each case forks from clean static state and has a five-second alarm so an
accidental blocking read fails rather than hanging the suite. Production command
logs are suppressed within children; failures remain on stderr.

Eleven cases verify:

- Empty nonblocking pipe/EAGAIN and fragmented lines; clean EOF closes channel.
- Ordered mouse messages, `PM_NOREMOVE` preservation, cursor state, queued
  complete commands surviving producer close.
- Invalid descriptor, write-only pipe and regular-file rejection.
- Incomplete EOF and malformed input rejection without executing the bad line
  or its subsequent tail.
- Lifetime 4096-step limit even when the queue drains; partial six-step click
  expansion at 4094 rolls back, while exactly 4096 single steps succeed.
- Initial script's present wait and queued message execute before live tail.
- Overlong lines, embedded NUL, and a 256-byte per-poll budget under blank-line
  flooding.

Run from repository root, private unique output directory:

```sh
mkdir -p build/save-state-check/live-input
out=$(mktemp -d build/save-state-check/live-input/run-XXXXXXXX)
for cc in gcc clang; do
  "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror \
    -ffunction-sections -fdata-sections -Iruntime/include \
    tests/astra_live_input/live_input_test.c -Wl,--gc-sections -pthread \
    -o "$out/test-$cc" || exit
  "$out/test-$cc" || exit
  "$cc" -std=c11 -O1 -g -Wall -Wextra -Werror \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -ffunction-sections -fdata-sections -Iruntime/include \
    tests/astra_live_input/live_input_test.c -Wl,--gc-sections -pthread \
    -o "$out/san-$cc" || exit
  ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
    "$out/san-$cc" || exit
done
```

Verified GCC and Clang, plain and ASan/UBSan, on 2026-10-11. All four runs:

```text
PASS eagain_and_fragments
PASS order_and_noremove
PASS descriptor_validation
PASS eof_partial_rejected
PASS malformed_stops_tail
PASS lifetime_bound_and_rollback
PASS exact_capacity
PASS script_then_live_tail
PASS long_line_rejected
PASS poll_budget
PASS nul_rejected
live_input_test: 11 cases, 0 failures
```

Limits: this tests the production input routines directly, not main's option
parsing, runner descriptor inheritance, screenshot output, Win32 message-loop
integration, named-FIFO read/write mode, or live game behavior. Waiting for live
input does not pause simulation. No archive or production source is modified by
the tests. Initial ASan linking exposed unreferenced trampoline-table metadata
retention; the fail-fast test-only stubs resolved that harness issue, after
which both sanitized builds passed.
