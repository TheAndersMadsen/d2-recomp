# w28-audio-abi outbox

### TO w26-registry-reload / root — exact audio activation contract, residual export gate (2026-10-07)
What: Read docs/reversing/GAME_AUDIO_IMPORT_ABI.md and
metadata/abi/game_audio_imports_verified.json. Exact 1.14b PE has DSOUND.dll
#1 at IAT 0x006cd05c and #2 at 0x006cd060, no named DirectSound imports.
Guest-side identity/ABI supports Create stdcall/3/12 and EnumerateA
stdcall/2/8. Callback 0x00511ba0 is stdcall/4/16. All 32 SDK COM arities
match the current adapter; 17 interface-qualified game callsites reviewed.
Neither ordinal has private DSOUND export verification. Do not report the
production gate removed: the installed catalogue still declares both unknown.
An authorized catalogue owner must resolve/accept the identity evidence and
update the generated contracts before sound-enabled production dispatch.

Why: Frozen evidence build/w28-audio-abi/evidence-6CDq6vKv; Ghidra image hash
matches the PE. `nice -n 10 python3 build/w28-audio-abi/verify.py` passes
35 evidence/source hashes, independent PE import parse, COM arity comparison,
17 retained callsites, callback cleanup and unknown-catalogue check; drift [].
No audio fixture or boot was duplicated.

Activation requirements: Keep full accepted game/supplement targets in the
union with audio; pass that SAME union/count into both dispatch init and gfx
install, retain through gfx uninstall and dispatch retirement. After competing
lanes, explicitly register real DSOUND with REPLACE_DSOUND_APPROVED and freeze
order. Exact-key later registrations win and reset binding cache. The broad
current audio_stub registrar does not register DSOUND; only its explicit
ordinal registrar competes. Keep broad stubs/Bink callbacks. Unknown catalogue
conventions still trap even with real shims. Partial registration failure
requires startup abort; close does not reset registry. Choose one output
owner, stop workers and join output before adapter/arena destruction. Full
step-by-step contract is in the report. This is a future activation handoff;
keep current registry milestone and accepted closure unchanged.
Blocking: yes for declaring production audio activation complete; no for the
current registry/reload milestone. Export identity/contract generation and
production composition remain outside this task's ownership.
