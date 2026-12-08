# w16-storm — done, bounded archive comparison READY

Read docs/FLEET.md, fleet/README.md, wave10/11/12/13/15/16 rosters,
complete storm-harness status, and relevant DRLG/Abyss outboxes. Wave14 roster,
w15-storm status/outbox and storm-harness outbox are absent. Wave15 failed
capacity without a deliverable per renewed brief. Earliest status was wave10,
with no READY files. Its private r01 report showed an archive-phase timeout.
Existing untracked harness/runner were preserved and recovered, not replaced.

## Result

Fixed a demonstrated harness-only memory-layout bug: the old 64 MiB scratch
mapping at 0x7e000000 occupied worker TEB pages. Worker allocation failed;
Storm synchronous reads waited forever. Scratch now starts at 0x60000000,
within the documented free arena. Runner defaults to one compiler and adds
-Werror. No peer runtime changes or canonical build/boot.

Frozen baseline: archive opens, then rc=4 / timeout=15 / phase=file. Debugger
snapshot shows only main + watchdog, main waiting from guest call 0x416672.
Corrected GCC and Clang: global and explicit-archive reads both byte-identical
to runtime mpq.c on the ONE selected existing patchstring.tbl member.
53,008 bytes, CRC32 ae637d6b, SHA256
9a7fe7625d9a63dea3786a69d0059aa67d76831d1618ff2cd842462a72412d49.

Archive SHA256 81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc;
3,915,305 bytes copied from build/drlg-harness/installer-patch_d2.mpq.
Installer origin is inherited predecessor provenance; this wave hashed/copied
that existing artifact. Image/library hashes are in STORM_HARNESS.md and the
manifest. No user archive repair, broad corpus, downloads or new extraction.

## READY TO COMMIT — exact files

- platform/host/storm_harness.c
- tools/recomp/run_storm.py
- tests/storm_harness_test.py
- docs/reversing/STORM_HARNESS.md
- docs/fleet/status/w16-storm.md
- docs/fleet/outbox/w16-storm.md

No git writes performed. Only the files above and ignored build/w16-storm/**
were written. C was drafted in the frozen private tree and passed both
compilers before promotion. The 59-file final manifest preserves the tested snapshot. The last drift
check found ONE live dependency change after verification:
`runtime/src/winsock_adapters.c` (frozen
`2f6809bdf05003f30421be5aadc2ec430667552cb92b0ca1eea56329095df83f`, live
`8c6c033a89b73d1b7854c642b512e7cc732c2c500849ada1c5bf4078010cb034`).
Frozen files are unchanged. The earlier pre-promotion check had zero drift.
Initial hashes remain in manifest.json, pre-promotion drift in
drift-before-promotion.json, final hashes in final-manifest.json, final drift
in drift-final.json. Results apply to the frozen snapshot, not the edited
live Winsock dependency. No redundant live rebuild was run.

## VERIFY — exact executed commands and output

From repository root:

```sh
storm_run="$PWD/build/w16-storm/verify-b1mbyghj"
CC=gcc PYTHONDONTWRITEBYTECODE=1 python3 "$storm_run/src/tests/storm_harness_test.py"
CC=clang PYTHONDONTWRITEBYTECODE=1 python3 "$storm_run/src/tests/storm_harness_test.py"
```

GCC: `Ran 1 test in 0.637s` / `OK`.
Clang: `Ran 1 test in 0.366s` / `OK`.
Each test builds C11 Wall/Wextra/Werror with nice10, then executes both the
real scratch mapping worker-completion check and original-mapping negative
control. No private image or library is needed for this regression. The
promoted test is byte-identical to the frozen test; root can run it directly
with the two commands documented in STORM_HARNESS.md.

Exact full harness invocations (already-used output paths must not be reused):

```sh
PYTHONDONTWRITEBYTECODE=1 python3 "$storm_run/src/tools/recomp/run_storm.py" --cc gcc --jobs 1 --image "$storm_run/Game.exe" --lib "$storm_run/libgame114b.a" --data "$storm_run/data" --archive patch_d2.mpq:5000:2 --file 'data\local\lng\eng\patchstring.tbl' --no-tables --timeout 15 --out "$storm_run/src/build/gcc-final"
PYTHONDONTWRITEBYTECODE=1 python3 "$storm_run/src/tools/recomp/run_storm.py" --cc clang --jobs 1 --image "$storm_run/Game.exe" --lib "$storm_run/libgame114b.a" --data "$storm_run/data" --archive patch_d2.mpq:5000:2 --file 'data\local\lng\eng\patchstring.tbl' --no-tables --timeout 15 --out "$storm_run/src/build/clang"
```

Both outputs include:

```text
file MATCH storm=ok        size=   53008 crc=ae637d6b native=ok data\local\lng\eng\patchstring.tbl
per-archive SFileOpenFileEx reads: 1/1 match
status: pass (rc=0)
```

Both report build warnings=[] and -std=c11/-Wall/-Wextra/-Werror. The same
prebuilt native lifted library was linked for both; it was not recompiled.
Complete logs: gcc-final.log, clang.log; complete reports/stdout/stderr in
the respective output directories. For root reruns, use fresh output names
such as review-gcc and review-clang on these frozen sources (exact example
in STORM_HARNESS.md).

Additional checks: owned-path `git diff --check` exited 0; `git check-ignore`
confirmed the frozen image, library and member dump remain ignored. No
aggregate live-tree test/guard sweep was run during peer editing.

## Limitations / next

Original default multiarchive/table-loader scope remains unverified; no
D2Common-table, gameplay, multiplayer, Apple execution or determinism claim.
The runner does not freeze sources or hash/drift them itself; use an external
snapshot as here. It can count matching absence as a comparison match, so
positive byte claims require successful reads and size evidence. Source of
the original archive was not re-extracted this wave. The inherited harness
uses process exit for worker teardown; full reusable lifecycle is outside
this bounded task. Aggregate gates and registration belong to build owner.

Next: root reviews/commits these six files; build owner registers the two
compiler regression commands if desired. No unresolved blocker for this
one-member mission.
