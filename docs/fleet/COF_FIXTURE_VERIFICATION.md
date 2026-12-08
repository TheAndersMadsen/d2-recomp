# COF test fixture race — fix and verification (w16-cof-fixture)

Fixes the race documented as a known nit in
`docs/fleet/status/w13-unit-assets.md` ("cof_test's file-wrapper fixture
uses the fixed path `build/cof_test_fixture.cof`").

## The bug

`runtime/src/cof_test.c` `test_file()` wrote, read and removed the fixed
shared path `build/cof_test_fixture.cof`. Two concurrent instances of the
suite (two compilers, two terminals, CI shards — `make runtime` runs every
suite from the same CWD) share that path. The fixture bytes are identical
in every process, so most interleavings happen to pass, but the losing
interleavings are real:

- writer has the file open `"wb"` (truncated) while the other reads →
  `truncated COF`
- one instance's final `remove()` lands between the other's two
  `d2r_cof_from_file()` calls → `cof from_file(NULL) failed`
- one instance's `remove()` lands before the other's first read →
  `file I/O error`

Reproduced before the fix (pre-edit source snapshot preserved at
`build/w16-cof-fixture/orig/cof_test.c`, binary `cof_test_prefix`):
20 pairs of concurrent instances → 3 of 40 processes exited 1 with
exactly those three messages
(`build/w16-cof-fixture/logs/race_{a,b}_{1,7,15}.log`).

## The fix (test-only; no decoder changes)

`runtime/src/cof_test.c` is the only source file touched. All original
assertions are preserved verbatim; only the fixture location and cleanup
changed:

- Each run owns a unique per-run directory
  `build/cof_test_fixture.<pid>.<attempt>/` created with `mkdir(0755)`.
  Two live processes can never share a pid; the `attempt` counter (0..63)
  covers a recycled pid that left a stale directory behind.
- The fixture file and the deliberate missing-file (`D2R_COF_ERR_IO`)
  path both live inside the private directory.
- `cleanup_fixture()` removes the file then the (empty) directory and is
  registered with `atexit()` before the directory is created, so every
  `exit(1)` assertion path also cleans up.
- New assertion: after cleanup, both paths must be gone (`access(F_OK)`),
  so cleanup reliability is itself tested.

Byte-level drift manifest (`build/w16-cof-fixture/hashes/`):
`cof.c` and `include/d2r/cof.h` are byte-identical to w13's frozen hashes;
`address_space.c` carries the inherited (non-mine) dirty change, frozen
before/after at `dd6468…` — untouched. Only `cof_test.c` changed
(`b63961…` before, matching w13's frozen hash, → `75c59b…` after).

## Verification (all `nice -n 10`, aarch64 Linux, gcc 16.1.1 + clang 22.1.8)

Builds, both compilers, `-std=c11 -Wall -Wextra -Werror -pedantic`: clean.

    nice -n 10 gcc   -std=c11 -O0 -g -Wall -Wextra -Werror -pedantic \
      -Iruntime/include -o build/w16-cof-fixture/cof_test_gcc \
      runtime/src/cof_test.c runtime/src/cof.c runtime/src/address_space.c
    nice -n 10 clang -std=c11 -O0 -g -Wall -Wextra -Werror -pedantic \
      -Iruntime/include -o build/w16-cof-fixture/cof_test_clang \
      runtime/src/cof_test.c runtime/src/cof.c runtime/src/address_space.c

1. Single runs, both compilers: full suite output ends `runtime cof: PASS`,
   zero leftover `build/cof_test_fixture.*`, fixed path never created.
2. Canonical two-instance concurrent run (mission requirement): one gcc
   and one clang instance started simultaneously → both exit 0, both end
   `runtime cof: PASS`
   (`build/w16-cof-fixture/logs/conc_gcc_A.log`, `conc_clang_A.log`).
3. Extended stress: 10 rounds × 4 concurrent instances (2 gcc + 2 clang)
   → 40/40 exit 0, every log contains exactly one `runtime cof: PASS`,
   no leftovers (`build/w16-cof-fixture/logs/stress_*.rc|.log`).
4. Makefile integration: `nice -n 10 make BUILD_DIR=build/w16-cof-fixture/mk
   runtime-module-cof` → `PASS runtime/cof` (auto-pattern rule unchanged).
5. Sanitized: clang `-fsanitize=address,undefined -fno-sanitize-recover=all`
   single run and a concurrent pair, `detect_leaks=1` → all exit 0, no
   leaks, no leftovers (`logs/san_a.log`, `san_b.log`).

Orchestrator re-run equivalents:

    nice -n 10 make BUILD_DIR=build/cof-verify-mk runtime-module-cof
    # -> PASS runtime/cof
    nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include \
      -o build/cof-verify-gcc runtime/src/cof_test.c runtime/src/cof.c \
      runtime/src/address_space.c && \
    nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include \
      -o build/cof-verify-clang runtime/src/cof_test.c runtime/src/cof.c \
      runtime/src/address_space.c && \
    ( nice -n 10 build/cof-verify-gcc & nice -n 10 build/cof-verify-clang & wait )
    # -> both print: runtime cof: PASS

## Limitations

- Cleanup covers normal exits and every assertion `exit(1)` (atexit). A
  `SIGKILL`/`SIGTERM` mid-run can still leave an empty, gitignored
  `build/cof_test_fixture.<pid>.<n>/` directory; it is harmless, never
  read by another run (unique name), and no signal handlers were added to
  keep the change minimal.
- `build/` must exist before the test runs (true under `make`, which
  creates it as an order-only prerequisite; matches the previous test's
  assumption).
- Unit-level verification only: no gameplay, boot, Apple/hardware, or
  byte-exactness claims beyond what the assertions state.
