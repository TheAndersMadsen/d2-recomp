# Native D2Gfx present contract

Wave 13 confirmed the source is `runtime/src/d2gfx_driver.c`, with synthetic
coverage in `runtime/src/d2gfx_driver_test.c`. The predecessor status/outbox and
`platform/host/gfx_harness.c`, `tools/recomp/run_gfx.py`, and
`tests/gfx_harness_test.py` were absent. This delivery does not create or claim a
real-game draw harness. Wave 13 explicitly owns the driver; wave 10/11 graphics
briefs did not assign it to another currently active lane.

Slot 8 now returns zero when no guest framebuffer is available, shadow allocation
fails, or the backend returns a nonpositive surface handle. Such failures do not
increment `d2r_d2gfx_info.presents`. Backend allocation failure leaves the cached
surface unchanged and retries next time. Palette/upload/present hooks are not
called with the failed handle. Explicit NULL-backend mode still converts a valid
guest framebuffer and returns success; it is not display evidence.

The synthetic dispatched-slot tests cover zero and negative allocation failures,
initial creation, retry, resize with an existing handle, successful reuse, closed
framebuffer, exact stack/return behavior, and palette-converted marker pixels.
GCC and Clang C11 `-Wall -Wextra -Werror` each pass 365/365 checks. Running the same
new regression against the frozen original driver exits 1 with 338/369 checks
passed (31 failures). The different check count follows the original driver's
extra invalid-handle upload callbacks. Shadow malloc failure is handled but not
fault-injected in this suite.

Reproduce the frozen verification from the repository root:

```sh
sh build/w13-gfx/contract-9sm08xuk/verify.sh
```

That script runs one nice10 compiler at a time and writes only to its private
snapshot. Its exact compile command, for each `cc` in `gcc clang`, from that
snapshot directory is:

```sh
nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -Iruntime/include runtime/src/d2gfx_driver_test.c runtime/src/d2gfx_driver.c runtime/src/address_space.c -pthread -lm -o "$cc-test"
"./$cc-test"
```

`inherited.json` records frozen source/header SHA256 hashes; `drift.json` was empty
immediately before publication. `published.json` records delivered implementation
and documentation hashes. No canonical build or actual game boot was run.

## Frame capture integration inspection

`platform/host/game_session.c` returns zero on capture-surface allocation failure
and positive handles on success, matching SDL and GDI consumers. Install its
capture backend with `d2r_d2gfx_set_backend` while guest rendering is quiescent;
keep the session/backend alive until detached. Native slot 8 already converts the
guest indexed framebuffer and submits a full rectangle with pitch in pixels.
Serialize guest framebuffer/palette writers during this operation. Drain the
session on its creator/main thread. Failed replacement allocation preserves the
old surface, but does not submit a frame at the wrong dimensions.

This was source inspection, not a native-driver/session end-to-end run. Both
upload and present callbacks return void: session pending-frame allocation can
fail inside `capture_present`, or stopping can suppress publication, without
propagating an error to slot 8. Thus successful slot 8 and `presents` count backend
submission, not capture delivery or GPU display. Boot/session owners must test
actual safe-thread installation, capture/drain and shutdown integration. No guest
rendering, gameplay, Apple-device, or numerical-determinism claim is made here.
