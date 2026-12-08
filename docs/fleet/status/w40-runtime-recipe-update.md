# w40-runtime-recipe-update

STATUS: done — READY TO COMMIT.

Successor of the terminal historical recipe. The portable current
runtime-prepare recipe now reproduces the **post-w39-quiesce 24-wrap
closure**: the same source list as the w33 recording, with the wrap set
extended from the recorded 20 to the registered `GAME_RUNTIME_WRAPS` 24
(`d2r_mem_unmap`, `pthread_join`, `d2r_thread_group_begin`,
`d2r_thread_group_end` — introduced by the completed w37 thread-group
adoption and w39 owner-thread quiesce). Historical w33 snapshots are
preserved as HISTORICAL; the historical difference (old 20-wrap command
fails link on the current worktree) is published with probe evidence; the
accepted root snapshot `build/w39-runtime-quiesce/verify-03bjpbxk`
(GCC + Clang + clang-sanitizer all passed, `drift.json` `[]` after quiesce)
is documented as the current sealed evidence. Worktree evidence is frozen
and labeled precisely: live-lane runs record `worktree-drift.json` and fall
back to the sealed `source/` copy under the SEALED-SNAPSHOT label while
active owners hold drifted closure files. **No HEAD-level claim is made**:
`platform/host/game_runtime.c`, `platform/host/game_runtime.h` and
`tests/astra_wave33/game_runtime_prepare_test.c` are untracked,
`runtime/src/winshim.c` is modified, and the USER32 files are mid-upgrade by
`w40-user32-exit`. One nice-10 compiler per round; no global failure matrix;
no boot/gameplay/aggregate; no git writes; inherited dirty edits elsewhere
preserved untouched.

FILES (complete, ready to commit):
- docs/fleet/RUNTIME_PREPARE_RECIPE.md
- tests/astra_wave37/test_runtime_prepare_recipe.py
- docs/fleet/status/w40-runtime-recipe-update.md
- docs/fleet/outbox/w40-runtime-recipe-update.md

(Ignored run evidence under `build/w40-runtime-recipe-update/`:
`old20wrap-probe-w40r1/` (20-wrap link-failure probe + build log),
`worktree-probe-w40r1/` (24-wrap worktree probe, command, drift json, logs,
binary), `20261007T2308CEST-vdagl_jg/` (SEALED-SNAPSHOT live-lane run).)

What changed in the two owned deliverables:
- Recipe doc: Lane 1 now publishes the exact 24-wrap GCC command (token equal
  to `verify-03bjpbxk/gcc.command` and `clang.command`); Lane 2 publishes the
  accepted sanitizer lane (clang, `-fsanitize=address,undefined
  -fno-omit-frame-pointer` prepended at `-O0`, equal to
  `verify-03bjpbxk/sanitize.command`) and records the w33 sanitizer shape
  (gcc `-O1`, tail appended) as part of the historical difference; new
  *Historical difference* section (20-wrap replay probe, four undefined
  `__real_` symbols); new *Accepted snapshot* section for `verify-03bjpbxk`
  with retained-binary rerun commands; w33 *Historical proof* section
  retained (frozen, not rebuilt); *No fresh HEAD claim* updated to the
  current untracked/dirty state; outputs moved to
  `build/w40-runtime-recipe-update/`.
- Regression test: rewritten for the 24-wrap closure (doc lanes checked
  token-for-token against `verify-03bjpbxk` recordings; current-snapshot
  cross-checks incl. wrap count 24, `drift.json == []`, sealed `source/`
  copy; historical w33 cross-checks incl. wrap count 20; fixture forwards
  all 24 wrapped boundaries without replacing any registrar; live lane
  freezes against `verify-03bjpbxk/inputs.json`, labels WORKTREE only when
  undrifted, otherwise SEALED-SNAPSHOT + `worktree-drift.json`).

VERIFY (actual commands + output, this worktree, 2026-10-07):

```sh
python3 tests/astra_wave37/test_runtime_prepare_recipe.py
```
```text
Ran 23 tests in 0.013s
OK (skipped=1)        # the one skip is the opt-in live compile lane
```

```sh
D2R_RUNTIME_RECIPE_LIVE=1 python3 tests/astra_wave37/test_runtime_prepare_recipe.py
```
```text
Ran 23 tests in 2.452s
OK
SEALED-SNAPSHOT live lane run dir:
  build/w40-runtime-recipe-update/20261007T2308CEST-vdagl_jg
```
The live lane recorded `worktree-drift.json` (6 files:
`runtime/include/d2r/crt_native.h`, `runtime/include/d2r/winshim.h`,
`runtime/src/dispatch.c`, `runtime/src/user32_adapters.c`,
`runtime/src/user32shim.c`, `runtime/src/winshim.c`), compiled the sealed
`verify-03bjpbxk/source` copy, and its run ends:
```text
PASS actual group binding refusal, closed-handle child BUSY retention,
     join-error + INCOMPLETE retry, quiesce/media/retire order, one successful join/end
```

Probes (one nice-10 gcc per round): old 20-wrap command vs worktree fails
link on `__real_d2r_thread_group_begin` / `__real_d2r_thread_group_end` /
`__real_pthread_join` / `__real_d2r_mem_unmap`
(`old20wrap-probe-w40r1/gcc.build.log`, exit 1); current 24-wrap command vs
worktree compiles, links and runs green exit 0 with all PASS lines
(`worktree-probe-w40r1/`, drift-frozen, excluded from current claims).

```sh
python3 tools/repo_guard.py tree
```
```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

READY TO COMMIT — the four FILES above; verify with the static command and
tree guard (both fast, deterministic). The opt-in live lane is expected to
keep reporting SEALED-SNAPSHOT until `w40-user32-exit` and the other drifted
owners commit; that label is the honest state, not a defect.

Not claimed: committed HEAD (inputs untracked/dirty), gameplay/boot
completion, aggregate/canonical build, global compiler matrix.
