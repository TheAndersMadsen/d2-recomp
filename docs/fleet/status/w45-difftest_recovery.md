# w45-difftest_recovery — READY TO COMMIT

STATUS: done for owned callee-stub recovery. Known corpus failures remain
honestly classified; no whole-project completion claim. HEAD at start:
`1e0de941da75b57d03be87720b611b05223a385f`. Explicit succession; no agents
spawned, installs, git writes, boots, or global aggregate builds.

## FILES

Ready owned files (inherited implementation included):
- tools/recomp/difftest/emu.py
- tools/recomp/difftest/harness.c
- tools/recomp/difftest/image.py
- tools/recomp/difftest/run.py
- tools/recomp/difftest/scale.py
- tests/glm_wave2/callee_stubs_test.py
- docs/fleet/CALLEE_STUBS.md
- docs/fleet/status/w45-difftest_recovery.md
- docs/fleet/outbox/w45-difftest_recovery.md

Private evidence: `build/w45-difftest_recovery/run-m2y3ytu7/` (ignored).
The inherited seven-file snapshot/diff/hash manifest is retained there.
Recovery-only diff counts: harness +16/-9; image +8/-1; tests +92/-28;
documentation +70/-44. Inherited emu/run/scale edits are byte-preserved.
All other owners' files are untouched.

## Exact delta

Pinned returns retain EAX=RET, ECX=EDX=0, no seeded-ring consumption,
full call logging, cache/report metadata, and nonleaf-float selection.
Added serializer duplicate/range rejection; legacy D2DS EOF compatibility;
strict partial/unsorted/duplicate D2DP rejection. Added callee-cleanup,
noreturn precedence, legacy/malformed input and exact-fp80 unsupported-op
regressions. Replaced stale optional artifact assertions with authored
coverage. Clarified trust limits and removed unsupported claims of stub
independence. Comparator and verdict taxonomy unchanged.

## VERIFY

All commands used frozen sources and unique lane outputs. Compiler work
was serial and inherited nice level 10. For readability below:

```sh
R=build/w45-difftest_recovery/run-m2y3ytu7
F=$R/frozen-final
nice -n 10 build/venv/bin/python "$F/tests/glm_wave2/callee_stubs_test.py" -v
# Ran 12 tests in 3.474s
# OK
nice -n 10 build/venv/bin/python "$F/tools/recomp/difftest/test_difftest.py" -v
# Ran 23 tests in 1.913s
# OK
nice -n 10 build/venv/bin/python "$F/tests/glm_wave2/difftest_scale_test.py" -v
# Ran 6 tests in 0.007s
# OK
nice -n 10 build/venv/bin/python "$F/tests/glm_wave2/difftest_recover_test.py" -v
# Ran 12 tests in 0.010s
# OK
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -I"$F/runtime/include" -c "$F/tools/recomp/difftest/harness.c" -o "$R/harness-gcc.o"
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -I"$F/runtime/include" -c "$F/tools/recomp/difftest/harness.c" -o "$R/harness-clang.o"
# Both: exit 0, no diagnostics.
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- tools/recomp/difftest/
# exit 0, no output
nice -n 10 build/venv/bin/python "$R/corpus-final.py"
# default rc=1 stable=True {'pass': 3, 'fail': 1, 'untriaged-liveness': 2}
# pin0 rc=1 stable=True {'pass': 3, 'fail': 1, 'untriaged-liveness': 2}
# pin1 rc=1 stable=True {'pass': 3, 'fail': 1, 'untriaged-liveness': 2}
```

Corpus: exactly six known functions, four seeds, 200000 instruction/20000
prefix budgets, jobs=1, no result cache. Exact argv in
`*-final-command.json`; all per-seed outcomes in reports and summary log.
Three regimes = 72 seed executions. Each runner returns 1 for the real
remaining failure; the driver collects all reports rather than hiding it.
Pass: 0x605080, 0x605f00, 0x61bce0. Liveness: 0x679190, 0x679250.
Fail: 0x67a140 (seeds 0/1/3 lifted memtrap at 0x67a1b8; seed 2 pass).
No unsupported-op real row in this bounded corpus; authored exact-fp80
FSIN coverage proves unsupported execution stays lift-trap/UNSUPPORTED-OPS.
A shorter initial 5000/1000-budget probe failed the strict prefix comparison
for 0x605f00 seed 0 (ZF at 0x605f19); preserved, not hidden or relaxed.

Frozen-source drift: none. Owned live-source drift: none. Concurrent live
source drift: `runtime/src/excel_compile.c` (another owner; tests used the
frozen tree). The intentional wrapper-vs-real-lifter difference reported
by run.py is expected; D2R_PCODELIFT_REAL explicitly selects the frozen
real lifter. Full SHA-256s: `frozen-final/source-hashes.json`,
`final-input-hashes.json`, `output-hashes.json`. Recovery diff/counts:
`recovery.diff`, `recovery-delta.json`. Reproduction: use freeze.py into a
fresh output tree before rerunning; do not overwrite this evidence.

## PROPOSALS

- Lifter owner: investigate 0x67a140 flags/control-flow and memtrap at
  0x67a1b8 against the frozen reports. Keep the failure and the separate
  untriaged-liveness category. No production lifter edits made here.
- w45-build_audit: run the required global `make poc test runtime` after
  collecting lane changes. This lane deliberately did not run it.

## NEXT

Review/commit the exact owned file list; triage 0x67a140 before expanding
the nonleaf float corpus. No sweeping game retranslation requested.
