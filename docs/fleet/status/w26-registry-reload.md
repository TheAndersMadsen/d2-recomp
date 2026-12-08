# w26-registry-reload — full-state replay complete

STATUS: DONE for bounded registry + saved-file reload, movement, resave and ExitProcess(0). No general-gameplay or strict returned-entry claim.

Explicit T3-owned successor sole boot/canonical owner to terminal w24-world-play. Read FLEET, fleet README, WAVE24/25/26, predecessor status/outbox and exact WAVE11 boot ownership. Prior runner list: tools/recomp/{run_boot,build_game,recover_boot_targets,recover_shared_tails,boot_trace,menu_path}.py and their tests. This task changes only boot_probe.c registry codec, necessary run_boot.py handling/help, focused authored test and own docs/private build. Inherited dirty work preserved. No runtime/Winshim/audio/sharedCPU/header/Bink edits, git writes, installs, nested agents, schedules, relifts or canonical rebuilds. One nice10 compiler at a time.

## Fix and compatibility

`hex(TYPE):BYTES` preserves exact type, length and bytes for defined Windows registry types0..11, including REG_MULTI_SZ, embedded NUL, nonprintable/unterminated strings, empty values and nonstandard DWORD lengths. Existing sz/expand/dword/bin seeds remain supported. Printable terminated strings and four-byte DWORDs retain old output syntax; binary retains bin. DWORD assembly is explicitly little-endian.

Unknown types, invalid/oversize data and malformed hex are rejected. Unsupported export emits an explicit `export-error` record and stderr error; runner rejects that record before overwriting state. The legacy `bin:... # non-binary type` remains rejected, because its type cannot be recovered from the record alone. No parser weakening or silently dropping lost types.

## Preserved closure and precise migration

B = `build/w26-registry-reload/run-kwkc5589`.
Canonical SHA256 remains `7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495`. All seven supplements, immutable lineage, reports/source hashes and accepted w22 runtime closure copied from sealed w24 snapshot. Frozen probe retains predecessor read-only observer; only registry block changes. Frozen runner has only error handling/help delta. No live Bink/memory/header upgrades included.

w24's original attempt5 and all213 sealed artifacts remain byte-identical. Complete original state4 retained in B/preserved-state4. A separate B/replay-input restores exactly one gateways record to type7 using successful attempt4 RegSetValueExA's recorded `00000007` type argument; bytes are unchanged. B/migration.json records source/trace hashes, exact evidence line and before/after records. This explicit, evidence-backed private migration is not automatic recovery of ambiguous old exports. All original saved files copied byte-for-byte; no user saves accessed.

## Actual full-state replay

Exact command B/fullstate1-command.txt, private sandbox/output B/frozen/build/fullstate1, persistent result B/frozen/build/state. Runner rc0, guest rc0, status guest-exit, ExitProcess args00000000, unresolved0,145709511 imports,1030 presents.44/47 input steps execute; final release/wait/shot cannot execute after guest exit.

All9 registry values seed successfully and retain exact type/bytes after the run. Guest RegQueryValueExA succeeds for gateways with type7/length121; double-NUL data preserved. SaveHero visibly listed as level1 Barbarian. Original980-byte save checksum6723dfa5 loads at(4873,4228); same player/backpointer moves to(4880,4228); Save and Exit clears player and returns to main menu; new980-byte save independently validates checksum62df9de4. Guest reads original file and writes new save under private sandbox. Gateway Europe visibly retained.

Runner strict remains false with sole reason `status guest-exit`; classification/pass semantics unchanged. No all-item/quest equivalence, full save-parser acceptance, deterministic replay, combat, multiplayer, audio or aggregate/runtime upgrade acceptance inferred.

Seven raw PPM/pixel-exact PNG screenshots and conversion hashes retained at B/fullstate1-png. Visually reviewed saved-character-list, reloaded-movement and second-save-exit; B/visual-review.json records observations. Complete/stable frozen compiler provenance with no unfrozen dependency; full private probe compiles warning-free GCC/Clang C11/O1/Wall/Wextra/Werror.

## READY TO COMMIT (root alone stages)

- platform/host/boot_probe.c — registry block only; inherited changes retained
- tools/recomp/run_boot.py — export-error rejection and typed-format help only; inherited changes retained
- tests/astra_wave26/test_registry_roundtrip.py
- docs/fleet/status/w26-registry-reload.md
- docs/fleet/outbox/w26-registry-reload.md

Private tooling: build/w26-registry-reload/{prepare,run,screenshots,verify}.py and B evidence. Do not rerun prepare/run into accepted outputs; verify.py is read-only. Final artifact seal binds private evidence/tooling.

VERIFY:
`python3 tests/astra_wave26/test_registry_roundtrip.py`
```
PASS exact type/length/bytes: 72 roundtrips; legacy forms; malformed/unsupported/oversize rejection
PASS exact type/length/bytes: 72 roundtrips; legacy forms; malformed/unsupported/oversize rejection
Ran 2 tests in 0.251s
OK
```
Expected unsupported-type diagnostics are negative controls. Authored codec tests compile production functions verbatim and record the import boundary; gameplay replay separately exercises accepted real registry implementation.

`python3 build/w26-registry-reload/verify.py`
```
PASS predecessor sealed213 artifacts unchanged, including failed attempt5
PASS canonical SHA, seven supplements, lineage and accepted runtime closure; only codec/runner delta
PASS complete/stable frozen compiler provenance, full probe GCC/Clang warning-clean
PASS all9 registry values exact type/bytes before/after; guest queried gateways type7 length121
PASS SaveHero980 checksum6723dfa5 -> full-state reload -> movement(4873,4228) to(4880,4228) -> save980 checksum62df9de4
PASS guest ExitProcess(0), rc0 unresolved0; 44/47 steps; strict remains false: status guest-exit
PASS seven pixel-exact screenshots retained; character list, movement, main menu visually reviewed
LIMIT legacy type7 restoration is explicit/evidence-backed; not automatic recovery of ambiguous exports
```

`python3 tools/repo_guard.py tree` — `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
`git diff --check -- platform/host/boot_probe.c tools/recomp/run_boot.py tests/astra_wave26/test_registry_roundtrip.py docs/fleet/status/w26-registry-reload.md docs/fleet/outbox/w26-registry-reload.md` — rc0, no output.
Aggregate make poc/test/runtime remains root/build-owner controlled; not rerun or claimed from this frozen closure.

PROPOSALS: none needed for registry milestone. Root audio-binding handoff acknowledged; optional production audio remains separate and unactivated.
NEXT: root independently replay verify_final.py and focused regression, review saved-character/world/menu images, then accept the narrow codec/runner delta. No precise gameplay blocker occurred in this bounded run.


## Final compatibility refinement and second fresh replay

Final runner guard checks only the value's type field for `export-error:`, preserving legal legacy string payloads containing literal `=export-error:`. Regression now explicitly covers this case (2 tests OK,0.221s). First replay and its69-artifact seal remain unchanged.

Final B2 = `build/w26-registry-reload/final-1zx9tpki`. A second fresh sandbox copies the first replay's complete saved state byte-for-byte, with no migration or discarded registry data. Its only source change from first replay is the narrower runner error guard; codec and accepted runtime are identical. Exact command B2/command.txt. All9 registry records remain byte-identical; actual guest query still type7/length121. Save980 checksum62df9de4 reloads, same player moves(4873,4228)->(4880,4228), saves980 checksum62df9f54, then ExitProcess(0), rc0 unresolved0. Strict still false solely status guest-exit. Seven additional pixel-exact captures retained; final movement image reviewed. Final fixture snapshot/log and evidence sealed separately.

Final read-only verification command (covers both cycles and both seals):
`python3 build/w26-registry-reload/verify_final.py`
Additional real output:
```
PASS final runner allows literal =export-error: string data; only error type field rejected
PASS second fresh full-state cycle from first replay output; all9 registry records byte-identical, guest type7 len121
PASS save980 62df9de4 -> reload/move(4873,4228)->(4880,4228) -> save980 62df9f54
PASS final runner ExitProcess(0), rc0 unresolved0; strict unchanged false; seven screenshots retained
```
Final tooling is final_replay.py/screenshots_final.py/verify_final.py; original private tools and evidence remain immutable. Root should use verify_final.py for the final handoff.
