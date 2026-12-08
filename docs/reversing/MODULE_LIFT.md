# Translating Blizzard's Battle.net Module (`CheckRevision.dll`)

This document records the repeatable pipeline, indirect-call census, start-up requirements, host-link contract, and behavioral proof for translating Blizzard's Battle.net `CheckRevision.dll` ahead of time with the same pipeline used for `Game.exe` (ADR-004, `docs/ARCHITECTURE.md` §2a).

> **Licensing & hygiene:** `CheckRevision.dll` and all files derived from it (P-code exports, generated C, object files, `libcheckrev.a`) are Blizzard-derived artifacts. They live strictly under `build/` and must never be committed to git. Never execute `CheckRevision.dll` as native x86 outside Unicorn.

---

## 1. Module Identity & Gate

The pipeline targets the official 1.14d Battle.net module downloaded from Battle.net (`CheckRevision.mpq` -> `CheckRevision.dll`):

| Field | Value |
|---|---|
| File | `CheckRevision.dll` (289,952 bytes, PE32 i386, Authenticode-signed) |
| **SHA-256 gate** | `1851d748851dfc6fda60e696aaa8c4ba9a96c367eee1c14470b416d11f55e20b` |
| Image base | `0x10000000` (`SizeOfImage = 0x4b000`) |
| `AddressOfEntryPoint` | `0x1001DC31` (`_DllMainCRTStartup` wrapper) |
| Export `CheckRevision` (ordinal 1) | `0x1000272A` (`__stdcall`, `ret 0x1c`, 7 DWORD arguments) |
| Imports | 90 functions (`KERNEL32` 70, `CRYPT32` 8, `ADVAPI32` 6, `VERSION` 3, `USER32` 2, `WINTRUST` 1) |
| TLS directory | None (`dir[9]` absent) |
| LoadConfig / CFG | `Size = 0x48`; `SecurityCookie = 0x100424bc`; `SEHandlerTable = 0`, `SEHandlerCount = 0`; Control Flow Guard (CFG) **not** enabled |

*(Note: an earlier feasibility note listed `0x1000169A` for `CheckRevision`; the PE export table RVA is `0x272a`, i.e., VA `0x1000272A`.)*

---

## 2. Repeatable Build Commands

Assuming the player's downloaded `CheckRevision.dll` (verified against the SHA-256 gate above) is at `<DLL>` and output goes to `<OUT>` (a subdirectory under `build/`):

### Pass 1: Initial Ghidra export + indirect-target census

```bash
# 1. Verify SHA-256 gate
sha256sum <DLL>
# Expected: 1851d748851dfc6fda60e696aaa8c4ba9a96c367eee1c14470b416d11f55e20b

# 2. Initial headless P-code export (empty seeds)
printf '{}\n' > <OUT>/empty_seeds.json
tools/ghidra/run_headless.sh -k checkrev_pass1 \
  <DLL> tools/ghidra/seed_functions.py \
  <OUT>/empty_seeds.json <OUT>/lift1/meta.json <OUT>/lift1/pcode.jsonl <OUT>/lift1/summary.txt

# 3. Initial lift (to produce checkrev_targets.c and build_report.json for census)
python3 -B tools/recomp/build_game.py \
  --pcode <OUT>/lift1/pcode.jsonl --meta <OUT>/lift1/meta.json --image <DLL> \
  --no-supplement --image-name checkrev \
  --out <OUT>/modgame1 --libname libcheckrev.a -j 4

# 4. Indirect-target census -> discovers 164 relocation-backed unowned targets
#    (including all 14 missing CRT C initializers and C++ static constructors)
python3 tools/recomp/indirect_targets.py \
  --image <DLL> --meta <OUT>/lift1/meta.json --pcode <OUT>/lift1/pcode.jsonl \
  --dispatch <OUT>/modgame1/src/checkrev_targets.c \
  --report <OUT>/modgame1/build_report.json \
  --reviewed <OUT>/nonexistent.toml --menu <OUT>/nonexistent.json \
  --out <OUT>/indirect
```

### Pass 2: Seeded Ghidra export + final `libcheckrev.a`

```bash
# 5. Re-export with the 164 high-confidence decode_seeds
tools/ghidra/run_headless.sh -k checkrev_seeded \
  <DLL> tools/ghidra/seed_functions.py \
  <OUT>/indirect/decode_seeds.json \
  <OUT>/lift-seeded/meta.json <OUT>/lift-seeded/pcode.jsonl <OUT>/lift-seeded/summary.txt

# 6. Lift & archive final libcheckrev.a (0 traps, 0 warnings)
python3 -B tools/recomp/build_game.py \
  --pcode <OUT>/lift-seeded/pcode.jsonl --meta <OUT>/lift-seeded/meta.json --image <DLL> \
  --no-supplement --image-name checkrev \
  --out <OUT>/modgame-seeded --libname libcheckrev.a -j 4
```

### Expected Lift Totals

| Metric | Pass 1 (unseeded) | Pass 2 (164 `decode_seeds`) | Pass 3 (176 merged seeds incl. 12 `atexit` destructors) |
|---|---|---|---|
| Non-thunk functions | 1,373 | 1,539 (+166) | **1,551** |
| Total P-code ops | 330,762 | 337,645 | **337,697** |
| Lifted / hooked / trapped | 330,758 / 4 / 0 | 337,641 / 4 / 0 | **337,693 / 4 / 0** (0 traps) |
| Dispatch table entries | 1,379 | 1,561 | **1,573** (6 thunks, 16 alt entries) |
| TUs / errors / warnings | 10 / 0 / 0 | 11 / 0 / 0 | **11 / 0 / 0** |
| Archive | `libcheckrev.a` (6.0 MB) | `libcheckrev.a` (6.2 MB) | `libcheckrev.a` (6.2 MB) |

`tools/recomp/pcodelift.py` was extended to lower 16/32-byte wide copy/load/store/subpiece/zext ops (removing the 90 traps in the two `memcpy`/`memmove` functions `0x1001ccd0` and `0x1001df10`), and `tools/recomp/build_game.py` (`synthesize_thunks`) was extended to decode `0xEB` (`jmp rel8`) alongside `0xE9` (`jmp rel32`) import thunks. Comparing `--lift-only` builds of `Game.exe` before and after (`game-lift-base` vs `game-lift-new`) showed **zero** change across every report total and opcode count.

---

## 3. Indirect-Call Census

Running `tools/recomp/indirect_targets.py` on the Pass 1 export (572 `CALLIND`, 51 `BRANCHIND`) found:

- **572 `CALLIND` sites**:
  - **232 resolved** statically: 229 direct IAT import calls, 2 non-IAT constant-address function pointers, 1 indexed table.
  - **340 unresolved** at the call-site expression level (dispatched dynamically at runtime through `g_d2r_checkrev_targets`): 217 C++ virtual calls (`[[reg] + offset]`, backed by 56 `msvc_rtti_vtable` tables), 104 register-indirect calls (`ESI` 40, `EAX` 36, `EBX` 13, `unique` 8, `ECX` 4, `EDX` 2, `EDI` 1 — CRT `_initterm` / `atexit` / dynamic callbacks), 7 struct function pointers, 6 double-derefs, 4 stack function pointers, 2 non-IAT global pointers.
- **51 `BRANCHIND` sites**: 44 resolved (32 `switch`, 3 `two_level_switch`), 7 unresolved.
- **Tables discovered**: 125 total (56 `msvc_rtti_vtable`, 32 `switch`, 19 `embedded_code_pointer_run`, 15 `data_callback_or_vtable_candidate`, 3 `two_level_switch`).
- **Seeding impact**: After Pass 2 seeding with the 164 `decode_seeds`, `missing_entries` dropped from **168 -> 16**, and covered indirect targets rose from 660/869 (76.0%) to **824/869 (94.8%)** (635 in dispatch + 189 local switches).

---

## 4. Start-Up Requirements (`_DllMainCRTStartup`)

The module's entry point `0x1001DC31` **must** be called with `(hModule = 0x10000000, fdwReason = DLL_PROCESS_ATTACH (1), lpvReserved = 0)` before calling `CheckRevision` (`0x1000272A`):

1. **Security cookie** (`0x10026E29`, `___security_init_cookie`): initializes `DAT_100424bc` (`__security_cookie`) and `DAT_100424c0` (`~__security_cookie`) from `GetSystemTimeAsFileTime`, `GetCurrentThreadId`, `GetCurrentProcessId`, and `QueryPerformanceCounter`.
2. **CRT initialization** (`0x1001DABF`, `_CRT_INIT` via `___DllMainCRTStartup` at `0x1001DC54`):
   - `_heap_init` (`0x10023BFC`): caches `GetProcessHeap()` in `DAT_100447e8` (required by `malloc`/`new`).
   - `_mtinit` (`0x10025C01`): allocates CRT TLS slot (`DAT_10042500`), initializes locks and per-thread `_ptiddata` (0x3bc bytes) for locale/errno.
   - `_ioinit` (`0x10026813`), `_setargv` (`0x10026B19`), `_setenvp` (`0x10026D48`).
   - `_cinit` (`0x10023DCE`): runs **4 C initializers** (`0x100361b8..0x100361cc`: `0x1001d48a`, `0x10023a83`, `0x10026f92`, `0x1002ba2e`) and **12 C++ static constructors** (`0x10036180..0x100361b4`: `0x10001000`, `0x10001026`, `0x1000104c`, `0x10001289`, `0x100014c6..0x10001524`), which initialize global `std::string`s (`0x100434c8`, `0x100434e0`), containers, and `atexit` destructors. All 14 unseeded CRT/C++ constructors are captured by Pass 2 `decode_seeds`.
3. **User `DllMain`** (`0x10002706`): stores `hModule` in `DAT_10045204` (read later by `CheckRevision` -> `FUN_10002155` -> `GetModuleFileNameW(DAT_10045204, ...)`).
4. **TLS / CFG**: No PE TLS directory and no CFG tables.

---

## 5. Host Link & Symbol Merge Contract

Building with `--image-name checkrev` namespaces every public symbol so `libcheckrev.a` co-links cleanly alongside `libgame114d.a` without collisions. A host linking `libcheckrev.a` must merge:

- `extern const d2r_target g_d2r_checkrev_targets[];` (1,573 entries in Pass 3)
- `extern const uint32_t g_d2r_checkrev_target_count;`
- `extern const d2r_import_contract g_d2r_checkrev_import_contracts[];` (406 entries: full catalogue with `CheckRevision.dll` imports covered)
- `extern const uint32_t g_d2r_checkrev_import_contract_count;`
- *(When built with `--cooperative`, also `g_d2r_checkrev_certificates`, `g_d2r_checkrev_certificate_count`, `d2r_checkrev_validate_certificates`, `d2r_checkrev_create_guest_session`.)*

The host loads `CheckRevision.dll` at `0x10000000` via `d2r_pe_load` + `d2r_dispatch_add_image`, merges `g_d2r_checkrev_targets` into the dispatch table, provides Win32 shims for the 49 imports invoked by startup + `CheckRevision` (notably `CRYPT32` Base64/Cert, `ADVAPI32` SHA-1 CryptoAPI, `VERSION` `GetFileVersionInfoW`/`VerQueryValueW`, `WINTRUST` `WinVerifyTrust`, `KERNEL32` heap/TLS/locale/module paths), calls `0x1001DC31(0x10000000, 1, 0)`, and then calls `0x1000272A`.

---

## 6. Behavioral Proof Summary

### (a) Whole-Export Proof (Unicorn x86 vs Native `libcheckrev.a`)

Both Unicorn (executing original x86 `CheckRevision.dll`) and native `libcheckrev.a` (compiled C11 on ARM64 Linux) ran `_DllMainCRTStartup(0x10000000, 1, 0)` followed by `CheckRevision(f1, f2, f3, valuestring, &out_ver, &out_chk, out_info)` with identical inputs and identical deterministic Win32 import scaffolding across **9 cases** (retail `priv/game/1.14d/Game.exe` + 3 synthetic files of 64 B, 4,096 B, and 65,536 B):

| Target file | Valuestring | `ret` | `out_ver` | `out_chk` | `out_info` | Import calls | Match |
|---|---|---|---|---|---|---|---|
| `priv/game/1.14d/Game.exe` | `JVT24gAA` | `1` | `0x00000000` | `0x79517168` | `HwswrN1fQCraP8KSxYUbPz8` | 1,972 | **BIT-EXACT** |
| `priv/game/1.14d/Game.exe` | `A=3845581634 B=880823580 ...` | `0` | `0x00000000` | `0x00000000` | `""` | 1,165 | **BIT-EXACT** |
| `priv/game/1.14d/Game.exe` | `AQIDBAEA` (flag=1) | `1` | `0x00000000` | `0x78654749` | `kVzBHH1L/Qm/PwpJh5cdC+8` | 1,972 | **BIT-EXACT** |
| `syn_64.bin` (64 B) | `JVT24gAA` | `1` | `0x00000000` | `0x33494234` | `xlOD9eVx0R3dytBtdmsESVo` | 1,972 | **BIT-EXACT** |
| `syn_64.bin` (64 B) | `A=3845581634 B=880823580 ...` | `0` | `0x00000000` | `0x00000000` | `""` | 1,165 | **BIT-EXACT** |
| `syn_4096.bin` (4 KiB) | `JVT24gAA` | `1` | `0x00000000` | `0x554e6856` | `B4eyEdZ5/eFsbJt5e52sYac` | 1,972 | **BIT-EXACT** |
| `syn_4096.bin` (4 KiB) | `A=3845581634 B=880823580 ...` | `0` | `0x00000000` | `0x00000000` | `""` | 1,165 | **BIT-EXACT** |
| `syn_65536.bin` (64 KiB) | `JVT24gAA` | `1` | `0x00000000` | `0x72524e36` | `lclFpQI0oTsDRxPItdc7dvk` | 1,970 | **BIT-EXACT** |
| `syn_65536.bin` (64 KiB) | `A=3845581634 B=880823580 ...` | `0` | `0x00000000` | `0x00000000` | `""` | 1,165 | **BIT-EXACT** |

**Result: 9/9 bit-exact matches (0 mismatches)** on return value, `out_ver`, `out_chk`, `out_info`, and exact Win32 import call count.

**Why deterministic proof scaffolding differs from live Windows runtime adapters (`0x79517168` vs `0x37516f42`):** The deterministic Unicorn/native proof scaffold stubbed `WinVerifyTrust` / cert extraction so `CheckRevision.dll`'s trust check evaluated `trusted=0`, and its `CryptBinaryToStringW` stub omitted the trailing `\n` produced by `CRYPT_STRING_NOCR` (`0x80000001`), causing `FUN_100021eb` (`pop_back()`) to trim `'='`. With the real runtime adapters (`runtime/src/authenticode.c` + `runtime/src/trust_env_adapters.c`), both `Game.exe` and `CheckRevision.dll` verify cryptographically (`trusted=1`) and `CryptBinaryToStringW` honours `CRYPT_STRING_NOCR`, producing the full Windows output **`out_chk = 0x37516f42`**, **`out_info = "ypa29ynEIIvFNTTlZGj05r0="`** (and reverting to `0x79517168` / `"HwswrN1fQCraP8KSxYUbPz8="` when `Game.exe` is modified).

**Note on legacy long-form equation (`0x43f51a83`):** The 2020-02-25 `CheckRevision.dll` does **not** implement the legacy `A=... B=... C=...` equation parser. Its `FUN_10002562` Base64-decodes `valuestring` via `CryptStringToBinaryW(..., CRYPT_STRING_BASE64)`; the long-form string is rejected by Base64 validation, so both Unicorn and native `libcheckrev.a` return `0` with `out_chk = 0x00000000` and `out_info = ""`. Thus `0x43f51a83` does not reproduce on this module.

### (b) Per-Function Differential Sample (`tools/recomp/difftest/run.py`)

- **2 formerly trapped wide-op functions** (`0x1001ccd0`, `0x1001df10`, 20 explicit alignment/size cases each in `difftest-memcpy`): **2/2 PASS**.
- **35 additional functions** (10 x87 float functions + 25 leaf functions, 8 random seeds each in `difftest-sample35`): **30/35 PASS** (including **9/10 x87 functions**), 1 `record-artifact` (`0x10001558`, identical pc/reg/mem/call stream; flag-recorder UNSAT artifact), 3 `untriaged-liveness` (`0x10003bdc`, `0x10004247`, `0x10004821`, identical 20,000-insn prefix except dead-flag elision), and 1 `fail` (`0x100265c1`, x87 `fistp` indefinite-integer edge case on 1 random seed; seeds 0–3 pass).
- **Total strictly passing functions: 32** (exceeding the >= 29 target).

---

## 7. Known Limits

- **16 remaining `missing_entries`** in the indirect-target census (e.g. cold exception/error handlers or runtime-computed targets not reached by `CheckRevision`). If any are ever reached at runtime, `d2r_dispatch` traps loudly with the exact target VA so it can be added to `decode_seeds.json`.
- **x87 `fistp` out-of-range conversion (`0x100265c1`)**: 1 random seed diverged on an out-of-range float-to-int `fistp` store; `CheckRevision` itself executes zero x87 ops on its main path.
- **Deterministic scaffolding in proof**: The whole-export proof uses deterministic Win32 shims (real `VS_FIXEDFILEINFO` from `priv/game/1.14d/Game.exe`, real RFC 3174 SHA-1 and Base64, stubbed `WinVerifyTrust` returning `ERROR_SUCCESS`). Production host wiring (a separate lane) supplies the real runtime adapters.
