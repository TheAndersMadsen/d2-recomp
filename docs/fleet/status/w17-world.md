# w17-world — terminal bounded handoff

STATUS: DONE for the requested loader implementation and rerun to the next
concrete blocker. World entry remains BLOCKED; no gameplay claim. Stopped.

Read fleet rules/README, wave11/12/13/15/16/17 ownership, full successful
w12-boot and boot-lead status/outbox. w16-world and w15-world status/outbox and
wave14 roster are absent; the user-provided wave14 capacity-failure/no-edits
brief and wave15/16 rosters supply that history. Read w15-indirect's full
status/outbox after the new executed gap matched its prior observation.
Preserved inherited dirty work; no git writes, agents, installs, schedules,
watchers, external messages, peer edits or canonical rebuilds. Compilers run
one at a time at nice10. Frozen code lives under ignored build/w17-world/.

## Measured outcome

- Final boot: `build/w17-world/candidate/build/create-world/report.json`.
- `134424507 LoadLibraryExA args=006d6eec,00000000,00000002 s0="D2.LNG" -> eax=50000001 err=2`.
  Nonzero mapped handle means success; LastError2 is stale. No LNG-manager
  failure message. Real1536-byte D2.LNG is read from the sandbox.
- Next FIRST blocker: `cpu-trap pc=00464d65`, unresolved control transfer to
  `0x00464d6c` inside `f_00464d00`. rc3;134630289 imports; unresolved1;
  input35/39. Matches w15-indirect's reviewed input_state_0 gap.
- Initial save remains335 bytes, version96, class4, level1, FleetHero;
  stored/recomputed checksum `0x8952c571`. No save reload/full-save claim.
- Screenshots: `build/w17-world/menu.png`, `creation-form.png`; exact conversions
  of menu present300 / named Barbarian form present622. Four original PPMs are
  in the run's entry.shots. Visually inspected named form. Final framebuffer
  is0 bytes; post-create/world captures did not execute. No world image claim.
- Canonical library unchanged:
  `aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d`.

The first private draft boot remains under `frozen/build/create-world`, with
error126 because it searched only the guest working directory. The corrected
candidate searches beside the executable first. An authored nested-install
regression verifies that precise layout. The unsuccessful draft is not READY.

## Implementation and limits

`d2r_pe_load_datafile` validates PE32 headers and maps unchanged raw bytes
read-only/non-executable, with no relocation/import/export/TLS initialization.
Flag2 handles use base|1, are excluded from executable module/procedure queries,
and support separate repeated loads, FreeLibrary, reset and arena ownership.
File IO uses the existing case-folding sandbox resolver. The guest's actual LNG
initialization progresses past this loader; no success substitute was added.
Probe also permits bounded LoadStringA diagnostics (none were called in this run).

Scope: flag2 datafile loading; files capped at64MiB; free spans selected in
0x50000000..0x60000000; supported search is executable-directory then guest CWD
for bare names, explicit paths directly. This is not the full Windows system/
PATH/search-flags loader. Existing flags0/8 registered-module behavior remains;
other flags fail explicitly. Resource API/string decoding is not introduced.
Mapping/lifetime operations require quiescent externally serialized guest
execution, like existing PE/dispatcher setup. No general multi-thread loader,
malformed-resource traversal, allocation-fault injection or complete Windows
loader parity is claimed. Semantics reference:
https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-loadlibraryexa

## Provenance and integration limits

Initial264-file snapshot inventory: `build/w17-world/manifest.json`. Candidate
keeps frozen dependencies and owned changes. Before publication, each owned
live source matched its initial hash, preserving inherited content. Seven
published code/test files exactly match the tested candidate. The probe's large
diff versus HEAD includes inherited changes; this task adds only LoadStringA
trace selection and USER32 eligibility to it.

Final boot provenance is complete, all compiler dependencies frozen, and private
inputs stable. `verify_evidence.py` rehashes every boot input and binds source,
library, screenshots, logs and save artifacts in `evidence.json`. Current measured
live drift: `runtime/src/kernel32_files_adapters.c` only. Evidence is for the
frozen package; current-tree/root integration acceptance remains pending.
No broad make poc/test/runtime sweep was duplicated while peer owners edit;
root/build owner retains aggregate acceptance.

## Verification actually run

From repository root, sequential compilers (choose fresh outputs when repeating):

```sh
nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -I build/w17-world/candidate/runtime/include -o build/w17-world/misc-gcc-v3 build/w17-world/candidate/tests/claude_wave4/misc_adapter_test.c build/w17-world/candidate/runtime/src/{misc_adapters,winshim,user32shim,dispatch,cpu,pe_image,address_space}.c -lpthread -lm
build/w17-world/misc-gcc-v3
nice -n 10 clang -std=c11 -O1 -Wall -Wextra -Werror -I build/w17-world/candidate/runtime/include -o build/w17-world/misc-clang-v3 build/w17-world/candidate/tests/claude_wave4/misc_adapter_test.c build/w17-world/candidate/runtime/src/{misc_adapters,winshim,user32shim,dispatch,cpu,pe_image,address_space}.c -lpthread -lm
build/w17-world/misc-clang-v3
# each: misc_adapter_test: ok (21 adapters registered, 157 dispatcher shim calls)

nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -I build/w17-world/candidate/runtime/include -o build/w17-world/misc-sanitized build/w17-world/candidate/tests/claude_wave4/misc_adapter_test.c build/w17-world/candidate/runtime/src/{misc_adapters,winshim,user32shim,dispatch,cpu,pe_image,address_space}.c -lpthread -lm
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 build/w17-world/misc-sanitized
# misc_adapter_test: ok (21 adapters registered, 157 dispatcher shim calls)
# No sanitizer diagnostics; rc0.

nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -I build/w17-world/candidate/runtime/include build/w17-world/candidate/runtime/src/{pe_image_test,pe_image,address_space}.c -o build/w17-world/pe-gcc
nice -n 10 clang -std=c11 -O1 -Wall -Wextra -Werror -I build/w17-world/candidate/runtime/include build/w17-world/candidate/runtime/src/{pe_image_test,pe_image,address_space}.c -o build/w17-world/pe-clang
(cd build/w17-world/candidate && ../pe-gcc && ../pe-clang)
# each: PE datafile raw layout/lifetime: PASS
# pe_image: boundary suite PASS (22 malformed cases + positive edges)
# fib.exe loader: PASS
# Game.exe rebased load/unload: PASS (base 0x02000000)
# Game.exe loader: PASS
# runtime pe_image: PASS

nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -I build/w17-world/candidate/runtime/include -c build/w17-world/candidate/platform/host/boot_probe.c -o build/w17-world/probe-gcc.o
nice -n 10 clang -std=c11 -O1 -Wall -Wextra -Werror -I build/w17-world/candidate/runtime/include -c build/w17-world/candidate/platform/host/boot_probe.c -o build/w17-world/probe-clang.o
# Both rc0, no diagnostics.

nice -n 10 python3 -B build/w17-world/candidate/tools/recomp/run_boot.py --plan entry --timeout 65 --install-data /home/anders/.t3/worktrees/d2-recomp/t3code-0a611284/build/boot-lead/install-1.14b --input build/w17-world/candidate/metadata/boot/single-player-create.txt --out build/w17-world/candidate/build/create-world
# build: ok; 0 warnings (0 in probe/lanes)
# [entry] entry 0x006854f2: blocked (rc=3)
# input: INPUT-STATS steps=39 executed=35
# first blocker: kind=cpu-trap pc=00464d65 ... unresolved control transfer to 0x00464d6c
# Runner rc0 without --strict is not guest/world success.

nice -n 10 python3 -B build/w17-world/candidate/tests/claude_wave4/boot_runner_test.py
# Ran 15 tests in 26.539s; OK
nice -n 10 python3 -B build/w17-world/candidate/tests/glm_wave1/boot_probe_test.py
# Ran 24 tests in 56.697s; OK
python3 build/w17-world/verify_evidence.py
# PASS published sources match tested candidate; complete/stable boot provenance
# PASS LoadLibraryExA D2.LNG -> 50000001; LNG failure message absent
# PASS initial save length335/version96/checksum; 4 pre-blocker screenshots
# PASS canonical library unchanged: aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d
# Measured-input live drift: runtime/src/kernel32_files_adapters.c
# Final framebuffer: 0 bytes; post-create screenshot not reached (no world image claimed)
# BLOCKER: kind=cpu-trap pc=00464d65 ... unresolved control transfer to 0x00464d6c
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Full output is preserved in create-world-candidate.log, pe-{gcc,clang}.log,
misc-sanitized.log, runner-tests.log, probe-tests.log, evidence-check.log and
repo-guard.log under build/w17-world. Tests use authored synthetic data; optional
PE loader Game.exe checks validate mapping only, not gameplay.

## READY TO COMMIT

Exact complete ten-file package; root alone stages/commits:

- runtime/src/misc_adapters.c
- runtime/include/d2r/misc_adapters.h
- runtime/src/pe_image.c
- runtime/include/d2r/pe_image.h
- runtime/src/pe_image_test.c
- tests/claude_wave4/misc_adapter_test.c
- platform/host/boot_probe.c
- docs/reversing/BOOT_PROGRESS.md
- docs/fleet/status/w17-world.md
- docs/fleet/outbox/w17-world.md

PROPOSALS: no peer code edits needed for this loader package. Root/next boot
owner should evaluate reviewed input_state_0 recovery for the executed gap;
separate fresh freeze required for current adapter integration.
NEXT: bounded target recovery at00464d65 ->00464d6c, then rerun creation. No
canonical supplement automatically accepted, no gameplay/device/determinism
claims. This bounded task is stopped.
