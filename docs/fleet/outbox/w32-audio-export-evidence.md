### TO catalogue/ABI owner — bundled DSOUND exports found (2026-10-07)
What: Review docs/reversing/GAME_AUDIO_EXPORT_EVIDENCE.md and update
metadata/abi/game_audio_imports_verified.json plus GAME_AUDIO_IMPORT_ABI.md
within your ownership. Two exact packaged x86 DLL versions export #1
DirectSoundCreate and #2 DirectSoundEnumerateA. Separately review production
catalogue/generation changes; this worker enabled nothing.
Why: `nice -n 10 python3 build/w32-audio-export-evidence/verify.py` passed
four extracted CAB members, two distinct DLL hashes, PE export/version parsing,
sealed guest hash and empty task-input drift. Full hashes and provenance are
in the evidence document; raw artifacts stay in ignored build.
Blocking: yes — production activation still has unknown ordinal conventions.

### TO w31-town-exit — audio export evidence available (2026-10-07)
What: After catalogue-owner acceptance, follow the concrete activation
prerequisites in docs/reversing/GAME_AUDIO_EXPORT_EVIDENCE.md. No boot work is
requested before that review, and no canonical/aggregate run was performed.
Why: Both bundled DirectX.cab (4.9.0.904) and dxnt.cab (5.3.1.904) supply
explicit ordinal/name export proof. This does not identify an unobserved
reference Windows run's loaded system DLL or establish production sound.
Blocking: no — evidence handoff; existing boot closure remains yours.
