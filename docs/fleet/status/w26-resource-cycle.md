# w26-resource-cycle — done

Read fleet rules/README, latest wave24/25/26 rosters, w21 resources and w22 CMake
reports/outboxes and current public resource/asset/MPQ APIs. No applicable
AGENTS.md exists in the owned paths. Inherited dirty work preserved; no git
writes, installs, nested delegation, schedules, runtime/CMake writes or shared
builds. One nice10 compiler at a time, frozen inputs, unique private outputs.

Delivered authored archive/resource cycle integration regression. No production
lifecycle defect reproduced. Tests observe real APIs across 12 cycles: 745
archive opens/closes, 36 arena allocations/destructions, 48 identity callbacks.
Exact optional absent/valid/invalid and required missing/invalid classifications,
wrong PE identity, rejected live-owner reprepare and loader unwind pass. Procfs
checks find no retained archive descriptor/mapping at checked return boundaries.
Two private mutations (omit archive close / omit arena destruction) both fail
the intended assertions. No duplicate reserve fault injection.

VERIFY:

```sh
python3 build/w26-resource-cycle/verify.py
python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave26/resource_cycle_test.c docs/fleet/RESOURCE_CYCLE_RESULTS.md docs/fleet/status/w26-resource-cycle.md docs/fleet/outbox/w26-resource-cycle.md
```

Actual GCC, Clang, ASan/UBSan+leak detection output (each):

```text
resource cycles: PASS (12 cycles, archives 745/745, arenas 36/36, identities 48)
classification: PASS (optional absent/valid/invalid, required missing/invalid, wrong identity, loader unwind)
```

Both negative controls: `negative control: DETECTED (expected assertion, exit -6)`.
Hash check: `Frozen input/live dependency hashes: PASS (no drift)`.
Guard: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Whitespace verification exits 0 with no output. Frozen evidence:
`build/w26-resource-cycle/run-ujt_leb0/` (hashes, exact compile argv, log, snapshots).
Published test is byte-identical. Report includes a self-contained independent
GCC/Clang snapshot/build recipe; that recipe was also executed successfully.

Limits: Linux GNU linker wrappers/procfs; no NDEBUG. No MPQ mounts, production
identity certificate, private assets, Apple run, session integration, arbitrary
fault coverage, global import thunk reclamation or gameplay proof. No canonical,
boot or aggregate run; those remain with world/build owners. Runtime fix: none.

## READY TO COMMIT — exact files

- tests/astra_wave26/resource_cycle_test.c
- docs/fleet/RESOURCE_CYCLE_RESULTS.md
- docs/fleet/status/w26-resource-cycle.md
- docs/fleet/outbox/w26-resource-cycle.md

Rerun commands above or the independent recipe in RESOURCE_CYCLE_RESULTS.md.
Private build/w26-resource-cycle evidence is not for commit.
NEXT: build owner review/register Linux-only focused lane if desired.
