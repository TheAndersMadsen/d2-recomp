# storm-harness status

Updated: 2026-10-07 (wave 10). Owner files: platform/host/storm_harness.c,
tools/recomp/run_storm.py, tests/storm_harness_test.py,
docs/reversing/STORM_HARNESS.md.

## Current task

Writing platform/host/storm_harness.c + tools/recomp/run_storm.py (draft under
build/storm-harness/ until it compiles clean on gcc and clang).

## Early facts for drlg-harness / gfx-harness (1.14b Game.exe VAs; static analysis, not yet run)

Storm file API (all `__stdcall`; arg count confirmed from each function's `ret N`):

| API | VA | args |
|---|---|---|
| SFileOpenArchive(path, prio, flags, HANDLE*) | 0x417200 | 4 |
| SFileCloseArchive(h) | 0x415210 | 1 |
| SFileOpenFileEx(hArchive or 0, name, scope, HANDLE*) | 0x414aa0 | 4 |
| SFileOpenFile(name, HANDLE*) → OpenFileEx(0, name, scope, ph) | 0x415110 | 2 |
| SFileGetFileSize(h, DWORD *high) | 0x411c30 | 2 |
| SFileReadFile(h, buf, n, DWORD *read, ovl, 0, 0) | 0x416230 | 7 |
| SFileCloseFile(h) | 0x415060 | 1 |

Fog thin wrappers D2 uses (`__fastcall`, ECX/EDX + stack): open 0x402250,
close 0x402260, read 0x402270, size 0x4022a0. D2 "read whole file into a Fog
buffer": 0x515165. D2Win LoadMpq: 0x515407 (ECX=name, EDX=0, stack: cb=0,
priority); priorities d2data/d2sfx/d2speech/d2delta/d2kfixup 1000,
patch_d2 5000, d2exp 3000 (0x4f8160).

Init chain the game runs before tables (D2 main 0x401e40 → run 0x401630):
`0x403140` (ECX="D2") paths; Fog init `0x404510` (ECX="Diablo II", EDX=0,
stack "v1.14", 1); Storm/alloc setup `0x4021e0` (ECX=direct-file flag 0,
EDX=0); async `0x405ae0` (ECX=1, EDX=0), `0x406b30`, `0x4068d0`; MPQs
`0x4f8160`.

D2Common tables: generic compiler `0x611590`; all-tables loader `0x619010`;
`.bin` vs `.txt` switch global 0x740d7c (1 = .bin, default). levels loader
`0x61c210` (`__fastcall`, ECX = mem pool) → table 0x9648c8, count 0x9648cc,
record 0x220. compcode inside `0x6119e0` (pool in EDI) → 0x963cec / count
0x963cf4, record 4.

## READY TO COMMIT

(nothing yet)
