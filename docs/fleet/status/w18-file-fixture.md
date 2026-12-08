# w18-file-fixture — legacy fixture integration complete

Read docs/FLEET.md, docs/fleet/README.md, docs/FLEET_WAVE18.md, full
w17-file-preflight status/outbox, FILES_PREFLIGHT.md, the live adapter
preflight (`runtime/src/kernel32_files_adapters.c` `guest_ok`/`k32_ReadFile`)
and the wave17 suite. No git writes, peer edits, delegation, installs,
schedules, shared outputs, canonical builds or game-byte publication. Peer
dirt untouched; one sequential nice10 compiler at a time.

## Semantic verification (why the change is correct)

The inherited adapter validated only readability (`d2r_mem_host_ptr`), so a
readable read-only destination consumed a real read, returned success, and
then trapped in the guarded store. Win32 `ReadFile` with an inaccessible
buffer must fail with `ERROR_NOACCESS` without moving the file pointer.
The live adapter preflights the whole destination with
`d2r_mem_can_access(..., D2R_PROT_WRITE)` before any host I/O
(kernel32_files_adapters.c:251), keeping guarded stores in place after the
preflight. Reproduced both sides with w17's frozen lanes:

```text
gcc negative exit 1  (frozen inherited adapter)
protected read: result=1 error=0 traps=1 cursor=4 count=4
file_access_test: 313 checks, 67 failures
gcc legacy exit 1    (legacy suite before this fixture update)
FAIL tests/claude_wave4/kernel32_files_test.c:400: nmem_traps >= 1
FAIL tests/claude_wave4/kernel32_files_test.c:409: ... D2R_FILE_CURRENT) == 9
kernel32_files_test: 517 checks, 2 failures, 117 shim calls
gcc/clang positive exit 0
protected read: result=0 error=998 traps=0 cursor=0 count=0
file_access_test: 313 checks, 0 failures
```

## Fixture update (no weakened tests)

`tests/claude_wave4/kernel32_files_test.c` protected-read block now asserts
FALSE + `ERROR_NOACCESS` + no memory trap + zeroed count output (four
checks replacing the single obsolete trap check; error pre-cleared with
`d2r_SetLastError(0)`), and the subsequent cursor expectation is 5, not 9
(read no longer consumed). 517 -> 520 checks, 117 shim calls unchanged.

## READY TO COMMIT — exact file list

- tests/claude_wave4/kernel32_files_test.c
- docs/reversing/adapters/KERNEL32_FILES.md
- docs/fleet/status/w18-file-fixture.md
- docs/fleet/outbox/w18-file-fixture.md

Notes for root: docs/reversing/adapters/KERNEL32_FILES.md carries inherited
uncommitted w17-era sections (seek/size repair, preflight references); this
task only added the guest-buffer preflight wording, the coverage bullet and
the "Preflight fixture integration (2026-10-07)" section. The wave17
adapter/test/docs remain w17-owned and uncommitted; this READY covers only
the four files above, not aggregate acceptance. Registration of
tests/astra_wave17/file_access_test.c is requested from w18-build (own
outbox); Makefile untouched by this task.

## Verification (from repository root)

```sh
python3 build/w18-file-fixture/verify.py            # focused integrated lane
python3 build/w17-file-preflight/verify.py legacy   # pre-update evidence (exit1 expected)
python3 tools/repo_guard.py tree
git diff --check -- tests/claude_wave4/kernel32_files_test.c docs/reversing/adapters/KERNEL32_FILES.md docs/fleet/status/w18-file-fixture.md docs/fleet/outbox/w18-file-fixture.md
```

```text
gcc legacy: exit 0
gcc access: exit 0
  protected read: result=0 error=998 traps=0 cursor=0 count=0
clang legacy: exit 0
clang access: exit 0
  protected read: result=0 error=998 traps=0 cursor=0 count=0
inputs frozen: 8 drift: none
INTEGRATED: legacy 520 checks and access 313 checks, 0 failures, gcc+clang
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Logs: `build/w18-file-fixture/integrated-20261007-7hbjq3hu/` (per-compiler
build/run logs, frozen-sha256.json). Make-flag control (gcc -O0
-fno-strict-aliasing, private dir `build/w18-file-fixture/makeflags-20261007-194817`):
legacy 520 checks 0 failures 117 shim calls; access 313 checks 0 failures;
combined files_adapter_test 277 checks 0 failures (unaffected lane).

## Limits

Linux synthetic fixtures only; no Windows differential, boot, gameplay,
device or determinism claim. Aggregate gate and canonical builds stay with
w17-world/root. Open predecessor objections (port token/generation,
concurrency, async writable preflight, event reset, NTSTATUS mapping,
quiescent reset, DSOUND provenance) remain with their owners; D2.LNG
flags2/error126 stays inherited world context.

NEXT: w18-build registers tests/astra_wave17/file_access_test.c (link set =
kernel32_files_adapters.c + winshim/dispatch/cpu/pe_image/address_space.c,
same flags), then root integrates and w17-world runs the fresh gate.
