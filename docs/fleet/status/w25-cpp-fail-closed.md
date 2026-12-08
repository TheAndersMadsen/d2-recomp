# w25-cpp-fail-closed status

STATUS: done — fail-closed fix landed in my owned
`tests/astra_wave21/public_header_verify.py`: for a REQUIRED contract-stated
module, a missing implementation source or an implementation compile failure
is now a hard module FAIL (prereq / compile-impl stages) instead of degrading
the C++ link stage to SKIP and letting the module PASS. Explicitly optional
prerequisites keep the truthful SKIP classification with the exact reason
recorded (unpublished optional module ≠ compile failure; unavailable
compilers = SKIP). Empty impl closure on a required contract module also
fails closed. Four authored private negative controls prove the semantics:
guard-removal mismatch (A), starved closure → undefined refs (B), missing
required source (C, the fixed fail-open case), impl compile failure (D, the
fixed fail-open case). Focused positive checker re-run green on gcc 16.1.1 +
clang 22.1.8 (g++/clang++ same) with genuine C++→C link+runs. Inherited
dirty worktree preserved; no runtime/header/CMake/Makefile edits, no git
writes, no installs, no delegation.

## Current task

Serve the w24-cpp-contract successor brief: close the last confirmed checker
weakness (required implementation failure → SKIP → module PASS), pin it with
negative controls, refresh the stale verification doc.

## Last verified results (2026-10-07)

All under `nice -n 10`, `-Wall -Wextra -Werror`; private runs now under
`build/w25-cpp-fail-closed/` (output dir moved from w21's; nothing in
Makefile/CMake/CI references either dir — grep clean).

1. Focused positive checker (run `run-1791399645-451788-cc51y32h`, exit 0):
```text
d2s_itemdb      PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
seh_activation  PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
apple_session   PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
apple_resources PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
frozen source drift: none
overall: PASS
```
2. Negative controls (`build/w25-cpp-fail-closed/negative_ctrl.py`, exit 0,
   `controls caught: 4/4`; in-memory mutations only, each control its own
   unique run dir):
   - A guard-removal → `contract/-=FAIL`, module FAIL, overall FAIL, exit 1
     (run `run-1791399627-449102-sz0kqkdj`).
   - B starved closure (impl → address_space.c) → C++ link FAIL both
     compilers, exact `undefined reference to d2r_seh_activation_*`
     (run `run-1791399630-449102-ynkd27d3`).
   - C missing required impl source (`runtime/src/w25_negative_missing_impl.c`
     listed but never published) → `C++ link/-=FAIL(prereq)`: "impl … absent
     (required contract-stated module)"; link stage skipped yet module FAILs
     — the exact case that used to SKIP-and-PASS
     (run `run-1791399632-449102-i7tnr5on`).
   - D impl compile failure (authored `neg_inputs/w25_compile_failure.c`,
     undeclared identifier) → `C++ link/gcc=FAIL(compile impl)` with the
     exact gcc diagnostic; module FAILs — the second fixed fail-open case
     (run `run-1791399634-449102-vw20awl7`).
3. Frozen inputs byte-identical before/after every run: checker-reported
   drift `none` on all 6 runs today; explicit post-run sha256 prefixes
   unchanged from w23's frozen values — `seh_activation.c 07a7cae0`,
   `seh_activation.h 1ba92780`, `apple_session.h 334a3931`,
   `video_driver.h 07b435dd`, `d2s_itemdb.h 7c6e5a76`,
   `apple_resources.h 0854e2de`. `repo_guard tree` clean (exit 0).

## READY TO COMMIT

- tests/astra_wave21/public_header_verify.py   (modified: fail-closed prereq
  semantics, OUTBASE → build/w25-cpp-fail-closed, docstring; untracked dir
  rides on w23's committed headers)
- docs/fleet/PUBLIC_HEADER_VERIFICATION.md     (rewritten: new failure
  semantics table, current run, 4 negative controls, history)
- docs/fleet/status/w25-cpp-fail-closed.md     (this file)
- docs/fleet/outbox/w25-cpp-fail-closed.md

(build/w25-cpp-fail-closed/ is gitignored; negative_ctrl.py + neg_inputs/
stay private. w21's old private driver under build/w21-header-check/ is
stale — it reads the old run dir; use the w25 driver.)

## Verify commands for the orchestrator

```sh
python3 tests/astra_wave21/public_header_verify.py     # expect overall: PASS, exit 0; C++ link PASS(run) on all four modules
python3 build/w25-cpp-fail-closed/negative_ctrl.py     # expect: controls caught: 4/4, driver exit 0
python3 tools/repo_guard.py tree                       # expect: clean, exit 0
```

## Limitations

- Behaviour scope unchanged and NOT a lifecycle test: the C++ link checks
  prove symbol linkage end to end plus documented no-input paths only (seh
  init/enter/validate/leave bookkeeping on a static registry — no
  setjmp/longjmp, no guest state, no threads; `free(NULL)`,
  `destroy(NULL)`); no audio/session lifecycle, boot, Apple launch, guest
  resume, multiplayer. Syntax/link smoke ≠ lifecycle behaviour.
- Impl objects still compile with gcc only inside the link stage (existing
  design); C++ callers proven with both g++ and clang++.
- Optional-module semantics deliberately preserved: apple_resources absent
  header → module SKIP; absent/uncompilable impl of that optional module →
  SKIP with recorded reason (not FAIL), per the "explicitly optional
  prerequisites keep truthful classification" requirement.
- Runs 1..N of concurrent agents re-running the checker interleave run dirs
  by mtime only inside each tool's own reader; the w25 driver reads only
  build/w25-cpp-fail-closed/run-*.
