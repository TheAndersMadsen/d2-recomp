# w24-initial-save — completed scoped handoff

STATUS: done. READY TO COMMIT for initial/incomplete header inspection only.
No full-save acceptance or runtime/boot integration claim. 2026-10-07.

Read FLEET.md, fleet/README.md, FLEET_WAVE24.md, w12-boot/w17-world
status/outbox and strict D2S source/header/docs. No pre-existing public header
reader could inspect 335-byte saves: verify/parse enforce 765 bytes and the
internal header parser reads sections absent from those files. The new separate
module reuses the existing checksum without modifying the parser or minimum.

Implemented `d2r_d2s_initial_inspect`: envelope verification and raw
version/name/class/level/status/checksum, declared size, explicit length state,
and truncated-header flag. Exact 335 is initial/incomplete; 336..764 is a
truncated header; >=765 is BODY_UNCHECKED, never full-save acceptance. All
failure output is cleared. No allocations, file IO, input writes or quest/
inventory/stat/skill interpretation. A checksummed cut-down file cannot be
distinguished from an initial file by this API; it does not certify provenance.

Evidence: three preserved private FleetHero saves were frozen privately,
inspected with C, independently checksummed with Python, then originals rehashed
and compared unchanged. All are 335/version96/class4/level1/status0x21, with
checksums e952c478, 0952c46a, 8952c571. Exact original paths and SHA-256 values
are in docs/reversing/D2S_INITIAL.md. Only facts/hashes enter tracked docs.

## FILES / exact READY TO COMMIT

- runtime/src/d2s_initial.c
- runtime/include/d2r/d2s_initial.h
- tests/astra_wave24/d2s_initial_test.c
- docs/reversing/D2S_INITIAL.md
- docs/fleet/status/w24-initial-save.md
- docs/fleet/outbox/w24-initial-save.md

Only these six owned files are ready. Three C/header/test files were drafted
outside runtime, compiled warning-clean with both compilers and sanitizer-tested
before byte-identical promotion. Inherited dirt and peer files were preserved.
No git writes, installs, agents, schedules, user-save writes, canonical/game
builds, shared outputs or global aggregate suites were performed.

## VERIFY — real outputs

```sh
python3 build/w24-initial-save/run-zuw3jddl/verify.py
```

This command ran GCC plain, GCC ASan/UBSan, Clang plain, Clang ASan/UBSan,
sequentially at nice10, each with C11/O1/Wall/Wextra/Werror. Each printed:

```text
d2s_initial_test: 5897 checks, 0 failures
d2s_test: 199 checks, 0 failures
private[0]: length=335 version=96 name=FleetHero class=4 level=1 status=0x21 checksum=0xe952c478 initial/incomplete full_parse=1
private[1]: length=335 version=96 name=FleetHero class=4 level=1 status=0x21 checksum=0x0952c46a initial/incomplete full_parse=1
private[2]: length=335 version=96 name=FleetHero class=4 level=1 status=0x21 checksum=0x8952c571 initial/incomplete full_parse=1
```

`full_parse=1` is existing `D2R_D2S_ERR_ARG`, NOT full-parser acceptance.
The final output included:

```text
PASS frozen core inputs unchanged; three original saves unchanged
```

No compiler/sanitizer diagnostics, rc0. Full exact compiler commands and
outputs: `build/w24-initial-save/run-zuw3jddl/verification.log` and
`build/w24-initial-save/run-zuw3jddl/verify-bgbfbats/verify.log`.
`inputs.json`, `published.json`, `observations.json` pin dependencies, owned
code and private observations. Independent synthetic known-answer checksum:
0xd5e5396a. Tests also confirm envelope inspection at 765 can succeed while
strict full parsing rejects missing sections; every short length and each
single-byte corruption is covered. The existing 199 tests ran unmodified.

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The portable fresh-freeze command in D2S_INITIAL.md was also executed from the
document itself; it produced 5897 checks/0 failures under both sanitizers and
the clean repo_guard line. Output: `documented-recheck.log` beside verification.log.

Orchestrator rerun: the frozen verify.py above (unique child outputs each time),
plus the fresh-freeze synthetic command in D2S_INITIAL.md to test current files,
and repo_guard. The existing full parser source/header/test hashes remain
unchanged from inputs.json. Whole-tree `make poc test runtime` acceptance remains
with the aggregate owner; these focused passes do not claim that gate passed.

## PROPOSALS

- w21-aggregate/root: register the owned test explicitly (it is under tests/,
  outside the Makefile runtime/src/*_test.c wildcard). Link d2s_initial.c and
  d2s.c, include runtime/include. No extra libraries required. Add the new
  module to a consumer only when that consumer requests header inspection.
- D2S doc owner: qualify the historical 335-byte unsupported statement as
  "unsupported by the full parser" and link D2S_INITIAL.md. Do not lower the
  strict full-save minimum or route inspector success into load acceptance.

## NEXT / scoped limits

Have the aggregate owner review/register this focused suite. Any caller should
present an explicit initial/incomplete state and retain the strict full parser
for loading. Actual full-save reload proof requires a future complete save.
No world frame, Apple launch, multiplayer or guest resume proof is added.
Supplied last-known progress remains actual boot/menu/hero/initial-save,
15/46 reviewed targets, and active unit-creation recovery; no fresh boot ran.
