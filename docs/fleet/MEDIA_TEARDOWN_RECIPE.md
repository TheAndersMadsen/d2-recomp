# Media teardown recipe — bounded current-source check of the w41 review test

2026-10-07 — w42-media-teardown-check. This recipe makes the completed
[wave41 runtime/session review test](../../tests/astra_wave41/runtime_session_review_test.c)
runnable source-only against the **current frozen source**, re-proving its real
partial media cleanup retry proof with the exact verifier closure that
[w41-session-independent-review](RUNTIME_SESSION_REVIEW.md) froze in
`build/w41-session-independent-review/run-9wdwsxwi/` (GCC argv, C11 `-O1 -g`
`-Wall -Wextra -Werror -fno-strict-aliasing`, ASan/UBSan no-recover, frame
pointers, `--wrap=pthread_create --wrap=calloc`, required PASS lines).

Distinct scope: the frozen w41 review is a snapshot certification and is **not**
re-certified here; [w41-composition-portable](GAME_RUNTIME_SESSION.md) owns the
original wave40 `game_runtime_session_test.c` fixture recipe, which this recipe
does not touch or rerun. A PASS here means: on the tree as it exists now, the
reviewed media-teardown behavior still holds and every input difference from
the reviewed snapshot is enumerated.

## Run

```sh
python3 -B tests/astra_wave42/test_media_teardown_recipe.py
```

Stdlib only; no `make`, no aggregate build, no priv/ or game assets, no
dependency on anything under gitignored `build/` (the reviewed snapshot hashes
are embedded in the test; the frozen w41 `review-inputs.json` is cross-checked
read-only when present). One `nice -n 10` GCC at a time; every subprocess is
timeout-bounded (`gcc -MM` 60 s, compile 240 s, test run 30 s — the C test
self-bounds with `alarm(20)`). All output goes to a unique frozen run dir
`build/w42-media-teardown-check/run-XXXXXXXX/` (mkdtemp; evidence is kept,
never overwritten).

## What it checks

1. The review test itself is byte-identical to the reviewed snapshot
   (sha256 pinned) — a rewritten oracle is refused.
2. All 73 reviewed closure inputs exist; any missing file is an explicit
   dependency failure.
3. The embedded snapshot equals the frozen w41 `review-inputs.json` when that
   run directory exists on the machine.
4. `gcc -MM` dependency discovery over the 36 compiled sources: a
   preprocess/dependency failure is an explicit failure; repo headers outside
   the recorded closure are reported as `DRIFT [new-dependency]`.
5. One ASan/UBSan GCC compile of the exact frozen source list and flags;
   compile failure is an explicit failure.
6. The test binary exits 0 under `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`
   / `UBSAN_OPTIONS=halt_on_error=1`, and each required line appears exactly
   once, including both partial-media lines:

```text
PASS adoption: missing hooks/allocation/foreign session/started/phase; handles and prior fence retained
PASS partial media mode 0: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation
PASS partial media mode 1: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation
PASS independent runtime/session review (authored host lifetimes only)
```

   The two `partial media` lines are the retry proof: the media hook closes the
   real game-audio binding, returns FAILED then PENDING then READY; the adapter
   retries the hook without repeating the producer fence (1 call) or the
   session output close (1 call), destroys the u32 host on READY, releases the
   arena once (mode-independent), and wrong-thread poll/abort/destroy between
   retries advances nothing (`foreign_rc == -1`). Both the natural-poll path
   (mode 0) and the failed-start `abort_unstarted` path (mode 1) are covered.

7. Explicit drift accounting vs the reviewed snapshot: every changed file is
   printed and classified `recorded-by-reviewed-handoff` (winshim.h, winshim.c,
   video_driver.h — already in the review's `drift.json`/`handoff-drift.json`)
   or `NEW-drift-since-reviewed-handoff`, and frozen into the run dir's
   `drift.json` alongside current input hashes (`inputs.json`).

## Evidence layout (per run dir)

`inputs.json` (current closure hashes), `drift.json` (changed/missing/
new-dependencies + recorded baselines), `deps.txt` (`gcc -MM` output),
`gcc-command.json` (exact argv), `gcc-version.txt`, `sdl.txt`,
`compile.log`, `run.log`, `result.json` (verdict + failed groups).

## Current drift findings (2026-10-07)

Five files differ from the reviewed snapshot; zero missing, zero new
dependencies:

- `runtime/include/d2r/winshim.h`, `runtime/src/winshim.c` — recorded by the
  reviewed handoff and still present: the concurrent winshim upgrade adds the
  opt-in cooperative stop binding (`D2R_THREAD_STOP_ABI`,
  `d2r_thread_stop_binding`, `d2r_thread_group_begin_stop`) alongside the
  unchanged legacy `d2r_thread_group_begin`.
- `runtime/include/d2r/video_driver.h` — the review's final-handoff
  comment-only pixel-contract correction.
- `runtime/include/d2r/dispatch.h`, `runtime/src/dispatch.c` — **new since the
  reviewed handoff**: the wave42 worker-dispatch owner added
  `d2r_dispatch_worker_binding` and its worker entry/stopped helpers.

Honest reading: this recipe compiles and links the **current** winshim.c and
dispatch.c, so the upgrades are link-compatible with the reviewed closure and
do not regress the exercised runtime/session/media-teardown behavior. The new
stop-binding API surface is **not exercised** by this test (it predates the
upgrade) and is owned by the worker-stop-binding / worker-dispatch verification
lanes. This PASS is therefore not winshim-upgrade acceptance, not a
re-certification of the frozen w41 review, and carries no gameplay, real-audio,
Apple-device, or macOS/iOS release claim.

## Limits

One GCC compiler (the frozen run's Clang lane is intentionally not repeated
here). No real game boot or retranslation; the fixture's PE image is authored
and never executed. Real gfx/cine cleanup failure and production native
callback admission remain outside the w41 review closure and outside this
recipe. Registration of this test into aggregate `make` lanes belongs to
w40-focused-registration and is proposed, not performed.
