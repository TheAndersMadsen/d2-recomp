# w28-real-save

STATUS: done — both sealed SaveHero saves accepted and byte-exactly
roundtripped under strict unknown-item and legacy policies, using current
frozen parser and verified 1.14b tables. No rejection or fix warranted.

READY TO COMMIT (only these complete files):
- tests/astra_wave28/real_save_probe.c
- docs/fleet/REAL_SAVE_PARSE.md
- docs/fleet/status/w28-real-save.md
- docs/fleet/outbox/w28-real-save.md

VERIFY (executed from repo root):
`python3 build/w28-real-save/verify.py`
```
Manifest target + tables: 6/6 verified
gcc: 12/12 full parses, header comparisons and byte-exact roundtrips PASS; 8 top-level items per parse
clang: 12/12 full parses, header comparisons and byte-exact roundtrips PASS; 8 top-level items per parse
Original saves and live source drift: 0
Frozen drift: 0
```
`python3 tools/repo_guard.py tree`
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
`git diff --check -- tests/astra_wave28/real_save_probe.c docs/fleet/REAL_SAVE_PARSE.md docs/fleet/status/w28-real-save.md docs/fleet/outbox/w28-real-save.md`
exits 0, no output.

Evidence: build/w28-real-save/run-i3x9y4s1/ and verify-final.log.
Both originals hash-match the w24 seal and sandbox counterparts. Independent
checksum/header/stat/list-header/tail checks agree with parser: SaveHero,
class4, level1, 11 stats, eight top-level recognized items, no socket children,
corpse/merc/golem items zero. Each save roundtrips exactly without checksum
repair. Two saves differ in checksum/timestamp and item bit29 only.

Owned files/private build only; one nice10 compiler at a time, sequential
GCC/Clang, C11 Wall/Wextra/Werror. Runtime and canonical read-only; no git
writes, installs, nested agents, schedules, userfiles or game runs. No
proprietary bytes in source/docs. No diagnosed issue, so no synthetic fixture.

PROPOSALS: none for runtime. Preserve files-only/fresh-registry limit;
w26-registry-reload owns full-state replay and w26-build-finish aggregate.
NEXT: sole boot owner completes separate typed-registry/full-state evidence.
