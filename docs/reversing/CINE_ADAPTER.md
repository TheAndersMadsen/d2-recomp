# Cinematic import adapter: wave 21 ABI gate

Status (2026-10-07): implementation blocked on semantic ABI evidence. No
callback bridge, guest handle allocator, backend registration API, or new
runtime behavior is published. Existing unsupported behavior is preserved.

## Evidence and decision

The current `metadata/win32-import-contracts.json` records all 15 Bink and
Smacker imports as `partial`. Every row has null `argument_count`,
`parameters`, and `return`. Its evidence establishes only the decorated
stdcall byte count. Specifically:

- `binkw32.dll!_BinkOpen@8`: stdcall, 8 stack bytes.
- `binkw32.dll!_BinkClose@4`: stdcall, 4 stack bytes.
- `smackw32.dll!_SmackOpen@12`: stdcall, 12 stack bytes.
- `smackw32.dll!_SmackClose@4`: stdcall, 4 stack bytes.

The existing adapter correctly describes these as unimplemented imports;
`nargs` in the dispatcher means stack dwords, not a verified vendor C
prototype. Matching those byte counts does not establish filename versus
memory input, flag meanings, a returned object's layout, or close semantics.

[The existing media research](../research/prior-art/apple-and-media.md),
section 3.4, explicitly leaves Game.exe's HBINK field offsets and BinkOpen's
source interpretation open. It cautions that a later header need not describe
the old DLL. No verified guest layout was found in the examined catalogue,
cinematic docs, runtime, host package, or media research. This is a limit of
the evidence examined, not a claim that the facts cannot be recovered.

Returning an invented integer token would not establish that the guest can
safely dereference it. Returning an allocated block with guessed fields would
violate the task's layout constraint. Delegating raw argument interpretation
and guest-block fabrication to a callback would merely move the same missing
contract into the host. Thus neither pair currently qualifies for the requested
concrete import lifecycle. No synthetic success handle is introduced.

## Existing backend is a separate contract

[The decoder package](CINEMATICS.md) exposes
`d2r_cine_open_memory`, `d2r_cine_get_info`, and `d2r_cine_close` in
`platform/host/cine.h`. The input buffer is borrowed until close. A host
`d2r_cine *` and host `d2r_cine_info` are not guest ABI objects and must never
be cast to 32-bit guest handles or copied into a guessed guest structure.

The w12-cine report records 6,743 synthetic checks and standalone private
sample decoding. The w18-cine-check report independently reverified that
package, including 316 synthetic lifecycle checks and 6,001 private sample
checks. These are historical decoder evidence, not wave 21 reruns or proof
of import wiring. Their old D2.LNG boot blocker is stale: this task's supplied
state says D2LNG and the first missing branch are fixed, with
`00464e42 -> 00464e58` assigned to w20-world. Wave 21 performed no boot run.

## Verification performed

The private runner freezes the existing audio stub test, five runtime source
files, runtime headers, and catalogue into a unique directory, hashing every
input. It builds sequentially at nice 10, using C11, `-Wall -Wextra -Werror`,
GCC and Clang, then Clang ASan/UBSan with leak detection. No new C was drafted
or published. No build registration or shared outputs changed.

Command:

```
nice -n 10 python3 build/w21-cine-adapter/verify.py
```

Observed run: `build/w21-cine-adapter/audit-ceh77jko`.
The runner and evidence are ignored local artifacts, not part of the commit
package. Compile commands are stored as `*.command.json`, with compile/test
logs, `registered.tsv`, `hashes.json`, and `drift.json` alongside frozen inputs.

Observed key output:

```
ABI _BinkClose@4: stdcall 4 bytes; partial; argument_count/parameters/return=null
ABI _BinkOpen@8: stdcall 8 bytes; partial; argument_count/parameters/return=null
ABI _SmackClose@4: stdcall 4 bytes; partial; argument_count/parameters/return=null
ABI _SmackOpen@12: stdcall 12 bytes; partial; argument_count/parameters/return=null
ABI gate: BLOCKED (15/15 vendor imports have unverified semantic types)
Registered vendor import identities/stack bytes match catalogue: 15/15
Source drift: none
Existing unsupported-import regression: PASS; callback lifecycle/guest layout: NOT IMPLEMENTED
```

Each of gcc, clang, and clang-san printed `audio stubs: PASS`; compiler logs
were empty. The expected IJL missing-shim and DSOUND contract-mismatch traps
were emitted by the existing negative tests. The codec tests invoke all 15
imports through synthetic PE IAT entries, require EAX zero, exact callee stack
cleanup, no arena traps on unmapped argument values, and diagnostic counts.
Bink's missing/mismatched catalogue contracts are also tested.

This does not test successful open, backend failed-open cleanup, close/reset
ownership, stale-handle rejection, or guest field layouts: no bridge exists.
EAX zero on non-open imports is an inherited diagnostic value, not a claim
of successful decode, copy, or close. No duplicate test was added at
`tests/astra_wave21/cine_adapter_test.c` to imply otherwise.

## Required implementation and host follow-up

1. ABI owner: verify one pair against the exact target version. Record input
   kinds, widths, accepted flags and source lifetime, return and close
   semantics, guest field reads/offsets/widths, and provenance in the catalogue
   or a linked facts document. If an opaque handle is valid, prove there are
   no required guest dereferences along the bounded supported path.
2. Adapter owner: only then implement optional registration and an explicit
   bounded owner registry. Define arena and backend ownership, partial-open
   rollback, duplicate/foreign/stale close rejection, reset ordering, and
   prevention of stale aliasing across allocation reuse. If addresses cannot
   safely be reused, bound lifetime allocations and fail closed at exhaustion.
   Require serialized calls and quiescent reset unless concurrency is designed
   and tested. Keep unsupported modes failing with no handle.
3. Host owner: add a separate host binding module; resolve the verified source
   through the existing asset/MPQ layer, retain the entire input buffer while
   `d2r_cine` borrows it, and free it after decoder close. On partial-open
   failure release both resources; on reset close every live decoder before
   freeing source buffers or destroying the arena. Never store native pointers
   in guest dwords. Register only through an explicit setup opt-in.
4. Build owner: register the focused test and optional binding/dependencies in
   the build once those files exist and pass. The runtime must not acquire an
   unconditional FFmpeg dependency. No host.mk or FFmpeg edits were made here.
5. Required acceptance tests: failed backend open, malformed/unmapped input,
   supported guest field layout with canaries and permissions, wrong-arena and
   unknown close, duplicate/stale close after reuse and reset, bounded capacity,
   reset/backend replacement with live objects, and exactly-once cleanup. Use
   a synthetic backend first; actual decoder and game playback are separate
   acceptance steps. Open/close alone must not be enabled for guest playback
   while the required frame APIs still return diagnostic zeros.

No world-frame, Apple launch, multiplayer, or in-game cinematic proof is
claimed. Broad `make poc test runtime` was not run: this package changes only
documentation, and the active build owner retains shared build authority.
