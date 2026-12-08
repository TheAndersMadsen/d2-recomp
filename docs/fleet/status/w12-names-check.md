# w12-names-check — status (2026-10-07, wave 12)

Current task: DONE — tracked stdlib tests for the names package plus
docs/reversing/MAC_TWIN.md, both verified.

## What this wave did

1. `tools/recomp/test_port_names.py` (NEW): promoted the authored wave-11
   validation (`build/naming-wave11/validate.py`, which lives in an ignored
   dir — naming's TO-root proposal) into a tracked, maintainable,
   stdlib-only unittest module.
   - Synthetic (always run, no repo data, unique per-run temp dirs):
     * the placeholder-vs-real ranking regression: wave-11's defect was
       `FUN_0052d310` out-voting `FreeUnusedItems` at 0x52ad80 because
       D2MOO_STYLE matches hex tails; tests pin that a placeholder never
       wins the primary slot even with higher address confidence or extra
       agreeing placeholder sources, and that a placeholder-only entry keeps
       its placeholder with the explicit note;
     * claim resolution onto 1.14b (direct / direct-label / direct-interior /
       direct-nofunc discount / 1.14c+delta incl. missing-delta skip /
       1.14d via the version map incl. unmapped skip / data paths /
       interior-kind skip);
     * pick(): synonym grouping, Mac-twin module agreement (+0.05) and
       conflict (−0.05) notes;
     * writers round-trip their own output (names TOML + meta counts,
       symbols TSV, modules TOML incl. module_ranges merge and how counts);
     * Universe/Names lookups (containing, describe exact/interior/unknown),
       ordinal bridging, delta loading.
   - Package checks re-run validate.py's 8 authored checks against the
     tracked `metadata/names/*.toml` and their build inputs; each class
     skips with a reason listing exactly which inputs are missing (fresh
     checkout / no build/): names schema + meta counts + uniqueness + tier
     rule; modules schema; provenance round-trip of all entries; fleet
     round-trip (name in primary or aliases, kind drift allowed);
     symbols-TSV round-trip; collisions == report; collision notes ==
     report extras; no guess-only `high` without corroboration.
   - No metadata regeneration; `port_names.py` untouched (import only).
2. `docs/reversing/MAC_TWIN.md` (NEW): the missing-doc reference in
   mac_twin.py's docstring (naming's TO-root proposal). Concise, evidence-
   backed: pipeline, outputs table, file_how/confidence vocabulary, measured
   numbers read from `build/mac_twin/{run.log,coverage.txt,seam.json}`
   (hold-out 306/0, 3,237 pairs, 48.6% file attribution, CRT exclusion,
   D2Gfx seeds, 33 Win32→Mac stand-ins), selftest, caveats, reproduce
   commands. Facts only; no Blizzard bytes/disassembly.

## Last verified results

- `python3 tools/recomp/test_port_names.py` → `Ran 42 tests ... OK`
  (0 skipped; all inputs present in this worktree).
- Fresh-copy smoke (`build/w12-names-check/fresh`, only the two .py files):
  `Ran 42 tests ... OK (skipped=11)` — the 11 package tests skip with
  explicit reasons naming the absent files; the 31 synthetic tests all run.
- `python3 build/naming-wave11/validate.py` (pre-flight, unmodified) →
  13 PASS, `0 checks failed`.
- `python3 tools/recomp/test_version_match.py` → `Ran 34 tests ... OK`
  (peers untouched).
- `python3 tools/repo_guard.py tree` → clean.

## Honest limitations

- Package checks validate the current generated state; they do not freeze
  metadata (regeneration drift is visible only by running them).
- MAC_TWIN.md numbers are the 2026-10-07 snapshot of gitignored
  `build/mac_twin/`; a re-run of mac_twin.py may shift them (doc says so).
- Ghidra re-exports / full mac_twin re-run not executed (heavy; inputs
  frozen); the doc documents the existing snapshot only.

## READY TO COMMIT

Files (complete and green):

- tools/recomp/test_port_names.py   (NEW)
- docs/reversing/MAC_TWIN.md        (NEW)
- docs/fleet/status/w12-names-check.md, docs/fleet/outbox/w12-names-check.md

Commands to re-run:

    python3 tools/recomp/test_port_names.py
    python3 tools/recomp/test_version_match.py
    python3 tools/repo_guard.py tree

Next: none pending for this owner; both naming proposals to root are now
implemented in files I own.
