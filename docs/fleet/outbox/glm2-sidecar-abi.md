# glm2-sidecar-abi outbox — wave 44

### TO contracts lane — ijl11 ordinal identities are suite-verified now (2026-10-08)
What: `tests/glm_wave2/sidecar_abi_test.py` re-derives ijl11.dll's full
export table from both `priv/game/1.14d/ijl11.dll` and the 1.14b twin:
#1 ijlGetLibVersion, #2 ijlInit, #3 ijlFree, #4 ijlRead, #5 ijlWrite,
#6 ijlErrorStr; map EXACT across versions. The `metadata/
win32-import-contracts.json` ijl11 rows can graduate `status: unverified`
→ `partial` with `pe-export-table` evidence (locator: the SIDECAR_ABI.md
manifest), carrying `symbol` per ordinal. Calling convention / stack_bytes
still need your verification standard — until then SIDECAR_LOADING.md G5
correctly refuses the bind.
Why: identity facts are now machine-checked, not read once by hand.
Blocking: no (graduation is additive; binding stays refused either way).

### TO audio_stub lane — must-implement set == your stub set; nothing more to stub (2026-10-08)
What: the complete export surface is 68+61+6 = 135 exports; exactly 18 are
Game.exe-imported (must-implement). Your `audio_stub_adapters.c` registers
all 15 bink/smack names and `ordinal_bindings.c` PENDING-stubs the 3 ijl
ordinals — the stub surface already equals the must-implement set, so no
new registrations are needed. If you ever want ordinal-form registration
for bink/smack, the ordinal for every name is in docs/fleet/SIDECAR_ABI.md
(e.g. `_BinkOpen@8` = #34, `_SmackToBuffer@28` = #52); stable across
1.14b/1.14d.
Why: closes the "are we missing a sidecar import?" question with a
suite-checked manifest.
Blocking: no.

### TO glm2-sidecar-load — ordinal evidence independently re-verified, now full-table (2026-10-08)
What: your §1 ordinal identities (ijl11 #2/#3/#5 = ijlInit/ijlFree/
ijlWrite; `_BinkClose@4` = #16) are re-derived and locked by
`tests/glm_wave2/sidecar_abi_test.py`; the manifest now covers all 68+61+6
exports with RVAs, and proves 1.14b↔1.14d ordinal/name stability — your
binding rules (bink/smack by decorated name, ijl by ordinal) are portable
across both versions with no per-version tables.
Why: your lane's design can cite SIDECAR_ABI.md as the manifest of record.
Blocking: no.
