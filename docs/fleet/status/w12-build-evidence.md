# w12-build-evidence — collection complete

Updated: 2026-10-07T17:00Z

Current: collected final GCC/Clang gate evidence from build-steward's finished
background snapshots (read-only). Deliverable written:
`docs/fleet/BUILD_EVIDENCE_W12.md`; frozen artifact copies + sha256 manifest
under `build/build-evidence-wave12/` (gitignored). No builds started, no
steward files touched, no gate duplicated (confirmed no check_all/make/compiler
processes running at collection time).

## Last verified results

- Final wave-11 gate snapshot `build/build-steward-wave11/20261007T164205Z-k6dmm5mg/`
  (16:42–16:46Z): 23/23 targets PASS, exit 0, gcc 16.1.1 + clang 22.1.8 —
  poc/test/runtime(22 modules)/host/runtime-sanitize + kernel32-sync/files
  sanitize + 4 audio adapter lanes + repo-guard. Console:
  `RESULT 23 passed, 0 failed/incomplete; SNAPSHOT_EXIT=0`.
- All three earlier regressions (winshim VirtualAlloc hang, stale kernel32
  sync/files table counts, GCC O1 mixer maybe-uninitialized) verified fixed in
  the final snapshot; timeline in the evidence doc.
- Secondary (older provenance, classified incomplete for W12): test-winsock(+sanitize),
  test-xcheck, test-net, test-portability, cine — last PASS 16:19–16:38Z runs.
- Entry probe: not in final gate; classified incomplete; canonical boot is
  w12-boot's alone.
- Hash drift at ~16:54Z: live tree vs snapshot manifest = 646/673 unchanged,
  27 changed, 0 removed (concurrent wave-12 edits); gate evidence is bit-exact
  for the frozen snapshot, not the live tree.
- `python3 tools/repo_guard.py tree` (live, read-only): clean, 0 violations.

## READY TO COMMIT

Files (tracked):
- docs/fleet/BUILD_EVIDENCE_W12.md (new)

Ignored supporting artifacts (not for commit): build/build-evidence-wave12/**
(frozen evidence copies, drift json, MANIFEST.sha256, README.md);
build/w12-build-evidence/ (scratch).

Verify commands:
- `tail -2 build/build-steward-wave11/final-snapshot-console.log`
- `python3 -c "import json;d=json.load(open('build/build-evidence-wave12/final-snapshot-20261007T164205Z-k6dmm5mg/results.json'));print(sum(r['status']=='PASS' for r in d['results']),'/',len(d['results']),'PASS')"`
- `(cd build/build-evidence-wave12 && sha256sum -c MANIFEST.sha256 | grep -c OK)` → 35
- `python3 tools/repo_guard.py tree`

Known blockers: none for this collection. Root decision requested (see outbox):
whether to require current-tree reruns of the five stale-provenance targets
before committing wave-12 packages that touch their sources.
