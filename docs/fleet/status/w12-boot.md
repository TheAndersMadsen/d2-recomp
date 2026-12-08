# w12-boot — terminal bounded handoff

Updated 2026-10-07. Read FLEET.md, fleet/README, wave10/11/12, predecessor
boot-lead status/outbox and relevant peer findings/responses. Inherited dirty
changes/history preserved. No git writes, new agents, installations, watchers,
external messages, canonical rebuild or build-steward gate duplication.

## Outcome and blocker

PARTIAL mission: selected Barbarian, visibly entered FleetHero, clicked OK and
observed initial character-save creation. First world entry remains BLOCKED:
`LoadLibraryExA("D2.LNG", NULL, 2) -> 0`, LastError126; game displays
`Unable to start LNG manager.` then calls ExitProcess(0). File exists in sandbox.
Function0x44c940 calls loader at0x44c9c0 and reaches error branch0x44c9cb.
Frozen misc_adapters does not implement datafile/resource mapping. Exact request
and cross-owner proposal are in outbox/w12-boot.md. No bypass or success stub.
No observed missing target justifies integrating the reviewed46 supplement yet.

Measured runs under ignored build/w12-boot/:

- frozen/build/class-form: 29/29 steps; 191871964 imports; 876 presents;
  unresolved0; watchdog45 blocked rc4. Name form visually inspected.
- frozen/build/create-world: 34/39 steps; 134504839 imports; 627 presents;
  unresolved0; guest-exit rc0 at LNG failure.
- candidate/build/create-world: diagnostic repeat, 34/39 steps;
  134155502 imports; 627 presents; unresolved0; same guest-exit rc0;
  zero build warnings. LoadLibraryExA path/flags/error now explicit.

Screenshots: menu.png (before), creation-form.png (selected Barbarian and visible
FleetHero), creation-exit.png (black final framebuffer with cursor). Original
PPMs and reports remain under each run. Post-creation scripted shots did NOT run.
The 335-byte initial save has version96, declared length335, class4, level1,
status0x21, matching stored/recomputed checksum. First run checksum0xe952c478.
This is initial save creation, not full-save parsing/reload or a playable world.
No gameplay, multiplayer/network, Apple/device or determinism claim.

## Changes

- Add LoadLibraryExA to existing bounded path diagnostics.
- Count null LoadLibraryExA handles as failures; regression includes stale error
  on a successful handle, which must not count as failure.
- Add reproducible fresh-sandbox Barbarian/name/create input script.
- Append measured progress and exact limitation to boot documentation.

The C change was drafted privately and compiled GCC/Clang C11 Wall/Wextra/Werror
before publication. Original inherited boot implementation remains intact.

## Frozen provenance and drift

181 outer files frozen to build/w12-boot/frozen; manifest.json pins them.
Candidate copies keep the same runtime/library dependencies and add only the
probe diagnostic, runner classification and regression. Each actual run report
has complete dependency binding, unchanged private inputs and no unfrozen deps.
verify_evidence.py rehashes all reported frozen inputs and screenshots/save
artifacts, verifies save header/checksum, confirms published sources match the
candidate and script commands match executed input, then records evidence.json.

Canonical library unchanged:
`aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d`.
Original frozen tree unchanged. Measured-input LIVE drift at final check:

- runtime/include/d2r/d2gfx_driver.h
- runtime/include/d2r/dsound_adapters.h
- runtime/include/d2r/winshim.h
- runtime/src/d2gfx_driver.c
- runtime/src/dsound_adapters.c
- runtime/src/winshim.c

Full outer inventory drift (including unrelated files and deliberate owned edits)
is recorded separately in evidence.json. This is frozen-package evidence;
root current-tree integration acceptance remains pending.

## Verification actually run

From worktree root:

```sh
nice -n 10 python3 -B build/w12-boot/frozen/tools/recomp/run_boot.py --plan entry --timeout 45 --install-data build/boot-lead/install-1.14b --input build/w12-boot/class-form.txt --out build/w12-boot/frozen/build/class-form
# build: ok; 0 warnings (0 in probe/lanes)
# [entry] entry 0x006854f2: blocked (rc=4)
# input: INPUT-STATS steps=29 executed=29

nice -n 10 python3 -B build/w12-boot/frozen/tools/recomp/run_boot.py --plan entry --timeout 65 --install-data build/boot-lead/install-1.14b --input build/w12-boot/create-world.txt --out build/w12-boot/frozen/build/create-world
# [entry] entry 0x006854f2: guest-exit (rc=0)
# input: INPUT-STATS steps=39 executed=34

nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -I build/w12-boot/candidate/runtime/include -c build/w12-boot/candidate/platform/host/boot_probe.c -o build/w12-boot/probe-gcc.o
nice -n 10 clang -std=c11 -O1 -Wall -Wextra -Werror -I build/w12-boot/candidate/runtime/include -c build/w12-boot/candidate/platform/host/boot_probe.c -o build/w12-boot/probe-clang.o
# both produced objects, no diagnostics

nice -n 10 python3 -B build/w12-boot/candidate/tools/recomp/run_boot.py --plan entry --timeout 65 --install-data build/boot-lead/install-1.14b --input build/w12-boot/create-world.txt --out build/w12-boot/candidate/build/create-world
# build: ok; 0 warnings (0 in probe/lanes)
# [entry] entry 0x006854f2: guest-exit (rc=0)
# input: INPUT-STATS steps=39 executed=34
# stderr: [d2r-user32] MessageBox (Diablo 2.EXE): Unable to start LNG manager.

nice -n 10 python3 -B build/w12-boot/candidate/tests/claude_wave4/boot_runner_test.py
# Ran 15 tests in 26.390s
# OK
nice -n 10 python3 -B build/w12-boot/candidate/tests/glm_wave1/boot_probe_test.py
# Ran 24 tests in 56.795s
# OK

python3 build/w12-boot/verify_evidence.py
# PASS frozen/build/class-form: blocked rc=4; complete/stable frozen provenance; unresolved=0; 0 initial saves
# PASS frozen/build/create-world: guest-exit rc=0; complete/stable frozen provenance; unresolved=0; 1 initial saves
# PASS candidate/build/create-world: guest-exit rc=0; complete/stable frozen provenance; unresolved=0; 1 initial saves
# PASS published diagnostic sources match tested candidate; published script matches executed commands
# PASS original frozen tree and canonical library unchanged
# BLOCKER: 134154655 LoadLibraryExA args=006d6eec,00000000,00000002 s0="D2.LNG" -> eax=00000000 err=126

python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Actual runner output was redirected to class-form.log, create-world.log and
create-world-diagnostic.log under build/w12-boot; test output to runner-tests.log
and probe-tests.log. Preserve those original run directories; choose a new --out
if re-executing a boot. No make poc/test/runtime global gate was duplicated.

## READY TO COMMIT

Exact complete package, root alone stages/commits (includes inherited dirty
content already identified by predecessor; this report does not accept peers):

- platform/host/boot_probe.c
- tools/recomp/run_boot.py
- tests/claude_wave4/boot_runner_test.py
- metadata/boot/single-player-create.txt
- docs/reversing/BOOT_RUNNER.md
- docs/reversing/BOOT_PROGRESS.md
- docs/fleet/status/w12-boot.md
- docs/fleet/outbox/w12-boot.md

Rerun the two private test commands, both compiler checks, verify_evidence.py and
repo_guard above. Fresh boot integration must freeze the accepted peer runtime
and use a new output path with single-player-create.txt. Current expected result
is the measured LNG error, not world-entry success.

NEXT: adapter owner implements/tests native D2.LNG resource-data loading; boot
owner then freezes accepted dependencies and repeats the script. Stopping here.
