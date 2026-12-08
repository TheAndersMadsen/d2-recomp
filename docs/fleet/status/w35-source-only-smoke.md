# w35-source-only-smoke

STATUS: DONE — lightweight explicit curated source-only smoke delivered for
the three stdlib tool items (gameplay input generator, ownership index,
save fixture runner planning), with an exact 16-file dependency manifest
and a portable authored smoke test. Full recipe, manifest and evidence:
`docs/fleet/SOURCE_ONLY_SMOKE.md`.

## What was delivered

- `tests/astra_wave35/test_source_only_smoke.py` (new, 10 tests, stdlib
  only): stages the manifest from **current worktree bytes** into a unique
  per-run minimal tree under `build/w35-source-only-smoke/smoke/`, then
  proves in that tree — generator `--list` + byte-identical dual
  regeneration + metadata sha256 binding + owner suite green; ownership
  index `--stdout` read-only (snapshot-verified) with an authored manifest,
  embedded roster contains no `priv/` path; fixture runner `--list`
  allowlist + labelled control + owner self-test green; tree is priv-free,
  `build/game`-free and < 2 MiB. Missing manifest file ⇒ named
  `MISSING_DEPENDENCY` skip; concurrent worktree edit of a staged file ⇒
  named `STAGE_DRIFT` skip (observed live, see below). No C compile, no
  game run, no `priv/` access, outputs only in the unique run dir.
- `docs/fleet/SOURCE_ONLY_SMOKE.md` (new): the curated recipe (reuses
  GAMEPLAY_INPUT_PLANS / OWNER_INDEX / FOCUSED_FIXTURES commands verbatim,
  zero new C fixtures), the exact dependency manifest with per-file sha256
  and the explicit HEAD-vs-worktree distinction
  (`platform/host/boot_probe.c` is Modified vs HEAD `80c922e`; staging it
  is a current-worktree claim, never a clean-checkout claim), executed
  verification with real output, limits.

## Verified (exact commands + key output)

```text
$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave35/test_source_only_smoke.py
Ran 10 tests in 2.567s
OK
# also green: 20:15:07Z, 20:17:04Z, 20:18:46Z runs (unique dirs each time)

$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

$ python3 tools/check_doc_links.py --root .
# only pre-existing breakage from ANOTHER agent's minutes-old
# docs/fleet/THREAD_MEMBERSHIP.md:99 → status/w35-thread-membership.md
# (not my file); zero broken links in my files.

$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave29/test_gameplay_input_plan.py   # Ran 19 tests ... OK
$ nice -n 10 python3 tests/astra_wave26/test_run_fleet_fixture.py
# Ran 31 tests ... OK
```

Live concurrent-edit event (documented, not hidden): the ownership-index
owner's lineage edited `tools/fleet_owner_index.py` + its self-test
mid-verification; one smoke run failed its live-vs-staged hash check, which
is now a named `STAGE_DRIFT` skip; final pins are the 20:18:46Z staged
bytes (`4d0a3db4…` tool / `31b9a80d…` suite). Their suite is temporarily
red at 20:19 UTC from their own in-flight work — my smoke does not depend
on it (it drives the tool CLI directly and passed against the new bytes).
Details + courtesy note: `outbox/w35-source-only-smoke.md`.

## READY TO COMMIT

- `tests/astra_wave35/test_source_only_smoke.py` (new)
- `docs/fleet/SOURCE_ONLY_SMOKE.md` (new)
- `docs/fleet/status/w35-source-only-smoke.md` (own status, rides by
  convention)
- `outbox/w35-source-only-smoke.md` (own outbox, rides by convention)

Verify commands for the orchestrator (from repo root):

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave35/test_source_only_smoke.py   # → Ran 10 tests ... OK
python3 tools/repo_guard.py tree                 # → clean, 0 violations
```

Do NOT attribute to this commit: the currently-red
`tests/astra_wave33/test_fleet_owner_index.py` (its own owner is
mid-edit — see outbox) and the broken link in
`docs/fleet/THREAD_MEMBERSHIP.md` (another agent's new file).

## Boundaries honored

No git writes, no installations, no nested agents, no schedules, no
compilers run, no aggregate/canonical rebuild. Only my OWNED files plus my
status/outbox touched; active owners (acceptance index, gallery, header
checker, Makefile/`check_all.sh`, boot, game_runtime, audio contracts,
cine binding, commit closure) only read. All outputs under unique
`build/w35-source-only-smoke/smoke/<stamp>-<rand>/` dirs (gitignored); no
Blizzard-derived bytes anywhere tracked; no all-tree copy (staged tree
500 KiB, 16 files + manifest).
