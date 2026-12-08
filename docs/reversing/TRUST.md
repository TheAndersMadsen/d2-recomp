# Authenticode Trust Verification (`d2r/authenticode.h`)

Implements ADR-004 condition 2 (`docs/ARCHITECTURE.md` §2a): Battle.net's
downloaded `CheckRevision.dll` (and any PE checked via `WINTRUST!WinVerifyTrust`)
is verified cryptographically for real, with **no "trust on hash" shortcut** and
**no network access**.

## What is checked (in order)

Implemented in `runtime/include/d2r/authenticode.h` and
`runtime/src/authenticode.c` (C11 over OpenSSL `libcrypto`):

1. **PE bounds & certificate table**: parses PE32 / PE32+ headers, validates
   section ranges, locates `DataDirectory[4]` (Security Directory), and iterates
   8-byte-aligned `WIN_CERTIFICATE` entries with `wRevision == 0x0200` and
   `wCertificateType == 0x0002` (`WIN_CERT_TYPE_PKCS_SIGNED_DATA`).
   Missing table or no PKCS#7 entry -> `D2R_TRUST_NO_SIGNATURE` (`TRUST_E_NOSIGNATURE`).
2. **PKCS#7 SignedData & `SpcIndirectDataContent`**:
   - Outer type must be `SignedData` (`1.2.840.113549.1.7.2`).
   - Encapsulated content type must be `SpcIndirectDataContent`
     (`1.3.6.1.4.1.311.2.1.4`) containing a DER `SEQUENCE`.
   - `data.type` must be `SpcPeImageData` (`1.3.6.1.4.1.311.2.1.15`).
   - `messageDigest` supplies the image hash algorithm (SHA-1, SHA-256, etc.)
     and expected digest bytes.
3. **PE Authenticode image hash** (Microsoft PE Authenticode specification):
   - Hashes `[0, CheckSum)` (omitting the 4-byte `CheckSum`),
     `[CheckSum+4, SecurityDirEntry)` (omitting the 8-byte Security Directory
     entry), and `[SecurityDirEntry+8, SizeOfHeaders)`.
   - Sorts sections with `SizeOfRawData > 0` by `PointerToRawData` ascending and
     hashes each section's raw bytes.
   - Hashes any trailing overlay bytes `[sum_of_bytes_hashed, file_size - cert_size)`.
   - Compares constant-time (`CRYPTO_memcmp`) with the signed digest.
   - Mismatch -> `D2R_TRUST_BAD_DIGEST` (`TRUST_E_BAD_DIGEST`).
4. **SignerInfo authenticated attributes & signature**:
   - Locates signer certificate in `SignedData.certificates` matching
     `SignerInfo.issuerAndSerialNumber`.
   - Verifies signed `contentType` (`1.2.840.113549.1.9.3`) ==
     `SpcIndirectDataContent`.
   - Verifies signed `messageDigest` (`1.2.840.113549.1.9.4`) == digest of the
     `SpcIndirectDataContent` inner value octets (outer `0x30 <len>` stripped).
   - Re-encodes `auth_attr` as a canonically sorted DER `SET OF` (tag `0x31`)
     and verifies the RSA (PKCS#1 v1.5 or PSS) or ECDSA signature with the
     signer certificate's public key.
5. **Countersignature (timestamping)**:
   - Supports both RFC 3161 (`1.3.6.1.4.1.311.3.3.1` -> nested `SignedData`
     carrying `TSTInfo` `1.2.840.113549.1.9.16.1.4`) and legacy PKCS#9
     (`1.2.840.113549.1.9.6` -> `SignerInfo` with `signingTime`
     `1.2.840.113549.1.9.5`, including the raw-digest PKCS#1 v1.5 format used by
     legacy VeriSign/Symantec TSAs).
   - Verifies the countersignature digest over the primary signer's signature
     bytes, verifies the TSA signature (including legacy VeriSign/Symantec
     PKCS#9 raw-digest PKCS#1 v1.5 countersignatures by recovering the RSA
     block into a modulus-sized buffer before checking digest length and
     constant-time equality), checks `id-kp-timeStamping` EKU, and validates
     the TSA certificate chain against the trust store at the timestamp time.
   - When valid, the timestamp supplies the chain validation time (`has_timestamp = 1`);
     otherwise the caller's `now` clock is used (`has_timestamp = 0`).
6. **Code-signing EKU & X.509 chain validation**:
   - Signer certificate must permit code signing (`1.3.6.1.5.5.7.3.3`,
     `1.3.6.1.4.1.311.2.1.22`, `1.3.6.1.4.1.311.2.5.1`, `2.5.29.37.0`, or no
     EKU extension).
   - Validates chain from signer through embedded intermediates to a root in the
     trust store at `signing_time` (`X509_verify_cert`).
   - Maps `X509_V_ERR_CERT_HAS_EXPIRED` / `NOT_YET_VALID` -> `D2R_TRUST_EXPIRED`
     (`CERT_E_EXPIRED`), usage errors -> `D2R_TRUST_WRONG_USAGE`
     (`CERT_E_WRONG_USAGE`), and untrusted/missing roots -> `D2R_TRUST_UNTRUSTED`
     (`CERT_E_UNTRUSTEDROOT`).

## Trust store & platform notes

- **Linux**: `d2r_trust_store_add_default_roots()` loads OpenSSL's default CA
  paths plus `/etc/ca-certificates/extracted/ca-bundle.trust.crt` and
  `/etc/pki/ca-trust/extracted/ca-bundle.trust.crt` (p11-kit bundles). Setting
  `D2R_TRUST_ROOTS` (PEM file or directory of `*.pem`/`*.crt`) replaces the
  default store.
- **Apple / macOS**: uses the exact same OpenSSL `libcrypto` C11 path (linked
  via Homebrew OpenSSL / `pkg-config libcrypto`; guarded for OpenSSL 3.x and
  4.1+ `ASN1_STRING_length` / `ASN1_STRING_get_length`). **Compile-checked on
  Linux only** (no Mac on this host).

## Documented limits

- **No revocation checks (offline by design)**: no CRL, OCSP, or AIA network
  request is ever made. `d2r_trust_result.revocation` is always
  `D2R_REVOCATION_UNKNOWN`; `WinVerifyTrust` maps this the same way Windows does
  when revocation checking is disabled (`WTD_REVOKE_NONE`).
- **Clock source**: when no trusted countersignature is present, verification
  uses the host clock (`time(NULL)`), or a test-supplied fixed clock via
  `d2r_trust_env_set_clock()`.
- **No Disallowed store**: explicit distrust lists (Windows Disallowed store)
  are not consulted.
- **2016 `Game.exe` legacy Symantec/Thawte countersignature**: `Game.exe`
  (1.14d, signed 2016-05-31, leaf cert valid 2015-11-14 .. 2018-01-18) is
  countersigned by `Symantec Time Stamping Services Signer - G4` ->
  `Symantec Time Stamping Services CA - G2` -> `Thawte Timestamping CA`. Modern
  Linux CA bundles dropped `Thawte Timestamping CA` after its 2020 expiry.
  To verify legacy retail timestamps without broadening code-signing trust,
  `struct d2r_trust_store` keeps an isolated TSA-only store (`tsa_st`, seeded
  with `Thawte Timestamping CA` only in `d2r_trust_store_add_default_roots()`
  when `D2R_TRUST_ROOTS` is unset); `tsa_st` is consulted strictly when
  validating countersignature chains and is never added to the primary
  code-signing store (`st`). Consequently, both `CheckRevision.dll`
  (2020-02-25, GlobalSign TSA) and retail `Game.exe` (2016-05-31, Symantec/Thawte
  TSA) verify `D2R_TRUST_OK` (`ERROR_SUCCESS`, `trusted=1`, `has_timestamp=1`)
  at 2026 wall-clock time under the default store.

## Evidence

### Real-file probe (local scratch, never committed: `build/bnet/w95-crypto/probe/verify_real`)
- `build/bnet/root/dl/CheckRevision.dll`: `status=ok (0)`, `trusted=1`,
  `digest=SHA1(20)`, `ts=1`, `signing_time=1582668218` (2020-02-25 22:03:38 UTC),
  `chain_depth=3`, `signer_simple='Blizzard Entertainment, Inc.'`,
  `signer_org='Blizzard Entertainment, Inc.'`.
- `priv/game/1.14d/Game.exe` at 2026 wall-clock (`1464721343` via TSA timestamp):
  `status=ok (0)`, `trusted=1`, `digest=SHA1(20)`, `ts=1`, `chain_depth=3`,
  `signer_simple='Blizzard Entertainment, Inc.'`,
  `signer_org='Blizzard Entertainment, Inc.'`.
- 1-byte-flipped `Game.exe` and `CheckRevision.dll`: `status=bad digest (2)`, `trusted=0`.
- Unsigned PE (security directory cleared): `status=no signature (1)`, `trusted=0`.
- Empty trust store (`Game.exe` and `CheckRevision.dll`): `status=untrusted chain (4)`, `trusted=0`, `chain_err=20`, `tsa_err=20`.

### Committed synthetic suite (`tests/w95/trust_env_test.c`)
- Generates a fresh RSA-2048 CA + code-signing leaf cert and Authenticode-signed
  PE32 in-test (zero Blizzard bytes), including a synthetic expired leaf with a
  legacy PKCS#9 raw-digest countersignature evaluated at current time.
- Exercises all CRYPT32 / ADVAPI32 / VERSION / WINTRUST / KERNEL32 shims
  through the dispatcher, including 12 guest-dispatched tests for pointer
  encoding, critical section spin count, `SetFilePointerEx`, `GetModuleFileNameW`,
  `GetStartupInfoW`, and `IsProcessorFeaturePresent`.
- Passes under GCC 16, Clang 23, and Clang 23 ASan+UBSan (`-std=c11 -Wall -Wextra -Werror`).
