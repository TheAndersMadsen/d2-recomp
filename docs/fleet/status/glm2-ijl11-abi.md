# glm2-ijl11-abi — wave 44

State: **DONE** (2026-10-08). ABI-only verification of the three
Game.exe-imported ijl11.dll exports (#2 ijlInit, #3 ijlFree, #5 ijlWrite),
from the sidecar binary itself — closing the registration gap that kept
`d2r_register_audio_stub_ijl11_ordinals` bodies unregistered. Read-only over
`priv/game/1.14d/ijl11.dll` (+ Game.exe IAT + 1.14b twin); no boot runs, no
git writes.

## Delivered

- `docs/fleet/IJL11_ABI.md` — per-ordinal ABI table (convention / arg count /
  callee-pop / return), the Ghidra epilogue evidence (byte-verified `ret N`
  sites), registration-ready shim signatures + registrar shape, global-state
  notes, honesty limits. 100 lines, suite-checked.
- `tests/glm_wave2/ijl11_abi_test.py` — stdlib unittest; re-derives every doc
  claim from the binaries via `tools/recomp/pe.py` (library use): export
  table, ordinal-only IAT, epilogue `C2 imm16` bytes at the cited RVAs,
  doc/registrar consistency, deferred-row parity, 1.14b name-map portability.
  Skips cleanly without priv/; report JSON in unique per-run dirs under
  `build/glm2-ijl11-abi/`.

## Key facts (all binary-verified, 1.14d ijl11.dll, base 0x60000000)

| ord | name | RVA | conv | args | callee-pop | return |
|---|---|---|---|---|---|---|
| 2 | ijlInit | 0x187d0 | __stdcall | 1 | 4 (ret 4 ×2) | int32 (IJLERR) |
| 3 | ijlFree | 0x18ba0 | __stdcall | 1 | 4 (ret 4 ×3) | int32 (IJLERR) |
| 5 | ijlWrite | 0x19870 | __stdcall | 2 | 8 (ret 8 ×6) | int32 (IJLERR) |

Method: Ghidra 12.1.4 headless (run_headless.sh throwaway project), decompile
+ instruction-level RET dump; every cited epilogue's raw bytes re-proven as
`C2 imm16 00` by the suite (no Ghidra at test time). Matches public ijl.h 1.1
(DOC-INFERENCE: IJLAPI = __stdcall, IJLERR enum). Bodies: SEH-framed, no
direct .data writes; state = caller's JPEG_PROPERTIES (≥0x4e40 bytes) + CRT
heap — nothing the failure stubs need. Registration = by ordinal, never name.

## Verified

- `python3 tests/glm_wave2/ijl11_abi_test.py` — 8/8 PASS (+ clean skip when
  priv/ absent); report under `build/glm2-ijl11-abi/run-*/report.json`.
- Ghidra headless runs: `run_headless.sh priv/game/1.14d/ijl11.dll
  build/glm2-ijl11-abi/decomp_ijl11.py …` (evidence JSON + decompiled bodies
  under `build/glm2-ijl11-abi/<run>/`, gitignored).
- `python3 tools/repo_guard.py tree` clean; `make poc test runtime` green.

## Honesty limits

Static evidence, one image; decode fidelity itself is the
libjpeg-turbo-equivalent lane's job. Stub return policy (EAX=0 = IJL_OK vs a
diagnostic failure) belongs to the audio-stub lane; a "successful" Write that
writes nothing is a documented lie if chosen.
