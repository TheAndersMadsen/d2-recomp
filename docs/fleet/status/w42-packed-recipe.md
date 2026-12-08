# w42-packed-recipe

STATUS: done — portable packed-present recipe published, cross-checked against
the accepted w41 frozen evidence, and live-verified with one bounded GCC run.

READY TO COMMIT (root only):
- docs/fleet/PACKED_PRESENT_RECIPE.md
- tests/astra_wave42/test_packed_present_recipe.py
- docs/fleet/status/w42-packed-recipe.md
- docs/fleet/outbox/w42-packed-recipe.md

(build/w42-packed-recipe/ is ignored per-run evidence, not committed.)

VERIFY (re-runnable by root):

1. `python3 tests/astra_wave42/test_packed_present_recipe.py`
   `Ran 15 tests ... OK (skipped=2)` — the two skips are the opt-in live
   lanes. Static checks include: both doc lanes token-for-token equal to the
   literal accepted w41 commands; every closure input exists (hard named
   failure otherwise); fixture forwards `__wrap_d2r_mem_host_ptr` to the real
   `d2r_mem_host_ptr`; SDL readback compares every expected pixel and reads
   the PPM to EOF; no `make`/`verify.py`/`priv/` in command fences; no
   duplicate fixture under `tests/astra_wave42/`. When the ignored frozen run
   exists it is cross-checked read-only: sealed manifest set == published
   nine-source closure + 64 headers (73 entries), recorded `verify.log`
   compile commands == published lanes, recorded PASS lines + `DRIFT []`.

2. `D2R_PACKED_PRESENT_RECIPE_LIVE=1 python3 tests/astra_wave42/test_packed_present_recipe.py`
   `Ran 15 tests ... OK (skipped=1)` and
   `WORKTREE-DRIFTED live lane run dir: build/w42-packed-recipe/20261007T2329CEST-6em3e8wi`
   - 73-entry `inputs.txt` sha256 seal written before the compile
   - `gcc.build.log`: empty (clean -Wall -Wextra -Werror compile)
   - `gcc.test.log`: `PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, rejection, resize, teardown`
   - `worktree-drift.txt` vs sealed w41 manifest (labeled, not hidden):
     changed `runtime/include/d2r/dispatch.h`, `runtime/include/d2r/video_driver.h`,
     `runtime/include/d2r/winshim.h` — their owners moved them after the w41
     run; label keeps a green line from masquerading as fresh-HEAD proof.

3. `python3 tools/repo_guard.py tree`
   `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`

Scope honored: exactly one bounded `nice -n 10` gcc compile+run (30s bound);
the Clang/sanitizer/SDL matrix is retained from the accepted frozen w41 run
(`build/w41-packed-presentation/run-0u5x5cwa/`, `DRIFT []`), not repeated.
SDL3 present here (`pkg-config --modversion sdl3` → 3.4.16, resolves to
`-lSDL3`); the optional SDL live lane was left unrun per the one-run bound —
its policy (DEPENDENCY_MISSING: report with probe evidence, never fail,
never silently skip, never invent success) is published in the doc and
encoded in `WorktreeLiveSdlLane`. No Makefile/CI edits, no aggregate build,
no boot/retranslation, no git writes, no installs. Inherited dirty changes
(e.g. `platform/host/sdl_input.c`) preserved untouched; only OWNED files
plus this status/outbox and ignored build/w42-packed-recipe/ were written.

PROPOSALS: none required.

NEXT: root review/commit; optionally run the fresh SDL readback seal
(`D2R_PACKED_PRESENT_RECIPE_LIVE=1 D2R_PACKED_PRESENT_RECIPE_SDL=1 python3
tests/astra_wave42/test_packed_present_recipe.py`); re-run the regression
after any owner lands changes to the closure — drift stays labeled.
