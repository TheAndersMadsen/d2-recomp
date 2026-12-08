# glm2-bink-smack-register

STATUS: done for the owned opt-in registrar + probe/parity suite. Boot-lane
wiring stays a proposal. READY TO COMMIT (all paths owned per brief):

- runtime/src/bink_smack_register.c
- runtime/include/d2r/bink_smack_register.h
- tests/glm_wave2/bink_smack_register_test.c
- docs/fleet/BINK_SMACK_REGISTER.md
- docs/fleet/status/glm2-bink-smack-register.md
- docs/fleet/outbox/glm2-bink-smack-register.md

Characterization (evidence): the 15 name-keyed binkw32/smackw32 imports ARE
currently registered to working stubs — `d2r_register_audio_stubs()`
(audio_stub_adapters.c) owns them and `platform/host/game_runtime.c` step
`audio_stub` runs it; the suite binds all 15 through the real dispatcher
(`d2r_dispatch_describe` → `[shim]`) and the non-imported control name
stays `[NO SHIM]` + loud trap.

New module: `d2r_register_bink_smack_stubs()` — opt-in, NAME-keyed (no
ordinals needed), exactly the 15 imported names, honest bodies returning
the documented EAX 0 with argument validation + refusal/alien-handle
counters; zero guest-visible EAX delta vs the default stubs. Registrar
self-checks `@N == stack_bytes`; table-parity pins module == audio-stub ==
SIDECAR_ABI.md transcript == real Game.exe IAT (15/15, static in-memory
parse, skip when Game.exe absent). No git writes, no boot runs, no
Blizzard bytes in tracked files; sidecars untouched.

VERIFY (exit 0, pasted in the wave report):

```sh
RUN=$(mktemp -d build/glm2-bink-smack-register/XXXX)
for cc in gcc clang; do
  $cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
      -o $RUN/bsm_test_$cc tests/glm_wave2/bink_smack_register_test.c \
      runtime/src/bink_smack_register.c runtime/src/audio_stub_adapters.c \
      runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
      runtime/src/address_space.c -pthread -lm
  $RUN/bsm_test_$cc
done
python3 tools/repo_guard.py tree
make poc test runtime
```
