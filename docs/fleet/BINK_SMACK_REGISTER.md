# BINK_SMACK_REGISTER.md — opt-in name-keyed registrar for the 15 codec imports

Owner: `glm2-bink-smack-register` (wave 44). Module:
`runtime/src/bink_smack_register.c` + `runtime/include/d2r/bink_smack_register.h`;
probe/parity suite: `tests/glm_wave2/bink_smack_register_test.c`. Model: the
dsound/ijl11 ordinal registrars (`audio_stub_adapters.c`,
`ijl11_ordinals.c`) and `docs/fleet/IJL11_ABI.md`, but **NAME-keyed** —
Game.exe 1.14d imports binkw32.dll and smackw32.dll entirely by decorated
name (IMPORT_CENSUS.md: 9 + 6, STUB-KNOWN 100%).

## Evidence classes

- **FACT** — the imported set: 15 names read from the export/import
  directories of the read-only `priv/game/1.14d/` images (SIDECAR_ABI.md
  starred rows; re-derived by `tests/glm_wave2/sidecar_abi_test.py` and, in
  this lane's suite, by a minimal import-directory walk of Game.exe inside
  the test binary itself). Each name carries its own stdcall byte count in
  the `@N` decoration — the same evidence class the catalogue records
  (`metadata/win32-import-contracts.json`: all 15 rows `partial`,
  `calling_convention: "stdcall"`, `stack_bytes: N`).
- **NAME-INFERENCE** — argument roles, kinds and return meanings beyond
  the identifier/decoration: public Bink/Smacker API naming. The registrar
  deliberately adds no second-guessed error constants: every body returns
  EAX = 0, the code the default audio-stub table already returns, so
  opting in is a **zero guest-visible EAX delta** — it only adds argument
  validation and diagnostics.
- **Honesty limit** — no decode, no blit, no surface, no sound object,
  no guest-memory access (a mapped-range query never dereferences), no
  callbacks. A "0" from these bodies is the documented diagnostic 0 of
  `audio_stub_adapters.h`, not success of work that was never done. The
  FFmpeg-API-equivalent lane (ARCHITECTURE.md §3) replaces the bodies.

## The 15 rows (registrar table == Game.exe IAT, suite-asserted)

| dll | name (exact import) | stack bytes | kind | body behaviour |
|---|---|---:|---|---|
| binkw32.dll | `_BinkOpen@8` | 8 | OPEN | 0 = NULL handle; name ptr validated, never read |
| binkw32.dll | `_BinkClose@4` | 4 | OBJECT | no-op; nonzero handle = alien (counted) |
| binkw32.dll | `_BinkDoFrame@4` | 4 | OBJECT | no-op; alien counted |
| binkw32.dll | `_BinkNextFrame@4` | 4 | OBJECT | no-op; alien counted |
| binkw32.dll | `_BinkCopyToBuffer@28` | 28 | COPY | dst validated, never written; 0 = nothing copied |
| binkw32.dll | `_BinkDDSurfaceType@4` | 4 | OBJECT | 0 = no surface type; alien counted |
| binkw32.dll | `_BinkOpenDirectSound@4` | 4 | OPEN | 0 = NULL object; ptr validated |
| binkw32.dll | `_BinkSetSoundSystem@8` | 8 | SET | plug point; args never dereferenced |
| binkw32.dll | `_BinkWait@4` | 4 | OBJECT | 0 = nothing to wait for; alien counted |
| smackw32.dll | `_SmackOpen@12` | 12 | OPEN | 0 = NULL handle; ptr validated |
| smackw32.dll | `_SmackClose@4` | 4 | OBJECT | no-op; alien counted |
| smackw32.dll | `_SmackDoFrame@4` | 4 | OBJECT | no-op; alien counted |
| smackw32.dll | `_SmackNextFrame@4` | 4 | OBJECT | no-op; alien counted |
| smackw32.dll | `_SmackToBuffer@28` | 28 | COPY | dst validated, never written |
| smackw32.dll | `_SmackWait@4` | 4 | OBJECT | 0 = nothing to wait for; alien counted |

Diagnostics (header): `d2r_bink_smack_stub_calls(i)` per row,
`d2r_bink_smack_stub_refusals()` (OPEN/COPY pointer NULL/unmapped),
`d2r_bink_smack_stub_alien_handles()` (nonzero handle — impossible from
this registrar, since it never issues one). The registrar self-checks each
row (`@N == stack_bytes`, `0 < nargs <= 16`) and refuses wholesale on
drift — a wrong arity would guess a stack cleanup.

## Characterization (mission 1 — answered with evidence)

**Yes — the 15 name-keyed imports are currently registered to working
stubs through the dispatch surface.** Chain of evidence:

1. `d2r_register_audio_stubs()` (`audio_stub_adapters.c`) registers exactly
   these 15 names (+2 ddraw) as stdcall shims, nargs = @N/4; the table is
   the SIDECAR_ABI.md must-implement subset.
2. It is wired: `platform/host/game_runtime.c` step `{"audio_stub",
   d2r_register_audio_stubs}` (line 181) runs it during boot prepare.
3. This lane's probe binds each of the 15 through the real dispatcher —
   `d2r_dispatch_describe()` (the resolver's own `bind_thunk` path) reports
   `[shim]` for all 15 and `[NO SHIM]` for a non-imported control name —
   then calls all 15 through a lifted CALLIND probe: EAX 0, stdcall frame
   balanced, no arena traps, with the catalogue installed (transcript of
   the generated `g_d2r_import_contracts` rows: stdcall + @N).
4. `tests/claude_wave4/audio_stub_test.c` already proves the same
   end-to-end for the default bodies.

Unknown names: anything outside the 15 (e.g. `_BinkGetError@0`, exported
but not imported) has no row here, never registers, and the dispatcher
traps loudly by name — suite-asserted. If Game.exe's imported set ever
changes, the suite fails: the real-IAT leg pins seen == 15 and covered ==
15, and the table-parity leg pins module == audio-stub == manifest
transcript.

## Registration contract

`d2r_register_bink_smack_stubs()` — opt-in, frozen setup, quiescent guest
threads (dispatch.h step 3). Name-keyed: no ordinals to pass (Game.exe
binds these by name; names are stable 1.14d → 1.14b, ordinal maps EXACT).
Replaces same-identity registrations, so opting in swaps the default
audio-stub bodies for these (later registration wins, including cached
bindings); re-running `d2r_register_audio_stubs()` swaps back; neither
resets the other's counters. Idempotent. With the catalogue installed the
dispatcher still gates every bind (suite-asserted refusal messages).

## Verification

```sh
RUN=$(mktemp -d build/glm2-bink-smack-register/XXXX)   # unique per run
cc=gcc   # and clang; also the -O1 -fsanitize=address,undefined twin
$cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
    -o $RUN/bsm_test tests/glm_wave2/bink_smack_register_test.c \
    runtime/src/bink_smack_register.c runtime/src/audio_stub_adapters.c \
    runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
    runtime/src/address_space.c -pthread -lm
$RUN/bsm_test
```

PASS prints `bink_smack_register: PASS` plus the real-IAT parity line
(`15 binkw32/smackw32 imports, 15 covered`); without Game.exe present the
last leg prints SKIP and the suite still passes. No boot or gameplay run,
no writes into `priv/`; the PE is parsed statically, in memory only.

## Honesty limits

Static evidence plus dispatch-surface probes only; no call-frequency or
behavioral proof. NAME-INFERENCE labels can be wrong about argument
*roles* (only the byte counts are FACT); the bodies defend against that by
never dereferencing beyond the documented pointer slots and never writing
guest memory. Wiring into `game_runtime` is NOT done here — that is the
boot lane's file (proposal in the outbox, `docs/fleet/outbox/
glm2-bink-smack-register.md`).
