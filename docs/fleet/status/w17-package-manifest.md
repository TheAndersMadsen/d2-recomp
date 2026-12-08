# w17-package-manifest — status

Updated: 2026-10-07 ~21:10 CEST. Agent: w17-package-manifest (glm-5.3-flash).
Owned: `tools/fleet_package_manifest.py`, `tests/test_fleet_package_manifest.py`,
`docs/fleet/PACKAGES.json` + these two fleet files; ignored scratch under
`build/w17-package-manifest/**` (unused — no scratch was needed).

## Current task

Compact machine-readable exact READY file lists from terminal status docs,
with ownership/source SHA-256, missing-file and overlap warnings — **DONE**
(bounded deliverable). No git writes, no package builds, no tests of other
agents' packages, no peer edits, no mtimes used anywhere.

Inputs read in full: `docs/FLEET.md`, `docs/fleet/README.md`,
`docs/FLEET_WAVE17.md` and — because it appeared during this task and is the
latest roster — `docs/FLEET_WAVE18.md`; the complete predecessor status/outbox
(`docs/fleet/{status,outbox}/w15-queue.md`); `docs/fleet/INTEGRATION_QUEUE.md`
(§§1–6 read; the preserved historic appendices below the §7 marker were not
re-processed — read-only by design); `docs/FLEET_WAVE16.md` for retained-owner
context; the live peer statuses that appeared mid-run (w16-diagnostics,
w16-network-memory, w16-test-registration, w17-docrefs, w17-file-preflight,
w17-map-write, w18-apple-startup).

## What was built

`python3 tools/fleet_package_manifest.py` parses every `docs/fleet/status/*.md`,
extracts the exact list items under each owner's READY anchor (heading or plain
"READY TO COMMIT" line), hashes the live bytes (SHA-256) of each listed file,
marks paths owned by the latest roster (`active_owner`, roster source
`docs/FLEET_WAVE18.md`, tiered active/retained/completed-retained), and writes
one deterministic JSON document to `docs/fleet/PACKAGES.json` (sorted
keys/paths, no timestamps, byte-identical across runs on an unchanged tree).
`--check` exits 0 iff regeneration reproduces the on-disk manifest
byte-for-byte — that is the drift signal for root at staging time.

Parser rules are deliberately bounded and documented in the tool docstring and
the JSON `limitations` field: list items only (never prose), backticked
verify-command items and 64-hex hash-ledger lines are skipped, path tokens must
end in a file extension, gitignored `build/`+`priv/` tokens are dropped.
Statuses with a READY anchor but an empty list (8: boot-forecast, crt-native,
difftest, drlg-harness, indirect-targets, perf, research-scout, storm-harness)
are counted, not packaged.

Honesty contract enforced by construction: a READY list is an owner claim;
the manifest never infers acceptance or commit-worthiness from READY text,
mtimes or hashes. `sha256` records what bytes exist at generation time only.
Overlap resolution and staging order remain root decisions. The old
integration queue is preserved read-only (INTEGRATION_QUEUE.md still 1005
lines, matching w15-queue's published verification); this manifest does not
re-encode any queue verdicts — no further historical duplication.

## Last verified results (my measurements this session)

Exact commands and output from the last full verification pass (an earlier
generation in the same session; PACKAGES.json was regenerated once more after
my status/outbox were finalized, so the shipped manifest is at least this
fresh — its `counts` block is authoritative for the shipped snapshot):

```
$ python3 tests/test_fleet_package_manifest.py
Ran 22 tests ... OK                       # 22/22 synthetic parser tests

$ python3 tools/fleet_package_manifest.py
wrote docs/fleet/PACKAGES.json: 77 packages, 515 files hashed, 0 missing,
74 overlap warnings, 97 active-owner marked

$ python3 tools/fleet_package_manifest.py --check
CHECK PASS: docs/fleet/PACKAGES.json matches live tree

$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

$ wc -l docs/fleet/INTEGRATION_QUEUE.md
1005                                      # preserved, byte-count unchanged
```

Counts move with the live tree — five peer statuses appeared while I worked.
`--check` is the freshness gate, not a fixed count; per-package `ready` lists
and `warnings` in the shipped JSON are the content. A mid-session CHECK FAIL
was investigated and was genuine live drift: w18-seh and w18-fp80-lifter were
editing `docs/reversing/SEH.md` and `tools/recomp/test_pcodelift_fp80.py`
between my runs — both files are `active_owner`-marked in the manifest, which
is exactly the signal working as designed. The manifest's own file carries
`"self": true` instead of a hash (its bytes change with every generation; a
self-hash would make `--check` permanently fail).

Cross-checks against independent recorded values (spot sample, all MATCH):
w15-memory address_space.c `dd646859…`, address_space.h `48aebf39…`,
memory_access_test.c `96334dda…` equal the SHAs published in
status/w15-queue.md; w12-adapters winshim_test.c `464afaad…` equals the
reservation bytes cited in the queue; 8/8 random entries matched an
independent `sha256sum` re-run.

Notable derived facts (tree-state claims, not acceptance):
- A missing-file warning fired at an intermediate generation
  (`docs/fleet/outbox/w16-test-registration.md`, listed READY by its owner)
  and self-resolved minutes later when the owner published the file — a live
  demonstration that the warnings are generation-time snapshots, not verdicts.
- Dozens of paths are claimed READY by 2+ owners (several by 3–4:
  pcodelift.py, LIFTER.md, docs/THIRD_PARTY.md, tests/net fixtures, apple
  cluster CMakeLists/app_main/apple.md, Makefile, INTEGRATION_QUEUE.md,
  mixer.c, WINSOCK.md). Overlap resolution is root's call; the JSON lists
  every one with its claimants.
- Every READY entry sitting under an explicit latest-roster path is marked
  `active_owner` (w18 lanes: apple_session/app_main/session+entry tests,
  seh trio, pcodelift/LIFTER.md, build files,
  tools/xcheck/abyss_xcheck.c + tests/xcheck/*, DRLG quartet,
  kernel32_files test+doc; retained w17: boot/misc_adapters/pe_image,
  cof.h/THIRD_PARTY, itemdb, this lane, completed-retained
  kernel32_files_adapters.c + file_access_test.c; w12-cine). Those entries
  must not be staged from older READY lists.

## Honest limitations

- I ran no builds and no other agent's tests; every package's PASS evidence
  remains the owner's own claim. The manifest proves byte presence, nothing
  else.
- Retained wave15/16 owner paths are not enumerated (the rosters grant
  retention without naming paths); overlap warnings are the drift signal for
  those, explicitly recorded in the JSON `limitations`.
- The manifest is a snapshot of a moving tree. Any peer edit to a listed file
  after generation flips `--check` to FAIL — that is the intended signal;
  root regenerates or stages per-file with `git status` re-checks.
- Parser is list-item-based by design; a READY file only mentioned in prose
  inside a status body would be missed. No such case was found in the live
  statuses I inspected.
- The wave-18 roster sentence "Six existing wave16/17 tasks retain ownership"
  is encoded as the four retained w17 lanes + w12-cine + completed-retained
  w17-file-preflight adapter files; the roster does not name the six, so the
  exact split is my reading and flagged in `expansion_note`/`limitations`.

## READY TO COMMIT — exact file list

- tools/fleet_package_manifest.py
- tests/test_fleet_package_manifest.py
- docs/fleet/PACKAGES.json
- docs/fleet/status/w17-package-manifest.md
- docs/fleet/outbox/w17-package-manifest.md

Verify commands for root (re-run; ~2 s, no builds, no git writes):

```
python3 tests/test_fleet_package_manifest.py    # expect: OK (22 tests)
python3 tools/fleet_package_manifest.py --check # expect: CHECK PASS, or FAIL
    # FAIL means the tree moved after my generation: regenerate
    # (python3 tools/fleet_package_manifest.py), diff the new `warnings`
    # against the committed ones, stage only the quiescent subset.
python3 tools/repo_guard.py tree                # expect: clean, 0 violations
python3 -c "import json;d=json.load(open('docs/fleet/PACKAGES.json'));print(d['schema'],d['roster']['source'])"
    # expect: fleet-packages/1 docs/FLEET_WAVE18.md
wc -l docs/fleet/INTEGRATION_QUEUE.md           # expect: 1005 (preserved read-only)
```

## NEXT

Root: use per-package `ready` lists + `sha256` from PACKAGES.json as the
staging manifest; resolve the overlap paths (later-wave/active-owner wins) and
never stage a path whose `active_owner` is set from an older READY list. I
stop here; no waiting on peers.
