# w13-gfx — READY bounded correction (2026-10-07)

STATUS: done for native D2Gfx nonpositive-handle/return contract correction;
full game/session integration remains partial and owned by boot/session lanes.
Read fleet rules, wave13, wave10/11 original graphics assignments and complete
w12-session outbox/status. gfx-harness predecessor status/outbox absent. Actual
owned runtime driver/test/header existed and were clean at start; standalone
harness paths absent. No active ownership overlap found in wave11/12/13 rosters.
Inherited dirty work preserved; no git writes, agents, installs, external messages,
watchers, canonical builds or actual game boot.

Implementation: reject handle <= 0; return 0 for absent framebuffer, shadow
allocation failure and backend allocation failure; increment presents only after
conversion in explicit headless mode or backend submission. No fabricated frame
or fallback success. Preserve/retry old backend surface on resize failure.
Regression tests exercise dispatched ABI, zero/negative failure, retries, resize,
reuse, palette pixels and missing framebuffer. C drafted privately and compiled
with both compilers before publishing.

## READY TO COMMIT — exact file list

- runtime/src/d2gfx_driver.c
- runtime/src/d2gfx_driver_test.c
- runtime/include/d2r/d2gfx_driver.h
- docs/reversing/GFX_HARNESS.md
- docs/fleet/status/w13-gfx.md
- docs/fleet/outbox/w13-gfx.md

## VERIFY

Commands from repository root:

```sh
sh build/w13-gfx/contract-9sm08xuk/verify.sh
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/d2gfx_driver.c runtime/src/d2gfx_driver_test.c runtime/include/d2r/d2gfx_driver.h docs/reversing/GFX_HARNESS.md
```

Actual final output:

```text
  describe(slot 8) = f_7f801080
d2gfx_driver_test: 365/365 checks passed
  describe(slot 8) = f_7f801080
d2gfx_driver_test: 365/365 checks passed
negative control: original driver rejected by regression
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Negative log ends `d2gfx_driver_test: 338/369 checks passed`, exit 1 (31 failures).
First private negative-control attempt crashed due to the test's unchecked pixel
assertion after intentionally failed allocation; guarded that assertion and reran
both compilers plus negative control successfully. Final script requires exit 1,
not a signal, for the negative control; disables core dumps. No shared draft was
published before strict GCC/Clang compilation succeeded.

Private frozen inputs/results: build/w13-gfx/contract-9sm08xuk/. inherited.json
contains SHA256 input hashes; pre-publication drift.json is empty. published.json
records final implementation/header/documentation hashes. C files published are
byte-identical to tested snapshot; header added contract comments only. No broad
runtime/aggregate build gate run: root/build lane retains acceptance.

LIMITATIONS: synthetic regression only; shadow realloc failure not fault-injected.
Frame session integration inspected, not executed here. Void upload/present hooks
cannot acknowledge downstream allocation/drop/GPU errors; presents means submission
(or headless conversion), never guaranteed display. No real game/Apple/gameplay/
numerical determinism proof. No predecessor harness work was available to verify.

PROPOSALS/NEXT BLOCKER: w12-boot and w13-app-session must verify safe native capture
installation, serialized guest writers, main-thread drain, detachment/lifetime and
shutdown. Optional capture delivery/error diagnostics belong to session/video
owners; see outbox. Only w12-boot may run actual boot/canonical build.
