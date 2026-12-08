# Adapter Contract: `trust_env` (`runtime/src/trust_env_adapters.c`)

Registrar: `int d2r_register_trust_env(void)` (`runtime/include/d2r/trust_env_adapters.h`).
All 19 shims register as `D2R_SHIM_FULL`, `D2R_CONV_STDCALL`, lane `"trust_env"`.

## Shim inventory (19 imports)

| DLL | Export | Args | Contract |
|---|---|---:|---|
| `WINTRUST.dll` | `WinVerifyTrust` | 3 | Reads 32-bit `WINTRUST_DATA` (`pFile` at `+0x18`, `dwUnionChoice == 1`, `dwStateAction == 2` returns `ERROR_SUCCESS`) and `WINTRUST_FILE_INFO` (`pcwszFilePath` at `+0x04` or `hFile` at `+0x08`). Runs `d2r_authenticode_verify` and maps status to `ERROR_SUCCESS` / `TRUST_E_NOSIGNATURE` / `TRUST_E_BAD_DIGEST` / `CERT_E_UNTRUSTEDROOT` / `CERT_E_EXPIRED` / `CERT_E_WRONG_USAGE`. |
| `CRYPT32.dll` | `CryptQueryObject` | 11 | Opens guest PE via `d2r_CreateFileW`, extracts embedded `WIN_CERT_TYPE_PKCS_SIGNED_DATA` PKCS#7, populates in-memory cert store handle (`*phCertStore`) and message handle (`*phMsg`). |
| `CRYPT32.dll` | `CryptMsgGetParam` | 5 | Supports `CMSG_SIGNER_INFO_PARAM` (6): writes 32-bit `CMSG_SIGNER_INFO` (`Issuer` blob at `+0x04/+0x08`, little-endian `SerialNumber` blob at `+0x0C/+0x10`) and trailing bytes into guest `pvData` (or size query when `pvData == NULL`). |
| `CRYPT32.dll` | `CertFindCertificateInStore` | 6 | Supports `CERT_FIND_SUBJECT_CERT` (`0x000B0000`, matching `CERT_INFO` `SerialNumber` at `+0x04/+0x08` and `Issuer` at `+0x18/+0x1C`) and `CERT_FIND_ANY` (`0`). Allocates a real guest-memory `CERT_CONTEXT` (`pCertInfo` at `+0x0C`) + `CERT_INFO` (`SubjectPublicKeyInfo.PublicKey` at `+0x44/+0x48`, dereferenced directly by `CheckRevision.dll`) via `d2r_VirtualAlloc`. |
| `CRYPT32.dll` | `CertGetNameStringW` | 6 | Formats subject (or issuer with `CERT_NAME_ISSUER_FLAG`) in UTF-16LE for `CERT_NAME_ATTR_TYPE` (3, reading guest ASCII OID `pvTypePara`, e.g. `"2.5.4.10"` as used by `Game.exe` `0x517c30`), `CERT_NAME_SIMPLE_DISPLAY_TYPE` (4), `CERT_NAME_FRIENDLY_DISPLAY_TYPE` (5), `CERT_NAME_EMAIL_TYPE` (1), and `CERT_NAME_RDN_TYPE` (2). |
| `CRYPT32.dll` | `CertFreeCertificateContext` | 1 | Releases guest `VirtualAlloc` block and host `X509*` ref. `NULL` returns `TRUE`. |
| `CRYPT32.dll` | `CertCloseStore` | 2 | Frees store `STACK_OF(X509)`. `NULL` returns `TRUE`. |
| `CRYPT32.dll` | `CryptMsgClose` | 1 | Frees `PKCS7*`. `NULL` returns `TRUE`. |
| `CRYPT32.dll` | `CryptBinaryToStringW` | 5 | Encodes binary to UTF-16LE Base64 (`0x0`, `0x1`) or Hex (`0x4`, `0xC`) with `NOCRLF`/`NOCR` flags. Size query includes NUL; output write sets `*pcchString` excluding NUL per Win32. |
| `CRYPT32.dll` | `CryptStringToBinaryW` | 7 | Decodes UTF-16LE Base64 or Hex to binary, writing `*pcbBinary` and optional `*pdwSkip`/`*pdwFlags`. |
| `ADVAPI32.dll` | `CryptAcquireContextW` | 5 | Allocates CryptoAPI provider handle. |
| `ADVAPI32.dll` | `CryptReleaseContext` | 2 | Releases provider handle. |
| `ADVAPI32.dll` | `CryptCreateHash` | 5 | Creates OpenSSL `EVP_MD_CTX` for `CALG_MD5` (`0x8003`), `CALG_SHA1` (`0x8004`), `CALG_SHA_256` (`0x800C`), `CALG_SHA_384` (`0x800D`), `CALG_SHA_512` (`0x800E`). |
| `ADVAPI32.dll` | `CryptDestroyHash` | 1 | Frees `EVP_MD_CTX` and hash handle. |
| `ADVAPI32.dll` | `CryptHashData` | 4 | Feeds guest bytes into `EVP_DigestUpdate`. |
| `ADVAPI32.dll` | `CryptGetHashParam` | 5 | Serves `HP_ALGID` (1), `HP_HASHVAL` (2, finalized once and cached), and `HP_HASHSIZE` (4). |
| `VERSION.dll` | `GetFileVersionInfoSizeW` | 2 | Opens guest PE via `d2r_CreateFileW`, locates `RT_VERSION` (resource type ID 16), zeroes `*lpdwHandle`, returns resource byte size. |
| `VERSION.dll` | `GetFileVersionInfoW` | 4 | Copies `RT_VERSION` bytes into guest `lpData`. |
| `VERSION.dll` | `VerQueryValueW` | 4 | Walks guest `VS_VERSIONINFO` tree in-place, returning guest pointers inside `pBlock` for `"\\"`, `"\\VarFileInfo\\Translation"`, and `"\\StringFileInfo\\<langcodepage>\\<key>"`. |

## Registration commutativity with `win32_114d`

`runtime/src/win32_114d_adapters.c` skips registering its bounded-refusal
fallbacks for `WINTRUST.dll` and `CRYPT32.dll` if a `D2R_SHIM_FULL` entry is
already registered. Thus `d2r_register_trust_env()` and
`d2r_register_win32_114d()` can be called in either order, while standalone
`win32_114d` tests continue to observe all 21 `win32_114d` rows unchanged.
