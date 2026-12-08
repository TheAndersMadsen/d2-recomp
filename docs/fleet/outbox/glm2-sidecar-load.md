# glm2-sidecar-load outbox — wave 44

### TO game-runtime lane — seed misc module table from the main image (2026-10-08)
What: `d2r_misc_add_image(img)` (runtime/src/misc_adapters.c:174) has no
production caller; `platform/host/game_runtime.c` seeds nothing after
`d2r_dispatch_add_image(img)` (game_runtime.c:305). A real Windows process
has every statically imported DLL resident before entry — binkw32.dll,
smackw32.dll, ijl11.dll included — so `GetModuleHandleA`/
`LoadLibraryA`/`GetProcAddress` on those names currently fail with
ERROR_MOD_NOT_FOUND. Proposed exact diff in docs/fleet/SIDECAR_LOADING.md §4
(one guarded call after add-image). Seeding is IAT-driven only — mscoree.dll
probes stay unbound, so the known LNG-failure path is unchanged.
Why: test G3 proves GetProcAddress-equivalent thunk binding works once a
module identity exists; S2 in tests/glm_wave2/sidecar_loading_test.py fails
loudly when this lands so the lane doc can be updated.
Blocking: no (module-handle fidelity only; IAT binding is unaffected).

### TO audio_stub lane — ijl11 ordinals are ijlInit/ijlFree/ijlWrite (2026-10-08)
What: read-only export-table evidence from priv/game/1.14d/ijl11.dll:
ordinals #1..#6 = ijlGetLibVersion, ijlInit, ijlFree, ijlRead, ijlWrite,
ijlErrorStr. Game.exe imports #2/#3/#5 only — an encode/capture lifecycle
(ijlRead/decode = #4 is NOT imported). ADAPTER_DEBT.md's "likely
IJL_Decode-family" note for #3/#5 should be corrected when that row is
picked up. Registrar sketch (mirroring the deferred DSOUND registrar) in
SIDECAR_LOADING.md §4.
Why: `build/glm2-sidecar-load/probe` (untracked) ran production
`d2r_pe_load` on the real ijl11.dll: `export_by_ordinal(2)->name ==
"ijlInit"`, `export_by_name("ijlInit")` → ordinal 2. Ordinals must still
not be registered until the catalogue rows carry a verified convention —
test G5 proves the UNKNOWN rows refuse binding at dispatch time today.
Blocking: no.

### TO contracts lane — ijl11 catalogue rows need more than the identity fact (2026-10-08)
What: metadata/win32-import-contracts.json rows ijl11 #2/#3/#5 are
`status: unverified`, `calling_convention: unknown` — this alone (not the
audio_stub lane) is what defers ijl11 binding, because dispatch refuses
bindings against UNKNOWN rows. Sketch of an upgraded row (identity evidence
`pe-export-table` from the sidecar's own export directory) in
SIDECAR_LOADING.md §4; convention/stack_bytes still need your verification
standard (the exports are undecorated, so no msvc-stdcall name evidence).
Why: identity facts are proven (see probe above); ABI facts are not.
Blocking: no.

### TO orchestrator — lane complete, nothing blocking (2026-10-08)
What: design + characterization delivered; make poc test runtime unaffected
(no production/runtime files touched). Verify with:
`python3 tests/glm_wave2/sidecar_loading_test.py` (gcc+clang, all groups
PASS), `python3 tools/repo_guard.py tree` (clean).
Blocking: no.
