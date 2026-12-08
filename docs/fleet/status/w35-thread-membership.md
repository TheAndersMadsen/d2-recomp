# w35-thread-membership

STATUS: done within owned scope. READY TO COMMIT the six files below, preserving
all inherited dirty hunks in winshim. No product adoption or parity claim.

FILES:
- runtime/src/winshim.c
- runtime/include/d2r/winshim.h
- tests/astra_wave35/thread_membership_test.c
- docs/fleet/THREAD_MEMBERSHIP.md
- docs/fleet/status/w35-thread-membership.md
- docs/fleet/outbox/w35-thread-membership.md

Implementation: opt-in generation/arena binding; admission-close atomic with
create; retained membership independent of guest handles; exactly one join
owner; BUSY for running/self/concurrent barriers; INCOMPLETE retains failed
cleanup; reset refusal while bound. Default no-group behavior unchanged.

VERIFY: repository root, one nice-10 compiler at a time, frozen authored inputs.
Exact executed command: `bash build/w35-thread-membership/final-tuhnxd9_/verify.sh`
(exit 0). The script is:

```bash
#!/bin/bash
set -eu
p=build/w35-thread-membership/final-tuhnxd9_
for cc in gcc clang; do
 nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -pthread -I"$p/source/runtime/include" "$p/source/tests/astra_wave35/thread_membership_test.c" "$p"/source/runtime/src/{address_space,winshim,cpu,pe_image,dispatch}.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o "$p/$cc-test"
 for mode in return exit cleanup close; do timeout 25s "$p/$cc-test" "$mode"; done
 nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -pthread -I"$p/source/runtime/include" "$p"/source/runtime/src/{winshim_test,winshim,address_space}.c -lm -o "$p/$cc-winshim-test"
 timeout 30s "$p/$cc-winshim-test"
done
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -fsanitize=address,undefined -fno-omit-frame-pointer -g -I"$p/source/runtime/include" "$p/source/tests/astra_wave35/thread_membership_test.c" "$p"/source/runtime/src/{address_space,winshim,cpu,pe_image,dispatch}.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o "$p/san-test"
for mode in return exit cleanup close; do ASAN_OPTIONS=detect_leaks=0 timeout 25s "$p/san-test" "$mode"; done
```

Actual output (GCC four modes + inherited test, Clang same, Clang ASan/UBSan four):

```text
PASS: return retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: exit retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: cleanup retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: close retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS: return retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (62 admitted, 2 rejected)
PASS: exit retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (63 admitted, 1 rejected)
PASS: cleanup retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (61 admitted, 3 rejected)
PASS: close retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS: return retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (17 admitted, 47 rejected)
PASS: exit retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (14 admitted, 50 rejected)
PASS: cleanup retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (7 admitted, 57 rejected)
PASS: close retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (48 admitted, 16 rejected)
```

Additional commands:

```bash
python3 tools/repo_guard.py tree
git check-ignore build/w35-thread-membership/final-tuhnxd9_/inputs.json
python3 - <<'CHECK'
import pathlib, hashlib, json
p = pathlib.Path('build/w35-thread-membership/final-tuhnxd9_')
h = json.loads((p / 'inputs.json').read_text())
d = [s for s, v in h.items() if hashlib.sha256(pathlib.Path(s).read_bytes()).hexdigest() != v]
print(f'Frozen inputs: {len(h)}; live drift: {len(d)}')
for s in d:
    print(s, 'frozen=' + h[s], 'live=' + hashlib.sha256(pathlib.Path(s).read_bytes()).hexdigest())
CHECK
```

Hash drift at final review:

- `runtime/include/d2r/audio_stub_adapters.h`: frozen `f19799c2462b7e194e55afb454413d5e54230956140b74ab786a8a245caa2286`, live `88efbdddc74894b5b18c231cf8546b013d1418cefa6eb900f22db528203c27a2`.

The snapshot copied all 44 runtime headers plus five runtime sources and two
tests (51 inputs). The changed audio header belongs to another active owner;
our three implementation/test inputs have zero drift. Do not overwrite that
owner's changes. Snapshot outputs are immutable; use a new unique output folder
if refreezing. No canonical artifact was read or rebuilt.

Owned implementation/test SHA-256:
- `runtime/src/winshim.c`: `1cfe2591710e656bc0fd900cc706dd4e7df8aee833e8ab7aab9b8278e4e3f480`
- `runtime/include/d2r/winshim.h`: `9e45eead21e281a806b25d9a4a9b98fbc88644426f365301f3a073bf93d4ead4`
- `tests/astra_wave35/thread_membership_test.c`: `2dcb25a89b20b3b7d8c2d18463f8d33d557081d6e7d4bb35cc99b2e088ffc526`

Inherited-file before images and hashes are retained at
`build/w35-thread-membership/run-0x8oou5r/before/` and `before.json`. Targeted review:

```bash
diff -u build/w35-thread-membership/run-0x8oou5r/before/runtime/src/winshim.c runtime/src/winshim.c
diff -u build/w35-thread-membership/run-0x8oou5r/before/runtime/include/d2r/winshim.h runtime/include/d2r/winshim.h
```

Only membership fields/APIs, create registration, close join ownership and the
opt-in reset guard were added to inherited production files. No applicable
AGENTS.md was found in repository/physical ancestors or owned paths.

LIMITS: native joins may wait for TLS destructors after guest exit. Host must
prove quiescence before begin (unmanaged detached workers cannot be adopted).
No running-child stop API, process-exit hook, pre-entry module, boot, global
aggregate, canonical rebuild, git writes, installations, schedules, subagents,
Apple/device, lifted CRT, TSan, leak-sanitizer or parity claim. ASan leak checking
was disabled because fixture globals intentionally retain arena/dispatch until
standalone process exit. Existing failed-create VM cleanup policy is unchanged.

PROPOSALS: w33runtimeprepare may adopt the documented API in a separately owned
future integration; BUSY/INCOMPLETE must retain the owner graph. w33combat alone
can validate actual lifted _beginthreadex coverage and accepted boot closure.
Running-child stop and structured process/callback exit remain separate work.
No modifications requested to current accepted frozen boot closure.

NEXT: review the opt-in API, then assign a separate host integration with proof
of pre-entry binding and no arena teardown on BUSY/INCOMPLETE.

Final guard output:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
build/w35-thread-membership/final-tuhnxd9_/inputs.json
Frozen inputs: 51; live drift: 1
runtime/include/d2r/audio_stub_adapters.h frozen=f19799c2462b7e194e55afb454413d5e54230956140b74ab786a8a245caa2286 live=88efbdddc74894b5b18c231cf8546b013d1418cefa6eb900f22db528203c27a2 compiled_dependency=False
Compiled dependency drift: 0
```

Dependency drift was checked with these exact commands (exit 0):

```bash
nice -n 10 gcc -std=c11 -pthread -MM -Ibuild/w35-thread-membership/final-tuhnxd9_/source/runtime/include build/w35-thread-membership/final-tuhnxd9_/source/tests/astra_wave35/thread_membership_test.c build/w35-thread-membership/final-tuhnxd9_/source/runtime/src/{address_space,winshim,cpu,pe_image,dispatch,winshim_test}.c > build/w35-thread-membership/final-tuhnxd9_/dependencies.txt
python3 - <<'CHECK'
import pathlib,hashlib,json
p=pathlib.Path('build/w35-thread-membership/final-tuhnxd9_');h=json.loads((p/'inputs.json').read_text());deps=(p/'dependencies.txt').read_text()
d=[s for s,v in h.items() if hashlib.sha256(pathlib.Path(s).read_bytes()).hexdigest()!=v]
print(f'Frozen inputs: {len(h)}; live drift: {len(d)}')
for s in d: print(s,'frozen='+h[s],'live='+hashlib.sha256(pathlib.Path(s).read_bytes()).hexdigest(),'compiled_dependency='+str(s in deps))
assert all(s not in deps for s in d)
print('Compiled dependency drift: 0')
CHECK
git diff --check -- runtime/src/winshim.c runtime/include/d2r/winshim.h tests/astra_wave35/thread_membership_test.c docs/fleet/THREAD_MEMBERSHIP.md docs/fleet/status/w35-thread-membership.md docs/fleet/outbox/w35-thread-membership.md
```

Diff whitespace check exited 0 with no diagnostics.
