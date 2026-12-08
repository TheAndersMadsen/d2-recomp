# abyss-harvest — wave 10

State: **DONE on available corpus; READY TO COMMIT** (2026-10-07).
Requested 1.14b MPQ verification cannot be claimed: no MPQs exist there. Used the
11 existing priv/game/1.14d archives explicitly. All other task items exhausted;
no runtime/host ownership violations or shared-worktree git writes.

## Completed and verified

- Three shallow recursive reference clones pinned; no actual submodules declared.
- Unmodified current MIT C engine builds as ARM aarch64 ELF, upstream CTest 1/1.
  Private CMake install under build/abyss-harvest/venv; no sudo or desktop config changes.
- Inventory: 3 repositories, 159 source/header files, 15,103 physical lines;
  every module described/mapped, every file counted in TOML.
- Combined real-file checker: **552 attempted; 457 pass; 95 classified nonpassing**.
  Equal bytes: 1,390,233,776. 79 DC6s / 2,532 frames; 19 palettes; 14 font tables /
  3,584 glyph records; 197 WAVs / 343,096,242 scalar samples; 148 other files.
- Nonpassing: 86 upstream embedded-header failures, 6 standalone ADPCM dispatch gaps,
  1 upstream flipped DC6 mismatch, 2 non-Woo font schema exclusions. No native defect
  demonstrated. Palette packing/alpha difference explicitly normalized.
- Separate codec stages: **747 sectors / 0 failures**; 327 Huffman intermediates,
  333 ADPCM, 414 PKWARE; 2,362,204 final bytes. Confirms ADPCM utility itself works.
- **12 synthetic tests pass GCC + Clang**, including direct DCL table initialization.
  Owned C -std=c11 -Wall -Wextra -Werror; upstream warnings retained in logs.
- `make test-xcheck` integration passes (Ran 12 tests / OK, exit 0).
- `make poc test runtime` passes in isolated snapshot under own build directory.
- repo_guard clean, TOML census validated, all mismatch/port reports sent in own outbox.
- Five-project subsystem fallback table + hybrid verdict; no iOS/multiplayer run claim.
- FindFFMPEG separate BSD notice and identical GPL-era DMG-script provenance exception
  flagged to apple-shell. Earlier outbox DMG-location mistake explicitly corrected.

## READY TO COMMIT — exact file list

1. docs/research/prior-art/abyssengine.md
2. metadata/prior-art/abyssengine.toml
3. tools/xcheck/abyss_inventory.py
4. tools/xcheck/abyss_xcheck.py
5. tools/xcheck/abyss_xcheck.c
6. tools/xcheck/abyss_stages.py
7. tools/xcheck/abyss_stages.c
8. tests/xcheck/test_abyss_xcheck.py
9. tests/xcheck/test_abyss_stages.py
10. docs/fleet/outbox/abyss-harvest.md
11. docs/fleet/status/abyss-harvest.md

No reference clones, raw sectors, logs, binaries or build outputs are commit candidates.

## VERIFY commands + actual outputs

```sh
nice -n 10 make -j3 test-xcheck
# Ran 12 tests in 4.015s / OK (exit 0)
CC=clang nice -n 10 python3 -m unittest discover -s tests/xcheck -v
# Ran 12 tests in 3.344s / OK
nice -n 10 build/abyss-harvest/venv/bin/cmake --build build/abyss-harvest/upstream -j3
# [100%] Linking C executable AbyssEngine ... Built target AbyssEngine
build/abyss-harvest/venv/bin/ctest --test-dir build/abyss-harvest/upstream --output-on-failure
# 100% tests passed out of 1
file build/abyss-harvest/upstream/AbyssEngine
# ELF 64-bit LSB pie executable, ARM aarch64 ...
python3 tools/xcheck/abyss_inventory.py
# JSON: AbyssEngine 5582; AbyssEngineOld 5948; OpenDiablo2 3573 physical lines
python3 -I -c "import tomllib; d=tomllib.load(open('metadata/prior-art/abyssengine.toml','rb')); assert sum(r['source_files'] for r in d['repository']) == 159; print('TOML OK: 159 source files')"
# TOML OK: 159 source files
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
nice -n 10 make -C build/abyss-harvest/verify-snapshot -j3 poc test runtime
# PASS runtime/*; PE/import/MPQ/boot tools OK; last boot probe group: Ran 24 tests / OK
```

Real comparisons, OPTIONAL and deliberately NOT an all-green oracle gate:

```sh
nice -n 10 python3 tools/xcheck/abyss_xcheck.py --assets priv/game/1.14d --limit 40
# unique output: build/abyss-harvest/xcheck-*; 457 pass; failures: 95; EXPECT exit 1
# Retained final run: build/abyss-harvest/real-final/{members.jsonl,summary.json}
nice -n 10 python3 tools/xcheck/abyss_stages.py build/abyss-harvest/real-final/members.jsonl
# {"totals":{"huffman":327,"adpcm":333,"pkware":414,"bytes":2362204,"sectors":747},
#  "masks":{"0x8":414,"0x41":259,"0x81":68,"0x80":5,"0x40":1},"failure_count":0}
# Retained final stage output: build/abyss-harvest/stages-souhek1f/summary.json
```

Logs: build/abyss-harvest/{cmake.log,upstream-build.log,real-final.log,
stages-final-gcc.log,synthetic-all-gcc.log,synthetic-all-clang.log,
make-xcheck.log,fleet-check.log}. Initial stage development log stages-yz0lonrs
was a harness initialization error, superseded by final all-matching stage run;
not a decoder finding. Detailed reproduction and private snapshot method in report.

NEXT: preserve existing native decoders; owners adopt bounded MIT media/font/
Apple ideas with exact attribution, and prioritize two-process recomp TCP/IP
host/join. Re-run corpus with 1.14b MPQs if those become available.
