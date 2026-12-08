# outbox — glm2-ordinal-bindings (wave 44)

FILES:
- runtime/include/d2r/ordinal_bindings.h, runtime/src/ordinal_bindings.c —
  census-exact ordinal binding table (WS2_32 ×24 identity rows, DSOUND #1/#2
  verified identities, ijl11 #2/#3/#5 PENDING direct bodies), resolve with
  name↔ordinal↔arity parity check, dsound helper mirroring the audio-stub
  contract, `d2r_ordinal_bindings_init()` for the boot lane.
- tests/glm_wave2/ordinal_bindings_test.c — parity + coverage + end-to-end
  dispatcher test; ordinal fixture committed as numbers (pe.py, read-only).
- docs/fleet/ORDINAL_BINDINGS.md (85 lines), docs/fleet/status/glm2-ordinal-
  bindings.md, artifacts under build/glm2-ordinal-bindings/{gcc,clang}/.

VERIFY:
- gcc/clang -std=c11 -Wall -Wextra -Werror (link set = socket lanes:
  ordinal_bindings.c + socket_stub_adapters.c + audio_stub_adapters.c +
  winsock_adapters.c + winshim.c + dispatch.c + cpu.c + pe_image.c +
  address_space.c -pthread -lm):
  "ordinal bindings: PASS" ×2 (both compilers), and ×2 again under
  -fsanitize=address,undefined with detect_leaks=1.
- python3 tools/repo_guard.py tree → clean (ordinals/names only, no bytes).
- make poc test runtime → green (tail in final report).

STATUS: done. One boot-lane call (`d2r_ordinal_bindings_init()`) closes the
DSOUND #1/#2 unbound surface (ADAPTER_DEBT #1/#2); ijl11 #2/#3/#5 stays
loudly unbound until its ABI is verified (guessing a stack cleanup would
corrupt ESP silently); WS2_32 stays owned by the socket lanes (re-register
from here would downgrade live winsock bodies to offline stubs).

PROPOSALS (files I don't own):
- platform/host/game_runtime.c: in frozen setup after
  d2r_register_audio_stubs(), call d2r_ordinal_bindings_init() (0 == ok)
  before the first guest thread runs.
- Makefile: add ORDINAL target —
  ORDINAL_TEST_SRC := tests/glm_wave2/ordinal_bindings_test.c
  runtime/src/ordinal_bindings.c runtime/src/socket_stub_adapters.c
  runtime/src/audio_stub_adapters.c runtime/src/winsock_adapters.c
  $(WINSHIM_SEMANTICS_SRC) — as $(BUILD_DIR)/ordinal_bindings_test with
  -pthread -lm, plus a test-ordinal-bindings target listed in
  RUNTIME_EXTRA_TARGETS so `make runtime` runs it (today it is standalone).

NEXT: ijl11 lane verifies #2/#3/#5 against dll_export_evidence (bundled
ijl11 exports); once the catalogue rows go verified, register real/0-bodies
via this table and the parity test already enforces the shape.
