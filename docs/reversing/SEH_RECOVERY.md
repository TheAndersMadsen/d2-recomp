# Explicit host recovery boundaries

Wave22 adds an optional mark/close/retire protocol to `seh_activation.c/.h`.
It resolves the w21 abandoned-owner counterexamples **when the host recovery
site explicitly participates**. Nothing detects arbitrary `longjmp`, registers
lifted wrappers automatically, installs a jump buffer, or enables guest resume.
CPU callback behavior and `d2r_cpu` layout are unchanged; `cpu.h` documents the
obligation and the authored tests execute the actual CPU callback entry points.

Read together with [activation ownership](SEH_ACTIVATION.md),
[the w21 lifetime objection](SEH_LIFETIME.md), and
[the retained guest-transfer requirements](SEH.md). Earlier reports describe
historical evidence; their unregistered-escape objection remains reproducible.

## Host protocol

1. Initialize the caller-owned registry once for a stable CPU and guest-stack
   lifetime. Serialize access. Preserve the existing token/storage lifetime
   contract; registry storage cannot be copied, moved, or reinitialized.
2. At the live host recovery destination, call
   `d2r_seh_recovery_mark_current(registry, cpu, &mark)` before entering code
   that can escape. It registers the exact current owner prefix, including
   an empty prefix, and returns a fresh recovery-generation token. Store the
   mark and mutable recovery data outside modified nonvolatile automatic
   objects in the activation containing `setjmp`. A helper which executes
   `setjmp` and then returns is not a valid recovery destination.
3. On normal completion, owner epilogues leave normally, then
   `d2r_seh_recovery_close(registry, cpu, mark)` consumes the newest boundary.
   Both the saved owner depth and boundary nesting must match; otherwise it
   returns ORDER without mutation. A returning callback preserves live owners.
4. After an escape, the surviving host catch site must call
   `d2r_seh_recovery_retire(registry, cpu, mark)` **before validating owners or
   reusing the registry/CPU**. This retires only owners entered after the mark,
   keeps the preserved parent prefix, and consumes that mark and every younger
   mark. Alternatively retire immediately before a guaranteed nonreturning
   transfer to that exact host boundary. Execution must not continue through
   retired wrappers. An error requires an explicit terminal/integration
   decision; it never authorizes blind reuse.

Marks use a separate nonwrapping 64-bit sequence and a bounded 256-entry stack.
Owner and recovery generations never reset. Repeated consumption returns
STALE, including copied tokens. Equal-depth or empty nested boundaries remain
separate identities: retiring the outer one stales all younger marks. Normal
owner leave or subtree invalidation also stales boundaries whose preserved
owners were removed, before another owner can reuse the same depth. This
preserves the depth/identity invariant without guessing native stack addresses.
Foreign CPU/registry, missing output, capacity and generation exhaustion fail
without changing the registry or output. Storage fields remain module-private;
tokens are trusted bookkeeping, not unforgeable capabilities.

The registry has additional private-layout fields, so consumers must rebuild
against the updated header. There is no new link dependency for `cpu.c`, and
no production code calls the new API by default.

## Scope and remaining integration gate

The test installs CPU trap and unresolved hooks through `d2r_cpu_set_trap` and
`d2r_set_unresolved_hook`. Authored native owner functions enter through real
`d2r_call_extern`/`d2r_dispatch` target lookup. Nested callbacks reach
`d2r_trap`, `d2r_callother`, or `d2r_x87_todo`; unresolved escapes use both
control-flow entry points. Test-only `longjmp` reaches a live host catch site;
explicit retirement then makes the two nested abandoned tokens, or the single
unresolved-owner token, STALE while the saved parent still validates. Counters
prove abandoned epilogues/statements did not execute. Returning callbacks keep
owners valid until normal epilogues. Slot reuse cannot revive old generations.
Both catch-site retirement and immediate pre-escape retirement are exercised.

No partial production wrapper integration is published. CPU traps alone cannot
cover memory callbacks, budget exits, signals, adapter escapes, direct lifted
calls, alternate entries or CRT/jumptable exits. The host/lifter/dispatch owners
must establish coverage for **every permitted escape and ordinary exit** before
turning on wrapper tracking. Boundary registration, all failure policies and
host-resource cleanup must be coordinated. These APIs are not async-signal-safe;
a signal recovery design must return to safe host code before using them and
must separately establish that interrupted registry updates remain sound.

Retirement is only bookkeeping. It neither restores CPU registers, ESP, EIP,
flags, FS or guest stack, nor unwinds guest scopes or releases host resources.
Exact saved-context destination identity, live native pad, interior target
coverage, ABI restoration, and guest ContinueExecution remain unresolved.
The selecting SEH registration still cannot substitute for the destination.
No boot was run. Reported native menu/creation/save progress is context only;
there is no world proof here, and missing-branch recovery remains separate work.

## Executed verification

Draft C/header files remained under ignored `build/w22-seh-recovery/` until
GCC and Clang passed `-std=c11 -O1 -Wall -Wextra -Werror`, normally and with
`-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer`. One nice10 compiler ran at a time with frozen inputs
and unique outputs. Commands, SHA256 input hashes and full logs are retained in:

- `build/w22-seh-recovery/verify-rk6x5byi/verification.json`: new recovery,
  inherited w20 activation, and inherited CPU suites, all twelve executions
  passed; input drift `[]`.
- `build/w22-seh-recovery/controls-9toh8jlr/verification.json`: four authored
  mutations rejected by assertions (retain abandoned owners, retire parent,
  keep consumed equal-depth marks, revive stale anchor). These are sensitivity
  controls, not predecessor defects.
- `build/w22-seh-recovery/w21-control-7dvbncf_/snapshot/build/w21-seh-lifetime/verify-jrrp1mv4/verification.json`:
  unchanged w21 runner/lifter on a private snapshot, all four variants still
  reproduce unregistered escapes. Nothing outside the owned build directory
  receives these outputs.
- `build/w22-seh-recovery/publication.json`: exact equality of four published
  source/header files to the tested draft; `cpu.c` unchanged from entry.

Executed commands:

```sh
nice -n 10 python3 build/w22-seh-recovery/verify.py
nice -n 10 python3 build/w22-seh-recovery/controls.py
nice -n 10 python3 "$(cat build/w22-seh-recovery/w21-control)/tests/astra_wave21/seh_lifetime_test.py"
python3 tools/repo_guard.py tree
```

The private verifier accepts `--live` for a new snapshot of published inputs.
For a portable focused rerun without private scripts, from the repository root:

```sh
mkdir -p build/w22-seh-recovery
seh_out=$(mktemp -d build/w22-seh-recovery/recheck-XXXXXX)
seh_inputs='runtime/src/cpu.c runtime/src/address_space.c runtime/src/seh_activation.c runtime/include/d2r/cpu.h runtime/include/d2r/address_space.h runtime/include/d2r/fp80.h runtime/include/d2r/seh_activation.h tests/astra_wave22/seh_recovery_test.c'
sha256sum $seh_inputs > "$seh_out/before.sha256"
for src in $seh_inputs; do
  mkdir -p "$seh_out/snapshot/$(dirname "$src")"
  cp "$src" "$seh_out/snapshot/$src" || exit 1
done
(cd "$seh_out/snapshot" && sha256sum -c ../before.sha256) || exit 1
for cc in gcc clang; do
  for mode in normal san; do
    seh_flags=''
    if [ "$mode" = san ]; then
      seh_flags='-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'
    fi
    nice -n 10 "$cc" -std=c11 -O1 -Wall -Wextra -Werror $seh_flags \
      -I"$seh_out/snapshot/runtime/include" \
      "$seh_out/snapshot/tests/astra_wave22/seh_recovery_test.c" \
      "$seh_out/snapshot/runtime/src/cpu.c" \
      "$seh_out/snapshot/runtime/src/address_space.c" \
      "$seh_out/snapshot/runtime/src/seh_activation.c" \
      -o "$seh_out/$cc-$mode" || exit 1
    nice -n 10 "$seh_out/$cc-$mode" || exit 1
  done
done
sha256sum -c "$seh_out/before.sha256" || exit 1
```

Aggregate make/check_all gates remain with w21-aggregate; they were not run
against shared outputs. Focused test registration is proposed in the owned
outbox, not applied to Makefile or CI.
