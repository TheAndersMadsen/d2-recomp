# w28-manifest-doc

STATUS: DONE for the bounded doc-linking task. No relift, no tool runs beyond
synthetic `--help`, no canonical writes, no acceptance decisions.

Read FLEET.md, docs/fleet/README.md, FLEET_WAVE28.md, docs/reversing/BUILD_GAME.md
(owned, inherited content preserved), docs/fleet/RECOVERY_MANIFEST.md,
tools/recomp/make_recovery_manifest.py (exact source comparison), plus
w22-world-unit status/outbox, w24-overlay-manifest status and
w26-registry-reload status.

## What changed (docs/reversing/BUILD_GAME.md only)

1. **Link.** The `--supplement-manifest` section now names
   `tools/recomp/make_recovery_manifest.py` as the supported authoring tool and
   links `docs/fleet/RECOVERY_MANIFEST.md` (`../fleet/RECOVERY_MANIFEST.md`),
   after comparing every claim in that doc against the tool source
   (required flags, repeatable order-preserving `--recovery`, `--gaps`
   default/`--no-gaps`, `--gaps-evidence`, `--evidence DIR=PATH`, fail-closed
   identity/inventory/PE checks, opt-in `--check-base-pcode`, first-seen dedupe,
   drift stop, build/-confined never-silently-overwrite write, report sidecar).
   All documented options confirmed present via synthetic `--help`.
2. **Five vs seven.** Replaced the stale "w22 world owner is evaluating"
   paragraph with both accepted lists: older five (`w19-input-state-0`,
   `w20-input-state-2`, `w21-input-state-{1,3,4}`; 15 entries, 15/46 reviewed
   targets, no world frame) vs accepted seven (those plus
   `w22-unit-type-creation`, `w22-gfx-unit-type-switch` per the w22-world-unit
   outbox regeneration instruction 2026-10-07; +9 entries = 24; known46
   coverage 25/46 `complete=false`; canonical
   `7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`).
3. **Gap row separate.** The canonical decode-only gap export is pinned as a
   manifest's separate first row (`--gaps` default when present, `--no-gaps`
   deliberate), not one of the seven: 6 rows for five groups, 8 for seven.
4. **Hashes ≠ acceptance.** SHA256 pins establish identity and detect drift
   only; not a semantic verifier or trust signature; clean loads renew no
   boot/oracle/whole-image proof.
5. **Selection by canonical owner.** Which list authorizes a rebuild is the
   sole boot/canonical owner's decision (wave 28: w26-registry-reload); the
   document records both lists and decides nothing.
6. **Safety retained.** No documented command overwrites the accepted canonical
   archive; regeneration re-authoring confirms byte-identical or refuses.
   No mutable autodiscovery anywhere. Inherited w21/w23 sections preserved.

## VERIFY actually run

```sh
nice -n 10 python3 -B tools/recomp/make_recovery_manifest.py --help
```
All ten options documented in RECOVERY_MANIFEST.md present (pcode, meta, image,
recovery, gaps, no-gaps, gaps-evidence, evidence, check-base-pcode, out).
Cross-check loop output: `BOTH` for all ten. Synthetic only — no inputs read,
nothing written except the ignored help capture.

```sh
grep -o "](\.[^)]*)" docs/reversing/BUILD_GAME.md | ... # resolve relative links
```
`OK ../fleet/RECOVERY_MANIFEST.md` (only relative link; target exists).

```sh
python3 tools/repo_guard.py tree
```
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`

Trailing-whitespace check on BUILD_GAME.md: none. `git status` tracked-file
modifications: pre-existing inherited dirt only; this task touched no tracked
file. No test suite rerun (mission bound: synthetic `--help` only; the w24
owner's suite result stands, optional re-run listed below).

## READY TO COMMIT

- docs/reversing/BUILD_GAME.md
- docs/fleet/status/w28-manifest-doc.md
- docs/fleet/outbox/w28-manifest-doc.md

Orchestrator re-run: the `--help` capture, the link-resolve grep, and
`python3 tools/repo_guard.py tree`. Optional (owner-verified elsewhere, hermetic
synthetic fixtures): `nice -n 10 python3 -B tests/astra_wave24/test_recovery_manifest.py`.

Limitations: documentation only — no code, manifests, builds or boots; no
statement here accepts any supplement list or renews any proof. Tool/doc
facts current as of 2026-10-07.

PROPOSALS: docs/fleet/RECOVERY_MANIFEST.md (not owned) does not mention the
`--description DIR=TEXT` provenance-description override that exists in the
tool; harmless omission, one sentence would close it.

NEXT: canonical owner picks five- vs seven-supplement manifest (or later list)
at an authorized rebuild; w28-inventory-refresh may classify this doc trio as
one independent committable group.
