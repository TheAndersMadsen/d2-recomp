# glm2-ordinal-bindings — wave 44

State: **DONE** (2026-10-08). Ordinal-keyed import bindings as NEW code for
the three DLLs 1.14d Game.exe imports entirely by ordinal (WS2_32.dll 24,
DSOUND.dll #1/#2, ijl11.dll #2/#3/#5 — 29 thunks). Read-only over binaries,
no boot runs, no git writes, no live-path wiring (boot lane owns
game_runtime.c; init exported for it instead).

## Delivered

- `runtime/include/d2r/ordinal_bindings.h` + `runtime/src/ordinal_bindings.c`
  — the census-exact table `{dll, ordinal, canonical name | direct handler,
  nargs, proof}`: WS2_32 identity rows resolving through the socket-stub
  table with name↔ordinal↔arity parity enforced on every resolve; DSOUND
  catalogue-verified identities with a registration helper mirroring
  `d2r_register_audio_stub_dsound_ordinals` (delegating to it — bodies keep
  a single owner); ijl11 direct PENDING failure bodies that are never
  registered. `d2r_ordinal_bindings_init()` binds dsound #1/#2 in one call
  for the boot lane; WS2_32/ijl11 deliberately untouched (see doc).
- `tests/glm_wave2/ordinal_bindings_test.c` — synthetic ordinal-only PE
  (audio_stub_test harness pattern) + fixture ordinal numbers generated
  read-only from priv/game/1.14d/Game.exe via tools/recomp/pe.py. Proves:
  exact bidirectional census coverage, handler-pointer parity with the
  name-keyed path (offline stub table + live winsock table), documented
  unknown-ordinal failure, end-to-end DSOUND bind/behavior under the
  current catalogue, loud ijl11 traps.
- `docs/fleet/ORDINAL_BINDINGS.md` — 100-line doc: table, parity evidence,
  boot-lane integration proposal, honesty notes.

## Key facts

- 1.14d ordinal surface: WS2_32 ×24 = socket stub table exactly; DSOUND
  #1=#DirectSoundCreate (stdcall/12), #2=#DirectSoundEnumerateA (stdcall/8)
  per the now-verified catalogue rows; ijl11 #2/#3/#5 unverified.
- The DSOUND gap ADAPTER_DEBT.md ranks #1/#2 closes with ONE boot-lane call
  (`d2r_ordinal_bindings_init()`); ijl11 stays loudly unbound by design.

## Verified

- gcc 16.1.1 + clang 22.1.8, `-Wall -Wextra -Werror`: test builds and runs
  `ordinal bindings: PASS` on both; also PASS under
  `-fsanitize=address,undefined` (leak-checked) on both.
- `python3 tools/repo_guard.py tree` clean; `make poc test runtime` green.
