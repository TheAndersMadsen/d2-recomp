# Audio / video / DirectDraw failure stubs

Status: implemented and tested with synthetic IAT calls, 2026-10-07. A separate
[native DirectSound adapter](AUDIO.md) now implements software PCM playback,
guest COM buffers and explicit silent/disabled modes. Register it separately;
the failure-stub registration below deliberately keeps its existing behavior.
Its host/ABI-catalogue integration is tracked in the audio-adapters and
w12-audio fleet outboxes. The separate adapter now offers explicit host output
open/close hooks and joins its attached renderer before COM teardown; these
failure stubs and their registration are unchanged.
These are
**failure stubs for `-w -ns` bring-up**, not audio, video or DirectDraw
emulation. Nothing here plays sound, decodes video or JPEG, creates a COM
object, allocates guest memory or calls guest code. This describes this failure
stub module only, not the separate DirectSound implementation. Bink/Smacker
import playback and JPEG decoding remain unimplemented (see
[BOOT.md](../BOOT.md) section 3.2 / 3.3 for the plan).

Owned files: `runtime/include/d2r/audio_stub_adapters.h`,
`runtime/src/audio_stub_adapters.c`, `tests/claude_wave4/audio_stub_test.c`,
this document. Contract source: `metadata/win32-import-contracts.json`
(see [IMPORT_CONTRACTS.md](../IMPORT_CONTRACTS.md)).

## Registration

`d2r_register_audio_stubs()` calls `d2r_register_shim()` 17 times (all
`D2R_CONV_STDCALL`, `nargs = stack_bytes / 4`). It must run in frozen process
setup before any guest thread, like every other adapter registration
(`dispatch.h` step 3). It returns 0, or -1 if any registration failed (the rest
are still attempted); a second call just replaces the first.

**Coverage is exactly the registered table** (`d2r_audio_stub_info_at`). Header
declarations and function bodies are not coverage. In particular the two
DSOUND bodies exist but are *not* registered by default (below).

| DLL | import (exact identity) | bytes | catalogue status | behaviour |
|---|---|---|---|---|
| ddraw.dll | `DirectDrawCreate` | 12 | verified | see below |
| ddraw.dll | `DirectDrawEnumerateA` | 8 | verified | see below |
| binkw32.dll | `_BinkClose@4`, `_BinkDDSurfaceType@4`, `_BinkDoFrame@4`, `_BinkNextFrame@4`, `_BinkOpenDirectSound@4`, `_BinkWait@4` | 4 | partial | EAX = 0 |
| binkw32.dll | `_BinkOpen@8`, `_BinkSetSoundSystem@8` | 8 | partial | EAX = 0 |
| binkw32.dll | `_BinkCopyToBuffer@28` | 28 | partial | EAX = 0 |
| smackw32.dll | `_SmackClose@4`, `_SmackDoFrame@4`, `_SmackNextFrame@4`, `_SmackWait@4` | 4 | partial | EAX = 0 |
| smackw32.dll | `_SmackOpen@12` | 12 | partial | EAX = 0 |
| smackw32.dll | `_SmackToBuffer@28` | 28 | partial | EAX = 0 |

Bink/Smacker names are registered with their `_Name@N` decoration exactly as
the PE import table spells them; the stack bytes are the `@N` value, which the
catalogue records as the stdcall cleanup. The catalogue does **not** verify
their parameter counts/kinds or return types, so nothing below may be read as a
vendor prototype.

### Deliberately unregistered (unknown ABI)

| DLL | ordinal | catalogue | why |
|---|---|---|---|
| dsound.dll | #1, #2 | unverified, convention unknown | ordinal-to-API mapping and ABI not verified from an authoritative source; the game skips D2Sound under `-ns` |
| ijl11.dll | #2, #3, #5 | unverified, convention unknown | JPEG library; no signature evidence |

The dispatcher reports each by name (`import DSOUND.dll!#1 (thunk 0x...) has no
registered shim; called from f_...`). `d2r_audio_stub_deferred_at` lists them.
WS2_32, IMM32 and the other DLLs are outside this module.

## Failure contracts

All HRESULTs are the Windows SDK values (`MAKE_HRESULT(1, fac, code)`, checked
against the pinned header snapshot under `build/codex-import-contracts/`):

| name | value |
|---|---|
| `E_INVALIDARG` | `0x80070057` |
| `CLASS_E_NOAGGREGATION` (= `DSERR_NOAGGREGATION`) | `0x80040110` |
| `DDERR_NODIRECTDRAWSUPPORT` (0x876:222) | `0x887600DE` |
| `DDERR_INVALIDDIRECTDRAWGUID` (0x876:561) | `0x88760231` |
| `DSERR_NODRIVER` (0x878:120) | `0x88780078` |

A pointer passes the range check when its whole range is mapped in the arena.
That check does not establish write permission: a mapped read-only output slot
raises an arena trap on the attempted store, remains unchanged, and the body
still returns a failure HRESULT. NULL, unmapped and reserve-only output slots
return `E_INVALIDARG` without a store. Committed no-access pages are currently
unsupported by the arena.

**`DirectDrawCreate(lpGUID, lplpDD, pUnkOuter)`** (12 bytes). Evaluated in order:

1. `lplpDD` NULL or not mapped for 4 bytes: `E_INVALIDARG`, nothing written.
2. `*lplpDD = 0` is attempted now; writable slots are cleared before later
   argument checks. Read-only slots behave as described above.
3. `pUnkOuter != 0`: `E_INVALIDARG`. This is the disabled stub's aggregation
   policy; Windows HRESULT parity has not been established.
4. `lpGUID` is `0`, `1` (`DDCREATE_HARDWAREONLY`) or `2`
   (`DDCREATE_EMULATIONONLY`) or a mapped 16-byte range; anything else
   (`3`, `0xFFFF`, an unmapped pointer): `DDERR_INVALIDDIRECTDRAWGUID`.
5. Otherwise `DDERR_NODIRECTDRAWSUPPORT`. No object is ever produced.

**`DirectDrawEnumerateA(lpCallback, lpContext)`** (8 bytes). `lpCallback == 0`:
`E_INVALIDARG`; otherwise `DDERR_NODIRECTDRAWSUPPORT`. The callback is **never**
invoked: "no DirectDraw" is a failure, not an empty successful enumeration.

**Bink / Smacker**: always `EAX = 0`, stack popped per the table, no memory
touched (junk pointers are never dereferenced). `BinkOpen` and `SmackOpen`
produce no handle. The independent review identified three calls that do not
require a Bink handle: `BinkSetSoundSystem` configures sound setup,
`BinkOpenDirectSound` supplies sound setup, and `BinkDDSurfaceType` queries a
DirectDraw surface. These can be called independently of `BinkOpen`; sound
setup can precede it. A non-zero counter therefore does not prove that guest
code ignored a failed open.

Zero from `BinkDDSurfaceType` may look like a valid surface type to the guest.
The disabled `DirectDrawCreate` cannot supply a surface through a newly created
DirectDraw object, but that does not prove this stub is unreachable from every
guest path. The catalogue verifies stack cleanup only, not vendor prototypes
or the guest's interpretation of these return values. Counters establish which
stubs were called. **Bink, Smacker and JPEG remain unimplemented.**

### Opt-in DSOUND bodies

`d2r_register_audio_stub_dsound_ordinals(create_ordinal, enumerate_ordinal)`
binds two failure bodies to DSOUND ordinals. Call it only after the catalogue
verifies those ordinals; `d2r_register_audio_stubs()` never does. With a
catalogue installed the dispatcher still refuses the binding unless the
contract is stdcall with 12 bytes (create) / 8 bytes (enumerate). The emitted
table carries convention and stack bytes, not catalogue status; verifying the
ordinal identity remains the caller's responsibility. A
swapped mapping traps with `contract is stdcall/8 bytes but the shim is
registered stdcall/3 dwords`. Registration failure can leave one of the two
ordinals bound; this opt-in operation is not transactional. Boot setup must use
only `d2r_register_audio_stubs()` while these catalogue rows remain unknown.

- `DirectSoundCreate(pcGuidDevice, ppDS, pUnkOuter)` (12 bytes): `ppDS`
  NULL/unmapped: `E_INVALIDARG`; then attempt `*ppDS = 0` with the same
  read-only-slot limitation as DirectDraw; `pUnkOuter != 0`:
  `DSERR_NOAGGREGATION`; `pcGuidDevice` nonzero and not a mapped 16-byte range:
  `E_INVALIDARG`; otherwise `DSERR_NODRIVER` (D2Sound logs and continues,
  BOOT.md 3.2).
- `DirectSoundEnumerateA(cb, ctx)` (8 bytes): `cb == 0`: `E_INVALIDARG`;
  otherwise `DSERR_NODRIVER`; callback never invoked.

## Bring-up behaviour

The boot plan expects `-ns` to skip D2Sound (stage 20) and GDI mode 1 to avoid
the DirectDraw playback path. These expectations are not proof of runtime
reachability. A non-zero counter establishes that a stub was called; it does
not establish playback or which larger guest path completed.

Individual counters are atomic, but `d2r_audio_stub_total_calls()` sums separate
loads and is not an atomic snapshot. Counts survive shim reset and dispatcher
shutdown; call `d2r_audio_stub_reset_counts()` with guest threads quiescent for
a fresh diagnostic session. Registration also requires frozen process setup.
Concurrent guest calls and product restart behavior have not been established
by the independent review; no new ThreadSanitizer acceptance is claimed.

## Verification

```sh
make test-audio-stubs
make CC=clang test-audio-stubs-sanitize
build/audio_stub_test --dump
```

The test builds a synthetic PE (22 audio/video import identities, mixed-case DLL
names) and drives each import through a lifted-shape probe via
`d2r_dispatch`, with a hand-typed catalogue mirroring the 1.14b entries. It
checks return values, output clearing, ESP balance (exact callee pop), the
absence of arena traps, call counters, that unregistered imports trap loudly
without running any stub, contract-disagreement traps, and the opt-in DSOUND
gating. It does **not** cover concurrent guest threads, a real
`build/game` link, or any actual audio/video/JPEG behaviour.

An independent frozen review also generated all 334 real catalogue rows and
checked exact equality with `build_game.emit_contracts()`. Its 314 checks passed
normally, at `-O2`, and under ASan/UBSan/LSan. They cover all 17 import frames,
contract mismatch refusal, pointer boundaries, untouched codec memory,
deferred unknown ABIs, reset/re-registration and counter lifetime. Six behavior
mutants were caught. Commands, controls and the conditional acceptance are
in ignored `build/opus-fleet-wave6-20261007/audio_adapter_review_round1/`.
Root corrected the comments and documentation without changing C tokens;
fresh integration checks bind the corrected package to committed dependencies.
These results establish failure-stub coverage, not media functionality or a
menu, full game link, gameplay, or native Apple acceptance.
