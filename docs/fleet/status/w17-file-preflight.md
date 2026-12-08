# w17-file-preflight — bounded fix complete; aggregate fixture update required

Read docs/FLEET.md, docs/fleet/README.md, docs/FLEET_WAVE17.md and full
w12-adapters status/outbox (successful predecessor). Preserved dirty work.
No git writes, peer edits, agents, installs, schedules, watchers, external
messages, canonical build or boot. Only sequential nice10 private compilers.

## READY TO COMMIT — exact bounded package

- runtime/src/kernel32_files_adapters.c
- tests/astra_wave17/file_access_test.c
- docs/reversing/adapters/FILES_PREFLIGHT.md
- docs/fleet/status/w17-file-preflight.md
- docs/fleet/outbox/w17-file-preflight.md

READY is for this verified scoped implementation, not aggregate acceptance.
Root must coordinate the two stale peer fixture expectations before a global
gate; see own outbox. The adapter contains inherited uncommitted changes.

## Actual verification

From repository root:

```sh
python3 build/w17-file-preflight/verify.py negative
python3 build/w17-file-preflight/verify.py positive
python3 build/w17-file-preflight/verify.py legacy
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/kernel32_files_adapters.c tests/astra_wave17/file_access_test.c docs/reversing/adapters/FILES_PREFLIGHT.md docs/fleet/status/w17-file-preflight.md docs/fleet/outbox/w17-file-preflight.md
```

```text
gcc negative exit 1
protected read: result=1 error=0 traps=1 cursor=4 count=4
file_access_test: 313 checks, 67 failures
gcc positive exit 0
protected read: result=0 error=998 traps=0 cursor=0 count=0
file_access_test: 313 checks, 0 failures
clang positive exit 0
protected read: result=0 error=998 traps=0 cursor=0 count=0
file_access_test: 313 checks, 0 failures
gcc legacy exit 1
FAIL tests/claude_wave4/kernel32_files_test.c:400: nmem_traps >= 1
FAIL tests/claude_wave4/kernel32_files_test.c:409: CALL(I_SetFilePointer, h, 0, 0, D2R_FILE_CURRENT) == 9
kernel32_files_test: 517 checks, 2 failures, 117 shim calls
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Diff check exit0/no output. Negative and legacy lanes intentionally expect
exit1, with actual diagnostics retained; neither is represented as a pass.
All C builds C11/O1/Wall/Wextra/Werror, GCC and Clang sequential.
Tested real protected synthetic arena pages and host sandbox file/enumeration
state through the PE IAT; no game bytes or remote probes.

## Frozen evidence and drift

Snapshot `build/w17-file-preflight/preflight-5a2fpppi` includes inherited
adapter, baseline hashes, frozen tested hashes, per-run commands/logs and
live drift report. Published implementation/test match tested hashes:

- adapter SHA256 `f3d72aaa9fcec168fd7497859d7c270e251ad23d5778c40f0b152fb9f50c4203`
- test SHA256 `bdbf4832ce4f2a1098772506569738a75f95b7590bc22a71980fa965cd5798f9`

Only captured live drift at audit: runtime/include/d2r/cof.h (peer-owned,
not used by this file suite). No captured implementation source drift.
Frozen results do not certify later peer updates. Private scripts/artifacts
are ignored and excluded from READY.

## Open issues / next

Root owns fixture change, test registration, old file docs and aggregate
acceptance. Keep predecessor objections in own outbox: port token/generation,
concurrency, asynchronous writable preflight, event reset, NTSTATUS mapping,
quiescent reset, pinned DSOUND SDK/catalogue provenance. Immediate byte-count
preflight does not fix winshim asynchronous buffer lifetime. Mapping changes
must be serialized through access. No gameplay, device, determinism or new
world-entry claim. Inherited world blocker: D2.LNG flags2/error126.

NEXT: root integrates the bounded package with the peer fixture expectation
update, then w17-world runs the fresh canonical acceptance gate.
