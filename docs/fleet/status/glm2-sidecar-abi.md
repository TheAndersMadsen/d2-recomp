# glm2-sidecar-abi — wave 44

State: **DONE** (2026-10-08).

## Deliverables

- `docs/fleet/SIDECAR_ABI.md` (130 lines, cap respected): full export
  manifests for binkw32.dll (68), SmackW32.dll (61), ijl11.dll (6) —
  ordinal/name/RVA per export, `*`-marked must-implement subset,
  replacement-mapping legend (FFmpeg-API-equivalent /
  libjpeg-turbo-equivalent / trap-unused) with evidence classes, counts +
  cross-version stability table.
- `tests/glm_wave2/sidecar_abi_test.py` (9 tests, stdlib + `tools/recomp/pe.py`
  as a library; helper lives inside the test file, no new tools/ files):
  manifest completeness vs the binaries, cross-version ordinal-map
  stability, must-implement set == Game.exe 1.14d IAT set, forwarder-free
  corollary, ijl11 ordinal identities, audio_stub surface parity. Unique
  run dirs under `build/glm2-sidecar-abi/run-*/` (report.json per run).
- Sidecar DLLs opened READ-ONLY everywhere; no bytes in any tracked file.

## Findings (evidence)

- **Export counts (1.14d):** binkw32 68, SmackW32 61, ijl11 6 — all 135
  exports named, zero ordinal-only, zero forwarders (suite-asserted).
- **Cross-version: 1.14b → 1.14d ordinal→name maps are EXACT** for all
  three sidecars (same counts, same ordinal→name sequence; per-export
  RVAs differ, which is irrelevant — dispatch binds name/ordinal, never
  sidecar VAs). Ordinal or decorated-name binding is portable across both
  versions.
- **Must-implement subset = 18 exports = exactly Game.exe 1.14d's IAT:**
  binkw32 ×9 by name (#16 _BinkClose@4, #18 _BinkCopyToBuffer@28,
  #19 _BinkDDSurfaceType@4, #20 _BinkDoFrame@4, #33 _BinkNextFrame@4,
  #34 _BinkOpen@8, #35 _BinkOpenDirectSound@4, #47 _BinkSetSoundSystem@8,
  #51 _BinkWait@4), smackw32 ×6 by name (#29 _SmackClose@4,
  #33 _SmackDoFrame@4, #38 _SmackNextFrame@4, #39 _SmackOpen@12,
  #52 _SmackToBuffer@28, #57 _SmackWait@4), ijl11 ×3 by ordinal
  (#2 ijlInit, #3 ijlFree, #5 ijlWrite). 1.14b Game.exe imports the same
  18 (identical name sets; same ijl ordinals, different thunk order).
- **Runtime parity:** `audio_stub_adapters.c` registers exactly the 9+6
  named imports; `ordinal_bindings.c` carries ijl11 #2/#3/#5 as PENDING
  failure stubs — no hidden sidecar dependency exists beyond the
  must-implement set.
- Doc vs binary drift is machine-caught: the suite flagged missing `*`
  markers on ijl11 #2/#3/#5 during development (regenerator starred by
  name only; ijl11 imports are ordinal-only) and passes only with the
  corrected manifest.

## Verification

`python3 tests/glm_wave2/sidecar_abi_test.py` → 9/9 OK; per-run
`build/glm2-sidecar-abi/<run>/report.json` carries export counts, sha256
fingerprints of all six images, and the must-implement ordinal sets.
