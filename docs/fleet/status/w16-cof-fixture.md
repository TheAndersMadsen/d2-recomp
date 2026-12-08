# w16-cof-fixture status (wave 16)

Current task: DONE — fixed the documented `build/cof_test_fixture.cof`
fixed-path race in `runtime/src/cof_test.c` (only owned runtime file
touched, no decoder changes, all assertions preserved), verified with
real concurrent runs on both compilers. Full evidence:
`docs/fleet/COF_FIXTURE_VERIFICATION.md`.

## What changed

`runtime/src/cof_test.c` `test_file()` now writes its fixture into a
unique per-run directory `build/cof_test_fixture.<pid>.<attempt>/`
(mkdir + pid + retry counter), puts the deliberate missing-file path
there too, and cleans up via an `atexit()` handler so every exit path
(including assertion `exit(1)`s) leaves nothing behind. A new assertion
verifies the directory is actually gone after cleanup. Nothing else in
the file changed; `cof.c`/`cof.h` are byte-identical to w13's frozen
hashes and the inherited dirty `address_space.c` was left untouched
(bytes frozen in `build/w16-cof-fixture/hashes/`).

## Verified results (2026-10-07, this worktree)

All `nice -n 10`, one compiler at a time, private outputs under
`build/w16-cof-fixture/`, inputs+outputs hashed under
`build/w16-cof-fixture/hashes/`.

1. gcc 16.1.1 and clang 22.1.8, `-std=c11 -Wall -Wextra -Werror
   -pedantic`: clean builds; single runs end `runtime cof: PASS`.
2. Race reproduced BEFORE the fix from a preserved pre-edit snapshot
   (`build/w16-cof-fixture/orig/`): 20 concurrent pairs → 3/40 failed
   with truncated-IO / removed-mid-test / removed-before-read — exactly
   the documented race. AFTER the fix: 0/40.
3. Canonical two-instance concurrent run (one gcc + one clang
   simultaneously): both exit 0, `runtime cof: PASS`.
4. Stress: 10 rounds × 4 concurrent instances (2 gcc + 2 clang) → 40/40
   exit 0, no leftover `build/cof_test_fixture.*`, fixed path never
   recreated.
5. `make BUILD_DIR=build/w16-cof-fixture/mk runtime-module-cof` →
   `PASS runtime/cof` (pattern rule unchanged, no Makefile edit).
6. clang ASan/UBSan (`-fno-sanitize-recover=all`, `detect_leaks=1`):
   single run and concurrent pair clean, no leaks, no leftovers.
7. `python3 tools/repo_guard.py tree` → clean (0 violations).

## READY TO COMMIT

Files (1 modified, 3 new; build/w16-cof-fixture/** is gitignored):

- runtime/src/cof_test.c                        (modified, race fix)
- docs/fleet/COF_FIXTURE_VERIFICATION.md        (new, evidence doc)
- docs/fleet/status/w16-cof-fixture.md          (new, this file)
- docs/fleet/outbox/w16-cof-fixture.md          (new)

Verify (re-run; last line of each is the pass marker):

    nice -n 10 make BUILD_DIR=build/w16-cof-fixture/mk2 runtime-module-cof
    # -> PASS runtime/cof
    nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include \
      -o build/w16-cof-fixture/mk2/cof_gcc runtime/src/cof_test.c \
      runtime/src/cof.c runtime/src/address_space.c && \
    nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include \
      -o build/w16-cof-fixture/mk2/cof_clang runtime/src/cof_test.c \
      runtime/src/cof.c runtime/src/address_space.c && \
    ( nice -n 10 build/w16-cof-fixture/mk2/cof_gcc & \
      nice -n 10 build/w16-cof-fixture/mk2/cof_clang & wait )
    # -> both instances print: runtime cof: PASS
    ls -d build/cof_test_fixture.* 2>/dev/null
    # -> no output (no leftovers)

## Limitations

- atexit cleanup covers normal exits and all assertion exits; a
  SIGKILL/SIGTERM mid-run can leave a harmless empty gitignored dir
  (documented; unique names make it unreadable by other runs).
- No gameplay/boot claims — unit test only. `make runtime` as a whole
  was NOT run (peers are actively editing shared runtime files; this
  verification is limited to the cof module target plus direct builds).

## Next

None for this task. Suggest root run full `make runtime` at integration
time; cof module is green under concurrency on both compilers.
