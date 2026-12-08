# Saved-context activation ownership prerequisite

`seh_activation.h` / `seh_activation.c` add opt-in, bounded ownership
bookkeeping. They do not implement guest resume. No CPU, lifter, SEH dispatch,
FS-chain, guest-memory, or canonical build behavior changes merely by adding
these files. The module has no dependencies beyond standard C headers.

The full w12/w13/w16/w18 reports, `seh.h`, `SEH.md`, and independent integration
review identify an unresolved distinction: a registration selecting
ContinueExecution is not the saved context's destination activation. Existing
CPU source/header have no activation registry to reuse. This separate module
addresses the bookkeeping prerequisite without duplicating chain dispatch or
scope unwind. Earlier native-pad and transfer objections remain open.

## Contract

Allocate a zero-initialized `d2r_seh_activation_registry` in stable storage.
Initialize once with a nonnull CPU identity and half-open guest-stack bounds
`[low, high)`, with `high <= 2^32`. Its address and CPU identity must remain
valid until every token, including stale copies, is discarded. Never copy,
move, clear, or reinitialize it; even an empty initialized registry rejects
initialization. One registry represents one CPU/guest-stack lifetime. External
serialization is required; there is no process-global state or thread safety.
Public structure fields exist for caller-owned allocation only and must not
be modified directly. CPU address reuse and registry storage reuse are outside
the lifetime contract. A registry per stack distinguishes equal numeric guest
ranges on the same CPU. This is trusted integration metadata, not an
unforgeable capability or a defense against corrupted host memory.

- `enter`: supply the exact current parent token, or NULL only when empty.
  Supply a trusted allowed saved-ESP interval inside the registry's stack.
  Returns a fresh nonzero 64-bit generation tied to this registry. Capacity is
  256 active owners. Capacity or generation exhaustion returns EXHAUSTED;
  generation never wraps or resets, including after retirement of every owner.
- `validate`: supply the saved context's explicit owner token, current CPU
  identity, and saved ESP. Reject foreign CPU/registry, retired or absent
  generation, and ESP outside the owner's declared range. Ancestors remain
  valid while descendants live. Bounds are byte bounds with no guessed frame
  alignment, stack ordering, EIP mapping, or native pad inference.
- `leave`: retire only the current top owner on normal return. Leaving an
  ancestor with live children returns ORDER without modifying state.
- `invalidate`: retire the named owner and every descendant, preserving its
  ancestors. This is a bookkeeping operation, not unwind or resource cleanup.
  A repeated invalidation returns STALE. It cannot by itself implement a
  transfer which must preserve its destination owner.

Errors leave registry state and `enter` output unchanged. Output storage must
not alias the registry or parent token. Owner ranges can overlap, including
identical recursive ranges; no address inequality picks an owner. Parentage
comes from explicit entry order and exact parent tokens, not from range
containment. The caller must capture a token at the actual context owner and
retain that token with the saved context. A selecting registration never
appears in this API. If a handler changes a context to a different owner, the
adapter must separately establish that owner; substituting the selecting
registration is invalid integration logic.

`OK` means these declared ownership and bounds checks passed. It does not
prove a live native activation, valid stack mapping, valid context layout,
enterable target, or ability to transfer. Caller failure to call leave or
invalidate can leave falsely declared liveness; no portable C helper can
observe host-frame lifetime automatically.

## Integration proposal (not implemented)

The CPU/lifter/adapter owner should store a registry outside automatically
modified setjmp locals and tie enter/leave to actual lifted-wrapper lifetime.
Use the token saved with the fault context in the resume adapter independently
of `d2r_seh_resume_fn`'s selecting frame. Validate immediately before any
proposed transfer while holding the caller's serialization boundary; do not
cache success across a leave/invalidate/reentry. All error results require an
explicit terminal/integration decision, never fallback to normal guest CALL.

Keep actual landing pads and stable mutable context storage in integration
code. Independently verify a live pad, target dispatch coverage and transfer
ABI, preserve the destination, retire abandoned descendants, and release their
host resources. This module cannot enumerate or release those resources.
Restore guest registers/flags/ESP/EIP/FS as required by the specific ABI and
transfer without a repeated guest prolog or manufactured return address. A
setjmp in a helper which has already returned is still invalid. Registry
storage must outlive tokens even after non-local transfer.

Acceptance still needs actual CPU/lifter tests of native owner/child/recursive
transfers, target failures, restored guest state, and nonexecution of abandoned
calls. No host longjmp, fake CPU restoration, guest resume, game execution,
Apple/device, multiplayer, or full Windows SEH claim is made here. Current boot
context remains the reported post-character-creation 335-byte initial save and
missing control transfer 00464d65 -> 00464d6c, owned by w19-world-target; this
module is not evidence of fixing that transfer. w18-build owns aggregate gates.

## Authored verification

`tests/astra_wave20/seh_activation_test.c` covers nested and identical-range
recursive owners; ancestor/child saved contexts independent of a selecting
registration; foreign CPU and equal-bounds foreign registry on every lifecycle
operation; stale leave/invalidate/parent tokens; reused slots; exact lower and
exclusive upper bounds including 2^32; malformed bounds; missing arguments;
non-top parents and leaves; double initialization; copied registry rejection;
subtree invalidation; 256-owner capacity; and nonwrapping generation exhaustion.
The exhaustion case explicitly uses white-box counter setup, not a public
mutation API. Rejected operations are checked for unchanged bookkeeping and
output. An authored selecting-registration field is changed independently of
the saved child token; no dispatcher or control transfer is simulated.

Final draft: `build/w20-seh-activation/run-BiUr0P/snapshot`.
Final verification: `build/w20-seh-activation/verify-ef09p1h8/verification.json`.
Publication hashes/equality: `build/w20-seh-activation/publication.json`.
Executed `nice -n 10 python3 build/w20-seh-activation/verify.py`: GCC and Clang,
normal and ASan/UBSan, sequential nice10 compilation with C11 and warnings as
errors. Four authored mutants are rejected by assertions: foreign CPU accepted,
generation decremented on leave, incomplete subtree invalidation, and omitted
ESP upper-bound check. These are sensitivity controls, not predecessor defects.
One intermediate private verifier run stopped because its mutation pattern
matched both retirement functions; the selector was narrowed and the full
final run passed. No intermediate source was published.

Portable focused reproduction, using a unique frozen snapshot:

```sh
mkdir -p build/w20-seh-activation
seh_activation_out=$(mktemp -d build/w20-seh-activation/recheck-XXXXXX)
seh_activation_inputs='runtime/src/seh_activation.c runtime/include/d2r/seh_activation.h tests/astra_wave20/seh_activation_test.c'
sha256sum $seh_activation_inputs > "$seh_activation_out/inputs.sha256"
for src in $seh_activation_inputs; do
  mkdir -p "$seh_activation_out/snapshot/$(dirname "$src")"
  cp "$src" "$seh_activation_out/snapshot/$src" || exit 1
done
(cd "$seh_activation_out/snapshot" && sha256sum -c ../inputs.sha256) || exit 1
for cc in gcc clang; do
  for mode in normal san; do
    seh_activation_flags=''
    if [ "$mode" = san ]; then
      seh_activation_flags='-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'
    fi
    nice -n 10 "$cc" -std=c11 -O1 -Wall -Wextra -Werror $seh_activation_flags \
      -I"$seh_activation_out/snapshot/runtime/include" \
      "$seh_activation_out/snapshot/runtime/src/seh_activation.c" \
      "$seh_activation_out/snapshot/tests/astra_wave20/seh_activation_test.c" \
      -o "$seh_activation_out/$cc-$mode" || exit 1
    nice -n 10 "$seh_activation_out/$cc-$mode" || exit 1
  done
done
sha256sum -c "$seh_activation_out/inputs.sha256" || exit 1
```

The test is outside runtime test auto-discovery. Registration is proposed to
w18-build in the owned outbox; no Makefile or peer-owned file was edited.
