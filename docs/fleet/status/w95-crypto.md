# Lane `w95-crypto` — Status Report

## FILES
- `runtime/include/d2r/authenticode.h` (new — real Authenticode verifier public API)
- `runtime/src/authenticode.c` (new — PE Authenticode image hash, PKCS#7/SpcIndirectDataContent, RFC 3161 + legacy PKCS#9 countersignatures, X.509 chain validation over OpenSSL `libcrypto`)
- `runtime/include/d2r/trust_env_adapters.h` (new — `d2r_register_trust_env(void)` registrar + host store/clock overrides)
- `runtime/src/trust_env_adapters.c` (new — 19 `D2R_SHIM_FULL` stdcall shims: `WINTRUST!WinVerifyTrust`, 9 `CRYPT32` shims, 6 `ADVAPI32` CryptoAPI hashing shims, 3 `VERSION` PE resource shims)
- `runtime/src/win32_114d_adapters.c` (edited — `WINTRUST.dll` and `CRYPT32.dll` rows skip overwriting an already-registered `D2R_SHIM_FULL` shim so `d2r_register_trust_env()` and `d2r_register_win32_114d()` are registration-order commutative; standalone 21-shim behavior unchanged)
- `tests/w95/trust_env_test.c` (new — synthetic OpenSSL-generated CA + signed PE32 + `RT_VERSION` fixture test suite; zero Blizzard bytes)
- `docs/reversing/TRUST.md` (new — verification rules, limits, Apple/Linux notes, real-file & synthetic evidence)
- `docs/reversing/adapters/TRUST_ENV.md` (new — contract notes for all 19 shims)
- `docs/fleet/status/w95-crypto.md`, `docs/fleet/outbox/w95-crypto.md` (new — this report)
- Scratch/build artifacts (untracked, strictly under `build/bnet/w95-crypto/`): `build/bnet/w95-crypto/probe/verify_real`, `build/bnet/w95-crypto/trust_env_test_{gcc,clang,asan}`, `build/bnet/w95-crypto/make/`.

## WHAT WAS PROVEN
1. **Real Authenticode verification on Blizzard binaries** (`./build/bnet/w95-crypto/probe/verify_real`, never committed):
   - `build/bnet/root/dl/CheckRevision.dll`: `status=ok (0)`, `trusted=1`, `digest=SHA1(20)`, `ts=1`, `signing_time=1582668218` (2020-02-25 22:03:38 UTC, GlobalSign TSA verified against system roots), `chain_depth=3` (`DigiCert Assured ID Root CA`), `signer_simple='Blizzard Entertainment, Inc.'`, `signer_org='Blizzard Entertainment, Inc.'`.
   - `priv/game/1.14d/Game.exe` at signing time (`1464721343`, 2016-05-31 19:02:23 UTC): `status=ok (0)`, `trusted=1`, `digest=SHA1(20)`, `chain_depth=3`, `signer_simple='Blizzard Entertainment, Inc.'`.
   - `priv/game/1.14d/Game.exe` at 2026 wall-clock against default Linux CA store (no `Thawte Timestamping CA` root): `status=expired (5)`, `trusted=0`.
   - 1-byte-flipped `CheckRevision.dll`: `status=bad digest (2)` (`TRUST_E_BAD_DIGEST`), `trusted=0`.
   - Unsigned PE (security directory cleared): `status=no signature (1)` (`TRUST_E_NOSIGNATURE`), `trusted=0`.
   - Empty trust store: `status=untrusted chain (4)` (`CERT_E_UNTRUSTEDROOT`), `chain_err=20`, `trusted=0`.
2. **All 19 Win32 shims + synthetic Authenticode end-to-end** (`tests/w95/trust_env_test.c` via real `d2r_call_guest()` dispatcher):
   - Positive, 1-byte-tampered, unsigned, untrusted, and expired Authenticode checks (both direct API and `WINTRUST!WinVerifyTrust`).
   - `CRYPT32` `Game.exe` (`0x517c30`) signer-name path (`CryptQueryObject` -> `CryptMsgGetParam(6)` -> `CertFindCertificateInStore(0xB0000)` -> `CertGetNameStringW(3, 0, "2.5.4.10")`) AND `CheckRevision.dll` (`0x1000202b`) direct guest `pCertContext->pCertInfo->SubjectPublicKeyInfo.PublicKey` (`[pCtx+0x0C]->[+0x44/+0x48]`) dereference!
   - `CryptBinaryToStringW` / `CryptStringToBinaryW` Base64 and HexRaw round-trips.
   - `ADVAPI32` CryptoAPI (`CryptAcquireContextW`, `CryptCreateHash`, `CryptHashData`, `CryptGetHashParam`, `CryptDestroyHash`, `CryptReleaseContext`) verified against standard MD5, SHA-1, and SHA-256 test vectors for `"abc"`.
   - `VERSION` (`GetFileVersionInfoSizeW`, `GetFileVersionInfoW`, `VerQueryValueW`) verified on synthetic PE `RT_VERSION` (`"\\"`, `"\\VarFileInfo\\Translation"`, `"\\StringFileInfo\\040904B0\\FileVersion"`, `"\\StringFileInfo\\040904B0\\ProductName"`).
   - Registration commutativity with `win32_114d` verified in both orders.
   - **PASS** under GCC 16 (`-std=c11 -Wall -Wextra -Werror`), Clang 23 (`-std=c11 -Wall -Wextra -Werror`), and Clang 23 ASan+UBSan (`-O1 -fsanitize=address,undefined -fno-sanitize-recover=all`, 0 leaks, 0 traps, 0 failures).
3. **Zero regression on existing `win32_114d` suite**:
   - `tests/w93/win32_114d_adapters_test.c`: `PASS win32_114d_adapters_test: all 21 shims verified`.

## WHAT WAS NOT PROVEN
- macOS / Apple build of `authenticode.c` + `trust_env_adapters.c` (compile-checked on Linux only; OpenSSL 3.x / 4.1+ compatibility macro is in place).
- Live end-to-end execution of `Game.exe` `0x516de1` -> `CheckRevision.dll` (depends on root folding `w95-crypto` + `w95-modload` + `w95-modlift` together).

## GAPS & PROPOSALS (for root at fold)
1. **G7 (`LoadLibraryA("advapi32.dll")` returning NULL in `runtime/src/misc_adapters.c`, owned by `w95-modload`)**:
   - Root cause: `ensure_baseline_locked()` at `runtime/src/misc_adapters.c:183-188` only seeds `"kernel32.dll"` and `"ntdll.dll"`.
   - Exact one-line fix in `runtime/src/misc_adapters.c` inside `ensure_baseline_locked()`:
     ```c
     add_module_locked("advapi32.dll");
     ```
2. **2016 `Game.exe` legacy Symantec/Thawte TSA root**:
   - `Game.exe` (1.14d, 2016-05-31) is countersigned by `Symantec Time Stamping Services Signer - G4` -> `Symantec Time Stamping Services CA - G2` -> `Thawte Timestamping CA`, which was removed from modern Linux CA bundles after its 2020 expiry. If `CheckRevision.dll` calls `WinVerifyTrust` on `Game.exe` at 2026 wall-clock time on Linux without `Thawte Timestamping CA` in the store, `WinVerifyTrust` will honestly return `CERT_E_EXPIRED` unless `D2R_TRUST_ROOTS` includes a bundle with that root.
3. **`Makefile` & host fold wiring** (not edited per lane ownership):
   - Add `runtime/src/authenticode.c` and `runtime/src/trust_env_adapters.c` to host/boot builds and link with `$(shell pkg-config --libs libcrypto)` (`-lcrypto`).
   - Call `d2r_register_trust_env();` in host setup (`platform/host/boot_probe.c`, `platform/apple/apple_game_launch.c`, and `platform/apple/CMakeLists.txt` linking OpenSSL `Crypto`).
   - Proposed `Makefile` target for the committed test:
     ```makefile
     test-trust-env: $(BUILD_DIR)/trust_env_test
         @mkdir -p $(BUILD_DIR)/trust_env_sb && "$(BUILD_DIR)/trust_env_test" "$(BUILD_DIR)/trust_env_sb"

     $(BUILD_DIR)/trust_env_test: tests/w95/trust_env_test.c \
         runtime/src/authenticode.c runtime/src/trust_env_adapters.c \
         runtime/src/win32_114d_adapters.c runtime/src/dispatch.c \
         runtime/src/cpu.c runtime/src/address_space.c runtime/src/pe_image.c \
         runtime/src/winshim.c runtime/src/kernel32_sync_adapters.c \
         runtime/src/kernel32_files_adapters.c runtime/src/advapi_adapters.c | $(BUILD_DIR)
         $(CC) $(CFLAGS) -Iruntime/include $(shell pkg-config --cflags libcrypto) -o $@ \
             tests/w95/trust_env_test.c runtime/src/authenticode.c \
             runtime/src/trust_env_adapters.c runtime/src/win32_114d_adapters.c \
             runtime/src/dispatch.c runtime/src/cpu.c runtime/src/address_space.c \
             runtime/src/pe_image.c runtime/src/winshim.c \
             runtime/src/kernel32_sync_adapters.c runtime/src/kernel32_files_adapters.c \
             runtime/src/advapi_adapters.c $(shell pkg-config --libs libcrypto) -pthread -lm
     ```

## VERIFICATION
- `make BUILD_DIR=build/bnet/w95-crypto/make poc test runtime`: **PASS** (`MAKE_RC=0`).
- `python3 tools/repo_guard.py tree`: **clean** (`0 violations`).
- `tests/w95/trust_env_test.c`: **PASS** on GCC 16, Clang 23, and Clang 23 ASan+UBSan (`-std=c11 -Wall -Wextra -Werror`).
- `tests/w93/win32_114d_adapters_test.c`: **PASS** (all 21 shims verified).

## NEXT
Root folds `w95-crypto` (`authenticode.c` + `trust_env_adapters.c` + `-lcrypto` + `d2r_register_trust_env()`), applies the G7 one-liner in `runtime/src/misc_adapters.c`, and runs the integrated `Game.exe` `0x516de1` -> `CheckRevision.dll` verification alongside `w95-modload` and `w95-modlift`.
