# w21-header-check status

STATUS: done — w23-public-cpp's two checker proposals implemented in my
owned `tests/astra_wave21/public_header_verify.py`:
(a) `expect_externc` is now `True` for `seh_activation` and `apple_session`
(their extern "C" guards are intentional contracts), and a contract that
appears/disappears by surprise is a hard module FAIL (previously only
recorded in results.json); (b) genuine C++→C link+run probes added for both
modules against the real C implementation closures w23-public-cpp
documented (no stubs): seh_activation ← `runtime/src/seh_activation.c`;
apple_session ← the 15-source closure including `pe_image.c` (their frozen
log shows the 14-object set fails on `dispatch.c → d2r_pe_thunk_lookup`).
SDL3 resolved via pkg-config (`pkg:` entries, `-lSDL3` fallback, logged).
Inherited dirty worktree preserved; no edits to any header, runtime source,
CMake, or Makefile. No git writes, no installs, no delegation.

## Current task

Serve w23-public-cpp's outbox proposals (a)+(b); keep the checker failing
contract mismatch instead of merely reporting it; negative-control proof.

## Last verified results (2026-10-07)

All under `nice -n 10`, gcc/clang 16.1.1/22.1.8 (g++/clang++ same),
`-Wall -Wextra -Werror`; private runs under `build/w21-header-check/`.

1. Full checker PASS (run `run-1791398860-425834-7c4bkpga`, exit 0):
```text
d2s_itemdb      PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
seh_activation  PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
apple_session   PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
apple_resources PASS  externC=True  C11/gcc=PASS C11/clang=PASS C++/g++=PASS C++/clang++=PASS C++ link/g++=PASS(run) C++ link/clang++=PASS(run)
frozen source drift: none
overall: PASS
```
   Genuine runs: seh `init(NULL)=1 init(&reg)=0 enter=0 gen=1
   validate=0 leave=0`; session `destroy(NULL)=1` — both under g++ AND
   clang++, linked against real gcc-compiled C objects (15-object session
   closure incl. `impl_14_pe_image.c.o`, `-lSDL3` via pkg-config).
2. Negative controls (`build/w21-header-check/negative_ctrl.py`, exit 0):
   - A guard-removal regression (detect externC=False for seh_activation):
     `contract/-=FAIL` — module FAIL, overall FAIL, checker exit 1
     (run `run-1791398998-428238-74o078ch`).
   - B starved closure (impl → address_space.c only): C++ link FAIL both
     compilers with exact `undefined reference to d2r_seh_activation_*`,
     module FAIL, overall FAIL, checker exit 1
     (run `run-1791399000-428238-gy2l5tj5`).
3. Frozen inputs byte-identical before/after every run: 19 inherited
   headers/sources hash-list diff clean except my own checker file
   (`37857ec2…` → `b9ddb4d9…`); `runtime/src/seh_activation.c` still
   `07a7cae0…` (w23's frozen value). `repo_guard tree` clean.
4. C11 suites still green with private BUILD_DIR:
   `palette_test` → `runtime palette: PASS`; `seh_activation_test` →
   `seh activation: PASS`.

## READY TO COMMIT

- tests/astra_wave21/public_header_verify.py   (modified; untracked dir rides on w23's committed headers)
- docs/fleet/status/w21-header-check.md        (this file)
- docs/fleet/outbox/w21-header-check.md

(build/w21-header-check/ is ignored; run artifacts + negative_ctrl.py stay private.)

## Verify commands for the orchestrator

```sh
python3 tests/astra_wave21/public_header_verify.py     # expect overall: PASS, exit 0; C++ link PASS(run) on all four modules
python3 build/w21-header-check/negative_ctrl.py        # expect both CONTROL lines: CAUGHT, driver exit 0
```

## Limitations

- Behaviour scope unchanged: documented no-input paths only (seh
  init/enter/validate/leave bookkeeping; session `destroy(NULL)`); no
  audio/session lifecycle, boot, Apple launch, guest resume, multiplayer.
- Link stage compiles impl with gcc only (existing design); C++ callers
  proven with both g++ and clang++. apple_resources remains optional-SKIP
  when unpublished. Impl-compile failure inside a contract-stated module
  still degrades to SKIP of the link stage, not a module FAIL (pre-existing
  semantics, unchanged).
- Negative controls mutate the checker in memory (private driver); they do
  not modify anything under tests/.
- `docs/fleet/PUBLIC_HEADER_VERIFICATION.md` still describes the old
  classification (INFO-FAIL for apple_session); outside my listed ownership
  this wave — refresh proposed.
