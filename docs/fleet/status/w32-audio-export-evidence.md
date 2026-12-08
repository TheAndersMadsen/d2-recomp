# w32-audio-export-evidence

STATUS: DONE evidence mission. Found packaged x86 DSOUND.dll versions
4.9.0.904 and 5.3.1.904; both explicitly export #1 DirectSoundCreate and #2
DirectSoundEnumerateA. Production activation remains gated and was not changed.
No reference-run loaded DLL identity or real sound claim.

READY TO COMMIT (only these owned files):
- docs/reversing/GAME_AUDIO_EXPORT_EVIDENCE.md
- docs/fleet/status/w32-audio-export-evidence.md
- docs/fleet/outbox/w32-audio-export-evidence.md

VERIFY from repository root:

```sh
nice -n 10 python3 build/w32-audio-export-evidence/verify.py
python3 tools/repo_guard.py tree
git check-ignore build/w32-audio-export-evidence/verify.py
```

Actual output:

```text
Diablo.II.Lord.Of.Destruction.v1.14b/DirectX.cab 4.9.0.904 PASS #1 DirectSoundCreate; #2 DirectSoundEnumerateA
Diablo.II.Lord.Of.Destruction.v1.14b/dxnt.cab 5.3.1.904 PASS #1 DirectSoundCreate; #2 DirectSoundEnumerateA
Diablo.II.v1.14b/DirectX.cab 4.9.0.904 PASS #1 DirectSoundCreate; #2 DirectSoundEnumerateA
Diablo.II.v1.14b/dxnt.cab 5.3.1.904 PASS #1 DirectSoundCreate; #2 DirectSoundEnumerateA
PASS sealed Game.exe hash; existing evidence flags unchanged; production ordinals unknown
Task input drift: []
PASS 4 CAB members; 2 distinct DLL hashes; independent PE exports/version resources
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
build/w32-audio-export-evidence/verify.py
```

Private evidence: build/w32-audio-export-evidence/. CAB listings (12/12 exit
0), four extracted members, LLVM PE/resource dumps, independent stdlib PE
verifier and seven frozen inputs are retained there. Source CABs are rehashed
and extracted members compared on verification. Prior ABI live hashes also
matched at inspection. No compiler/global aggregate was run. Initial GNU
objdump inspection exited 1; LLVM 22.1.8 inspection and independent parsing
succeeded. No acceptance claim is based on the failed command.

PROPOSALS: catalogue/ABI owner correct prior no-DLL finding and review exact
artifact evidence before metadata/catalogue/generated-table updates;
w31-town-exit retains sole boot/canonical integration. Outbox provides scope
and activation prerequisites. All other owners' files remained read-only.

NEXT: catalogue-owner review of bundled DLL evidence; then deliberately verify
production sound-enabled composition with installed contracts. If policy
requires a reference Windows run match, obtain that run's loaded x86 DSOUND
binary/hash/version plus module-load provenance; imports alone cannot pin it.

No git writes, agents, schedules, installations, network downloads, runtime
edits, import enablement, canonical rebuilds or vendor execution.
