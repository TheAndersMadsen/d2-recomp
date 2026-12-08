# IJL11_ABI.md — verified ABI of the three Game.exe-imported ijl11.dll exports

Owner: `glm2-ijl11-abi` (wave 44). Unblocks the audio-stub lane's registration
gap: `d2r_register_audio_stub_ijl11_ordinals` could not bind real bodies until
the three ordinals' conventions, argument counts and return types were
verified — now done from the sidecar binary itself. Suite:
`tests/glm_wave2/ijl11_abi_test.py` re-derives every FACT below from
`priv/game/1.14d/ijl11.dll` + Game.exe via `tools/recomp/pe.py`.

## Evidence classes
- **GHIDRA-BINARY** — Ghidra 12.1.4 headless (PyGhidra, throwaway project per
  `tools/ghidra/run_headless.sh`) of the read-only `priv/game/1.14d/ijl11.dll`
  (i386 PE32, image base 0x60000000): decompile of the export functions +
  instruction-level epilogue dump; JSON/bodies under
  `build/glm2-ijl11-abi/<run>/` (gitignored). The suite re-verifies each
  epilogue RVA's raw bytes, so the table is machine-checked.
- **DOC-INFERENCE** — public Intel JPEG Library 1.1 header knowledge
  (`ijl.h`: `IJLAPI(type,name)` = `__stdcall`; `JPEG_PROPERTIES`; `IJLERR`
  signed enum, `IJL_OK` = 0). Cross-checks, never overrides, binary facts.
- **FACT** — export-directory identity (ordinal/name/RVA, no forwarders) and
  Game.exe's import thunks; matches SIDECAR_ABI.md, suite-asserted.

## Per-ordinal ABI (1.14d ijl11.dll) — the registration contract

| ord | name | RVA | convention | args (dwords) | callee-pop | return |
|---|---|---|---|---|---|---|
| 2* | ijlInit | 0x187d0 | __stdcall | 1 (guest struct ptr) | 4 | int32 (IJLERR) |
| 3* | ijlFree | 0x18ba0 | __stdcall | 1 (guest struct ptr) | 4 | int32 (IJLERR) |
| 5* | ijlWrite | 0x19870 | __stdcall | 2 (ptr, int stage) | 8 | int32 (IJLERR) |

GHIDRA-BINARY evidence per row:
- Convention: every RET instruction in the function body carries the same
  nonzero immediate — callee-cleaned stack = __stdcall (a bare `RET`/cdecl
  would mean caller cleanup; none exists). Epilogue sites, byte-verified as
  `C2 imm16 00` by the suite:
  #2 `ret 4` @ 0x1896e, 0x18ab9 · #3 `ret 4` @ 0x18c07, 0x18c38, 0x18d35 ·
  #5 `ret 8` @ 0x198d3, 0x19923, 0x19a5a, 0x19ee6, 0x19f0f, 0x19f61.
- Arg count: Ghidra decompiler signatures — `ijlInit(undefined4 *)`,
  `ijlFree(int)`, `ijlWrite(int *, int)` — agree with the pop bytes (4/4/8)
  and the bodies' stack reads: #2 zeroes a ~0x4e40-byte struct through its
  one pointer; #3 frees heap blocks recorded at struct offsets
  (0x3824/0x387c/0x4e3c); #5 stores dword 2 then switches on a struct
  field (stage dispatch).
- Return: 4-byte EAX scalar; 0 on success, small negative constants on
  failure (0xfffffff6/-0xfffffff8/-0xfffffffb observed) — DOC-INFERENCE
  names the type: IJLERR signed enum, IJL_OK = 0.
- DOC-INFERENCE cross-check: `ijl.h` 1.1 declares `IJLAPI(IJLERR, ijlInit)
  (JPEG_PROPERTIES*)`, `ijlFree(JPEG_PROPERTIES*)`, `ijlWrite
  (JPEG_PROPERTIES*, ijlJPGWriteStage)`, `IJLAPI` = `__stdcall`. Every binary
  fact (conv, arity 1/1/2, pop 4/4/8, int return) matches exactly.

## Registration-ready signatures (audio_stub_adapters.c shim bodies)

```c
static uint32_t stub_ijl_init(d2r_cpu *c, const uint32_t *a);  /* #2 ijlInit  — __stdcall, pops 4: a[0] = JPEG_PROPERTIES* guest ptr */
static uint32_t stub_ijl_free(d2r_cpu *c, const uint32_t *a);  /* #3 ijlFree  — __stdcall, pops 4: a[0] = same guest struct ptr */
static uint32_t stub_ijl_write(d2r_cpu *c, const uint32_t *a); /* #5 ijlWrite — __stdcall, pops 8: a[0] = ptr, a[1] = stage (int) */
```

Registrar shape (opt-in, mirroring `d2r_register_audio_stub_dsound_ordinals`):
`d2r_register_shim_ordinal("ijl11.dll", N, body, nargs, D2R_CONV_STDCALL)`
with nargs 1 / 1 / 2 = stack_bytes 4 / 4 / 8, e.g.:

```c
int d2r_register_audio_stub_ijl11_ordinals(uint32_t init_ord, uint32_t free_ord, uint32_t write_ord);
```

Game.exe imports #2/#3/#5 **by ordinal only** — register by ordinal, never by
name. Catalogue graduation (contracts lane, proposal): the three
`metadata/win32-import-contracts.json` rows can move `unverified → verified`
with `calling_convention: "stdcall"`, `argument_count: 1/1/2`, `stack_bytes:
4/4/8`, `return: "int32"`, evidence `{"source": "ghidra-headless",
"locator": "docs/fleet/IJL11_ABI.md"}`. Until then the UNKNOWN-row bind
refusal (SIDECAR_LOADING.md G5) gates; these facts unlock it.

## Global state and honesty notes

- All three bodies establish an SEH frame (prologue `MOV EAX, FS:[0x0]`; scope
  tables .rdata 0x25918/0x25928/0x25948, shared handler 0x1f200); no direct
  .data writes inside the three bodies — only in-image data refs are those SEH
  tables plus one .text jump table (0x19f90, ijlWrite stage dispatch). Live
  state is the caller-owned JPEG_PROPERTIES (≥ 0x4e40 bytes) + the DLL's own
  CRT heap (KERNEL32 imports) — none exists in the recomp runtime, and a stub
  touches none of it. Stubs need no SEH machinery.
- ABI-only verification: producing real JPEG bytes is libjpeg-turbo-equivalent
  territory (ARCHITECTURE.md §3), not ours. The stub lane picks the return
  policy (EAX = 0 = IJL_OK is the least-hostile default for Init/Free; a
  "successful" Write that writes nothing is a documented diagnostic lie).
- Static evidence, one image (1.14d). The 1.14b twin has the same
  ordinal→name map (suite-asserted) and even the same export RVAs, though a
  different sha256 — re-run the epilogue check on any image before citing
  pop bytes against it. No boot runs, no git writes; sidecar read-only;
  only facts enter git.

## Verification
`python3 tests/glm_wave2/ijl11_abi_test.py` — re-derives the export table,
Game.exe's ordinal-only IAT, every epilogue byte, doc/binary/registrar
consistency; report JSON under `build/glm2-ijl11-abi/`.
