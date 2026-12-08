# glm2-ijl11-register — wave 44

State: **DONE** (2026-10-08). Opt-in registrar with honest bodies for the
three Game.exe-imported ijl11.dll ordinals (#2 ijlInit, #3 ijlFree,
#5 ijlWrite), built on the verified ABI (docs/fleet/IJL11_ABI.md: __stdcall,
callee-pop 4/4/8, int32 IJLERR, 0 = OK) and mirroring the
`d2r_register_audio_stub_dsound_ordinals` pattern exactly. Read-only over
the sidecar binaries; no boot runs, no git writes, no guest writes from any
body.

## Delivered

- `runtime/src/ijl11_ordinals.c` + `runtime/include/d2r/ijl11_ordinals.h` —
  the new module: `d2r_register_audio_stub_ijl11_ordinals(init, free, write)`
  binds three `d2r_shim_fn` bodies via `d2r_register_shim_ordinal
  ("ijl11.dll", N, fn, nargs, D2R_CONV_STDCALL)`, nargs 1/1/2 (registry
  failure can leave only some ordinals bound, like the dsound registrar).
  Bodies: init validates the caller's JPEG_CORE_PROPERTIES range (≥ 0x4e40
  bytes committed, the ABI doc's bound) and records an opaque host-side
  cookie (8 atomic slots; each init claims one); write refuses every call;
  free releases idempotently and always returns IJL_OK. Atomic diagnostic
  counters + reset; no guest memory is ever written.
- `tests/glm_wave2/ijl11_ordinals_test.c` — synthetic in-memory PE importing
  ijl11.dll by ordinals #2/#3/#5 only (the Game.exe import shape) + a
  hand-written lifted probe; every call resolves through the real dispatcher
  (thunk lookup → catalogue gate → stack-byte pop). Covers: opt-in default
  (loud "no registered shim" trap + unresolved-stat delta), catalogue gate
  (unverified rows refuse the bind with no body running), init/write/free
  lifecycle at contract-exact widths (balanced ESP = pops 4/8/4), idempotent
  free, refused inits (0 / unmapped / page-straddling, trap-free), honest
  exhaustion (9th init → IJL_MEMORY_ERROR), arity-exact contract mismatch
  trap, the init↔free swap the catalogue cannot see (documented), counter
  reset. Deterministic: no time/random/files.
- This status + `docs/fleet/outbox/glm2-ijl11-register.md`.

## Return policy (the honesty contract)

| body | success | failure | evidence level of the numbers |
|---|---|---|---|
| #2 ijlInit | `D2R_IJL_OK` (0) after range check + cookie claim | `D2R_IJL_UNSUPPORTED_FUNCTION` (0xFFFFFFFC = −4) for 0/uncommitted range; `D2R_IJL_MEMORY_ERROR` (0xFFFFFFF8 = −8) when the 8 slots are full | 0 = OK: FACT + DOC-INFERENCE name. −4/−8 values: DOC-INFERENCE from public ijl.h 1.1 (IJL_UNSUPPORTED_FUNCTION / IJL_MEMORY_ERROR); −8 is binary-consistent (0xfffffff8 is in the ABI suite's observed failure set, and a read-only `mov eax, imm32` scan of the doc's body windows finds −8 in #3); **−4 is observed in no body** — it is the header's documented "unsupported" code, chosen because no body-faithful alternative exists for a host without the codec |
| #5 ijlWrite | none — every call fails | `D2R_IJL_UNSUPPORTED_FUNCTION` (−4, DOC-INFERENCE as above) | a "successful" write producing no bytes is the documented diagnostic lie; refusal is the honest body until the libjpeg-turbo-equivalent lane lands |
| #3 ijlFree | `D2R_IJL_OK` always (idempotent; untracked pointers own nothing) | — | ABI doc: "EAX = 0 = IJL_OK is the least-hostile default for Init/Free" |

Brief-interpretation note: the task's "FALSE/0 on OOM per IJLERR semantics"
cannot mean returning 0 — IJLERR 0 = IJL_OK, so a 0 on OOM would read as
success (the exact diagnostic lie this lane exists to avoid). OOM returns
the nonzero `IJL_MEMORY_ERROR` instead; recorded here so the boot lane can
overrule if it ever wants different semantics.

Supplementary constant scan (mine, read-only, facts only — the ABI doc
remains the authority): `mov eax, imm32` with small negative immediates over
the doc's body windows of `priv/game/1.14d/ijl11.dll` yields #2 {−5},
#3 {−9, −8}, #5 {−10, −5, −9}; −4 never appears in that encoding (other
encodings like `or eax,-1`/`sub` are not covered, so the sets are not
exhaustive). No Blizzard bytes entered git.

## Known limits (honest)

- The stub does NOT initialize the guest JPEG_CORE_PROPERTIES (the real
  ijlInit zeroes ~0x4e40 bytes). Guests must not assume zeroed fields; the
  cookie is host-side diagnostic bookkeeping the guest never sees.
- The catalogue cannot distinguish the two 4-byte bodies: registering the
  init/free ordinals swapped binds cleanly (the dispatcher gate is
  arity-exact only). Callers must pass the verified mapping (2, 3, 5); the
  test documents the swap's mechanical consistency.
- `tests/glm_wave2/ijl11_ordinals_test.c` is NOT covered by the
  `make runtime` wildcard (that covers `runtime/src/*_test.c` only); it runs
  as manual dual-compiler lanes (below) until the build owner lands a
  Makefile target (outbox request).

## Verified

- gcc: `gcc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o
  build/glm2-ijl11-register/ijl11_ordinals_test_gcc
  tests/glm_wave2/ijl11_ordinals_test.c runtime/src/ijl11_ordinals.c
  runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c
  runtime/src/address_space.c -pthread -lm && ./…` → `ijl11 ordinals: PASS`
  (exit 0), zero warnings.
- clang: same command with `clang` → `ijl11 ordinals: PASS` (exit 0), zero
  warnings.
- Sanitizer twin: gcc `-O1 -fsanitize=address,undefined
  -fno-sanitize-recover=all`, `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`
  → `ijl11 ordinals: PASS` (exit 0).
- `make runtime` tail: `PASS runtime/winshim … make runtime exit=0`;
  `make poc` exit 0; `make test` → `Ran 24 tests … OK`.
- `python3 tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)`.
