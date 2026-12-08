# ORDINAL_BINDINGS.md — census-exact ordinal-keyed import bindings (wave 44)

Owner: `glm2-ordinal-bindings`. Code: `runtime/src/ordinal_bindings.c` +
`runtime/include/d2r/ordinal_bindings.h`; test:
`tests/glm_wave2/ordinal_bindings_test.c`; artifacts under
`build/glm2-ordinal-bindings/`. NOT wired into boot: the boot lane owns
`platform/host/game_runtime.c` — see the integration proposal below.

## Problem

1.14d Game.exe imports WS2_32.dll, DSOUND.dll and ijl11.dll ENTIRELY BY
ORDINAL — 29 thunks (IMPORT_CENSUS.md; verified read-only with
`tools/recomp/pe.py`). Name-keyed registries never see those thunks, so
identity knowledge was scattered: socket stub rows (WS2_32), the audio-stub
deferred table (dsound/ijl11), and ADAPTER_DEBT.md prose (DSOUND #1/#2 and
ijl11 #2/#3/#5 rank #1–#5 of unbound surface, 90 frozen reports each).

## The table (`d2r_ordinal_binding_at`, 29 rows)

Verified against `priv/game/1.14d/Game.exe` (pe.py; ordinals/names are
facts). DLL spellings are the import table's; lookup is DLL-case-insensitive.

| DLL | ordinals (canonical name / handler source) |
|---|---|
| WS2_32.dll (24) | 1 accept, 2 bind, 3 closesocket, 4 connect, 5 getpeername, 6 getsockname, 9 htons, 10 ioctlsocket, 11 inet_addr, 12 inet_ntoa, 13 listen, 15 ntohs, 16 recv, 18 select, 19 send, 21 setsockopt, 23 socket, 52 gethostbyname, 57 gethostname, 111 WSAGetLastError, 112 WSASetLastError, 115 WSAStartup, 116 WSACleanup, 151 __WSAFDIsSet — identity rows (name + catalogue arity); handlers resolve from `d2r_socket_stub_table`, requiring exact name↔ordinal↔arity agreement; registration stays with the socket lanes |
| DSOUND.dll (2) | 1 DirectSoundCreate (stdcall/12), 2 DirectSoundEnumerateA (stdcall/8) — catalogue-verified; bodies owned by the audio-stub lane, bound via `d2r_ordinal_bindings_register_dsound` → `d2r_register_audio_stub_dsound_ordinals` |
| ijl11.dll (3) | 2, 3, 5 — ordinals observed, ABI unverified ("no name or stack cleanup inferred", catalogue notes); direct failure bodies (EAX=0) with proof PENDING, exposed for the future ijl11 lane, NEVER registered |

## Parity-test evidence (real runs)

`tests/glm_wave2/ordinal_bindings_test.c` builds a synthetic PE importing
exactly those 29 ordinals and drives the real dispatcher. Asserts:
bidirectional fixture↔table coverage per DLL; for every WS2_32 row the
resolved handler is pointer-identical to the NAME-keyed socket-stub row's
handler and the live `d2r_winsock_table` pairs the same name with the same
ordinal; unknown ordinals (incl. WS2_32 #7/#8/#14… which exist on Windows
but are NOT imported) return NULL/-1 with zeroed output; DSOUND #1/#2 bind
end-to-end only after `d2r_ordinal_bindings_init()` and behave (E_INVALIDARG
/ NOAGGREGATION / DSERR_NODRIVER, balanced stacks, catalogue gate); ijl11
traps loudly `ijl11.dll!#N … has no registered shim`.

```
$ LINK="tests/glm_wave2/ordinal_bindings_test.c runtime/src/ordinal_bindings.c \
  runtime/src/socket_stub_adapters.c runtime/src/audio_stub_adapters.c \
  runtime/src/winsock_adapters.c runtime/src/winshim.c runtime/src/dispatch.c \
  runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c"
$ gcc -std=c11 -Wall -Wextra -Werror -Iruntime/include -o T $LINK -pthread -lm
$ clang -std=c11 -Wall -Wextra -Werror -Iruntime/include -o T $LINK -pthread -lm
$ ./T   # both binaries
ordinal bindings: PASS            # also PASS under -fsanitize=address,undefined
```

## Integration proposal (boot lane — file not owned by this lane)

In `platform/host/game_runtime.c` frozen setup, after
`d2r_register_audio_stubs()` and alongside the socket-lane registrations,
before the first guest thread:

```c
#include "d2r/ordinal_bindings.h"
if (d2r_ordinal_bindings_init() != 0) /* binds dsound.dll #1/#2 (census +  */
    return -1;                        /* catalogue-verified stdcall 12/8) */
```

Deliberately NOT done here: WS2_32 registration (both socket lanes already
bind all 24 ordinals; re-registering would silently REPLACE live winsock
bodies with offline stubs) and ijl11 registration (ABI unverified — a guest
reach must keep trapping loudly). Makefile (owner's call): add a
`test-ordinal-bindings` target with the link set above to
`RUNTIME_EXTRA_TARGETS`; the test is standalone until then.

## Honesty notes

- Ordinal↔name identity for dsound #1/#2 rests on the reviewed catalogue
  evidence (bundled-dsound exports, sealed callsites 0x005122ae/0x00512703,
  pinned SDK); WS2_32 identities rest on Wine/ReactOS/mingw agreement
  recorded per-row in `metadata/win32-import-contracts.json`.
- ijl11 #2/#3/#5 names are UNKNOWN — the doc deliberately claims nothing.
  A registered 0-returning stub with a guessed arity would corrupt the
  caller's stack silently; an unbound thunk is loud. Pending is the honest
  state until the ijl11 lane verifies the ABI.
- The parity guarantee is static + test-enforced, not runtime-verified
  against a booted game (no boot runs were made, per fleet rules).
- The exe fixture in the test is committed as ordinal NUMBERS only; no
  Blizzard bytes. `python3 tools/repo_guard.py tree` must stay clean.
