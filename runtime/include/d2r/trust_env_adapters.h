/* d2r/trust_env_adapters.h — Win32 Authenticode, CRYPT32, ADVAPI32 CryptoAPI
 * hashing, and VERSION resource shims (wave-95 lane w95-crypto).
 *
 * Implements 19 stdcall Win32 imports required by Diablo II 1.14d Game.exe and
 * Battle.net's CheckRevision.dll:
 *   - WINTRUST.dll (1): WinVerifyTrust
 *   - CRYPT32.dll  (9): CryptQueryObject, CryptMsgGetParam,
 *                       CertFindCertificateInStore, CertGetNameStringW,
 *                       CertFreeCertificateContext, CertCloseStore,
 *                       CryptMsgClose, CryptBinaryToStringW,
 *                       CryptStringToBinaryW
 *   - ADVAPI32.dll (6): CryptAcquireContextW, CryptReleaseContext,
 *                       CryptCreateHash, CryptDestroyHash, CryptHashData,
 *                       CryptGetHashParam
 *   - VERSION.dll  (3): GetFileVersionInfoSizeW, GetFileVersionInfoW,
 *                       VerQueryValueW
 *
 * Full contract notes: docs/reversing/adapters/TRUST_ENV.md,
 *                      docs/reversing/TRUST.md.
 */
#ifndef D2R_TRUST_ENV_ADAPTERS_H
#define D2R_TRUST_ENV_ADAPTERS_H

#include <stdint.h>
#include <time.h>

#include "d2r/authenticode.h"
#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_TRUST_ENV_SHIM_COUNT 19u

typedef struct d2r_trust_env_entry {
    const char *dll;
    const char *name;
    uint32_t    nargs;
    d2r_conv    conv;
} d2r_trust_env_entry;

/* Register all 19 trust_env shims with d2r_register_shim_ex(..., D2R_SHIM_FULL).
 * Safe to call before or after d2r_register_win32_114d(). Returns 0 on success. */
int d2r_register_trust_env(void);

/* Read-only catalogue of the 19 shims. */
const d2r_trust_env_entry *d2r_trust_env_entries(uint32_t *count);

/* Optional host configuration (tests / custom root bundles):
 * - d2r_trust_env_set_store(store): override the default system trust store
 *   used by WinVerifyTrust (borrowed pointer; pass NULL to revert to system
 *   roots).
 * - d2r_trust_env_set_clock(now): override the clock used by WinVerifyTrust
 *   when no countersignature is present (0 = live time(NULL)). */
void d2r_trust_env_set_store(const d2r_trust_store *store);
void d2r_trust_env_set_clock(time_t fixed_now);

/* Optional hook used by GetModuleFileNameW to resolve HMODULE handles (such
 * as loaded translated modules) to their guest path. Pass NULL to clear. */
typedef int (*d2r_trust_module_path_fn)(uint32_t handle, char *out, size_t cap);
void d2r_trust_env_set_module_path_fn(d2r_trust_module_path_fn fn);

/* Release all open CRYPT32 / CryptoAPI handles and reset host overrides. */
void d2r_trust_env_reset(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_TRUST_ENV_ADAPTERS_H */
