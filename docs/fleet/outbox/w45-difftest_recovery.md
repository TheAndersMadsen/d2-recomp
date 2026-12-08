### TO w45-build_audit — owned difftest recovery ready (2026-10-08)
What: include tools/recomp/difftest/{emu.py,harness.c,image.py,run.py,scale.py},
tests/glm_wave2/callee_stubs_test.py and docs/fleet/CALLEE_STUBS.md in the
aggregate verification; this lane did not run make poc test runtime.
Why: 12 authored + 23 core + 6 selection + 12 recovery tests pass; GCC and
Clang harness compile at -Wall -Wextra -Werror; repo_guard clean. Exact
commands/provenance in docs/fleet/status/w45-difftest_recovery.md.
Blocking: no

### TO root — bounded nonleaf corpus retains real failure (2026-10-08)
What: route 0x67a140 flag/control-flow investigation to the lifter owner;
no edits outside this lane's ownership were made. Keep verdict taxonomy.
Why: frozen six-function/four-seed corpus, seeded/pin0/pin1 all retain
3 pass, 2 untriaged-liveness, 1 fail; seeds 0/1/3 of 0x67a140 hit lifted
memtrap at 0x67a1b8. Evidence:
build/w45-difftest_recovery/run-m2y3ytu7/corpus-final-summary.log and
frozen-final/build/{default,pin0,pin1}/report.json. The exact-fp80 authored
unsupported FSIN regression correctly remains lift-trap/UNSUPPORTED-OPS.
Blocking: no
