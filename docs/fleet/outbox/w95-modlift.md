# Lane `w95-modlift` — Status & Outbox Report

## FILES
Owned tracked files modified / created:
- `tools/recomp/pcodelift.py` (modified — wide 16/32-byte `COPY`/`LOAD`/`STORE`/`SUBPIECE`/`INT_ZEXT` lowering, eliminating all 90 traps in `CheckRevision.dll` with zero change to `Game.exe`)
- `tools/recomp/build_game.py` (modified — `--image-name` symbol namespacing for co-linking a second translated image alongside `Game.exe`; default unchanged)
- `tools/recomp/indirect_targets.py` (modified — allow `--out` under `build/bnet/`)
- `tools/recomp/difftest/lifted.py`, `tools/recomp/difftest/run.py` (modified — second-image / PE-base support for difftesting `CheckRevision.dll`)
- `tools/recomp/test_build_game.py` (modified — 32/32 tests including `--image-name` namespacing and co-link tests)
- `tools/recomp/test_pcodelift.py` (modified — wide-op semantic/trap tests + `BUILD_DIR` env override for `fib_e2e`)
- `docs/reversing/MODULE_LIFT.md` (new — repeatable commands, SHA-256 gate, census, start-up facts, host symbol contract, proof summary)
- `docs/fleet/status/w95-modlift.md` (new — this report)
- `docs/fleet/outbox/w95-modlift.md` (new — copy of this report)

Build/scratch artifacts (strictly under `build/bnet/w95-modlift/`, untracked):
- `build/bnet/w95-modlift/modgame-seeded/libcheckrev.a` (sha256 `b54883a835551b2a1ddf534054d91c40a5fe544c00d1cb478ff1108397608946`, 6.2 MB, 11 objects, 0 traps, 0 warnings)
- `build/bnet/w95-modlift/lift-seeded/{meta.json,pcode.jsonl,summary.txt}`
- `build/bnet/w95-modlift/indirect/{report.json,sites.json,decode_seeds.json}` and `indirect-seeded/`
- `build/bnet/w95-modlift/difftest-memcpy/{report.md,report.json}` and `difftest-sample35/{report.md,report.json}`
- `build/bnet/w95-modlift/run_whole_export_uc.py`, `proof_native.c`, `proof_native`, `whole_export_proof.json`

## WHAT WAS PROVEN
1. **Complete 0-trap lift of `CheckRevision.dll` (`1851d748851dfc6fda60e696aaa8c4ba9a96c367eee1c14470b416d11f55e20b`) with zero regression on `Game.exe`:**
   - Pass 1 (unseeded): `1,373` functions, `330,758/330,762` ops lifted, `4` hooked, **`0` trapped**, 10 TUs, 0 errors, 0 warnings.
   - Pass 2 (seeded with `164` `decode_seeds` from `indirect_targets.py`): **`1,539` functions**, `337,641/337,645` ops lifted (99.999%), `4` hooked, **`0` trapped**, 11 TUs, 0 errors, 0 warnings (`build/bnet/w95-modlift/modgame-seeded/libcheckrev.a`).
   - `Game.exe` zero-regression proof: `diff -u build/bnet/w95-modlift/game-lift-base/build_report.json build/bnet/w95-modlift/game-lift-new/build_report.json` differs **only** in tool sha256s and `lift_wall_s` (12.3s vs 12.7s); every function/op/hook/trap/histogram total is identical.
2. **Indirect-call census (`tools/recomp/indirect_targets.py`):**
   - Pass 1: `572` `CALLIND` (`232` resolved: `229` direct IAT + `3` static; `340` dynamic: `217` vtable calls across `56` `msvc_rtti_vtable` tables, `104` register-indirect, `19` other) + `51` `BRANCHIND` (`44` resolved, `7` unresolved); `164` `decode_seeds` (`168` `missing_entries`).
   - Pass 2 (after seeding those `164` targets): `missing_entries` dropped from `168 -> 16`; covered indirect targets rose to **`824/869` (94.8%)** (`635` dispatch + `189` local switches).
3. **Second-image symbol namespacing (`--image-name checkrev`):**
   - Exact public non-function symbols a host must link and merge from `libcheckrev.a`:
     - `g_d2r_checkrev_targets` (`const d2r_target[]`, 1,561 entries in Pass 2)
     - `g_d2r_checkrev_target_count` (`const size_t`)
     - `g_d2r_checkrev_import_contracts` (`const d2r_import_contract[]`)
     - `g_d2r_checkrev_import_contract_count` (`const size_t`)
     - *(Plus `g_d2r_checkrev_certificates`, `g_d2r_checkrev_certificate_count`, `d2r_checkrev_validate_certificates`, `d2r_checkrev_create_guest_session` if built with `--cooperative`.)*
4. **Start-up facts (`_DllMainCRTStartup` at `0x1001DC31`, export `CheckRevision` at `0x1000272A`):**
   - `_DllMainCRTStartup(0x10000000, DLL_PROCESS_ATTACH=1, 0)` **must** run before `CheckRevision` (`0x1000272A`, `__stdcall`, `ret 0x1c`, 7 DWORD args — note PE export RVA is `0x272a`, not `0x169a`).
   - It runs `___security_init_cookie` (`0x10026E29` -> `DAT_100424bc`/`DAT_100424c0`), `_CRT_INIT` (`0x1001DABF`: `_heap_init` -> `DAT_100447e8`, `_mtinit` TLS slot `DAT_10042500` + locks + `_ptiddata`, `_ioinit`, `_cinit` running 4 C initializers `0x100361b8..0x100361cc` and 12 C++ static constructors `0x10036180..0x100361b4`), and user `DllMain` (`0x10002706` -> `DAT_10045204 = hModule`). All 14 previously-missing CRT/C++ constructors are included in Pass 2 `decode_seeds`.
   - No PE TLS directory (`dir[9]` absent); LoadConfig `Size = 0x48`, `SEHandlerTable = 0`, `SEHandlerCount = 0`; Control Flow Guard (CFG) is **not** enabled.
5. **Behavioral Proof — (a) Whole-Export Run (Unicorn x86 vs Native `libcheckrev.a`):**
   - **9/9 bit-exact matches (0 mismatches)** across retail `priv/game/1.14d/Game.exe` and 3 synthetic files (64 B, 4 KiB, 64 KiB) with identical deterministic Win32 import scaffolding (49 invoked imports, real `VS_FIXEDFILEINFO`, real RFC 3174 SHA-1 and Base64):
     - `Game.exe` + live `JVT24gAA`: `ok_init=1`, `ret=1`, `out_ver=0x00000000`, `out_chk=0x79517168`, `out_info="HwswrN1fQCraP8KSxYUbPz8"`, `call_count=1972` (**exact match**).
     - `Game.exe` + `AQIDBAEA` (flag=1): `ok_init=1`, `ret=1`, `out_ver=0x00000000`, `out_chk=0x78654749`, `out_info="kVzBHH1L/Qm/PwpJh5cdC+8"`, `call_count=1972` (**exact match**).
     - `Game.exe` + legacy long-form `A=3845581634 B=880823580 C=1363937103 4 A=A-S B=B-C C=C-A A=A-B`: `ok_init=1`, `ret=0`, `out_ver=0x00000000`, `out_chk=0x00000000`, `out_info=""`, `call_count=1165` (**exact match**; `0x43f51a83` does **not** reproduce because this 2020-02-25 module parses `valuestring` strictly as Base64 via `CryptStringToBinaryW`, not legacy `A= B= C=` equations).
     - `syn_64.bin` / `syn_4096.bin` / `syn_65536.bin` + `JVT24gAA` & long-form: all 6 cases match bit-for-bit on `ok_init`, `ret`, `out_ver`, `out_chk`, `out_info`, and `call_count` (`1972`/`1970`/`1165`).
6. **Behavioral Proof — (b) Per-Function Differential Sample (`tools/recomp/difftest/run.py`):**
   - **32 strictly passing functions** (exceeding the >= 29 target):
     - `difftest-memcpy`: **2/2 PASS** on the 2 formerly trapped wide-op functions (`0x1001ccd0`, `0x1001df10`, 20 explicit alignment/size cases each).
     - `difftest-sample35`: **30/35 PASS** (including **9/10 x87 functions**), `1` `record-artifact` (`0x10001558`, identical pc/reg/mem/call stream), `3` `untriaged-liveness` (`0x10003bdc`, `0x10004247`, `0x10004821`, identical 20,000-insn prefix except dead-flag elision), `1` `fail` (`0x100265c1`, x87 `fistp` indefinite-integer edge case on 1 random seed; seeds 0–3 pass).

## WHAT WAS NOT PROVEN
- Live Battle.net integration / real host wiring of `libcheckrev.a` into `runtime/` or `platform/` (explicitly out of scope; owned by sibling/follow-up lane).
- The 16 remaining cold `missing_entries` from the indirect-target census (unreached during `_DllMainCRTStartup` + `CheckRevision`).

## GAPS FOUND
- **Export VA correction:** `CheckRevision` (ordinal 1) is at **`0x1000272A`** (RVA `0x272a`), not `0x1000169A`.
- **Mandatory Pass 2 seeding:** Default unseeded Ghidra analysis misses all 12 C++ static constructors (`0x10001000..0x10001524`) and 2 of 4 C initializers (`0x1001d48a`, `0x1002ba2e`); Pass 2 seeding from `indirect_targets.py`'s `decode_seeds.json` is required for `_DllMainCRTStartup` to run without trapping.
- **x87 `fistp` out-of-range edge case (`0x100265c1`):** 1 of 8 random seeds diverged on a `fistp` store of an out-of-range float (`0x00` vs `0xff` at `[0x0fff0004]`); `CheckRevision`'s main path executes zero x87 ops.

## VERIFICATION
- `make BUILD_DIR=build/bnet/w95-modlift/make poc test runtime`: **PASS** (exit 0)
- `python3 tools/recomp/test_build_game.py`: **PASS** (32/32 OK)
- `BUILD_DIR=build/bnet/w95-modlift/snap/build python3 tools/recomp/test_pcodelift.py`: **PASS** (370 semantic cases + 15 trap binaries + JSONL load + fib e2e)
- `python3 tools/recomp/test_shift_flags.py`: **PASS** (17,280 normal + 17,280 sanitized, 0 failures)
- `python3 tools/repo_guard.py tree`: **CLEAN** (0 violations)

## NEXT
- Follow-up host-integration lane can link `libcheckrev.a` (built via the Pass 2 commands in `docs/reversing/MODULE_LIFT.md`), merge `g_d2r_checkrev_targets` / `g_d2r_checkrev_target_count` and `g_d2r_checkrev_import_contracts` / `g_d2r_checkrev_import_contract_count`, wire real Win32 adapters for the 49 invoked imports (notably `CRYPT32` Base64, `ADVAPI32` SHA-1, `VERSION`, `WINTRUST`), call `0x1001DC31(0x10000000, 1, 0)` on `LoadLibraryA`, and dispatch `GetProcAddress("CheckRevision")` to `0x1000272A`.
