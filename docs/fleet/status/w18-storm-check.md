# w18-storm-check — done, storm repair independently re-verified READY

Read docs/FLEET.md, docs/fleet/README.md, docs/FLEET_WAVE18.md, the
terminal w16-storm status/outbox, docs/reversing/STORM_HARNESS.md, and
the retained sources (`platform/host/storm_harness.c`,
`tools/recomp/run_storm.py`, `tests/storm_harness_test.py`). The
w16-storm frozen evidence tree `build/w16-storm/verify-b1mbyghj/` and
its manifests were used read-only.

## Result

Independent re-verification of the terminal w16-storm scratch-overlap
repair PASSED on the current live tree, using its exact retained bounded
one-member archive comparison. Evidence:
`docs/fleet/STORM_INTEGRATION_VERIFICATION.md`, run
`build/w18-storm-check/verify-20261007T194555-a3898a/`
(verification-summary.json, manifest.json with all 110 frozen source
hashes, drift.json, live-vs-w16.json, per-compiler reports/logs/dumps).

- Pinned inputs matched the retained hashes exactly: Game.exe
  `0680e266…52178`, libgame114b.a `aa714de2…0e89d`,
  installer-patch_d2.mpq `81470b76…88ddc`. Canonical paths hash
  identically; binaries unchanged since w16-storm, library linked
  read-only, never recompiled.
- Asset-free scratch/worker regression (retained, both compilers,
  sequential nice-10): GCC `Ran 1 test in 0.594s / OK`; Clang
  `Ran 1 test in 0.301s / OK`. Negative control still proves the
  original `[0x7e000000,…)` mapping rejects worker creation; the
  repaired `SCRATCH_VA 0x60000000` mapping completes a real winshim
  worker lifecycle.
- One-member comparison (patch_d2.mpq:5000:2 →
  `data\local\lng\eng\patchstring.tbl`, no tables, timeout 15) under
  GCC and Clang: `status: pass (rc=0)`, build `warnings=[]` with
  `-std=c11 -Wall -Wextra -Werror`, `file MATCH storm=ok size=53008
  crc=ae637d6b native=ok`, per-archive `SFileOpenFileEx 1/1 match`,
  `SUMMARY files=1 match=2 mismatch=0 archives_ok=1/1`. Native member
  dump: 53,008 bytes, CRC32 `ae637d6b`, SHA-256
  `9a7fe7625d9a63dea3786a69d0059aa67d76831d1618ff2cd842462a72412d49` —
  exactly the retained record.
- Drift: harness/runner/test sources byte-identical to the w16 freeze;
  zero drift introduced during the run. Six live files differ from the
  w16-storm final manifest (pe_image.c/.h, misc_adapters.c/.h,
  kernel32_files_adapters.c, winsock_adapters.c — exact hash pairs in
  the verification doc). All six are compiled into the measured harness
  lanes, so this result is newer than w16's frozen-runtime result: the
  repair holds with current live integration state.

## READY TO COMMIT — exact files

- tests/astra_wave18/storm_verify.py
- docs/fleet/STORM_INTEGRATION_VERIFICATION.md
- docs/fleet/status/w18-storm-check.md
- docs/fleet/outbox/w18-storm-check.md

`build/w18-storm-check/**` (frozen sources, pinned binary inputs, run
outputs) is gitignored evidence and stays untracked. No git writes; no
file outside OWNED touched; all inherited dirt preserved; storm
harness, run_storm and canonical library unmodified.

## VERIFY — exact commands and real output

From repository root:

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave18/storm_verify.py
```

Real output of the recorded run (fresh unique `verify-<id>` dir each
invocation, about 4 minutes):

```text
[PASS] pinned-inputs-match-retained-hashes — image=0680e266b1fbbc8e… (3590120 B); lib=aa714de278e07336… (51315302 B); archive=81470b762c497a8f… (3915305 B)
[PASS] sources-frozen-and-hashed — 110 files
[PASS] worker-regression-gcc — rc=0 stderr_tail=['Ran 1 test in 0.594s', '', 'OK']
[PASS] worker-regression-clang — rc=0 stderr_tail=['Ran 1 test in 0.301s', '', 'OK']
[PASS] archive-member-comparison-gcc — status=pass member size=53008 crc=ae637d6b sha256=9a7fe7625d9a63de…
[PASS] archive-member-comparison-clang — status=pass member size=53008 crc=ae637d6b sha256=9a7fe7625d9a63de…
[PASS] no-live-drift-during-run — 0 files changed
[PASS] w16-storm-drift-recorded — 6 live files differ from the w16-storm final manifest, 0 missing
storm_verify: PASS — evidence in /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w18-storm-check/verify-20261007T194555-a3898a
```

Exit code 0. The script is stdlib-only and enforces the retained
comparisons by hash; it fails if any pinned input or member hash stops
matching. Sequential compiler runs only, unique per-run output dirs.

## Limitations / not claimed

One archive member only — no corpus, default multiarchive/table-loader
scope, gameplay, multiplayer, Apple execution or determinism claims; no
sanitized archive runs (prebuilt uninstrumented lifted library makes
them false-signal-prone; retained comparison is normal builds only); no
canonical build/boot; matching-absence caveat handled by requiring
storm=ok/native=ok/size/hash for the positive claim. First run
`verify-20261007T194507-44fb6c` was discarded for a checker bug in my
own script (unittest OK on stderr), disclosed in the verification doc.

## Next

Root reviews/commits the four READY files. Build owner may register
`PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave18/storm_verify.py`
as the focused storm gate. No unresolved blocker.
