# w23-bink-lifecycle — 2026-10-07

STATUS: done for the optional explicit-backend lifecycle and narrow borrowed
source capability. READY TO COMMIT for this bounded package. Production decoder
metadata, successful real-media guest open and actual playback remain gated.

## FILES — READY TO COMMIT

- `runtime/src/audio_stub_adapters.c`
- `runtime/include/d2r/audio_stub_adapters.h`
- `runtime/src/winshim.c`
- `runtime/include/d2r/winshim.h`
- `platform/host/cine_binding.c`
- `platform/host/cine_binding.h`
- `tests/astra_wave23/bink_lifecycle_test.c`
- `docs/reversing/CINE_BINDING.md`
- `docs/fleet/status/w23-bink-lifecycle.md`
- `docs/fleet/outbox/w23-bink-lifecycle.md`

Preserve all inherited Winshim changes, especially terminal w22 async write-source
preflight. Only the new borrowed-tail function/declaration belong to this task's
Winshim delta. No w21/w22 report, ABI JSON/catalogue, canonical output, boot,
CMake, host.mk or other owner's file was edited. The world owner's existing
frozen Winshim is not replaced. Private evidence stays under ignored build/.

## Implementation

Read FLEET.md, fleet README, WAVE23, complete w21 adapter and w22 ABI status/
outbox reports, CINE_ADAPTER.md, CINE_ABI.md, cine_verified.json, and terminal
w22 async-source status/outbox. Optional callbacks preserve the default failure
stubs. The host binding accepts only 0x00800000; actual file handle/current origin
is copied under the file lock, capped at 64 MiB. Caller retains CloseHandle and
source cursor advances to EOF. All override modes and unknown/nonzero inherited
header dimension modes fail. Explicit backend must supply verified Bink metadata.

Four guest fields only: width +0, height +4, exact total frames +8, frame +12 = 1.
Guest page addresses never recycle within the binding, including after reset.
Close NULL is allowed; optional Close preserves incoming EAX without inventing
success. Close/reset/arena destruction retain source memory until decoder close,
then release it once. Partial opens are cleaned up. Pages are invalidated and
unmapped; unmap failures retain retry ownership without closing a decoder twice.
The host must uninstall callbacks before context destruction. All calls and
mapping ownership are externally serialized. No real gameplay activation.

## VERIFY — commands and actual output

```
nice -n 10 python3 build/w23-bink-lifecycle/verify.py
```

```text
RUN build/w23-bink-lifecycle/verify-ebvdo4ls
gcc-lifecycle: bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
gcc-audio: (expected) trap: import ijl11.dll!#5 (thunk 0xfff00150) has no registered shim; called from f_00401000
  (expected) trap: import DSOUND.dll!#2 (thunk 0xfff00030) contract is stdcall/8 bytes but the shim is registered stdcall/3 dwords; called from f_00401000
audio stubs: PASS
gcc-winshim: d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
gcc-async: write-only: rejected before I/O, status/event/queue unchanged, peer empty
execute-only: rejected before I/O, status/event/queue unchanged, peer empty
write-execute: rejected before I/O, status/event/queue unchanged, peer empty
protected-tail: rejected before I/O, status/event/queue unchanged, peer empty
inaccessible-tail: rejected before I/O, status/event/queue unchanged, peer empty
protected-low-event-bit: rejected before I/O, status/event/queue unchanged, peer empty
unmapped: rejected before I/O, status/event/queue unchanged, peer empty
wrapped: rejected before I/O, status/event/queue unchanged, peer empty
null: rejected before I/O, status/event/queue unchanged, peer empty
async_source_test: 522 checks, 0 failures
clang-lifecycle: bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
clang-audio: (expected) trap: import ijl11.dll!#5 (thunk 0xfff00150) has no registered shim; called from f_00401000
  (expected) trap: import DSOUND.dll!#2 (thunk 0xfff00030) contract is stdcall/8 bytes but the shim is registered stdcall/3 dwords; called from f_00401000
audio stubs: PASS
clang-winshim: d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
clang-async: write-only: rejected before I/O, status/event/queue unchanged, peer empty
execute-only: rejected before I/O, status/event/queue unchanged, peer empty
write-execute: rejected before I/O, status/event/queue unchanged, peer empty
protected-tail: rejected before I/O, status/event/queue unchanged, peer empty
inaccessible-tail: rejected before I/O, status/event/queue unchanged, peer empty
protected-low-event-bit: rejected before I/O, status/event/queue unchanged, peer empty
unmapped: rejected before I/O, status/event/queue unchanged, peer empty
wrapped: rejected before I/O, status/event/queue unchanged, peer empty
null: rejected before I/O, status/event/queue unchanged, peer empty
async_source_test: 522 checks, 0 failures
clang-san-lifecycle: bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)
clang-san-audio: (expected) trap: import ijl11.dll!#5 (thunk 0xfff00150) has no registered shim; called from f_00401000
  (expected) trap: import DSOUND.dll!#2 (thunk 0xfff00030) contract is stdcall/8 bytes but the shim is registered stdcall/3 dwords; called from f_00401000
audio stubs: PASS
clang-san-winshim: d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
clang-san-async: write-only: rejected before I/O, status/event/queue unchanged, peer empty
execute-only: rejected before I/O, status/event/queue unchanged, peer empty
write-execute: rejected before I/O, status/event/queue unchanged, peer empty
protected-tail: rejected before I/O, status/event/queue unchanged, peer empty
inaccessible-tail: rejected before I/O, status/event/queue unchanged, peer empty
protected-low-event-bit: rejected before I/O, status/event/queue unchanged, peer empty
unmapped: rejected before I/O, status/event/queue unchanged, peer empty
wrapped: rejected before I/O, status/event/queue unchanged, peer empty
null: rejected before I/O, status/event/queue unchanged, peer empty
async_source_test: 522 checks, 0 failures
Source drift: none
```


```
nice -n 10 python3 build/w23-bink-lifecycle/real_verify.py
```

```text
RUN build/w23-bink-lifecycle/real-ochpcz09
gcc: private Bink: decoded 1 frame from origin 7; unknown metadata rejected; decoder closed once; caller handle preserved: PASS
clang: private Bink: decoded 1 frame from origin 7; unknown metadata rejected; decoder closed once; caller handle preserved: PASS
clang-san: private Bink: decoded 1 frame from origin 7; unknown metadata rejected; decoder closed once; caller handle preserved: PASS
Source drift: none
```


```
nice -n 10 python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

```
git diff --check -- runtime/src/audio_stub_adapters.c runtime/include/d2r/audio_stub_adapters.h runtime/src/winshim.c runtime/include/d2r/winshim.h
```

Exit 0, no output. No git writes were performed.

All compiler invocations are sequential nice-10 C11/Wall/Wextra/Werror,
GCC/Clang and Clang ASan+UBSan with leak detection. Each unique run contains
frozen sources/headers, hashes.json, exact *.command.json, compile and test logs.
Latest private synthetic run: build/w23-bink-lifecycle/verify-ebvdo4ls/.
Latest private real run: build/w23-bink-lifecycle/real-ochpcz09/.
Runners and real probe source are ignored local evidence, not commit files.

The committed lifecycle test can also be compiled directly by the owner:

```
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g -Iruntime/include -Iplatform/host tests/astra_wave23/bink_lifecycle_test.c platform/host/cine_binding.c runtime/src/audio_stub_adapters.c runtime/src/winshim.c runtime/src/address_space.c -pthread -lm -o <private-output>/bink_lifecycle_test
<private-output>/bink_lifecycle_test
```

This last command is the portable registration recipe; exact executed absolute
commands are in the frozen command JSON, not a claim that the placeholder was run.
The lifecycle fixture captures actual shim registrations; existing audio tests
supply independent real-dispatch/stdcall regression. No fault-injected malloc or
unmap testing is claimed. Existing file integers have no generation after reuse;
stale movie object protection is separate and tested through monotonically used
pages. Multi-threaded calls and external file mutations are outside the contract.

The real probe decodes one Bink frame through d2r_cine_open_memory from origin 7,
then rejects guest open because cine_info lacks exact frames/header-mode proof.
This verifies real decode and rollback, not successful real-media guest objects.
No game bytes or decoded output were tracked. Full aggregate make poc test runtime
was not rerun: aggregate/world owner owns broad integration; focused frozen audio,
Winshim and async suites passed. No boot/world/playback, installs, delegation,
schedules, git writes or shared build output changes.

## PROPOSALS

Own outbox requests standalone fixture registration, owner-run aggregate checks,
and a separately validated decoder metadata extension. No build files are edited.
Keep current production defaults and all frame/copy/wait/sound gates closed.

## NEXT

Host/decoder owner should expose validated exact Bink total frames and inherited
header dimension mode, then implement this backend contract and prove successful
real-media guest open in an isolated harness before any broader import work.

## Concurrent dependency recheck

Final hash inspection initially found post-verification changes in unowned
runtime/src/address_space.c and runtime/include/d2r/address_space.h (new recovery
admission APIs). Owned sources were unchanged. Re-froze those new dependencies
and repeated both runners: latest runs above pass all lanes with no source drift
at completion. Earlier passing snapshots remain historical evidence only.
