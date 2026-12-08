# Act, difficulty and waypoint save preservation

`save_state_test.c` adds independent byte-offset expectations to the existing
broad save roundtrip tests. Its 814-byte expansion save is authored entirely
from documented v96 format facts; it contains empty stats/items and zero skills.
The input is not produced by the serializer under test. Its header includes
nonzero unknown bytes, reserved difficulty bits and waypoint bit 39 to catch
collateral writes. The checksum oracle is independent of the library.

The 262 cases cover an unchanged save, activation and deactivation of each of
39 waypoint bits in all three difficulties, all five saved acts with active
switching across three difficulties, and two-byte travel sentinels at each of
four travel offsets in all three difficulties. Each edited document must match
an independently edited whole-file expectation after serialization/checksum
repair, then survive strict reparse. Inactive difficulties, NPC data, map seed,
hotkeys, unknown bytes, tags, trailer and body are covered by whole-file equality.

This is synthetic parser/serializer preservation evidence. The library treats
quest/waypoint records as opaque bytes; it does not decide travel eligibility.
Sentinel quest values and reserved bits do not claim gameplay validity. No guest
boot or retail equivalence is tested. All retained game-save fixtures currently
identified in this repository were runtime-generated, not retail-written.

Run from repository root (unique private outputs; no Makefile edits):

```sh
mkdir -p build/save-state-check
out=$(mktemp -d build/save-state-check/run-XXXXXXXX)
for cc in gcc clang; do
  "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer -Iruntime/include \
    tests/astra_waypoint_state/save_state_test.c runtime/src/d2s.c \
    -o "$out/test-$cc" || exit
  ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
    "$out/test-$cc" || exit
done
```

Each compiler: `save_state_test: 262 cases, 3930 checks, 0 failures (synthetic only)`.
