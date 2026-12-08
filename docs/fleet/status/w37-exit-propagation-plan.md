# w37-exit-propagation-plan

STATUS: DONE for assigned code-generation prerequisite proof and implementation
plan. Production cooperative ExitProcess support remains unimplemented and
blocked on the proposed cross-owner changes. Verified 2026-10-07T20:29:51Z.

## FILES / READY TO COMMIT

Only these complete files belong to this worker:

- `docs/fleet/EXIT_PROPAGATION_IMPLEMENTATION.md`
- `tests/astra_wave37/test_exit_guard_codegen.py`
- `docs/fleet/status/w37-exit-propagation-plan.md`
- `outbox/w37-exit-propagation-plan.md`

`outbox/` is the location explicitly authorized by this task. No applicable
AGENTS.md was present in the touched/read source ancestor paths; fleet rules
and README were read. Shared dirty files were left in place. Production files
were only read/frozen, never edited. No git writes, installs, nested agents,
schedules, aggregate/canonical rebuild, boot or game retranslation ran.

## VERIFY

Re-run from repository root:

```sh
python3 tests/astra_wave37/test_exit_guard_codegen.py
```

Exit 0. Frozen run:
`build/w37-exit-propagation-plan/frozen-_1lerv1d`.
Sequential GCC and Clang compilations used one nice-10 compiler at a time,
both with `-std=c11 -O1 -Wall -Wextra -Werror -fno-strict-aliasing`.
Neither compiler emitted a warning. Each probe completed within its 20-second
subprocess timeout. Exact printed compile commands (working directory is the
frozen run above) were:

```sh
nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -fno-strict-aliasing -Iruntime/include probe.c runtime/src/cpu.c runtime/src/address_space.c runtime/src/dispatch.c runtime/src/pe_image.c runtime/src/winshim.c runtime/src/kernel32_process_adapters.c runtime/src/user32shim.c runtime/src/user32_adapters.c -pthread -lm -Wl,--wrap=d2r_register_shim -o probe-gcc
nice -n 10 clang -std=c11 -O1 -Wall -Wextra -Werror -fno-strict-aliasing -Iruntime/include probe.c runtime/src/cpu.c runtime/src/address_space.c runtime/src/dispatch.c runtime/src/pe_image.c runtime/src/winshim.c runtime/src/kernel32_process_adapters.c runtime/src/user32shim.c runtime/src/user32_adapters.c -pthread -lm -Wl,--wrap=d2r_register_shim -o probe-clang
```

The runner invokes `./probe-gcc` and `./probe-clang` sequentially from that
directory. Complete outputs are saved as `gcc.log` and `clang.log`. Identical
exit-signaled output and final summary from **each** compiler's executable:

```text
direct-lifted signal=1 caller-write=1 leaf-write=1 register-write=1 esp=restored current=restored callback-depth=0
direct-external signal=1 caller-write=1 leaf-write=0 register-write=1 esp=restored current=restored callback-depth=0
computed-CALL signal=1 caller-write=1 leaf-write=0 register-write=1 esp=restored current=restored callback-depth=0
CALLIND signal=1 caller-write=1 leaf-write=0 register-write=1 esp=restored current=restored callback-depth=0
tail-lifted-caller signal=1 caller-write=1 leaf-write=1 register-write=1 esp=restored current=restored callback-depth=0
tail-external-caller signal=1 caller-write=1 leaf-write=0 register-write=1 esp=restored current=restored callback-depth=0
tail-indirect-caller signal=1 caller-write=1 leaf-write=0 register-write=1 esp=restored current=restored callback-depth=0
switch-case-caller signal=1 caller-write=1 leaf-write=0 register-write=1 esp=restored current=restored callback-depth=0
switch-default-caller signal=1 caller-write=1 leaf-write=0 register-write=1 esp=restored current=restored callback-depth=0
native-callback signal=1 caller-write=1 leaf-write=1 register-write=1 esp=restored current=restored callback-depth=1
early-ordinary-return sentinel-diagnostic=1 esp=restored current=restored
PASS: 10 normal controls + 10 actual generated continuation gaps + sentinel blocker
```

Ten corresponding `signal=0` controls also passed; full lines are retained in
both logs. The pass is evidence of the current **defect**, not fixed exit
support. No rewritten/generated-guard prototype was substituted for production.

Negative zero-after-exit gate, run exactly as:

```sh
python3 - <<'PY'
import subprocess
p = subprocess.run(['python3', 'tests/astra_wave37/test_exit_guard_codegen.py', '--require-zero-after-exit', 'build/w37-exit-propagation-plan/frozen-_1lerv1d'], capture_output=True, text=True)
print(p.stdout, end='')
print('ZERO_GATE_EXIT', p.returncode)
assert p.returncode == 1
PY
```

Wrapper exit 0; underlying gate expected exit 1:

```text
ZERO_AFTER_EXIT REJECT ["direct-lifted", "direct-external", "computed-CALL", "CALLIND", "tail-lifted-caller", "tail-external-caller", "tail-indirect-caller", "switch-case-caller", "switch-default-caller", "native-callback"]
ZERO_GATE_EXIT 1
```

Frozen/live comparison:

```sh
python3 tests/astra_wave37/test_exit_guard_codegen.py --check-snapshot build/w37-exit-propagation-plan/frozen-_1lerv1d
```

Exit 0:

```text
FROZEN_HASH_CHECK PASS
MANIFEST_SHA256 fe7ce9597442a81162fe95cc4bae43c332c2d09124b37fe85060c26c7f721935
LIVE_DRIFT []
```

The manifest hashes the authored test, actual lifter, eight compiled production
C sources and runtime headers. Documentation and the additionally inspected
`crt_native.c` are not frozen compiler inputs. Drift detection is a point-in-time
comparison; it does not freeze other agents. New runs create unique directories.

```sh
python3 tools/repo_guard.py tree
```

Exit 0:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Limits

Authored P-code only; actual lifter/runtime compiled unchanged. The real
registered ExitProcess adapter was captured and directly invoked by an authored
target with authored arguments; this is not IAT or PE-loader coverage. Returning
legacy hook/trap behavior remains invalid outside this diagnostic experiment.
Ordinary callback stack/current-CPU/depth restoration was checked; USER32 lock
cleanup, stop-mode early return, generated guards, CRT comparator exit,
TerminateProcess, worker quiescence, blocked child behavior and reusable game
session release were **not** implemented or demonstrated. No sanitizer or game
boot claim. The sentinel experiment restores ESP only because its trap returns.

## PROPOSALS

Root should assign production owners for exact sections in
`docs/fleet/EXIT_PROPAGATION_IMPLEMENTATION.md`: all three `emit_call` transfer
arms plus the separate `emit_op:CALLIND` arm, entry/CRT wrapper admission,
CPU-bound cooperative stop predicate, dispatcher stopped outcome and mandatory
ESP/current-CPU cleanup, resolver skip of stopped guest RET emulation, explicit
process exit mode and callback cleanup. Preserve existing tail returns.
Audit USER32 native continuation/recursive cleanup and CRT BSEARCH comparator
continuation before enabling either path. No unconditional spinlock unlock at
every generated guard, legacy global-bit shortcut, or nonlocal unwind.

## NEXT

Assign those lifter/dispatcher/process/callback production sections, implement
the proposed contracts, then migrate the authored cases to require zero
post-exit guest effects with normal-control parity, stack/depth/lock cleanup
and diagnostic preservation. `w37runtimeadoption` must not adopt exit support
in `newgame_runtime` before these prerequisites. Boot remains solely
`w36combatreload`; Makefile/checkall belongs to `w36buildframe`; public checker,
read-only surface analysis, acceptance index and milestone docs retain their
active owners. No request to change those lanes for this proof.
