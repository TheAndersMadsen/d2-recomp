# w35-exit-boundary-design

STATUS: DONE for investigation/test/proposal; production reusable exit boundary
remains BLOCKED on the explicitly proposed cross-owner work. No runtime fix or
parity/device/boot claim. No production edits, git writes, nested agents,
installations, schedules, aggregate checks or canonical rebuilds.

## READY TO COMMIT

Only these four files are this worker's deliverables:

- docs/fleet/PROCESS_EXIT_BOUNDARY.md
- tests/astra_wave35/exit_callback_lock_test.c
- docs/fleet/status/w35-exit-boundary-design.md
- outbox/w35-exit-boundary-design.md

Inherited dirty work was left in place. There were no applicable AGENTS.md files
in the edited/source ancestor paths; the two discovered AGENTS files belong to
unrelated third-party/reference subtrees. Fleet rules and wave35 roster read.

## VERIFY

Frozen compiler working directory (all three compilers used this same frozen
input set; GCC command initially used equivalent root-prefixed input paths):

```sh
cd build/w35-exit-boundary-design/20261007T220934-r4
nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -fno-strict-aliasing -Iruntime/include tests/astra_wave35/exit_callback_lock_test.c runtime/src/{winshim,dispatch,cpu,pe_image,address_space,user32shim,user32_adapters,kernel32_process_adapters}.c -pthread -lm -Wl,--wrap=pthread_mutex_lock,--wrap=pthread_mutex_unlock,--wrap=d2r_register_shim -o probe-gcc && timeout 50 ./probe-gcc
nice -n 10 clang -std=c11 -O1 -Wall -Wextra -Werror -fno-strict-aliasing -Iruntime/include tests/astra_wave35/exit_callback_lock_test.c runtime/src/{winshim,dispatch,cpu,pe_image,address_space,user32shim,user32_adapters,kernel32_process_adapters}.c -pthread -lm -Wl,--wrap=pthread_mutex_lock,--wrap=pthread_mutex_unlock,--wrap=d2r_register_shim -o probe-clang && timeout 50 ./probe-clang
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -fno-strict-aliasing -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Iruntime/include tests/astra_wave35/exit_callback_lock_test.c runtime/src/{winshim,dispatch,cpu,pe_image,address_space,user32shim,user32_adapters,kernel32_process_adapters}.c -pthread -lm -Wl,--wrap=pthread_mutex_lock,--wrap=pthread_mutex_unlock,--wrap=d2r_register_shim -o probe-san && ASAN_OPTIONS=detect_leaks=0 timeout 50 ./probe-san
```

All three commands exited 0, no compiler warnings or sanitizer diagnostics.
Each produced:

```text
ShowWindow/returning-hook: held-at-hook=1 current-cpu-cleared=1 lock=released esp=restored continuation=1
ShowWindow/pthread_exit: held-at-hook=1 current-cpu-cleared=1 lock=EBUSY esp=not-restored continuation=0
DestroyWindow/returning-hook: held-at-hook=1 current-cpu-cleared=1 lock=released esp=restored continuation=1
DestroyWindow/pthread_exit: held-at-hook=1 current-cpu-cleared=1 lock=EBUSY esp=not-restored continuation=0
PASS: four isolated callback/dispatch boundary probes (no safe unwind claimed)
```

Leak checking deliberately disabled; process disposal is not release proof.
Directly invoking the captured real ExitProcess adapter does not test IAT
binding. No longjmp is implemented/tested. Failed authored fixture snapshots
r1/r2/r3 and their reasons are documented in PROCESS_EXIT_BOUNDARY.md.

From repository root:

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Exact hash/drift command from root:

```sh
python3 - <<'PYHASH'
from pathlib import Path
import hashlib
r=Path('build/w35-exit-boundary-design/20261007T220934-r4')
lines=(r/'SHA256SUMS').read_text().splitlines()
drift=[]
for line in lines:
 h,n=line.split('  ',1)
 if hashlib.sha256(Path(n).read_bytes()).hexdigest()!=h: drift.append(n)
print('FROZEN_MANIFEST_SHA256',hashlib.sha256((r/'SHA256SUMS').read_bytes()).hexdigest())
print('LIVE_DRIFT',drift)
for n in ['runtime/src/winshim.c','runtime/src/user32shim.c','runtime/src/user32_adapters.c','runtime/src/dispatch.c','runtime/src/kernel32_process_adapters.c','tests/astra_wave35/exit_callback_lock_test.c']:
 print(hashlib.sha256((r/n).read_bytes()).hexdigest(),n)
PYHASH
```

```text
FROZEN_MANIFEST_SHA256 09634cf24c358e3b83e691370da8555f79d6d46c71f3c4b6b7cc6d2dcb0181b3
LIVE_DRIFT []
2680d42da458d5ec59edcd7683955685f443eb5f67efde13b158a5c33930cd4c runtime/src/winshim.c
ff01d11aba51827f45ce317cddf2407af473290045b95136e453e2f649f8b2ab runtime/src/user32shim.c
81ee03fab034c86fbb5ce1ade5571a3932c9961726c062a54c07432f45277bce runtime/src/user32_adapters.c
a6350cd5c56f01a3797e84f5a0f4a8849cc00a334ddd127350aae240b6208d28 runtime/src/dispatch.c
085b56adb8cc2c21e0235ec8a4845c6d9ac7e76af4e872884f7e48dfe988284e runtime/src/kernel32_process_adapters.c
c208f671c442ed7152d25e74969b5349b8e4e59ef3b108248d41656b0afc972b tests/astra_wave35/exit_callback_lock_test.c
```

For a later verification, copy the manifest-listed files into another unique
ignored build/w35-exit-boundary-design directory before compiling; do not
silently treat new active-owner source as the above snapshot. Check manifest
inside that snapshot with `sha256sum -c SHA256SUMS`. No private/game-derived
inputs are used. The source-only compile recipe also works from a fresh copy of
the listed source/header dependencies; the frozen binaries are not deliverables.

## PROPOSALS / NEXT

Root should assign process-adapter, dispatcher/USER32 and lifter owners for the
exact changes in PROCESS_EXIT_BOUNDARY.md. An outer longjmp or pthread_exit hook
cannot be accepted as session support. Require instrumented ordinary returns
with zero post-exit guest instructions, no further callback delivery, lock and
TLS/ESP cleanup, and completed child/callback quiescence before runtime adoption.
w35-thread-membership retains winshim; w33-runtime-prepare retains its new module;
w33-combat-observation alone owns boot/canonical. No request to broaden their
current work or mutate audio/cine/build/acceptance/gallery/header-checker lanes.

## Final live-source drift — 2026-10-07T20:19:07Z

The earlier `LIVE_DRIFT []` was accurate at its check time. Final verification
of every frozen manifest row passed, but concurrent live-source drift appeared:

```text
FROZEN_HASH_CHECK PASS
LIVE_DRIFT ['runtime/include/d2r/audio_stub_adapters.h', 'runtime/src/winshim.c']
```

Command:

```sh
sha256sum runtime/include/d2r/audio_stub_adapters.h runtime/src/winshim.c build/w35-exit-boundary-design/20261007T220934-r4/runtime/include/d2r/audio_stub_adapters.h
```

```text
88efbdddc74894b5b18c231cf8546b013d1418cefa6eb900f22db528203c27a2  runtime/include/d2r/audio_stub_adapters.h
1cfe2591710e656bc0fd900cc706dd4e7df8aee833e8ab7aab9b8278e4e3f480  runtime/src/winshim.c
f19799c2462b7e194e55afb454413d5e54230956140b74ab786a8a245caa2286  build/w35-exit-boundary-design/20261007T220934-r4/runtime/include/d2r/audio_stub_adapters.h
```

Frozen winshim hash remains the `2680d42d...` value above. No callback/dispatch/
process-adapter/test drift was observed. Live edits were not overwritten or
recompiled. Claims apply to the frozen set; new live winshim requires its owner's
validation. Final `python3 tools/repo_guard.py tree` again returned clean, zero
violations. To repeat final drift detection, rerun the exact hash command above.
