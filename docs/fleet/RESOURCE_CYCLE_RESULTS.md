# Resource cycle results — wave 26

The frozen current implementation passed the authored resource lifecycle matrix.
No production lifecycle defect was reproduced. Two deliberately broken private
copies were rejected: missing archive close and missing arena destruction.
This is preparation/ownership evidence, not game startup or mounted asset proof.

Test: [resource_cycle_test.c](../../tests/astra_wave26/resource_cycle_test.c).
Read prerequisites: w21-apple-resources and w22-apple-cmake status/outbox reports,
[resource contract](../reversing/APPLE_RESOURCES.md), fleet rules and wave24–26
rosters. Runtime, headers, CMake and existing tests were read-only.

## What was exercised

The 66-byte authored MPQ comes from the existing resource test's documented
`tools/mpq.py build_mpq([])` fixture (alignment prefix omitted). A direct public
MPQ read independently checks that `(listfile)` decodes to CRLF. No game files
are read. The 1024-byte authored PE maps an inert data section at 0x401000.

Twelve cycles each exercise:

- Both optional movie archives absent: prepare succeeds; exact present mask
  contains only the nine required MPQs and Game.exe, with no missing/invalid bits.
- One valid optional movie, alternating its name: prepare succeeds with its bit
  present. Exactly nine or ten scanner opens match closes before prepare returns.
- Invalid optional movie: rejected even though absence was allowed. A valid
  earlier archive has already opened/closed; later scans also finish cleanly.
- Missing and then invalid required patch archive: distinct exact missing and
  invalid masks; identity callback is not called on either scan failure.
- Well-formed PE with one changed authored data byte: exact-byte verifier rejects
  before arena reservation. A repaired root can be reused with the same owner.
- Accepted authored identity but invalid PE section extent: real loader failure
  after reservation unwinds the arena, returning EMPTY with no image/memory.
- Prepared-owner reprepare: rejected without scanning, identity verification or
  pointer replacement. Successful destroy clears all report bits and pointers;
  second destroy performs no additional arena release.

GNU ld wrappers observe real `d2r_mpq_open/close` and `d2r_mem_reserve/destroy`;
no reserve/release errors are injected. Success and every checked failure return
have balanced archive ownership. Linux `/proc/self/fd` returns to baseline and
`/proc/self/maps` contains no fixture archive mapping, including while the PE
owner remains PREPARED. ASan/UBSan with leak detection emitted no diagnostics.

## Exact classifications, preserving current contracts

- Direct MPQ open of ordinary non-archive text: `D2R_MPQ_ERR_NO_HEADER`, output
  archive NULL. Asset validation returns 0 and `no MPQ header found`.
- Resource preparation coarsens that error to `<name>: invalid or unreadable`,
  with only that archive's invalid bit set; it does not expose the MPQ enum.
- Missing required archive: `patch_d2.mpq: missing`, missing bit only.
- Wrong PE identity: callback supplies `authored PE identity mismatch`, preserved
  by prepare; all assets still have valid structural scan bits. This is a test
  verifier's diagnostic, not a new public typed identity error or production hash.
- Reprepare: `Destroy existing resources before prepare`.
- PE loader rejection: nonempty existing loader diagnostic; no invented typed
  resource error and no assertion on private loader wording.

## Verification

Executed from repository root:

```sh
python3 build/w26-resource-cycle/verify.py
python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave26/resource_cycle_test.c docs/fleet/RESOURCE_CYCLE_RESULTS.md docs/fleet/status/w26-resource-cycle.md docs/fleet/outbox/w26-resource-cycle.md
```

Final draft evidence: `build/w26-resource-cycle/run-ujt_leb0/`. Each invocation
creates a unique run directory, snapshots source/header inputs, records SHA-256
hashes, and builds sequentially with one `nice -n 10` compiler. The private
runner's `*.command.json` records every exact compiler argument. Modes use C11,
`-O1 -g -Wall -Wextra -Werror`; sanitize adds Clang address/undefined sanitizers.
Published source is byte-identical to that tested snapshot.

Actual output in each of GCC, Clang and sanitizer modes:

```text
resource cycles: PASS (12 cycles, archives 745/745, arenas 36/36, identities 48)
classification: PASS (optional absent/valid/invalid, required missing/invalid, wrong identity, loader unwind)
```

Private negative-archive removes only `d2r_mpq_close(archive)` from the frozen
asset validator. The next scanner open fails `assert(!live_archive)`.
Private negative-arena replaces the resource destroy guard with `if (0)`,
skipping arena destruction but still clearing the owner. The first EMPTY check
fails the archive/arena balance assertion. Both terminate with SIGABRT (-6);
the runner requires both the signal and expected assertion text. Core dumps
are disabled; no production source is changed. Their leftover fixture files
remain isolated in the negative run's private directory.

```text
negative control: DETECTED (expected assertion, exit -6)
negative control: DETECTED (expected assertion, exit -6)
Frozen input/live dependency hashes: PASS (no drift)
```

For an independent positive rerun without the private Python runner, snapshot
inputs into a new private directory and run the following from repository root:

```sh
resource_run=$(mktemp -d build/w26-resource-cycle/manual-XXXXXX)
mkdir -p "$resource_run/frozen/runtime" "$resource_run/frozen/platform/apple"
cp -R runtime/include "$resource_run/frozen/runtime/"
cp runtime/src/address_space.c runtime/src/pe_image.c runtime/src/mpq.c "$resource_run/frozen/"
cp platform/apple/apple_assets.[ch] platform/apple/apple_resources.[ch] "$resource_run/frozen/platform/apple/"
cp tests/astra_wave26/resource_cycle_test.c "$resource_run/frozen/"
resource_src="$resource_run/frozen"
for resource_cc in gcc clang; do
  nice -n 10 "$resource_cc" -std=c11 -D_DEFAULT_SOURCE -O1 -g -Wall -Wextra -Werror \
    -I"$resource_src/runtime/include" -I"$resource_src/platform/apple" \
    "$resource_src/resource_cycle_test.c" "$resource_src/platform/apple/apple_assets.c" \
    "$resource_src/platform/apple/apple_resources.c" "$resource_src/address_space.c" \
    "$resource_src/pe_image.c" "$resource_src/mpq.c" \
    -Wl,--wrap=d2r_mpq_open -Wl,--wrap=d2r_mpq_close \
    -Wl,--wrap=d2r_mem_reserve -Wl,--wrap=d2r_mem_destroy \
    -lz -lbz2 -pthread -o "$resource_run/$resource_cc"
  "$resource_run/$resource_cc" "$resource_run"
done
```

## Limits and handoff

This Linux-only test uses GNU linker wrapping and procfs; do not register it
unconditionally on Apple. It uses assert and must be compiled without NDEBUG.
It does not test mount ordering, full archive content integrity, MPQ identity,
real imported-PE thunk reuse, retained CLEANUP_REQUIRED retry, concurrent folder
mutation, session borrowing, arbitrary allocation/I/O faults, Apple SDK/device
execution or actual gameplay. Those are not implied by successful preparation.
System compiler/compression libraries were installed inputs, not frozen copies.

CMake registration remains the existing w22 lane; no new target was added.
No canonical/boot/aggregate builds ran: shared acceptance belongs to the build
owner, canonical/boot exclusively to w24-world-play. No runtime fix is proposed.
The build owner may register this separate Linux focused test with the exact
link set above after review; existing reserve-failure tests stay unchanged.
