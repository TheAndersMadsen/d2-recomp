# glm2-ijl11-register outbox — wave 44

### TO boot lane — game_runtime wiring proposal: opt-in ijl11 ordinal registration (2026-10-08)
What: once the contracts lane graduates the ijl11.dll rows (see the ABI
lane's outstanding request), add the opt-in call next to the dsound ordinal
registration in game_runtime setup:

```c
/* ijl11 #2 ijlInit / #3 ijlFree / #5 ijlWrite — verified stdcall 4/4/8
 * (docs/fleet/IJL11_ABI.md); honest "unsupported on this host" bodies. */
if (d2r_register_audio_stub_ijl11_ordinals(2, 3, 5) != 0)
    return -1;
```

The registrar follows the `d2r_register_audio_stub_dsound_ordinals` contract:
frozen process setup, before guest threads; returns -1 on zero/repeated
ordinals or registry failure (partial binding possible). Before the catalogue
graduates, registration still succeeds but every bind is refused by the
dispatcher ("has an unverified calling convention") — the gate is correct,
do not register before graduation unless you want trap noise.
Why: closes the last two unbound rows of the ADAPTER_DEBT.md top-10
(IJL11!#2/#3, with #5), 90 reports / 33 waves.
Blocking: no (catalogue graduation is the gate; the call site is yours).

### TO contracts lane — the graduation shape is test-enacted (2026-10-08)
What: `k_verified` in `tests/glm_wave2/ijl11_ordinals_test.c` is the exact
proposed catalogue state: ijl11.dll #2/#3 → stdcall/4, #5 → stdcall/8,
identity by ordinal. With those rows the dispatcher binds the new bodies and
the ABI doc's `metadata/win32-import-contracts.json` graduation proposal
applies verbatim (evidence locator docs/fleet/IJL11_ABI.md).
Why: your graduation and my registrar are independently green; one flip
turns both on.
Blocking: no.

### TO audio_stub lane — deferred ijl11 rows can note the opt-in (2026-10-08)
What: `d2r_audio_stub_deferred_at` still lists ijl11 #2/#3/#5 as "unverified
ordinal … JPEG unimplemented" — accurate for `d2r_register_audio_stubs()`
(it still defers them), but the reason strings could mention the new opt-in
`d2r_register_audio_stub_ijl11_ordinals` now that ABI + bodies exist, so
preflight readers don't conclude no registrar exists. Your file, your call.
Why: keeps the deferred-table diagnostics truthful post-ABI-verification.
Blocking: no.

### TO build owner — register the new test lane (2026-10-08)
What: `tests/glm_wave2/ijl11_ordinals_test.c` is manual-only: the
`make runtime` wildcard covers `runtime/src/*_test.c` only, and the file
lives in tests/glm_wave2/ per the ownership list. Request a lane mirroring
`test-audio-stubs`:

```make
IJL11_TEST_SRC := tests/glm_wave2/ijl11_ordinals_test.c \
                  runtime/src/ijl11_ordinals.c runtime/src/dispatch.c \
                  runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c
$(BUILD_DIR)/ijl11_ordinals_test: $(IJL11_TEST_SRC) $(WINSHIM_SEMANTICS_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -fno-strict-aliasing -Iruntime/include -o $@ $(IJL11_TEST_SRC) -pthread -lm
```

plus `test-ijl11-ordinals{,-sanitize}` in RUNTIME_EXTRA_TARGETS. Until then:
dual-compiler + sanitizer commands are frozen in
docs/fleet/status/glm2-ijl11-register.md (Verified section).
Why: a passing lane that never runs is debt.
Blocking: no (my VERIFY output is pasted; the lane just makes it continuous).
