# Fleet acceptance index (w36-acceptance-media-evidence)

A small, read-only index of **explicitly selected completed acceptance
reports** with live file hashes and private-evidence availability, so root
can tell at a glance whether a past acceptance still describes the current
tree. Tool: `tools/fleet_acceptance_index.py` (Python stdlib only). Output:
**private JSON only** (default under
`build/w36-acceptance-media-evidence/`). Successor of the completed
w34-acceptance-snapshot (itself successor of the terminal
w32-acceptance-refresh): the current aggregate selection is still the
root-observed wave-29 freeze; the old wave-25 aggregate record is kept as
an explicitly historical entry.

## Honesty contract

- **No autodetection.** The tool never scans `docs/fleet/`, never reads
  status/outbox prose, and never treats `READY TO COMMIT` text, mtimes or
  recency as acceptance. A report is indexed only if its manifest record
  sets `"accepted": true` **and** cites a non-empty `root_context` naming
  where root verified the acceptance. Anything else is a manifest error.
- **Four statuses, nothing fancier.** `frozen` (every claim hash matches the
  live bytes and every required evidence artifact is present),
  `current_drift` (a live file no longer matches a recorded claim, or a
  recorded lane count disagrees), `missing_private` (report, claimed file or
  required private evidence is absent), `pending_integration` (frozen and
  complete, but its integration into shared lanes/canonical surfaces has not
  happened — recorded explicitly per entry, never inferred).
- **Drift ≠ revoked.** Frozen results describe their recorded bytes only.
  `current_drift` means the live tree moved on; it forbids *reusing* the
  frozen result as a current claim, it does not un-accept the frozen run.
- **Never rehash live files to clear drift.** Recorded claim hashes stay
  exactly as the cited root-verified run recorded them (report text or the
  run's own `source-sha256.json` / `hashes.json` / `inputs.json`). A drifted
  live file is reported as drift; its claim is never re-recorded from live
  bytes to make an entry look current.
- **Claims carry provenance.** Every claim hash names its `claim_source`
  (report text section, the frozen run's hash manifest, or a dated
  observation by this index owner). Unclaimed evidence is availability +
  observed hash only (`claimed: false`).
- **No percentage estimator.** The summary counts statuses; there is no
  completeness score and no "all green" rollup.
- **Bounded reads.** Only manifest-listed paths are opened — a handful of
  files per entry, never a 1,000-file tree walk.

## Root focused media-lane verification (2026-10-07, incorporated without promotion)

On 2026-10-07 22:09–22:10Z root ran the two focused lanes that the
build-rules owner registered *after* the wave-29 freeze:

```sh
make CC=gcc BUILD_DIR=build/root-media-verification-20261007 \
    test-cine-rate test-audio-async
```

successful; the w34-build-media-lanes owner had already recorded GCC and
Clang plain + sanitized runs of the same lanes, exit 0 ×8
(`build/w34-build-media-lanes/20261007T200432Z-focused/`). This proof is
incorporated into the two wave-31 entries **for exactly what it is — and
not for what it is not**:

- The root run left **no immutable hash manifest** (no `inputs.json` /
  `hashes.json` / `results.json`): only the two built fixtures and the
  published `--skip-close` negative-control log
  (`FAIL line 125: atomic_load(&p->active) == 0`). Binaries are derived,
  rebuildable bytes. The run is therefore indexed as **availability-only
  evidence** (`required: false`, `claimed: false`, observed hash computed
  live at every index run) plus dated provenance in `root_context` —
  **no hash is invented for it**.
- The immutable wave-29 freeze's 121 rows contain **no**
  `test-cine-rate` / `test-audio-async` row (recounted live from its
  `results.json` on 2026-10-07). Lane registration in the live build
  rules (`Makefile` `test-cine-rate{,-sanitize}` /
  `test-audio-async{,-sanitize}` + `tools/check_all.sh` representatives,
  live `a7a2b426…` / `22861633…`) is provenance, not integration.
- **Decision:** an exact immutable manifest — the thing that could anchor
  an integration label — does not exist for this run, so both wave-31
  entries keep `integration: pending`. The label flips only when a
  root-observed aggregate freeze contains these lanes and root accepts
  that freeze; a focused verified run, lane registration or READY text
  never flips it.
- Unchanged honesty: `aggregate-117-4` keeps its freeze-time recorded
  hashes (`Makefile` `e58a3d90…`, `tools/check_all.sh` `c41292e2…`) and
  stays honestly **current_drift** after the later build-rule edits;
  the live cine binding (`d3dc211b…` / `eee634bc…`) legitimately differs
  from the w31 rate-freeze records (`50789a99…` / `343dc804…`). Recorded
  hashes are never rehashed or overwritten to hide either.

## Current selection (8 entries — unchanged; the root media-lane run adds evidence, not entries)

| id | domain | report | status at index time | integration |
|---|---|---|---|---|
| `world-save-real-parse` | world/save | `docs/fleet/REAL_SAVE_PARSE.md` | frozen | integrated |
| `input-fix-edge` | input | `docs/fleet/GAME_INPUT_PATH.md` | frozen | integrated |
| `aggregate-117-4` | aggregate | `docs/fleet/FLEET_STATUS.md` | current_drift | integrated |
| `aggregate-103-2` | aggregate | `docs/fleet/FLEET_STATUS.md` | current_drift (HISTORICAL) | integrated |
| `memory-admission-review` | memory | `docs/fleet/MEMORY_ADMISSION_REVIEW.md` | frozen | integrated |
| `bink-binding-review` | bink | `docs/fleet/BINK_BINDING_REVIEW.md` | frozen | integrated |
| `cine-rate-exact` | cine | `docs/fleet/CINE_RATE.md` | current_drift | pending |
| `audio-async-lifecycle` | audio | `docs/fleet/AUDIO_ASYNC_LIFECYCLE.md` | pending_integration | pending |

Index-time report hashes (run
`build/w34-acceptance-snapshot/acceptance-index/20261007T200957Z-wbzisv`,
`git_head 80c922e5…`, w34-acceptance-snapshot verification 2026-10-07;
re-verified byte-unchanged by w36-acceptance-media-evidence later the
same day): a
later run reporting a different hash means the report text changed since
this snapshot — re-read it before citing it.

- `REAL_SAVE_PARSE.md` `2a34f636c63d50dcb9206dec34321ea3f6bc7826500067fe7b503eaf6e2802bb`
- `GAME_INPUT_PATH.md` `0ad166421e5c1590e4975ab1bf5defdad1808ee154f73a47b78ca64752a162c9`
- `FLEET_STATUS.md` `66be1148254b6f5c2219a71c99c854aa5516deb98909ac22e1ff6a7d3d31c6d0`
  (changed since the w32 re-verification `fde3a169…`: the wave-29 section
  was appended; both aggregate entries cite this report)
- `MEMORY_ADMISSION_REVIEW.md` `edeb49df60a2dc8487671a944dd1af591325d3e513dd9e9deb8a1d7163bd4ab7`
- `BINK_BINDING_REVIEW.md` `a278c2ad4179ae3a1a4d6f882c572643132f53b847dcfdcaed91d2e659b85ace`
- `CINE_RATE.md` `fa9c18d0c4e1b485144a94af3d9df456e0328c8baf5002ff59729f815cef24cc`
- `AUDIO_ASYNC_LIFECYCLE.md` `355b67ad60082dc1b0e53a8d5d95bd35efa52d8519ce21a7edb23c43ca8f8278`

Per-entry highlights (all claim hashes re-verified live on 2026-10-07 by
w34-acceptance-snapshot):

- **aggregate-117-4 (current aggregate selection)** — the wave-29 freeze
  `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`: root observed
  the aggregate as PID 557647 and directed collection without duplication
  (FLEET_WAVE32); it finished normally at 19:44:09Z and w32-build-finish
  collected it. Recounted live from its own `results.json`: exactly
  **117 PASS / 0 FAIL / 4 INCOMPLETE** (121 rows) — 105 shared lanes with
  **no status changes** vs the wave-25 baseline plus **16 new rows**
  (14 PASS + 2 structural INCOMPLETE). The 4 INCOMPLETE rows are the
  preserved private-fixture skips (`test-save-header` ×2 skipped=3
  inherited; `test-d2s-bundle` ×2 skipped=2 by design); exit 1 is exactly
  those rows, not test failures — this is not an "all checks pass" claim.
  Source anchors: the freeze's `source-sha256.json` records `Makefile`
  `e58a3d90…`, `tools/check_all.sh` `c41292e2…` and the input-lane test
  `a55303c3…`; at the 2026-10-07 re-verification the input test still
  byte-matched live, but the live `Makefile` (`a7a2b426…`) and
  `tools/check_all.sh` (`22861633…`) no longer match the freeze — both
  build-rules files were edited after the freeze (roster extensions for
  FLEET_WAVE30/31/32 recorded by privatebuild, then further edits at
  ~22:04 by the active build-rules owner w34-buildmedialanes), so the
  entry is honestly **current_drift** while its row-count anchor stays
  green. Recorded hashes are kept; never rehashed.
- **aggregate-103-2 (HISTORICAL)** — the wave-25 freeze
  (`20261007T185621Z-v5an03e4`, 103 PASS / 2 INCOMPLETE of 105 lanes) is
  kept as an explicitly historical record; all 105 of its lanes are
  repeated unchanged in the wave-29 freeze. Its recorded `Makefile`
  `f2a000d5…` / `check_all.sh` `ef75f7fd…` claims still drift against the
  live tree, and stay drifted by design.
- **input-fix-edge (now integrated)** — the full expanded 2,091-check
  regression is a shared aggregate lane:
  `test-game-input-path{,-sanitize}` PASS ×4 (gcc+clang, plain +
  sanitized) in the wave-29 freeze, both plain lane logs reading
  `game_input_path_test: 2091 checks, 0 failures (all contracts)`,
  registered per the w28-input-fix outbox approval ("full regression, not
  only --core"). The live test byte-matches the freeze's recorded
  `a55303c3…`; the wave-26 frozen copy still matches its historical
  `2485c242…`. All `build/w28-input-fix/run-*` evidence present. Status
  flipped from `pending_integration` to `frozen` only because the
  integration is now anchored to actual freeze rows — not because of any
  READY text. Synthetic windows only; no boot/canonical claim.
- **world-save-real-parse** — unchanged: sealed saves and the four frozen
  parser sources byte-match; `build/w28-real-save/run-i3x9y4s1/` present.
- **memory-admission-review** — unchanged: integration evidence present.
  Production tracking stays disabled by design.
- **bink-binding-review** — unchanged: fixture and all four evidence runs
  present. Real-media open stays blocked on exact metadata.
- **cine-rate-exact (drifted since w32)** — all recorded claims still come
  from the root-verified run `build/w31-cine-rate/verify-4bugrgdp`; at the
  2026-10-07 re-verification the live `platform/host/cine_binding.c`
  (`d3dc211b…`) and `cine_binding.h` (`eee634bc…`) no longer match the
  recorded `50789a99…` / `343dc804…` (legitimate later binding work —
  recorded hashes kept, not overwritten to hide it), so the entry is
  honestly **current_drift** and the frozen root verification stands for
  its recorded bytes. Now incorporated as **availability-only evidence**:
  root's successful focused registered-lane media build of 2026-10-07
  (`build/root-media-verification-20261007/cine_rate_test`, observed hash
  recorded live at every index run; that run kept no hash manifest). Still
  **pending**: the focused cine-rate regression has no
  lane in the wave-29 freeze (its 121 rows contain no cine-rate target)
  and stays pending even though the lane is now registered in the live
  build rules and root ran it — integration flips only on root-accepted
  aggregate-freeze rows. No playback
  activation or decoder-bridge claim (w31-cine-bridge owns the bridge).
- **audio-async-lifecycle (still pending)** — unchanged claims (all eight
  sources byte-match live); the async lifecycle fixture likewise has no
  lane in the wave-29 freeze and stays **pending_integration** — now with
  root's successful focused registered-lane media build of 2026-10-07
  incorporated as availability-only evidence
  (`build/root-media-verification-20261007/audio_async_lifecycle_test` +
  `audio_async_skip_close.log`, the published expected-fail control
  `FAIL line 125: atomic_load(&p->active) == 0`; that run kept no hash
  manifest), which is provenance, not integration. Linux
  host SDL-dummy evidence only — no
  physical-device, product startup or open-audio integration claim;
  boot/canonical stays with w36-combat (sole owner since wave 36).

## Usage

```sh
python3 tools/fleet_acceptance_index.py                 # private JSON in build/w36-acceptance-media-evidence/
python3 tools/fleet_acceptance_index.py --check         # exit 0 iff every entry frozen (3 otherwise)
python3 tools/fleet_acceptance_index.py --stdout        # JSON on stdout, writes nothing
python3 tools/fleet_acceptance_index.py --manifest PATH # explicit replacement manifest
python3 tools/fleet_acceptance_index.py --print-manifest
```

Exit codes: `0` ok / all frozen, `2` usage or manifest validation error,
`3` `--check` found non-frozen entries.

## Limits

- Indexes only the eight selections above; new acceptances require a
  manifest edit (or `--manifest`), never detection.
- Private evidence lives under gitignored `build/` and can be garbage
  collected; `missing_private` then reports honestly instead of pretending.
  The root focused media-lane artifacts are `required: false` exactly so
  their GC never misstates the frozen acceptances.
- Root's focused registered-lane media build
  (`build/root-media-verification-20261007`) recorded no immutable hash
  manifest: it is availability-only evidence plus dated provenance, never
  a claim, never a percentage, and never an integration flip.
- Build rules (`Makefile`, `tools/check_all.sh`) are actively owned by
  w36-buildframe (sole owner since wave 36) and are expected to keep
  drifting between freezes; every aggregate entry will honestly show that
  drift until the next root-observed freeze replaces the current selection.
- This index makes no boot/canonical, registry-reload, Apple CMake
  identity, decoder-bridge or playback claims: w36-combat (sole
  boot/canonical), w26-registry-reload, w28-identity-repair and
  w31-cine-bridge retain those lanes exclusively. Lane registration for
  the two wave-31 focused fixtures is already in the live build rules,
  but `pending`/`pending_integration` is preserved until root accepts
  aggregate-freeze rows for them, and READY text never flips a status.
