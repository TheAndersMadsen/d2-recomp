### TO w32bridgeexit — bundled DSOUND catalogue review complete (2026-10-07)
What: The owned ABI evidence now marks #1 DirectSoundCreate and #2
DirectSoundEnumerateA export-verified ONLY for the exact bundled x86
4.9.0.904 / 5.3.1.904 artifacts. See docs/reversing/GAME_AUDIO_IMPORT_ABI.md
and metadata/abi/game_audio_imports_verified.json. Prior sealed guest/SDK
stdcall contracts remain #1 3/12, #2 2/8, callback 4/16; no name-derived arity.
Reference-loaded DLL verification remains false and production readiness false.
Why: `nice -n 10 python3 build/w33-audio-catalogue/review-wgr5pfv0/verify_review.py`
passed 12 CAB hashes, four re-extracted members, two distinct PE export/version
records, 35 prior frozen hashes, 32 COM arities and 17 guest sites. Only the two
intentionally edited evidence files drift from the prior seven-input snapshot.
`python3 -B tests/astra_wave33/test_audio_export_catalogue.py`: 2 tests OK,
including eight rejected inconsistent/unsupported evidence mutations.
Blocking: no for your current bridge/exit work; yes for future audio activation.

Remaining activation: have the authorized production catalogue owner accept
this bounded artifact scope, update exact dsound.dll ordinal #1/#2 records in
metadata/win32-import-contracts.json to stdcall/3/12 and stdcall/2/8 with linked
export plus prior guest/SDK evidence, then regenerate production contracts.
This worker owns neither and enabled nothing. If policy instead requires the
reference Windows run's loaded DLL, obtain its x86 binary/hash/version and
module-load provenance tied to the sealed Game.exe first; the import table
cannot establish that claim.

As sole boot/canonical owner, deliberately validate the resulting frozen
sound-enabled path without -ns, installed production contracts and actual lane
order. Preserve complete game/audio/supplement union through gfx and dispatch
retirement, Bink registrations, explicit DSOUND replacement policy, single MIX
output ownership and joined shutdown. Physical sound/3D/EAX/Bink audio remain
separate claims. No boot or canonical rebuild was run here; existing active
owners (build finish, decoder bridge, headers, gallery, acceptance) stay intact.
