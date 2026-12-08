# w47-dt1-recipe status

Task: portable focused recipe for tests/astra_wave46/dt1_shared_test.c from
the W46_DT1_SHARED verify command. Authored-fixture default needs no pruned
build/private assets; real samples and the W46 baseline comparison are
explicit opt-ins. Actual gcc/clang/clang+ASan+UBSan runs with separate
per-variant outputs. No Makefile or production edits; no full sweep.

State: COMPLETE — ready to commit.

## READY TO COMMIT

Files (all new, all owned by this lane):

- tests/glm_wave47/dt1_recipe.py
- docs/fleet/W47_DT1_RECIPE.md
- docs/fleet/status/w47-dt1-recipe.md (this file)
- docs/fleet/outbox/w47-dt1-recipe.md (empty; no cross-agent requests)

Verify commands (from repo root):

```
python3 tests/glm_wave47/dt1_recipe.py
python3 tools/repo_guard.py tree
```

Last verified output (2026-10-08):

```
gcc (authored): PASS
clang (authored): PASS
clang-san (authored): PASS
real: NOT RUN by default (explicit --sample only); authored coverage real, real-asset coverage NOT claimed
DRIFT none — worktree inputs match the W46 frozen SHA256
w47-dt1-recipe: PASS (gcc, clang, clang-san)
EVIDENCE build/w47-dt1-recipe/run-20261008-092920-e82e6afc
```

Opt-in lanes also verified once (evidence
build/w47-dt1-recipe/run-20261008-092936-3ac8727a): 2 explicit samples
(gargtrap.dt1 v4.1, blank.dt1 v7.6 control) byte-identical across
gcc/clang/clang-san, reproducing W46's published canvas FNVs
(3ad14a52 / 765ba5c5), and the W46 frozen baseline variant with
canvas/count drift=0.

Notes:

- Inputs compiled were byte-identical to the W46 frozen SHA256 at run time
  (drift=none recorded in both manifests).
- Test binaries auto-removed from run dirs; logs/manifests/commands.json
  retained. No game bytes in tracked files; repo_guard clean.
