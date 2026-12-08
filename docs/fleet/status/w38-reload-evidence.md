# w38-reload-evidence

Current task: packaging the terminal w36 combat-reload proof as a tracked
evidence reference plus a portable read-only integrity checker. The sealed
w36 evidence is untouched; no gameplay re-run, no seal regeneration, no
private bytes in tracked files.

## FILES (ready to commit)

- docs/fleet/COMBAT_RELOAD_EVIDENCE.md — concise evidence reference (seals,
  closure, live XP33, save proof, exit boundary, captures, scope, and the
  manifest-integrity vs parser-behaviour distinction).
- tests/astra_wave38/test_combat_reload_evidence.py — tracked portable
  read-only checker (stdlib only, unittest). Hashes the sealed evidence in
  place; writes nothing; skips with an explicit reason when the ignored
  evidence is absent (fresh checkout), `--require` turns absence into
  failure. Exists so verification does not depend on the ignored helper
  `build/w36-combat-reload/verify.py`.
- docs/fleet/status/w38-reload-evidence.md — this file.
- docs/fleet/outbox/w38-reload-evidence.md — coordination log (empty; no
  cross-owner requests needed).

## VERIFY — commands actually run

`python3 tests/astra_wave38/test_combat_reload_evidence.py`:
```
test_input_route_state_and_registry ... PASS reload route is the sealed w33 route with one idle reload-stable shot replacing the combat block (no new combat scripted)
PASS full combat output state: 8 files copied byte-exact into the fresh session; sealed w33 source state still identical
PASS registry unchanged by the session: 9 lines, replay-input byte-identical to the frozen output state
ok
test_live_xp33_observations ... PASS live XP33 at presents 762/822/843: unit7e1c2500 class4/id1 level1, tile 4873,4228, owner/stat-owner identity constant, count21, stat13 shift0/min0
PASS post-save world observation cleared (unit=00000000); no exit-result shot exists and none is claimed
ok
test_pixel_exact_captures ... PASS 7 actual captures pixel-exact (PPM/PNG hashes, chunk CRCs, filter bytes and raster equality re-verified): 00-main-menu, 01-saved-character-list, 02-loaded-world, 03-reload-stable, 04-pause, 05-save-exit, entry.frame
ok
test_recorded_parser_logs_consistent ... PASS recorded parser behavioural evidence consistent: gcc and clang logs each hold 12 full parses with byte-exact roundtrips of SaveHero class4 level1, no partial parsing
NOTE manifest integrity vs parser behaviour: this checker re-reads the sealed bytes and the recorded logs only; the 12/12 GCC/Clang parses/roundtrips were executed by the frozen parser during the accepted w36 run and are NOT re-executed here. Scope stays this one SaveHero kill/reload/resave session, not a campaign or persistence claim.
ok
test_run_record_and_exit_boundary ... PASS one bounded run rc0 ExitProcess(0) (KERNEL32!ExitProcess args=00000000), unresolved0, complete stable provenance over 55 frozen inputs; strict false solely guest-exit; no COMBAT_INVALID
ok
test_save_integrity_and_recorded_stats ... PASS SaveHero save: 985 bytes in/out, both checksum-valid, XP33 preserved (stat13=33), all 12 saved stats unchanged; input/output not byte-identical (3 differing offsets, first at [13, 48, 49]), each independently full-parses
ok
test_seal_and_manifest_integrity ... PASS reload immutable seal: 620 artifact rows rehashed in place, every sha256 matches
PASS predecessor w33 observe seal unchanged: 663 artifact rows rehashed in place
PASS frozen closure manifest: 389 rows, hashes match frozen bytes; differs from the sealed w33 manifest exactly at platform/host/boot_probe.c (private XP observer swap); 7 recovery overlays; canonical libgame114b.a 7fcfcedf
NOTE live shared canonical 7fcfcedf; sealed frozen copy is the evidence and matches
ok

Ran 7 tests in 3.543s

OK
```

`python3 -m py_compile tests/astra_wave38/test_combat_reload_evidence.py`:
```
py_compile OK
```

Portability modes (staged copy of the test in a tree without build/):
```
python3 tests/astra_wave38/test_combat_reload_evidence.py
  -> OK (skipped=1)   # "ignored w36 combat-reload evidence absent ...; manifest integrity not claimed, nothing regenerated"
python3 tests/astra_wave38/test_combat_reload_evidence.py --require
  -> FAILED (errors=1), rc=1, listing the missing evidence paths
```

`python3 tools/repo_guard.py tree`:
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Notes and limits

- Every accepted w36 number re-verified against the real artifacts: 620-row
  reload seal, 663-row predecessor seal, 389-row manifests differing exactly
  at platform/host/boot_probe.c, canonical 7fcfcedf, seven recovery
  overlays, 8-file state copy, registry 9, presents 762/822/843 XP33, 985
  -byte saves with XP33 preserved (differ at 13/48/49), 12/12 GCC/Clang
  recorded parses, ExitProcess(0)/unresolved 0, 7 pixel-exact captures.
- The checker asserts only against immutable sealed evidence; the live
  shared `build/game/libgame114b.a` is reported as a NOTE, never asserted,
  so other owners' canonical work cannot false-fail this checker.
- Manifest integrity and parser behavioural verification are stated as
  separate claims in both deliverables; the parser is not re-executed.
- No gameplay re-run, no seal regeneration, no tracked private bytes, no
  git writes, no shared build-path changes.

## STATUS

READY TO COMMIT — the four FILES above, nothing else. Blockers: none.
