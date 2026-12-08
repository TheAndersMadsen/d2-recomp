# Native CRT candidates for Game.exe 1.14b

The CRT package contains 34 reviewed address candidates, including 33 exported
predicate wrappers and one service-aware `bsearch` operation. These are a
proposal: the current lifter and boot runner do not install them. Root has not
accepted the package. No speedup or game execution with these overrides is
claimed.

The exact supported image SHA256 is
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
Addresses assume its preferred image base. The runtime helpers do not identify
or hash an image; the build/host integration must reject other versions and
relocated addresses before enabling the proposal.

## Inventory and provenance

`metadata/crt/crt_functions.toml` records 909 recovered entries: 568 identified
and 341 unresolved. Its classifications are 34 `replace-native` candidates,
851 `keep-lifted`, and 24 `startup-only`. `replace-native` means guarded
eligibility, not unconditional replacement. `complete_identification=false`:
the inventory is not exhaustive for inlined STL or CRT code outside its stated
coverage. Zero call/operation counts on the added `_atol` thunk mean no retained
call-graph measurement, not proof that it is unused.

Inherited Rich-header facts identify VC8 / Visual C++ 2005, build 50727, and
linker 8.0. The service pack is unknown. FID version matches are compatibility
evidence, not a unique toolchain fingerprint; conflicting names remain
unresolved. Wave12 reconciles the four inherited secure-call candidates and
adds the already-tested `_atol` thunk to the catalogue. No function identity
was invented from an address range.

`metadata/crt/invalid_parameter.toml` retains the predecessor's static caller
facts. Its dynamic diagnosis is historical: `fprintf` at 0x006876e4 received
stream=0 after failed GameLogs opens; caller return 0x00687718 reached
`_invalid_parameter` at 0x0068bc37 and Watson at 0x0068bb03. This was a secondary
crash-logger error after an earlier Halt, not the initiating failure. The
0x0068bc6b alias name `_invalid_parameter_noinfo` has only medium confidence.
Wave12 did not rerun boot or suppress invalid-parameter behavior.

## Runtime and fallback contract

Include `d2r/crt_native.h` and link `runtime/src/crt_native.c` with the existing
address-space implementation. Pure wrappers add no dispatcher dependency.
`d2r_crt_native_call` is an operation-level helper; only the address table from
`d2r_crt_native_overrides` identifies reviewed guest entries. Additional helper
operations, such as wide strings, are synthetic-tested but are not approved
address overrides.

All table entries use guest cdecl: arguments start at `[ESP+4]`, results are
32-bit EAX, return pops EIP and advances ESP by four, and EBX/ESI/EDI/EBP remain
preserved. Guest pointers and UTF-16 units never become host pointers or host
`wchar_t` values. Callers must supply the normal ABI state, including DF clear.
Volatile registers/flags need not reproduce lifted implementation artifacts.

`int d2r_crtn_name(d2r_cpu *c)` and
`d2r_crt_native_try(c, address, services)` return:

- 1 after completing the callee return;
- 0 before guest register or memory mutation, requiring the original lifted
  body to execute on the unchanged call frame.

Memory faults follow the arena trap contract; invalid/unmapped-memory fault
ordering is not established as equivalent. Supported guarded behavior:

- C-locale ctype uses the guest ctype table's masks; locale-sensitive helpers
  defer when the image's locale-changed flag is nonzero.
- Integer parsing uses 32-bit Windows ranges, including signed minimum and
  unsigned negation. Invalid input pointers/radices and overflow defer before
  end-pointer writes; the original body retains errno/TLS behavior.
- Integer/byte formatting builds output privately, up to 4096 output bytes.
  Unsupported fields anywhere, all floating conversions, `%n`, wide character
  formats and excessive output defer. `_snprintf`/`_vsnprintf` with a nonnull
  destination defer on exact fill or truncation; they are not host C99
  `snprintf`. NULL destination with count zero is a tested count-only case.
- Secure copy/string functions handle successful cases. `strncpy_s` supports
  count=UINT32_MAX truncation with return 80 (`STRUNCATE`), and the tested
  count-zero cases. Invalid-parameter/capacity errors defer unchanged.
- `bsearch` preserves lower-middle selection and duplicate-key pointer identity.
  The generic API needs `d2r_crt_services services = { d2r_call_guest };`.
  The comparator receives two guest pointers through guest cdecl. Its JSON row
  stays disabled because no one-argument service-free wrapper exists.

`rand`, `qsort`, floating parse/format, libm and CRT allocation/FILE/TLS/startup
remain lifted. There is no host PRNG substitution or shipped emulator/JIT.

## Exact lifter and boot seam (not implemented here)

`metadata/crt/overrides.json` is a sorted array retaining the proposed `va`,
`try_symbol`, `enabled` interface. Each row also records name, operation,
fixed stack dword count (excluding return), image hash, ABI, required services,
guard, fallback and `review_status="candidate-tested"`. `enabled=true` is a
proposed selection for a future lifter option; it is not runtime installation
or root acceptance. The validator checks table, wrapper declaration/body and
catalogue agreement, not execution evidence.

The lifter owner needs an opt-in loader for `try_symbol` records, distinct from
unconditional `void` overrides. In `FuncLifter.emit`/`emit_tu`, retain each
original body as externally callable `l_<va>` and emit the wrapper, for example:

```c
void l_00684f6a(d2r_cpu *c); /* original lifted implementation */
void f_00684f6a(d2r_cpu *c) {
    if (!d2r_crtn_sprintf(c)) l_00684f6a(c);
}
```

Use `f_<va>` in `emit_call`, external tail transfers and `emit_targets_tu`.
Existing CALL setup pushes exactly one guest return address; the wrapper must
not push another. Existing tail-transfer setup retains its current frame.
Fallback must call `l_<va>`, never dispatch through `f_<va>` recursively.
Interior/alternate entries must continue to the appropriate lifted body and
must not enter the native entry wrapper with a partial CRT frame. Include the
CRT header in generated wrapper translation units. A resolver-only hook is
insufficient: resolved targets and direct native C calls bypass it.

The boot/build owner must plumb the opt-in selection through `build_game.py`
and `run_boot.py`, validate the loaded image and link `crt_native.c` wherever
the generated wrappers are linked. No current CLI flag is claimed. Initially
keep `bsearch` lifted. To enable it later, explicitly provide the guest-call
service and test real callback re-entry through the wrapper; do not install a
process-global mutable callback pointer.

Before canonical promotion, the owners should prove synthetic direct call,
indirect dispatch, tail call, alternate-entry bypass and unsupported-format
fallback. Retain an overrides-disabled archive or dispatch directly to `l_*`
for differential testing: comparing a native wrapper with itself is not an
oracle. Only the boot owner should then run the canonical boot milestone.

## Verification

Wave12 fresh GCC and Clang frozen lifted runs each report:

```text
crt_native: 378011 property/ABI cases, 99122 lifted comparisons, 34 proposed overrides PASS
```

Both private synthetic C11 builds also pass `-Wall -Wextra -Werror` and UBSan
with 378011 cases and zero lifted comparisons. The tests cover return bits,
cdecl return/stack, nonvolatile registers, 64 KiB scratch/fake TLS memory,
`bsearch` comparator sequence, secure-string boundaries, count-only formatting,
exact-fill fallback, final mapped-byte string length and predicate no-mutation.
The additional 13 boundary cases include seven lifted comparisons.

The oracle is a frozen copy of the pre-existing `build/game/libgame114b.a`, not
a fresh relift and not a dev x86 emulator. This does not establish equivalence
for all inputs, production TLS initialization, all memory faults, callback
side effects outside the tested model, Apple/device execution, gameplay,
networking or determinism. The existing suite uses fixed bounded synthetic
loops; no whole-game corpus was generated. No runtime implementation change
or additional override was needed by these checks.

Run from the repository root, with fresh output directory names and one
compiler at a time:

```sh
nice -n 10 python3 tools/recomp/test_crt_match.py
nice -n 10 python3 tools/recomp/crt_match.py --check metadata/crt/crt_functions.toml --check-overrides metadata/crt/overrides.json
nice -n 10 python3 tools/recomp/test_crt_match.py --lifted --cc gcc --out build/w12-crt/review-gcc
nice -n 10 python3 tools/recomp/test_crt_match.py --lifted --cc clang --out build/w12-crt/review-clang
```

The 16 Python tests use no private game input. Lifted verification requires the
local image and existing archive; it snapshots its inputs and emits compiler
commands, SHA256 hashes and drift in `report.json`. Never count missing private
fixtures as a passing comparison. See `docs/fleet/status/w12-crt.md` for exact
executed commands, artifact paths and the root review file list.
