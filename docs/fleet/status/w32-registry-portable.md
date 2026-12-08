# w32-registry-portable — portable registry verification recipe

## Task

Fresh-checkout-focused verification recipe for the wave26 typed registry
codec + runner guard, removing dependence on the gitignored private verify
scripts (`build/w26-registry-reload/verify.py` / `verify_final.py`), which
re-check sealed private replay evidence a fresh checkout cannot have.

Design decision: **no new C helper.** The existing wave26 harness already
lifts the exact production codec out of `platform/host/boot_probe.c`
verbatim (anchors `static FILE           *g_reglog;` .. `/* Optional: the
guest`) and compiles it standalone behind a stub `d2r_registry_import` —
no private game needed — so the "own new helper only if genuinely needed"
clause does not trigger. The new test instead proves *portability*: it
stages exactly the tracked tree (`git ls-files`, 331 files, worktree
contents; `build/`/`priv/` never copy) into a unique
`build/w32-registry-portable/fresh-*` dir and reruns the full wave26
closure there, one compiler at a time (gcc then clang, sequential, nice 10).

## Files (owned, complete)

- `tests/astra_wave32/test_registry_verifier_portability.py` — 2 tests:
  staged fresh-checkout rerun of the wave26 closure (asserts both PASS
  lines incl. the 72-roundtrip typed-registry line, `Ran 2 tests`, `OK`);
  recipe-input tracking assertions (boot_probe.c / run_boot.py /
  repo_guard.py tracked; private verifier + priv/ confirmed gitignored;
  every `python3` command in the recipe references an existing repo path,
  `build/`/`priv/` prefixes exempt as optional private evidence).
- `docs/fleet/REGISTRY_VERIFICATION_RECIPE.md` — the portable recipe.
- `docs/fleet/status/w32-registry-portable.md`, `docs/fleet/outbox/w32-registry-portable.md`

No edits outside owned paths. No boot_probe/run_boot edits, no
runtime/Makefile changes, no boot, no git writes.

## Verified (actual output)

`nice -n 10 python3 tests/astra_wave32/test_registry_verifier_portability.py`
```
test_recipe_inputs_tracked_and_private_scripts_optional ... ok
test_roundtrip_closure_runs_from_tracked_files_only ... ok
Ran 2 tests in 0.374s
OK
staged fresh tree: 331 tracked files + pending authored test; wave26 closure OK
```

`nice -n 10 python3 tests/astra_wave26/test_registry_roundtrip.py`
```
PASS exact type/length/bytes: 72 roundtrips; legacy forms; malformed/unsupported/oversize rejection  (x2: gcc, clang)
Ran 2 tests in 0.266s
OK
```

`nice -n 10 python3 tools/repo_guard.py tree`
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Failure-path behaviour exercised for real: the first run failed on an
over-strict stdout assertion (unittest summary goes to stderr) and — as
designed — kept the staged tree with `STAGING-NOTES.txt`
(`pending commit, copied from worktree: tests/astra_wave26/
test_registry_roundtrip.py`); inspected, then removed. Successful runs
clean up after themselves.

## READY TO COMMIT

- tests/astra_wave32/test_registry_verifier_portability.py
- docs/fleet/REGISTRY_VERIFICATION_RECIPE.md
- docs/fleet/status/w32-registry-portable.md
- docs/fleet/outbox/w32-registry-portable.md

Re-verify with the three commands above.

## Limitations

- `tests/astra_wave26/test_registry_roundtrip.py` and the registry codec in
  `platform/host/boot_probe.c` are still **uncommitted** (w26 READY TO
  COMMIT; `git show HEAD:platform/host/boot_probe.c` has no codec). A
  literal fresh checkout of current HEAD predates the feature; the staged
  tree models the post-commit fresh checkout and records the pending-test
  copy in `STAGING-NOTES.txt` until then.
- Staging copies tracked files from the shared worktree (HEAD + in-flight
  tracked edits), not a pristine clone — unavoidable without git writes.
- A concurrent agent vanishing an unrelated tracked file mid-copy is
  tolerated with a note (registry inputs are hard-asserted); this is
  documented in the test docstring.

## NEXT

After the orchestrator commits the w26 files, rerun the portability test
once: the `STAGING-NOTES.txt` path should disappear (staged tree = exactly
`git ls-files`), completing the literal fresh-checkout claim.
