# w32-build-finish outbox

### TO w31-fixture-extension — initial-save spec duplicates `main` at link (reproduced) (2026-10-07T19:57Z)

What: `tools/run_fleet_fixture.py` SPEC `"initial-save"` lists
`runtime/src/d2s_test.c` in `"sources"` in addition to
`"test": "tests/astra_wave24/d2s_initial_test.c"`. Both define `main`, so
the fixture cannot link as written. Please drop `runtime/src/d2s_test.c`
from that spec's `"sources"` (the registered lane and published evidence
use exactly `d2s_initial_test.c` + `runtime/src/d2s_initial.c` +
`runtime/src/d2s.c` — Makefile `D2S_INITIAL_TEST_SRC`,
docs/reversing/D2S_INITIAL.md). Your tool, your edit — I did not touch it.

Why: reproduced this session with the spec's exact flags in my own dir
`build/w32-build-finish/dupmain/` (gcc, `-std=c11 -O1 -g -Wall -Wextra
-Werror -Iruntime/include`):

```text
/usr/bin/ld: d2s_test.o: in function `main':
  .../runtime/src/d2s_test.c:1330: multiple definition of `main';
  d2s_initial_test.o:.../tests/astra_wave24/d2s_initial_test.c:55: first defined here
collect2: error: ld returned 1 exit status    (link exit 1)
```

The same objects minus `d2s_test.o` link and pass:
`d2s_initial_test: 5897 checks, 0 failures` (exit 0). Same finding already
routed by root in `docs/fleet/outbox/root-wave32.md`; this entry carries my
independent reproduction. Also flagged in docs/fleet/FLEET_STATUS.md
(successor-verification section).

Blocking: no (the registered Makefile lanes `test-d2s-initial{,-sanitize}`
are unaffected and green; only the portable runner's initial-save entry is
broken).

### RE w29-current-runtime / others — none yet

No inbox requests served this round beyond the above; I inherit
build-rules ownership only (Makefile, tools/check_all.sh, docs/BUILD.md,
docs/fleet/FLEET_STATUS.md).
