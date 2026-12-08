/* d2r/trust_env_adapters.c — WINTRUST, CRYPT32, ADVAPI32 CryptoAPI hashing,
 * and VERSION PE resource Win32 shims (wave-95 lane w95-crypto).
 *
 * See runtime/include/d2r/trust_env_adapters.h,
 *     docs/reversing/adapters/TRUST_ENV.md, and docs/reversing/TRUST.md.
 */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/trust_env_adapters.h"

#include "d2r/address_space.h"
#include "d2r/authenticode.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/winshim.h"

#include <openssl/asn1.h>
#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/objects.h>
#include <openssl/opensslv.h>
#include <openssl/pkcs7.h>
#include <openssl/x509.h>

#include <ctype.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define TRUST_ENV_PC 0x00000000u

/* Win32 error / HRESULT constants */
#define WIN_ERROR_SUCCESS                0x00000000u
#define WIN_ERROR_FILE_NOT_FOUND         0x00000002u
#define WIN_ERROR_INVALID_HANDLE         0x00000006u
#define WIN_ERROR_NOT_ENOUGH_MEMORY      0x00000008u
#define WIN_ERROR_INVALID_DATA           0x0000000Du
#define WIN_ERROR_INVALID_PARAMETER      0x00000057u
#define WIN_ERROR_INSUFFICIENT_BUFFER    0x0000007Au
#define WIN_ERROR_MORE_DATA              0x000000EAu
#define WIN_ERROR_NOACCESS               0x000003E6u
#define WIN_ERROR_RESOURCE_TYPE_NOT_FOUND 0x00000715u

#define WIN_E_INVALIDARG                 0x80070057u
#define WIN_TRUST_E_BAD_DIGEST           0x80096010u
#define WIN_TRUST_E_NOSIGNATURE          0x800B0100u
#define WIN_CERT_E_EXPIRED               0x800B0101u
#define WIN_CERT_E_UNTRUSTEDROOT         0x800B0109u
#define WIN_CERT_E_WRONG_USAGE           0x800B0110u
#define WIN_CRYPT_E_NOT_FOUND            0x80092004u
#define WIN_CRYPT_E_NO_MATCH             0x80092009u
#define WIN_NTE_BAD_ALGID                0x80090008u

/* CryptoAPI ALG_ID constants */
#define WIN_CALG_MD5                     0x00008003u
#define WIN_CALG_SHA1                    0x00008004u
#define WIN_CALG_SHA_256                 0x0000800Cu
#define WIN_CALG_SHA_384                 0x0000800Du
#define WIN_CALG_SHA_512                 0x0000800Eu

/* CryptGetHashParam dwParam constants */
#define WIN_HP_ALGID                     0x00000001u
#define WIN_HP_HASHVAL                   0x00000002u
#define WIN_HP_HASHSIZE                  0x00000004u

/* CRYPT32 constants */
#define WIN_X509_ASN_ENCODING            0x00000001u
#define WIN_PKCS_7_ASN_ENCODING          0x00010000u
#define WIN_CERT_QUERY_OBJECT_FILE       0x00000001u
#define WIN_CERT_QUERY_CONTENT_PKCS7_SIGNED_EMBED 10u
#define WIN_CERT_QUERY_FORMAT_BINARY     1u
#define WIN_CMSG_SIGNER_INFO_PARAM       6u
#define WIN_CERT_FIND_ANY                0x00000000u
#define WIN_CERT_FIND_SUBJECT_CERT       0x000B0000u
#define WIN_CERT_NAME_EMAIL_TYPE         1u
#define WIN_CERT_NAME_RDN_TYPE           2u
#define WIN_CERT_NAME_ATTR_TYPE          3u
#define WIN_CERT_NAME_SIMPLE_DISPLAY_TYPE 4u
#define WIN_CERT_NAME_FRIENDLY_DISPLAY_TYPE 5u
#define WIN_CERT_NAME_ISSUER_FLAG        0x00000001u

/* CryptBinaryToStringW / CryptStringToBinaryW flags */
#define WIN_CRYPT_STRING_BASE64HEADER    0x00000000u
#define WIN_CRYPT_STRING_BASE64          0x00000001u
#define WIN_CRYPT_STRING_HEX             0x00000004u
#define WIN_CRYPT_STRING_HEXASCII        0x00000005u
#define WIN_CRYPT_STRING_BASE64_ANY      0x00000006u
#define WIN_CRYPT_STRING_ANY             0x00000007u
#define WIN_CRYPT_STRING_HEX_ANY         0x00000008u
#define WIN_CRYPT_STRING_HEXRAW          0x0000000Cu
#define WIN_CRYPT_STRING_NOCRLF          0x40000000u
#define WIN_CRYPT_STRING_NOCR            0x80000000u

/* Max PE file read bound (128 MiB) */
#define MAX_PE_FILE_BYTES (128u * 1024u * 1024u)

static size_t asn1_str_len(const ASN1_STRING *s) {
#if OPENSSL_VERSION_NUMBER >= 0x40100000L
    return ASN1_STRING_get_length(s);
#else
    int n = ASN1_STRING_length(s);
    return n > 0 ? (size_t)n : 0u;
#endif
}

/* ---- guest memory helpers ------------------------------------------------ */

static int guest_can(d2r_memory *mem, uint32_t addr, uint32_t size,
                     uint32_t need) {
    if (!mem || addr == 0) return 0;
    if (size == 0) return 1;
    if ((uint64_t)addr + (uint64_t)size > 0x100000000ull) return 0;
    return d2r_mem_can_access(mem, addr, size, (int)need) != 0;
}

static int guest_read_bytes(d2r_memory *mem, uint32_t addr, uint8_t *out,
                            uint32_t len) {
    if (len == 0) return 0;
    if (!guest_can(mem, addr, len, D2R_PROT_READ)) return -1;
    for (uint32_t i = 0; i < len; i++) {
        out[i] = d2r_load8(mem, addr + i, TRUST_ENV_PC);
    }
    return 0;
}

static int guest_write_bytes(d2r_memory *mem, uint32_t addr, const uint8_t *in,
                             uint32_t len) {
    if (len == 0) return 0;
    if (!guest_can(mem, addr, len, D2R_PROT_WRITE)) return -1;
    for (uint32_t i = 0; i < len; i++) {
        d2r_store8(mem, addr + i, in[i], TRUST_ENV_PC);
    }
    return 0;
}

/* Read NUL-terminated UTF-16LE string from guest into `out` (max_chars units
 * including NUL). Returns char count excluding NUL, or -1 on error. */
static int guest_read_wstr(d2r_memory *mem, uint32_t addr, uint16_t *out,
                           size_t max_chars) {
    if (!mem || addr == 0 || !out || max_chars == 0) return -1;
    for (size_t i = 0; i < max_chars; i++) {
        uint32_t p = addr + (uint32_t)(i * 2u);
        if (!guest_can(mem, p, 2u, D2R_PROT_READ)) return -1;
        uint16_t ch = d2r_load16(mem, p, TRUST_ENV_PC);
        out[i] = ch;
        if (ch == 0) return (int)i;
    }
    out[max_chars - 1u] = 0;
    return -1;
}

/* Read NUL-terminated ASCII string from guest. Returns length, or -1. */
static int guest_read_cstr(d2r_memory *mem, uint32_t addr, char *out,
                           size_t max_bytes) {
    if (!mem || addr == 0 || !out || max_bytes == 0) return -1;
    for (size_t i = 0; i < max_bytes; i++) {
        uint32_t p = addr + (uint32_t)i;
        if (!guest_can(mem, p, 1u, D2R_PROT_READ)) return -1;
        char ch = (char)d2r_load8(mem, p, TRUST_ENV_PC);
        out[i] = ch;
        if (ch == '\0') return (int)i;
    }
    out[max_bytes - 1u] = '\0';
    return -1;
}

/* Read a guest file via winshim's sandboxed d2r_CreateFileW + borrowed tail.
 * Caller frees *out_bytes. Returns 0 on success, -1 on failure. */
static int read_guest_file_w(const uint16_t *wpath, uint8_t **out_bytes,
                             size_t *out_len) {
    *out_bytes = NULL;
    *out_len = 0;
    uint32_t h = d2r_CreateFileW(wpath, D2R_GENERIC_READ, 1u /* FILE_SHARE_READ */,
                                 D2R_OPEN_EXISTING, 0x80u /* FILE_ATTRIBUTE_NORMAL */);
    if (h == D2R_INVALID_HANDLE) return -1;
    int ok = d2r_file_copy_borrowed_tail(h, MAX_PE_FILE_BYTES, out_bytes, out_len);
    (void)d2r_CloseHandle(h);
    return ok ? 0 : -1;
}

/* Convert UTF-8 to UTF-16LE (BMP + replacement for invalid/astral).
 * Returns total UTF-16 code units needed (excluding NUL). Writes up to
 * cap - 1 units + NUL if out != NULL and cap > 0. */
static size_t utf8_to_utf16(const char *src, uint16_t *out, size_t cap) {
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)src;
    while (*p) {
        uint32_t cp = 0;
        if (*p < 0x80u) {
            cp = *p++;
        } else if ((*p & 0xE0u) == 0xC0u && (p[1] & 0xC0u) == 0x80u) {
            cp = ((uint32_t)(p[0] & 0x1Fu) << 6) | (uint32_t)(p[1] & 0x3Fu);
            p += 2;
        } else if ((*p & 0xF0u) == 0xE0u && (p[1] & 0xC0u) == 0x80u &&
                   (p[2] & 0xC0u) == 0x80u) {
            cp = ((uint32_t)(p[0] & 0x0Fu) << 12) |
                 ((uint32_t)(p[1] & 0x3Fu) << 6) |
                 (uint32_t)(p[2] & 0x3Fu);
            p += 3;
        } else if ((*p & 0xF8u) == 0xF0u && (p[1] & 0xC0u) == 0x80u &&
                   (p[2] & 0xC0u) == 0x80u && (p[3] & 0xC0u) == 0x80u) {
            cp = ((uint32_t)(p[0] & 0x07u) << 18) |
                 ((uint32_t)(p[1] & 0x3Fu) << 12) |
                 ((uint32_t)(p[2] & 0x3Fu) << 6) |
                 (uint32_t)(p[3] & 0x3Fu);
            p += 4;
        } else {
            cp = 0xFFFDu;
            p++;
        }
        if (cp <= 0xFFFFu) {
            if (out && n + 1u < cap) out[n] = (uint16_t)cp;
            n++;
        } else {
            cp -= 0x10000u;
            uint16_t hi = (uint16_t)(0xD800u + (cp >> 10));
            uint16_t lo = (uint16_t)(0xDC00u + (cp & 0x3FFu));
            if (out && n + 2u < cap) {
                out[n] = hi;
                out[n + 1u] = lo;
            }
            n += 2u;
        }
    }
    if (out && cap > 0) {
        size_t pos = n < cap - 1u ? n : cap - 1u;
        out[pos] = 0;
    }
    return n;
}

static uint32_t rd32_le(const uint8_t *b, size_t off) {
    return (uint32_t)b[off] | ((uint32_t)b[off + 1u] << 8) |
           ((uint32_t)b[off + 2u] << 16) | ((uint32_t)b[off + 3u] << 24);
}

static uint16_t rd16_le(const uint8_t *b, size_t off) {
    return (uint16_t)((uint16_t)b[off] | ((uint16_t)b[off + 1u] << 8));
}

/* ---- global state & handle tables ---------------------------------------- */

#define MAX_HANDLES 64u
#define STORE_HANDLE_BASE  0x54530001u /* 'TS' */
#define MSG_HANDLE_BASE    0x544D0001u /* 'TM' */
#define PROV_HANDLE_BASE   0x43500001u /* 'CP' */
#define HASH_HANDLE_BASE   0x43480001u /* 'CH' */

typedef struct {
    int in_use;
    STACK_OF(X509) *certs;
} store_slot;

typedef struct {
    int in_use;
    PKCS7 *p7;
} msg_slot;

typedef struct {
    int in_use;
    uint32_t guest_addr; /* VirtualAlloc'd CERT_CONTEXT + CERT_INFO + blobs */
    X509 *cert;
    uint32_t store_handle;
} cert_ctx_slot;

typedef struct {
    int in_use;
    uint32_t prov_type;
} prov_slot;

typedef struct {
    int in_use;
    uint32_t alg_id;
    EVP_MD_CTX *ctx;
    int finalized;
    uint8_t digest[EVP_MAX_MD_SIZE];
    unsigned digest_len;
} hash_slot;

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static const d2r_trust_store *g_override_store = NULL;
static d2r_trust_store *g_default_store = NULL;
static time_t g_override_clock = 0;
static d2r_trust_module_path_fn g_mod_path_fn = NULL;

static store_slot    g_stores[MAX_HANDLES];
static msg_slot      g_msgs[MAX_HANDLES];
static cert_ctx_slot g_certs[MAX_HANDLES];
static prov_slot     g_provs[MAX_HANDLES];
static hash_slot     g_hashes[MAX_HANDLES];

static const d2r_trust_store *get_active_store_locked(void) {
    if (g_override_store) return g_override_store;
    if (!g_default_store) {
        g_default_store = d2r_trust_store_new();
        if (g_default_store) {
            (void)d2r_trust_store_add_default_roots(g_default_store);
        }
    }
    return g_default_store;
}

void d2r_trust_env_set_store(const d2r_trust_store *store) {
    pthread_mutex_lock(&g_mu);
    g_override_store = store;
    pthread_mutex_unlock(&g_mu);
}

void d2r_trust_env_set_clock(time_t fixed_now) {
    pthread_mutex_lock(&g_mu);
    g_override_clock = fixed_now;
    pthread_mutex_unlock(&g_mu);
}

void d2r_trust_env_set_module_path_fn(d2r_trust_module_path_fn fn) {
    pthread_mutex_lock(&g_mu);
    g_mod_path_fn = fn;
    pthread_mutex_unlock(&g_mu);
}

void d2r_trust_env_reset(void) {
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < MAX_HANDLES; i++) {
        if (g_stores[i].in_use) {
            sk_X509_pop_free(g_stores[i].certs, X509_free);
            g_stores[i].certs = NULL;
            g_stores[i].in_use = 0;
        }
        if (g_msgs[i].in_use) {
            PKCS7_free(g_msgs[i].p7);
            g_msgs[i].p7 = NULL;
            g_msgs[i].in_use = 0;
        }
        if (g_certs[i].in_use) {
            X509_free(g_certs[i].cert);
            g_certs[i].cert = NULL;
            g_certs[i].guest_addr = 0;
            g_certs[i].in_use = 0;
        }
        g_provs[i].in_use = 0;
        if (g_hashes[i].in_use) {
            EVP_MD_CTX_free(g_hashes[i].ctx);
            g_hashes[i].ctx = NULL;
            g_hashes[i].in_use = 0;
        }
    }
    if (g_default_store) {
        d2r_trust_store_free(g_default_store);
        g_default_store = NULL;
    }
    g_override_store = NULL;
    g_override_clock = 0;
    g_mod_path_fn = NULL;
    pthread_mutex_unlock(&g_mu);
}

/* ---- PE helpers (extract PKCS#7 and RT_VERSION) -------------------------- */

static int extract_pe_pkcs7(const uint8_t *pe, size_t len,
                            const uint8_t **blob_out, size_t *blob_len_out) {
    if (!pe || len < 0x40u || pe[0] != 'M' || pe[1] != 'Z') return -1;
    uint32_t e = rd32_le(pe, 0x3Cu);
    if (e < 0x40u || (uint64_t)e + 24u + 20u > len) return -1;
    if (pe[e] != 'P' || pe[e + 1u] != 'E' || pe[e + 2u] != 0 || pe[e + 3u] != 0)
        return -1;
    uint32_t opt = e + 24u;
    uint16_t magic = rd16_le(pe, opt);
    int plus = (magic == 0x20Bu) ? 1 : (magic == 0x10Bu ? 0 : -1);
    if (plus < 0) return -1;
    uint32_t nrv_off = opt + (plus ? 0x6Cu : 0x5Cu);
    if ((uint64_t)nrv_off + 4u > len) return -1;
    if (rd32_le(pe, nrv_off) < 5u) return -1;
    uint32_t sec_dir = opt + (plus ? 0x70u : 0x60u) + 32u;
    if ((uint64_t)sec_dir + 8u > len) return -1;
    uint32_t cert_off = rd32_le(pe, sec_dir);
    uint32_t cert_size = rd32_le(pe, sec_dir + 4u);
    if (cert_off == 0 || cert_size < 8u || (uint64_t)cert_off + cert_size > len)
        return -1;
    uint64_t pos = cert_off;
    uint64_t end = (uint64_t)cert_off + cert_size;
    while (pos + 8u <= end) {
        uint32_t dw_len = rd32_le(pe, (size_t)pos);
        uint16_t w_rev = rd16_le(pe, (size_t)pos + 4u);
        uint16_t w_type = rd16_le(pe, (size_t)pos + 6u);
        if (dw_len < 8u || pos + dw_len > end) return -1;
        if (w_rev == 0x0200u && w_type == 0x0002u) {
            *blob_out = pe + pos + 8u;
            *blob_len_out = (size_t)(dw_len - 8u);
            return 0;
        }
        pos += ((uint64_t)dw_len + 7u) & ~7ull;
    }
    return -1;
}

static int pe_rva_to_off(const uint8_t *pe, size_t len, uint32_t sec_table,
                         uint16_t nsec, uint32_t rva, uint32_t *off_out) {
    for (uint16_t i = 0; i < nsec; i++) {
        size_t s = (size_t)sec_table + (size_t)i * 40u;
        if (s + 40u > len) return -1;
        uint32_t vsize = rd32_le(pe, s + 8u);
        uint32_t vaddr = rd32_le(pe, s + 12u);
        uint32_t rsize = rd32_le(pe, s + 16u);
        uint32_t raddr = rd32_le(pe, s + 20u);
        uint32_t span = vsize > rsize ? vsize : rsize;
        if (rva >= vaddr && rva < vaddr + span) {
            uint32_t delta = rva - vaddr;
            if (delta >= rsize) return -1;
            *off_out = raddr + delta;
            return 0;
        }
    }
    return -1;
}

/* Locate RT_VERSION (type ID 16) resource data in a PE32/PE32+ image. */
static int extract_pe_rt_version(const uint8_t *pe, size_t len,
                                 const uint8_t **data_out, size_t *size_out) {
    if (!pe || len < 0x40u || pe[0] != 'M' || pe[1] != 'Z') return -1;
    uint32_t e = rd32_le(pe, 0x3Cu);
    if (e < 0x40u || (uint64_t)e + 24u + 20u > len) return -1;
    if (pe[e] != 'P' || pe[e + 1u] != 'E' || pe[e + 2u] != 0 || pe[e + 3u] != 0)
        return -1;
    uint16_t nsec = rd16_le(pe, e + 6u);
    uint16_t optsz = rd16_le(pe, e + 20u);
    uint32_t opt = e + 24u;
    uint32_t sec_table = opt + optsz;
    if ((uint64_t)sec_table + (uint64_t)nsec * 40u > len) return -1;
    uint16_t magic = rd16_le(pe, opt);
    int plus = (magic == 0x20Bu) ? 1 : (magic == 0x10Bu ? 0 : -1);
    if (plus < 0) return -1;
    uint32_t nrv_off = opt + (plus ? 0x6Cu : 0x5Cu);
    if ((uint64_t)nrv_off + 4u > len || rd32_le(pe, nrv_off) < 3u) return -1;
    /* IMAGE_DIRECTORY_ENTRY_RESOURCE = index 2 -> +16 bytes */
    uint32_t rsrc_dir = opt + (plus ? 0x70u : 0x60u) + 16u;
    uint32_t rsrc_rva = rd32_le(pe, rsrc_dir);
    uint32_t rsrc_sz = rd32_le(pe, rsrc_dir + 4u);
    if (rsrc_rva == 0 || rsrc_sz < 16u) return -1;
    uint32_t rsrc_off = 0;
    if (pe_rva_to_off(pe, len, sec_table, nsec, rsrc_rva, &rsrc_off) != 0)
        return -1;
    if ((uint64_t)rsrc_off + 16u > len) return -1;

    /* Level 1: find type ID 16 (RT_VERSION) */
    uint16_t n_named = rd16_le(pe, rsrc_off + 12u);
    uint16_t n_id = rd16_le(pe, rsrc_off + 14u);
    uint32_t l2_sub = 0;
    int found = 0;
    for (uint32_t i = 0; i < (uint32_t)n_id; i++) {
        uint64_t ent = (uint64_t)rsrc_off + 16u + ((uint64_t)n_named + i) * 8u;
        if (ent + 8u > len) return -1;
        uint32_t id = rd32_le(pe, (size_t)ent);
        uint32_t off = rd32_le(pe, (size_t)ent + 4u);
        if (id == 16u && (off & 0x80000000u) != 0) {
            l2_sub = off & 0x7FFFFFFFu;
            found = 1;
            break;
        }
    }
    if (!found) return -1;

    /* Level 2: first name/ID entry -> Level 3 subdir */
    uint64_t l2 = (uint64_t)rsrc_off + l2_sub;
    if (l2 + 16u > len) return -1;
    uint16_t l2_cnt = (uint16_t)(rd16_le(pe, (size_t)l2 + 12u) +
                                 rd16_le(pe, (size_t)l2 + 14u));
    if (l2_cnt == 0 || l2 + 16u + 8u > len) return -1;
    uint32_t l3_off_field = rd32_le(pe, (size_t)l2 + 16u + 4u);
    if ((l3_off_field & 0x80000000u) == 0) return -1;

    /* Level 3: first language entry -> IMAGE_RESOURCE_DATA_ENTRY */
    uint64_t l3 = (uint64_t)rsrc_off + (l3_off_field & 0x7FFFFFFFu);
    if (l3 + 16u > len) return -1;
    uint16_t l3_cnt = (uint16_t)(rd16_le(pe, (size_t)l3 + 12u) +
                                 rd16_le(pe, (size_t)l3 + 14u));
    if (l3_cnt == 0 || l3 + 16u + 8u > len) return -1;
    uint32_t data_ent_off = rd32_le(pe, (size_t)l3 + 16u + 4u);
    if ((data_ent_off & 0x80000000u) != 0) return -1;
    uint64_t de = (uint64_t)rsrc_off + data_ent_off;
    if (de + 16u > len) return -1;
    uint32_t data_rva = rd32_le(pe, (size_t)de);
    uint32_t data_size = rd32_le(pe, (size_t)de + 4u);
    uint32_t data_off = 0;
    if (pe_rva_to_off(pe, len, sec_table, nsec, data_rva, &data_off) != 0)
        return -1;
    if ((uint64_t)data_off + data_size > len || data_size == 0) return -1;
    *data_out = pe + data_off;
    *size_out = data_size;
    return 0;
}

/* ---- WINTRUST.dll (1 shim) ----------------------------------------------- */

static uint32_t map_trust_status_to_hr(d2r_trust_status st) {
    switch (st) {
    case D2R_TRUST_OK:            return WIN_ERROR_SUCCESS;
    case D2R_TRUST_NO_SIGNATURE:  return WIN_TRUST_E_NOSIGNATURE;
    case D2R_TRUST_BAD_DIGEST:    return WIN_TRUST_E_BAD_DIGEST;
    case D2R_TRUST_BAD_SIGNATURE: return WIN_TRUST_E_BAD_DIGEST;
    case D2R_TRUST_UNTRUSTED:     return WIN_CERT_E_UNTRUSTEDROOT;
    case D2R_TRUST_EXPIRED:       return WIN_CERT_E_EXPIRED;
    case D2R_TRUST_WRONG_USAGE:   return WIN_CERT_E_WRONG_USAGE;
    case D2R_TRUST_BAD_FORMAT:    return WIN_TRUST_E_NOSIGNATURE;
    case D2R_TRUST_IO_ERROR:      return WIN_TRUST_E_NOSIGNATURE;
    }
    return WIN_TRUST_E_NOSIGNATURE;
}

/* LONG WinVerifyTrust(HWND hwnd, GUID *pgActionID, LPVOID pWVTData) — 3 args */
static uint32_t sh_WinVerifyTrust(d2r_cpu *c, const uint32_t *a) {
    uint32_t pgActionID = a[1];
    uint32_t pWVTData = a[2];
    if (pgActionID == 0 || pWVTData == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return WIN_E_INVALIDARG;
    }
    if (!guest_can(c->mem, pgActionID, 16u, D2R_PROT_READ) ||
        !guest_can(c->mem, pWVTData, 32u, D2R_PROT_READ)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return WIN_TRUST_E_NOSIGNATURE;
    }
    uint32_t cbStruct = d2r_load32(c->mem, pWVTData, TRUST_ENV_PC);
    if (cbStruct < 32u) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return WIN_E_INVALIDARG;
    }
    uint32_t dwUnionChoice = d2r_load32(c->mem, pWVTData + 0x14u, TRUST_ENV_PC);
    uint32_t pFile = d2r_load32(c->mem, pWVTData + 0x18u, TRUST_ENV_PC);
    uint32_t dwStateAction = d2r_load32(c->mem, pWVTData + 0x1Cu, TRUST_ENV_PC);
    /* WTD_STATEACTION_CLOSE (2) — release state, nothing to verify */
    if (dwStateAction == 2u) {
        d2r_SetLastError(WIN_ERROR_SUCCESS);
        return WIN_ERROR_SUCCESS;
    }
    if (dwUnionChoice != 1u || pFile == 0 ||
        !guest_can(c->mem, pFile, 12u, D2R_PROT_READ)) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return WIN_TRUST_E_NOSIGNATURE;
    }
    uint32_t pwszPath = d2r_load32(c->mem, pFile + 4u, TRUST_ENV_PC);
    uint32_t hFile = d2r_load32(c->mem, pFile + 8u, TRUST_ENV_PC);

    uint8_t *pe_bytes = NULL;
    size_t pe_len = 0;
    if (hFile != 0 && hFile != D2R_INVALID_HANDLE) {
        (void)d2r_SetFilePointer(hFile, 0, NULL, 0u /* FILE_BEGIN */);
        if (!d2r_file_copy_borrowed_tail(hFile, MAX_PE_FILE_BYTES,
                                         &pe_bytes, &pe_len)) {
            d2r_SetLastError(WIN_TRUST_E_NOSIGNATURE);
            return WIN_TRUST_E_NOSIGNATURE;
        }
    } else if (pwszPath != 0) {
        uint16_t wpath[1024];
        if (guest_read_wstr(c->mem, pwszPath, wpath, 1024u) < 0) {
            d2r_SetLastError(WIN_ERROR_NOACCESS);
            return WIN_TRUST_E_NOSIGNATURE;
        }
        if (read_guest_file_w(wpath, &pe_bytes, &pe_len) != 0) {
            d2r_SetLastError(WIN_TRUST_E_NOSIGNATURE);
            return WIN_TRUST_E_NOSIGNATURE;
        }
    } else {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return WIN_TRUST_E_NOSIGNATURE;
    }

    d2r_trust_result res;
    pthread_mutex_lock(&g_mu);
    const d2r_trust_store *store = get_active_store_locked();
    time_t now = g_override_clock ? g_override_clock : time(NULL);
    (void)d2r_authenticode_verify(pe_bytes, pe_len, store, now, &res);
    pthread_mutex_unlock(&g_mu);
    free(pe_bytes);

    uint32_t hr = map_trust_status_to_hr(res.status);
    d2r_SetLastError(hr);
    return hr;
}

/* ---- CRYPT32.dll (9 shims) ----------------------------------------------- */

/* Convert an OpenSSL ASN1_INTEGER serial number to Win32 little-endian bytes.
 * Returns byte length, or -1 on error. */
static int serial_to_le(const ASN1_INTEGER *serial, uint8_t *out, size_t cap) {
    if (!serial || !out || cap == 0) return -1;
    BIGNUM *bn = ASN1_INTEGER_to_BN(serial, NULL);
    if (!bn) return -1;
    int n = BN_num_bytes(bn);
    if (n == 0) {
        out[0] = 0;
        BN_free(bn);
        return 1;
    }
    if ((size_t)n > cap) {
        BN_free(bn);
        return -1;
    }
    uint8_t be[64];
    if ((size_t)n > sizeof be) {
        BN_free(bn);
        return -1;
    }
    BN_bn2bin(bn, be);
    for (int i = 0; i < n; i++) out[i] = be[n - 1 - i];
    BN_free(bn);
    return n;
}

/* BOOL CryptQueryObject(dwObjectType, pvObject, dwExpectedContentTypeFlags,
 *   dwExpectedFormatTypeFlags, dwFlags, pdwMsgAndCertEncodingType,
 *   pdwContentType, pdwFormatType, phCertStore, phMsg, ppvContext) — 11 args */
static uint32_t sh_CryptQueryObject(d2r_cpu *c, const uint32_t *a) {
    uint32_t dwObjectType = a[0];
    uint32_t pvObject = a[1];
    uint32_t pdwEnc = a[5], pdwCT = a[6], pdwFT = a[7];
    uint32_t phStore = a[8], phMsg = a[9], ppvCtx = a[10];

    for (uint32_t i = 5u; i <= 10u; i++) {
        if (a[i] && !guest_can(c->mem, a[i], 4u, D2R_PROT_WRITE)) {
            d2r_SetLastError(WIN_ERROR_NOACCESS);
            return 0;
        }
    }
    for (uint32_t i = 5u; i <= 10u; i++) {
        if (a[i]) d2r_store32(c->mem, a[i], 0u, TRUST_ENV_PC);
    }
    if (dwObjectType != WIN_CERT_QUERY_OBJECT_FILE || pvObject == 0) {
        d2r_SetLastError(WIN_CRYPT_E_NO_MATCH);
        return 0;
    }
    uint16_t wpath[1024];
    if (guest_read_wstr(c->mem, pvObject, wpath, 1024u) < 0) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    uint8_t *pe_bytes = NULL;
    size_t pe_len = 0;
    if (read_guest_file_w(wpath, &pe_bytes, &pe_len) != 0) {
        d2r_SetLastError(WIN_CRYPT_E_NO_MATCH);
        return 0;
    }
    const uint8_t *blob = NULL;
    size_t blob_len = 0;
    if (extract_pe_pkcs7(pe_bytes, pe_len, &blob, &blob_len) != 0) {
        free(pe_bytes);
        d2r_SetLastError(WIN_CRYPT_E_NO_MATCH);
        return 0;
    }
    const unsigned char *p = blob;
    ERR_clear_error();
    PKCS7 *p7 = d2i_PKCS7(NULL, &p, (long)blob_len);
    free(pe_bytes);
    if (!p7 || !PKCS7_type_is_signed(p7) || !p7->d.sign) {
        PKCS7_free(p7);
        d2r_SetLastError(WIN_CRYPT_E_NO_MATCH);
        return 0;
    }

    uint32_t h_store = 0, h_msg = 0;
    pthread_mutex_lock(&g_mu);
    if (phStore) {
        int sidx = -1;
        for (int i = 0; i < (int)MAX_HANDLES; i++) {
            if (!g_stores[i].in_use) { sidx = i; break; }
        }
        if (sidx < 0) {
            pthread_mutex_unlock(&g_mu);
            PKCS7_free(p7);
            d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        STACK_OF(X509) *copy = sk_X509_new_null();
        if (copy && p7->d.sign->cert) {
            int nc = sk_X509_num(p7->d.sign->cert);
            for (int i = 0; i < nc; i++) {
                X509 *x = sk_X509_value(p7->d.sign->cert, i);
                if (x && X509_up_ref(x) == 1) sk_X509_push(copy, x);
            }
        }
        g_stores[sidx].in_use = 1;
        g_stores[sidx].certs = copy;
        h_store = STORE_HANDLE_BASE + (uint32_t)sidx;
    }
    if (phMsg) {
        int midx = -1;
        for (int i = 0; i < (int)MAX_HANDLES; i++) {
            if (!g_msgs[i].in_use) { midx = i; break; }
        }
        if (midx < 0) {
            if (h_store) {
                uint32_t si = h_store - STORE_HANDLE_BASE;
                sk_X509_pop_free(g_stores[si].certs, X509_free);
                g_stores[si].certs = NULL;
                g_stores[si].in_use = 0;
            }
            pthread_mutex_unlock(&g_mu);
            PKCS7_free(p7);
            d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        g_msgs[midx].in_use = 1;
        g_msgs[midx].p7 = p7;
        h_msg = MSG_HANDLE_BASE + (uint32_t)midx;
    } else {
        PKCS7_free(p7);
    }
    pthread_mutex_unlock(&g_mu);

    if (pdwEnc) d2r_store32(c->mem, pdwEnc,
                            WIN_X509_ASN_ENCODING | WIN_PKCS_7_ASN_ENCODING,
                            TRUST_ENV_PC);
    if (pdwCT)  d2r_store32(c->mem, pdwCT,
                            WIN_CERT_QUERY_CONTENT_PKCS7_SIGNED_EMBED,
                            TRUST_ENV_PC);
    if (pdwFT)  d2r_store32(c->mem, pdwFT, WIN_CERT_QUERY_FORMAT_BINARY,
                            TRUST_ENV_PC);
    if (phStore) d2r_store32(c->mem, phStore, h_store, TRUST_ENV_PC);
    if (phMsg)   d2r_store32(c->mem, phMsg, h_msg, TRUST_ENV_PC);
    if (ppvCtx)  d2r_store32(c->mem, ppvCtx, 0u, TRUST_ENV_PC);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* BOOL CryptMsgGetParam(hCryptMsg, dwParamType, dwIndex, pvData, pcbData) — 5 args */
static uint32_t sh_CryptMsgGetParam(d2r_cpu *c, const uint32_t *a) {
    uint32_t hMsg = a[0];
    uint32_t dwParamType = a[1];
    uint32_t dwIndex = a[2];
    uint32_t pvData = a[3];
    uint32_t pcbData = a[4];

    if (pcbData == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, pcbData, 4u, D2R_PROT_READ | D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    if (hMsg < MSG_HANDLE_BASE || hMsg >= MSG_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (dwParamType != WIN_CMSG_SIGNER_INFO_PARAM) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }

    uint8_t *issuer_der = NULL;
    int issuer_len = 0;
    uint8_t serial_le[64];
    int serial_len = 0;

    pthread_mutex_lock(&g_mu);
    msg_slot *ms = &g_msgs[hMsg - MSG_HANDLE_BASE];
    if (!ms->in_use || !ms->p7 || !ms->p7->d.sign || !ms->p7->d.sign->signer_info ||
        (int)dwIndex >= sk_PKCS7_SIGNER_INFO_num(ms->p7->d.sign->signer_info)) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    PKCS7_SIGNER_INFO *si = sk_PKCS7_SIGNER_INFO_value(ms->p7->d.sign->signer_info,
                                                       (int)dwIndex);
    if (!si || !si->issuer_and_serial) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_INVALID_DATA);
        return 0;
    }
    issuer_len = i2d_X509_NAME(si->issuer_and_serial->issuer, &issuer_der);
    serial_len = serial_to_le(si->issuer_and_serial->serial, serial_le,
                              sizeof serial_le);
    pthread_mutex_unlock(&g_mu);

    if (issuer_len <= 0 || !issuer_der || serial_len <= 0) {
        OPENSSL_free(issuer_der);
        d2r_SetLastError(WIN_ERROR_INVALID_DATA);
        return 0;
    }

    /* 32-bit CMSG_SIGNER_INFO is 0x34 bytes, followed by issuer DER + serial LE */
    uint32_t hdr_sz = 0x34u;
    uint32_t needed = hdr_sz + (uint32_t)issuer_len + (uint32_t)serial_len;
    if (pvData == 0) {
        d2r_store32(c->mem, pcbData, needed, TRUST_ENV_PC);
        OPENSSL_free(issuer_der);
        d2r_SetLastError(WIN_ERROR_SUCCESS);
        return 1u;
    }
    uint32_t cap = d2r_load32(c->mem, pcbData, TRUST_ENV_PC);
    if (cap < needed) {
        d2r_store32(c->mem, pcbData, needed, TRUST_ENV_PC);
        OPENSSL_free(issuer_der);
        d2r_SetLastError(WIN_ERROR_MORE_DATA);
        return 0;
    }
    if (!guest_can(c->mem, pvData, needed, D2R_PROT_WRITE)) {
        OPENSSL_free(issuer_der);
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    uint8_t zero_hdr[0x34];
    memset(zero_hdr, 0, sizeof zero_hdr);
    (void)guest_write_bytes(c->mem, pvData, zero_hdr, hdr_sz);

    uint32_t issuer_va = pvData + hdr_sz;
    uint32_t serial_va = issuer_va + (uint32_t)issuer_len;
    (void)guest_write_bytes(c->mem, issuer_va, issuer_der, (uint32_t)issuer_len);
    (void)guest_write_bytes(c->mem, serial_va, serial_le, (uint32_t)serial_len);
    OPENSSL_free(issuer_der);

    d2r_store32(c->mem, pvData + 0x00u, 1u, TRUST_ENV_PC); /* dwVersion */
    d2r_store32(c->mem, pvData + 0x04u, (uint32_t)issuer_len, TRUST_ENV_PC);
    d2r_store32(c->mem, pvData + 0x08u, issuer_va, TRUST_ENV_PC);
    d2r_store32(c->mem, pvData + 0x0Cu, (uint32_t)serial_len, TRUST_ENV_PC);
    d2r_store32(c->mem, pvData + 0x10u, serial_va, TRUST_ENV_PC);
    d2r_store32(c->mem, pcbData, needed, TRUST_ENV_PC);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* Populate a real guest-memory CERT_CONTEXT + CERT_INFO + blobs so callers
 * that dereference pCertContext->pCertInfo->SubjectPublicKeyInfo.PublicKey
 * (CheckRevision.dll) work natively alongside CertGetNameStringW (Game.exe). */
static uint32_t alloc_guest_cert_context(d2r_memory *mem, X509 *cert,
                                         uint32_t hStore) {
    uint8_t *cert_der = NULL, *iss_der = NULL, *subj_der = NULL;
    int cert_len = i2d_X509(cert, &cert_der);
    int iss_len = i2d_X509_NAME(X509_get_issuer_name(cert), &iss_der);
    int subj_len = i2d_X509_NAME(X509_get_subject_name(cert), &subj_der);
    uint8_t ser_le[64];
    int ser_len = serial_to_le(X509_get0_serialNumber(cert), ser_le, sizeof ser_le);
    const ASN1_BIT_STRING *pub_bs = X509_get0_pubkey_bitstr(cert);
    const uint8_t *pub_data = pub_bs ? ASN1_STRING_get0_data(pub_bs) : NULL;
    size_t pub_len = pub_bs ? asn1_str_len(pub_bs) : 0u;

    if (cert_len <= 0 || iss_len <= 0 || subj_len <= 0 || ser_len <= 0) {
        OPENSSL_free(cert_der);
        OPENSSL_free(iss_der);
        OPENSSL_free(subj_der);
        return 0;
    }

    /* Layout: CERT_CONTEXT (0x14) + pad(0x0c) + CERT_INFO (0x70) + blobs */
    uint32_t off_info = 0x20u;
    uint32_t off_cert = off_info + 0x70u;
    uint32_t off_iss  = off_cert + (uint32_t)cert_len;
    uint32_t off_subj = off_iss + (uint32_t)iss_len;
    uint32_t off_ser  = off_subj + (uint32_t)subj_len;
    uint32_t off_pub  = off_ser + (uint32_t)ser_len;
    uint32_t total    = off_pub + (uint32_t)pub_len;

    uint32_t base = d2r_VirtualAlloc(mem, 0u, total,
                                     D2R_MEM_COMMIT | D2R_MEM_RESERVE,
                                     D2R_PAGE_READWRITE);
    if (base == 0) {
        OPENSSL_free(cert_der);
        OPENSSL_free(iss_der);
        OPENSSL_free(subj_der);
        return 0;
    }
    uint8_t zeros[0x90];
    memset(zeros, 0, sizeof zeros);
    (void)guest_write_bytes(mem, base, zeros, 0x90u);
    (void)guest_write_bytes(mem, base + off_cert, cert_der, (uint32_t)cert_len);
    (void)guest_write_bytes(mem, base + off_iss, iss_der, (uint32_t)iss_len);
    (void)guest_write_bytes(mem, base + off_subj, subj_der, (uint32_t)subj_len);
    (void)guest_write_bytes(mem, base + off_ser, ser_le, (uint32_t)ser_len);
    if (pub_data && pub_len > 0) {
        (void)guest_write_bytes(mem, base + off_pub, pub_data, (uint32_t)pub_len);
    }
    OPENSSL_free(cert_der);
    OPENSSL_free(iss_der);
    OPENSSL_free(subj_der);

    /* CERT_CONTEXT */
    d2r_store32(mem, base + 0x00u, WIN_X509_ASN_ENCODING, TRUST_ENV_PC);
    d2r_store32(mem, base + 0x04u, base + off_cert, TRUST_ENV_PC);
    d2r_store32(mem, base + 0x08u, (uint32_t)cert_len, TRUST_ENV_PC);
    d2r_store32(mem, base + 0x0Cu, base + off_info, TRUST_ENV_PC);
    d2r_store32(mem, base + 0x10u, hStore, TRUST_ENV_PC);

    /* CERT_INFO */
    uint32_t ci = base + off_info;
    d2r_store32(mem, ci + 0x00u, 2u, TRUST_ENV_PC); /* CERT_V3 */
    d2r_store32(mem, ci + 0x04u, (uint32_t)ser_len, TRUST_ENV_PC);
    d2r_store32(mem, ci + 0x08u, base + off_ser, TRUST_ENV_PC);
    d2r_store32(mem, ci + 0x18u, (uint32_t)iss_len, TRUST_ENV_PC);
    d2r_store32(mem, ci + 0x1Cu, base + off_iss, TRUST_ENV_PC);
    d2r_store32(mem, ci + 0x30u, (uint32_t)subj_len, TRUST_ENV_PC);
    d2r_store32(mem, ci + 0x34u, base + off_subj, TRUST_ENV_PC);
    /* SubjectPublicKeyInfo.PublicKey (CRYPT_BIT_BLOB at +0x44) */
    d2r_store32(mem, ci + 0x44u, (uint32_t)pub_len, TRUST_ENV_PC);
    d2r_store32(mem, ci + 0x48u, pub_len ? (base + off_pub) : 0u, TRUST_ENV_PC);
    d2r_store32(mem, ci + 0x4Cu, 0u, TRUST_ENV_PC);
    return base;
}

/* PCCERT_CONTEXT CertFindCertificateInStore(hCertStore, dwCertEncodingType,
 *   dwFindFlags, dwFindType, pvFindPara, pPrevCertContext) — 6 args */
static uint32_t sh_CertFindCertificateInStore(d2r_cpu *c, const uint32_t *a) {
    uint32_t hStore = a[0];
    uint32_t dwFindType = a[3];
    uint32_t pvFindPara = a[4];
    uint32_t pPrev = a[5];

    if (hStore < STORE_HANDLE_BASE || hStore >= STORE_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_CRYPT_E_NOT_FOUND);
        return 0;
    }

    uint8_t want_ser[64];
    uint32_t want_ser_len = 0;
    uint8_t *want_iss = NULL;
    uint32_t want_iss_len = 0;

    if (dwFindType == WIN_CERT_FIND_SUBJECT_CERT) {
        if (pvFindPara == 0 || !guest_can(c->mem, pvFindPara, 0x20u, D2R_PROT_READ)) {
            d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
            return 0;
        }
        want_ser_len = d2r_load32(c->mem, pvFindPara + 0x04u, TRUST_ENV_PC);
        uint32_t ser_va = d2r_load32(c->mem, pvFindPara + 0x08u, TRUST_ENV_PC);
        want_iss_len = d2r_load32(c->mem, pvFindPara + 0x18u, TRUST_ENV_PC);
        uint32_t iss_va = d2r_load32(c->mem, pvFindPara + 0x1Cu, TRUST_ENV_PC);
        if (want_ser_len == 0 || want_ser_len > sizeof want_ser ||
            want_iss_len == 0 || want_iss_len > 65536u) {
            d2r_SetLastError(WIN_CRYPT_E_NOT_FOUND);
            return 0;
        }
        if (guest_read_bytes(c->mem, ser_va, want_ser, want_ser_len) != 0) {
            d2r_SetLastError(WIN_ERROR_NOACCESS);
            return 0;
        }
        want_iss = malloc(want_iss_len);
        if (!want_iss) {
            d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        if (guest_read_bytes(c->mem, iss_va, want_iss, want_iss_len) != 0) {
            free(want_iss);
            d2r_SetLastError(WIN_ERROR_NOACCESS);
            return 0;
        }
    } else if (dwFindType != WIN_CERT_FIND_ANY) {
        d2r_SetLastError(WIN_CRYPT_E_NOT_FOUND);
        return 0;
    }

    X509 *matched = NULL;
    pthread_mutex_lock(&g_mu);
    /* Free pPrev if caller passed one (Win32 CertFindCertificateInStore contract) */
    int start_idx = 0;
    if (pPrev != 0) {
        for (uint32_t i = 0; i < MAX_HANDLES; i++) {
            if (g_certs[i].in_use && g_certs[i].guest_addr == pPrev) {
                X509_free(g_certs[i].cert);
                g_certs[i].cert = NULL;
                g_certs[i].in_use = 0;
                (void)d2r_VirtualFree(c->mem, pPrev, 0u, D2R_MEM_RELEASE);
                start_idx = 1;
                break;
            }
        }
    }
    store_slot *ss = &g_stores[hStore - STORE_HANDLE_BASE];
    if (ss->in_use && ss->certs) {
        int nc = sk_X509_num(ss->certs);
        for (int i = start_idx; i < nc; i++) {
            X509 *x = sk_X509_value(ss->certs, i);
            if (!x) continue;
            if (dwFindType == WIN_CERT_FIND_ANY) {
                matched = x;
                break;
            }
            uint8_t xser[64];
            int xser_len = serial_to_le(X509_get0_serialNumber(x), xser, sizeof xser);
            if (xser_len != (int)want_ser_len || memcmp(xser, want_ser, want_ser_len) != 0)
                continue;
            uint8_t *xiss = NULL;
            int xiss_len = i2d_X509_NAME(X509_get_issuer_name(x), &xiss);
            int iss_eq = (xiss_len == (int)want_iss_len && xiss &&
                          memcmp(xiss, want_iss, want_iss_len) == 0);
            OPENSSL_free(xiss);
            if (iss_eq) {
                matched = x;
                break;
            }
        }
    }
    if (matched && X509_up_ref(matched) != 1) matched = NULL;
    pthread_mutex_unlock(&g_mu);
    free(want_iss);

    if (!matched) {
        d2r_SetLastError(WIN_CRYPT_E_NOT_FOUND);
        return 0;
    }

    uint32_t guest_ctx = alloc_guest_cert_context(c->mem, matched, hStore);
    if (guest_ctx == 0) {
        X509_free(matched);
        d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }

    pthread_mutex_lock(&g_mu);
    int cidx = -1;
    for (int i = 0; i < (int)MAX_HANDLES; i++) {
        if (!g_certs[i].in_use) { cidx = i; break; }
    }
    if (cidx < 0) {
        pthread_mutex_unlock(&g_mu);
        X509_free(matched);
        (void)d2r_VirtualFree(c->mem, guest_ctx, 0u, D2R_MEM_RELEASE);
        d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    g_certs[cidx].in_use = 1;
    g_certs[cidx].guest_addr = guest_ctx;
    g_certs[cidx].cert = matched;
    g_certs[cidx].store_handle = hStore;
    pthread_mutex_unlock(&g_mu);

    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return guest_ctx;
}

static int x509_name_attr_utf8(const X509_NAME *name, const char *oid,
                               char *out, size_t cap) {
    if (!name || !oid || !out || cap == 0) return 0;
    out[0] = '\0';
    ASN1_OBJECT *obj = OBJ_txt2obj(oid, 1);
    if (!obj) return 0;
    int idx = X509_NAME_get_index_by_OBJ(name, obj, -1);
    ASN1_OBJECT_free(obj);
    if (idx < 0) return 0;
    const X509_NAME_ENTRY *ent = X509_NAME_get_entry(name, idx);
    if (!ent) return 0;
    const ASN1_STRING *data = X509_NAME_ENTRY_get_data(ent);
    if (!data) return 0;
    unsigned char *utf8 = NULL;
    int len = ASN1_STRING_to_UTF8(&utf8, data);
    if (len < 0 || !utf8) return 0;
    size_t copy = (size_t)len < cap - 1u ? (size_t)len : cap - 1u;
    memcpy(out, utf8, copy);
    out[copy] = '\0';
    OPENSSL_free(utf8);
    return 1;
}

/* DWORD CertGetNameStringW(pCertContext, dwType, dwFlags, pvTypePara,
 *                          pszNameString, cchNameString) — 6 args */
static uint32_t sh_CertGetNameStringW(d2r_cpu *c, const uint32_t *a) {
    uint32_t pCtx = a[0];
    uint32_t dwType = a[1];
    uint32_t dwFlags = a[2];
    uint32_t pvTypePara = a[3];
    uint32_t pszName = a[4];
    uint32_t cchName = a[5];

    if (pCtx == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }

    X509 *cert = NULL;
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < MAX_HANDLES; i++) {
        if (g_certs[i].in_use && g_certs[i].guest_addr == pCtx) {
            cert = g_certs[i].cert;
            if (cert && X509_up_ref(cert) != 1) cert = NULL;
            break;
        }
    }
    pthread_mutex_unlock(&g_mu);

    if (!cert) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }

    const X509_NAME *name = (dwFlags & WIN_CERT_NAME_ISSUER_FLAG)
                                ? X509_get_issuer_name(cert)
                                : X509_get_subject_name(cert);
    char utf8[512];
    utf8[0] = '\0';
    if (name) {
        if (dwType == WIN_CERT_NAME_ATTR_TYPE) {
            char oid[128];
            if (pvTypePara != 0 &&
                guest_read_cstr(c->mem, pvTypePara, oid, sizeof oid) > 0) {
                (void)x509_name_attr_utf8(name, oid, utf8, sizeof utf8);
            } else {
                (void)x509_name_attr_utf8(name, "2.5.4.3", utf8, sizeof utf8);
            }
        } else if (dwType == WIN_CERT_NAME_SIMPLE_DISPLAY_TYPE ||
                   dwType == WIN_CERT_NAME_FRIENDLY_DISPLAY_TYPE) {
            if (!x509_name_attr_utf8(name, "2.5.4.3", utf8, sizeof utf8)) {
                if (!x509_name_attr_utf8(name, "2.5.4.11", utf8, sizeof utf8)) {
                    (void)x509_name_attr_utf8(name, "2.5.4.10", utf8, sizeof utf8);
                }
            }
        } else if (dwType == WIN_CERT_NAME_EMAIL_TYPE) {
            (void)x509_name_attr_utf8(name, "1.2.840.113549.1.9.1", utf8, sizeof utf8);
        } else if (dwType == WIN_CERT_NAME_RDN_TYPE) {
            BIO *bio = BIO_new(BIO_s_mem());
            if (bio) {
                if (X509_NAME_print_ex(bio, name, 0,
                                       XN_FLAG_RFC2253 & ~ASN1_STRFLGS_ESC_MSB) >= 0) {
                    char *p = NULL;
                    long n = BIO_get_mem_data(bio, &p);
                    if (p && n > 0) {
                        size_t cp = (size_t)n < sizeof utf8 - 1u ? (size_t)n
                                                                 : sizeof utf8 - 1u;
                        memcpy(utf8, p, cp);
                        utf8[cp] = '\0';
                    }
                }
                BIO_free(bio);
            }
        }
    }
    X509_free(cert);

    uint16_t wbuf[512];
    size_t wlen = utf8_to_utf16(utf8, wbuf, 512u);
    if (wlen >= 512u) wlen = 511u;
    uint32_t needed = (uint32_t)(wlen + 1u); /* includes NUL */

    if (pszName == 0 || cchName == 0) {
        d2r_SetLastError(WIN_ERROR_SUCCESS);
        return needed;
    }
    uint32_t to_write = needed < cchName ? needed : cchName;
    if (!guest_can(c->mem, pszName, to_write * 2u, D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    for (uint32_t i = 0; i + 1u < to_write; i++) {
        d2r_store16(c->mem, pszName + i * 2u, wbuf[i], TRUST_ENV_PC);
    }
    d2r_store16(c->mem, pszName + (to_write - 1u) * 2u, 0u, TRUST_ENV_PC);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return to_write;
}

/* BOOL CertFreeCertificateContext(pCertContext) — 1 arg */
static uint32_t sh_CertFreeCertificateContext(d2r_cpu *c, const uint32_t *a) {
    uint32_t pCtx = a[0];
    if (pCtx == 0) return 1u;
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < MAX_HANDLES; i++) {
        if (g_certs[i].in_use && g_certs[i].guest_addr == pCtx) {
            X509_free(g_certs[i].cert);
            g_certs[i].cert = NULL;
            g_certs[i].guest_addr = 0;
            g_certs[i].in_use = 0;
            (void)d2r_VirtualFree(c->mem, pCtx, 0u, D2R_MEM_RELEASE);
            break;
        }
    }
    pthread_mutex_unlock(&g_mu);
    return 1u;
}

/* BOOL CertCloseStore(hCertStore, dwFlags) — 2 args */
static uint32_t sh_CertCloseStore(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t hStore = a[0];
    if (hStore == 0) return 1u;
    if (hStore < STORE_HANDLE_BASE || hStore >= STORE_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    store_slot *ss = &g_stores[hStore - STORE_HANDLE_BASE];
    if (!ss->in_use) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    sk_X509_pop_free(ss->certs, X509_free);
    ss->certs = NULL;
    ss->in_use = 0;
    pthread_mutex_unlock(&g_mu);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* BOOL CryptMsgClose(hCryptMsg) — 1 arg */
static uint32_t sh_CryptMsgClose(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t hMsg = a[0];
    if (hMsg == 0) return 1u;
    if (hMsg < MSG_HANDLE_BASE || hMsg >= MSG_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    msg_slot *ms = &g_msgs[hMsg - MSG_HANDLE_BASE];
    if (!ms->in_use) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    PKCS7_free(ms->p7);
    ms->p7 = NULL;
    ms->in_use = 0;
    pthread_mutex_unlock(&g_mu);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* BOOL CryptBinaryToStringW(pbBinary, cbBinary, dwFlags, pszString, pcchString) — 5 args */
static uint32_t sh_CryptBinaryToStringW(d2r_cpu *c, const uint32_t *a) {
    static const char k_b64[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static const char k_hex[] = "0123456789abcdef";

    uint32_t pbBin = a[0];
    uint32_t cbBin = a[1];
    uint32_t dwFlags = a[2];
    uint32_t pszStr = a[3];
    uint32_t pcchStr = a[4];

    if (pcchStr == 0 || (cbBin > 0 && pbBin == 0)) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, pcchStr, 4u, D2R_PROT_READ | D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    if (cbBin > 16u * 1024u * 1024u) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint8_t *in = NULL;
    if (cbBin > 0) {
        in = malloc(cbBin);
        if (!in) {
            d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
            return 0;
        }
        if (guest_read_bytes(c->mem, pbBin, in, cbBin) != 0) {
            free(in);
            d2r_SetLastError(WIN_ERROR_NOACCESS);
            return 0;
        }
    }

    uint32_t fmt = dwFlags & 0x0FFFFFFFu;
    int nocrlf = (dwFlags & WIN_CRYPT_STRING_NOCRLF) != 0;
    int nocr = (dwFlags & WIN_CRYPT_STRING_NOCR) != 0;
    const char *eol = nocrlf ? "" : (nocr ? "\n" : "\r\n");
    size_t eol_len = strlen(eol);

    /* Worst-case output length */
    size_t max_out = (size_t)cbBin * 4u + 64u;
    char *out = malloc(max_out);
    if (!out) {
        free(in);
        d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    size_t n = 0;

    if (fmt == WIN_CRYPT_STRING_BASE64 || fmt == WIN_CRYPT_STRING_BASE64HEADER) {
        size_t col = 0;
        for (uint32_t i = 0; i < cbBin; i += 3u) {
            uint32_t v = (uint32_t)in[i] << 16;
            if (i + 1u < cbBin) v |= (uint32_t)in[i + 1u] << 8;
            if (i + 2u < cbBin) v |= (uint32_t)in[i + 2u];
            out[n++] = k_b64[(v >> 18) & 63u];
            out[n++] = k_b64[(v >> 12) & 63u];
            out[n++] = (i + 1u < cbBin) ? k_b64[(v >> 6) & 63u] : '=';
            out[n++] = (i + 2u < cbBin) ? k_b64[v & 63u] : '=';
            col += 4u;
            if (!nocrlf && col >= 64u) {
                memcpy(out + n, eol, eol_len);
                n += eol_len;
                col = 0;
            }
        }
        if (!nocrlf && (col > 0 || cbBin == 0)) {
            memcpy(out + n, eol, eol_len);
            n += eol_len;
        }
    } else if (fmt == WIN_CRYPT_STRING_HEXRAW) {
        for (uint32_t i = 0; i < cbBin; i++) {
            out[n++] = k_hex[in[i] >> 4];
            out[n++] = k_hex[in[i] & 0x0Fu];
        }
        if (!nocrlf) {
            memcpy(out + n, eol, eol_len);
            n += eol_len;
        }
    } else if (fmt == WIN_CRYPT_STRING_HEX) {
        for (uint32_t i = 0; i < cbBin; i++) {
            if (i > 0 && (i % 16u) == 0 && !nocrlf) {
                memcpy(out + n, eol, eol_len);
                n += eol_len;
            } else if (i > 0) {
                out[n++] = ' ';
            }
            out[n++] = k_hex[in[i] >> 4];
            out[n++] = k_hex[in[i] & 0x0Fu];
        }
        if (!nocrlf) {
            memcpy(out + n, eol, eol_len);
            n += eol_len;
        }
    } else {
        free(out);
        free(in);
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    free(in);

    uint32_t needed_with_nul = (uint32_t)(n + 1u);
    if (pszStr == 0) {
        d2r_store32(c->mem, pcchStr, needed_with_nul, TRUST_ENV_PC);
        free(out);
        d2r_SetLastError(WIN_ERROR_SUCCESS);
        return 1u;
    }
    uint32_t cap = d2r_load32(c->mem, pcchStr, TRUST_ENV_PC);
    if (cap < needed_with_nul) {
        d2r_store32(c->mem, pcchStr, needed_with_nul, TRUST_ENV_PC);
        free(out);
        d2r_SetLastError(WIN_ERROR_MORE_DATA);
        return 0;
    }
    if (!guest_can(c->mem, pszStr, needed_with_nul * 2u, D2R_PROT_WRITE)) {
        free(out);
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    for (size_t i = 0; i < n; i++) {
        d2r_store16(c->mem, pszStr + (uint32_t)i * 2u, (uint16_t)(unsigned char)out[i],
                    TRUST_ENV_PC);
    }
    d2r_store16(c->mem, pszStr + (uint32_t)n * 2u, 0u, TRUST_ENV_PC);
    /* Win32: on output, *pcchString receives count EXCLUDING NUL */
    d2r_store32(c->mem, pcchStr, (uint32_t)n, TRUST_ENV_PC);
    free(out);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

static int b64_val(int ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
}

static int hex_val(int ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

/* BOOL CryptStringToBinaryW(pszString, cchString, dwFlags, pbBinary,
 *                           pcbBinary, pdwSkip, pdwFlags) — 7 args */
static uint32_t sh_CryptStringToBinaryW(d2r_cpu *c, const uint32_t *a) {
    uint32_t pszStr = a[0];
    uint32_t cchStr = a[1];
    uint32_t dwFlags = a[2];
    uint32_t pbBin = a[3];
    uint32_t pcbBin = a[4];
    uint32_t pdwSkip = a[5];
    uint32_t pdwFlags = a[6];

    if (pszStr == 0 || pcbBin == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, pcbBin, 4u, D2R_PROT_READ | D2R_PROT_WRITE) ||
        (pdwSkip && !guest_can(c->mem, pdwSkip, 4u, D2R_PROT_WRITE)) ||
        (pdwFlags && !guest_can(c->mem, pdwFlags, 4u, D2R_PROT_WRITE))) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    /* Measure if cchStr == 0 */
    uint32_t slen = cchStr;
    if (slen == 0) {
        while (slen < 16u * 1024u * 1024u) {
            if (!guest_can(c->mem, pszStr + slen * 2u, 2u, D2R_PROT_READ)) {
                d2r_SetLastError(WIN_ERROR_NOACCESS);
                return 0;
            }
            if (d2r_load16(c->mem, pszStr + slen * 2u, TRUST_ENV_PC) == 0) break;
            slen++;
        }
    } else if (!guest_can(c->mem, pszStr, slen * 2u, D2R_PROT_READ)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }

    uint8_t *out = malloc((size_t)slen + 1u);
    if (!out) {
        d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    size_t n = 0;
    uint32_t used_fmt = dwFlags;
    int is_hex = (dwFlags == WIN_CRYPT_STRING_HEX ||
                  dwFlags == WIN_CRYPT_STRING_HEXRAW ||
                  dwFlags == WIN_CRYPT_STRING_HEX_ANY);
    if (is_hex) {
        int hi = -1;
        for (uint32_t i = 0; i < slen; i++) {
            uint16_t ch = d2r_load16(c->mem, pszStr + i * 2u, TRUST_ENV_PC);
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') continue;
            int v = hex_val((int)ch);
            if (v < 0) {
                free(out);
                d2r_SetLastError(WIN_ERROR_INVALID_DATA);
                return 0;
            }
            if (hi < 0) {
                hi = v;
            } else {
                out[n++] = (uint8_t)((hi << 4) | v);
                hi = -1;
            }
        }
        if (hi >= 0) {
            free(out);
            d2r_SetLastError(WIN_ERROR_INVALID_DATA);
            return 0;
        }
        used_fmt = WIN_CRYPT_STRING_HEXRAW;
    } else {
        uint32_t acc = 0;
        int bits = 0;
        for (uint32_t i = 0; i < slen; i++) {
            uint16_t ch = d2r_load16(c->mem, pszStr + i * 2u, TRUST_ENV_PC);
            if (ch == '=') break;
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') continue;
            int v = b64_val((int)ch);
            if (v < 0) {
                free(out);
                d2r_SetLastError(WIN_ERROR_INVALID_DATA);
                return 0;
            }
            acc = (acc << 6) | (uint32_t)v;
            bits += 6;
            if (bits >= 8) {
                bits -= 8;
                out[n++] = (uint8_t)((acc >> bits) & 0xFFu);
            }
        }
        used_fmt = WIN_CRYPT_STRING_BASE64;
    }

    if (pbBin == 0) {
        d2r_store32(c->mem, pcbBin, (uint32_t)n, TRUST_ENV_PC);
        if (pdwSkip)  d2r_store32(c->mem, pdwSkip, 0u, TRUST_ENV_PC);
        if (pdwFlags) d2r_store32(c->mem, pdwFlags, used_fmt, TRUST_ENV_PC);
        free(out);
        d2r_SetLastError(WIN_ERROR_SUCCESS);
        return 1u;
    }
    uint32_t cap = d2r_load32(c->mem, pcbBin, TRUST_ENV_PC);
    if (cap < (uint32_t)n) {
        d2r_store32(c->mem, pcbBin, (uint32_t)n, TRUST_ENV_PC);
        free(out);
        d2r_SetLastError(WIN_ERROR_MORE_DATA);
        return 0;
    }
    if (guest_write_bytes(c->mem, pbBin, out, (uint32_t)n) != 0) {
        free(out);
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    d2r_store32(c->mem, pcbBin, (uint32_t)n, TRUST_ENV_PC);
    if (pdwSkip)  d2r_store32(c->mem, pdwSkip, 0u, TRUST_ENV_PC);
    if (pdwFlags) d2r_store32(c->mem, pdwFlags, used_fmt, TRUST_ENV_PC);
    free(out);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* ---- ADVAPI32.dll CryptoAPI hashing (6 shims) ---------------------------- */

/* BOOL CryptAcquireContextW(phProv, szContainer, szProvider, dwProvType, dwFlags) — 5 args */
static uint32_t sh_CryptAcquireContextW(d2r_cpu *c, const uint32_t *a) {
    uint32_t phProv = a[0];
    uint32_t dwProvType = a[3];
    if (phProv == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, phProv, 4u, D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    int idx = -1;
    for (int i = 0; i < (int)MAX_HANDLES; i++) {
        if (!g_provs[i].in_use) { idx = i; break; }
    }
    if (idx < 0) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    g_provs[idx].in_use = 1;
    g_provs[idx].prov_type = dwProvType;
    uint32_t h = PROV_HANDLE_BASE + (uint32_t)idx;
    pthread_mutex_unlock(&g_mu);
    d2r_store32(c->mem, phProv, h, TRUST_ENV_PC);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* BOOL CryptReleaseContext(hProv, dwFlags) — 2 args */
static uint32_t sh_CryptReleaseContext(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t hProv = a[0];
    if (hProv < PROV_HANDLE_BASE || hProv >= PROV_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    prov_slot *ps = &g_provs[hProv - PROV_HANDLE_BASE];
    if (!ps->in_use) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    ps->in_use = 0;
    pthread_mutex_unlock(&g_mu);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

static const EVP_MD *md_for_calg(uint32_t alg_id) {
    switch (alg_id) {
    case WIN_CALG_MD5:     return EVP_md5();
    case WIN_CALG_SHA1:    return EVP_sha1();
    case WIN_CALG_SHA_256: return EVP_sha256();
    case WIN_CALG_SHA_384: return EVP_sha384();
    case WIN_CALG_SHA_512: return EVP_sha512();
    default:               return NULL;
    }
}

/* BOOL CryptCreateHash(hProv, Algid, hKey, dwFlags, phHash) — 5 args */
static uint32_t sh_CryptCreateHash(d2r_cpu *c, const uint32_t *a) {
    uint32_t hProv = a[0];
    uint32_t alg_id = a[1];
    uint32_t phHash = a[4];

    if (phHash == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, phHash, 4u, D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    if (hProv < PROV_HANDLE_BASE || hProv >= PROV_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    const EVP_MD *md = md_for_calg(alg_id);
    if (!md) {
        d2r_SetLastError(WIN_NTE_BAD_ALGID);
        return 0;
    }
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    if (!ctx || EVP_DigestInit_ex(ctx, md, NULL) != 1) {
        EVP_MD_CTX_free(ctx);
        d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }

    pthread_mutex_lock(&g_mu);
    if (!g_provs[hProv - PROV_HANDLE_BASE].in_use) {
        pthread_mutex_unlock(&g_mu);
        EVP_MD_CTX_free(ctx);
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    int idx = -1;
    for (int i = 0; i < (int)MAX_HANDLES; i++) {
        if (!g_hashes[i].in_use) { idx = i; break; }
    }
    if (idx < 0) {
        pthread_mutex_unlock(&g_mu);
        EVP_MD_CTX_free(ctx);
        d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    memset(&g_hashes[idx], 0, sizeof g_hashes[idx]);
    g_hashes[idx].in_use = 1;
    g_hashes[idx].alg_id = alg_id;
    g_hashes[idx].ctx = ctx;
    g_hashes[idx].digest_len = (unsigned)EVP_MD_get_size(md);
    uint32_t h = HASH_HANDLE_BASE + (uint32_t)idx;
    pthread_mutex_unlock(&g_mu);

    d2r_store32(c->mem, phHash, h, TRUST_ENV_PC);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* BOOL CryptDestroyHash(hHash) — 1 arg */
static uint32_t sh_CryptDestroyHash(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t hHash = a[0];
    if (hHash < HASH_HANDLE_BASE || hHash >= HASH_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    pthread_mutex_lock(&g_mu);
    hash_slot *hs = &g_hashes[hHash - HASH_HANDLE_BASE];
    if (!hs->in_use) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    EVP_MD_CTX_free(hs->ctx);
    hs->ctx = NULL;
    hs->in_use = 0;
    pthread_mutex_unlock(&g_mu);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* BOOL CryptHashData(hHash, pbData, dwDataLen, dwFlags) — 4 args */
static uint32_t sh_CryptHashData(d2r_cpu *c, const uint32_t *a) {
    uint32_t hHash = a[0];
    uint32_t pbData = a[1];
    uint32_t dwLen = a[2];
    if (hHash < HASH_HANDLE_BASE || hHash >= HASH_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (dwLen == 0) {
        d2r_SetLastError(WIN_ERROR_SUCCESS);
        return 1u;
    }
    if (pbData == 0 || !guest_can(c->mem, pbData, dwLen, D2R_PROT_READ)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    uint8_t *buf = malloc(dwLen);
    if (!buf) {
        d2r_SetLastError(WIN_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    (void)guest_read_bytes(c->mem, pbData, buf, dwLen);

    pthread_mutex_lock(&g_mu);
    hash_slot *hs = &g_hashes[hHash - HASH_HANDLE_BASE];
    int ok = (hs->in_use && hs->ctx && !hs->finalized &&
              EVP_DigestUpdate(hs->ctx, buf, dwLen) == 1);
    pthread_mutex_unlock(&g_mu);
    free(buf);

    if (!ok) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* BOOL CryptGetHashParam(hHash, dwParam, pbData, pdwDataLen, dwFlags) — 5 args */
static uint32_t sh_CryptGetHashParam(d2r_cpu *c, const uint32_t *a) {
    uint32_t hHash = a[0];
    uint32_t dwParam = a[1];
    uint32_t pbData = a[2];
    uint32_t pdwLen = a[3];

    if (pdwLen == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, pdwLen, 4u, D2R_PROT_READ | D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    if (hHash < HASH_HANDLE_BASE || hHash >= HASH_HANDLE_BASE + MAX_HANDLES) {
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }

    uint8_t val[EVP_MAX_MD_SIZE];
    uint32_t vlen = 0;

    pthread_mutex_lock(&g_mu);
    hash_slot *hs = &g_hashes[hHash - HASH_HANDLE_BASE];
    if (!hs->in_use || !hs->ctx) {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (dwParam == WIN_HP_ALGID) {
        uint32_t alg = hs->alg_id;
        memcpy(val, &alg, 4u);
        vlen = 4u;
    } else if (dwParam == WIN_HP_HASHSIZE) {
        uint32_t sz = hs->digest_len;
        memcpy(val, &sz, 4u);
        vlen = 4u;
    } else if (dwParam == WIN_HP_HASHVAL) {
        if (!hs->finalized) {
            unsigned flen = 0;
            if (EVP_DigestFinal_ex(hs->ctx, hs->digest, &flen) != 1) {
                pthread_mutex_unlock(&g_mu);
                d2r_SetLastError(WIN_ERROR_INVALID_DATA);
                return 0;
            }
            hs->digest_len = flen;
            hs->finalized = 1;
        }
        vlen = hs->digest_len;
        memcpy(val, hs->digest, vlen);
    } else {
        pthread_mutex_unlock(&g_mu);
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    pthread_mutex_unlock(&g_mu);

    if (pbData == 0) {
        d2r_store32(c->mem, pdwLen, vlen, TRUST_ENV_PC);
        d2r_SetLastError(WIN_ERROR_SUCCESS);
        return 1u;
    }
    uint32_t cap = d2r_load32(c->mem, pdwLen, TRUST_ENV_PC);
    if (cap < vlen) {
        d2r_store32(c->mem, pdwLen, vlen, TRUST_ENV_PC);
        d2r_SetLastError(WIN_ERROR_MORE_DATA);
        return 0;
    }
    if (guest_write_bytes(c->mem, pbData, val, vlen) != 0) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    d2r_store32(c->mem, pdwLen, vlen, TRUST_ENV_PC);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* ---- VERSION.dll (3 shims) ----------------------------------------------- */

/* DWORD GetFileVersionInfoSizeW(lptstrFilename, lpdwHandle) — 2 args */
static uint32_t sh_GetFileVersionInfoSizeW(d2r_cpu *c, const uint32_t *a) {
    uint32_t lpFile = a[0];
    uint32_t lpdwHandle = a[1];

    if (lpdwHandle != 0) {
        if (!guest_can(c->mem, lpdwHandle, 4u, D2R_PROT_WRITE)) {
            d2r_SetLastError(WIN_ERROR_NOACCESS);
            return 0;
        }
        d2r_store32(c->mem, lpdwHandle, 0u, TRUST_ENV_PC);
    }
    if (lpFile == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint16_t wpath[1024];
    if (guest_read_wstr(c->mem, lpFile, wpath, 1024u) < 0) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    uint8_t *pe_bytes = NULL;
    size_t pe_len = 0;
    if (read_guest_file_w(wpath, &pe_bytes, &pe_len) != 0) {
        d2r_SetLastError(WIN_ERROR_FILE_NOT_FOUND);
        return 0;
    }
    const uint8_t *ver = NULL;
    size_t ver_len = 0;
    int rc = extract_pe_rt_version(pe_bytes, pe_len, &ver, &ver_len);
    free(pe_bytes);
    if (rc != 0) {
        d2r_SetLastError(WIN_ERROR_RESOURCE_TYPE_NOT_FOUND);
        return 0;
    }
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return (uint32_t)ver_len;
}

/* BOOL GetFileVersionInfoW(lptstrFilename, dwHandle, dwLen, lpData) — 4 args */
static uint32_t sh_GetFileVersionInfoW(d2r_cpu *c, const uint32_t *a) {
    uint32_t lpFile = a[0];
    uint32_t dwLen = a[2];
    uint32_t lpData = a[3];

    if (lpFile == 0 || lpData == 0 || dwLen == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint16_t wpath[1024];
    if (guest_read_wstr(c->mem, lpFile, wpath, 1024u) < 0) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    uint8_t *pe_bytes = NULL;
    size_t pe_len = 0;
    if (read_guest_file_w(wpath, &pe_bytes, &pe_len) != 0) {
        d2r_SetLastError(WIN_ERROR_FILE_NOT_FOUND);
        return 0;
    }
    const uint8_t *ver = NULL;
    size_t ver_len = 0;
    if (extract_pe_rt_version(pe_bytes, pe_len, &ver, &ver_len) != 0) {
        free(pe_bytes);
        d2r_SetLastError(WIN_ERROR_RESOURCE_TYPE_NOT_FOUND);
        return 0;
    }
    uint32_t copy = (uint32_t)(ver_len < dwLen ? ver_len : dwLen);
    if (guest_write_bytes(c->mem, lpData, ver, copy) != 0) {
        free(pe_bytes);
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    free(pe_bytes);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

static uint32_t align4(uint32_t v) { return (v + 3u) & ~3u; }

static int wstr_ieq_ascii_or_u16(const uint16_t *a, size_t alen,
                                 const uint16_t *b, size_t blen) {
    if (alen != blen) return 0;
    for (size_t i = 0; i < alen; i++) {
        uint16_t x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (uint16_t)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (uint16_t)(y - 'A' + 'a');
        if (x != y) return 0;
    }
    return 1;
}

/* Parse a VS_VERSIONINFO node at guest address `node_va` within `limit_va`.
 * Extracts header fields, key UTF-16LE, value VA, value byte size, and first
 * child VA. Returns 0 on success. */
typedef struct {
    uint16_t wLength;
    uint16_t wValueLength;
    uint16_t wType;
    uint16_t key[128];
    size_t   key_len;
    uint32_t val_va;
    uint32_t children_va;
    uint32_t end_va;
} ver_node;

static int parse_ver_node(d2r_memory *mem, uint32_t node_va, uint32_t limit_va,
                          ver_node *out) {
    if (node_va + 6u > limit_va || !guest_can(mem, node_va, 6u, D2R_PROT_READ))
        return -1;
    uint16_t wLen = d2r_load16(mem, node_va + 0u, TRUST_ENV_PC);
    uint16_t wValLen = d2r_load16(mem, node_va + 2u, TRUST_ENV_PC);
    uint16_t wType = d2r_load16(mem, node_va + 4u, TRUST_ENV_PC);
    if (wLen < 6u || node_va + wLen > limit_va) return -1;
    uint32_t end_va = node_va + wLen;
    uint32_t p = node_va + 6u;
    size_t klen = 0;
    while (p + 2u <= end_va && klen < 127u) {
        if (!guest_can(mem, p, 2u, D2R_PROT_READ)) return -1;
        uint16_t ch = d2r_load16(mem, p, TRUST_ENV_PC);
        p += 2u;
        if (ch == 0) break;
        out->key[klen++] = ch;
    }
    out->key[klen] = 0;
    uint32_t val_va = node_va + align4(p - node_va);
    /* wType == 1 means string value (wValueLength is in UTF-16LE words);
     * wType == 0 means binary value (wValueLength is in bytes). */
    uint32_t val_bytes = (wType == 1u) ? (uint32_t)wValLen * 2u : (uint32_t)wValLen;
    if (val_va + val_bytes > end_va) val_bytes = (end_va > val_va) ? (end_va - val_va) : 0u;
    uint32_t ch_va = node_va + align4((val_va - node_va) + val_bytes);

    out->wLength = wLen;
    out->wValueLength = wValLen;
    out->wType = wType;
    out->key_len = klen;
    out->val_va = val_va;
    out->children_va = ch_va;
    out->end_va = end_va;
    return 0;
}

/* BOOL VerQueryValueW(pBlock, lpSubBlock, lplpBuffer, puLen) — 4 args */
static uint32_t sh_VerQueryValueW(d2r_cpu *c, const uint32_t *a) {
    uint32_t pBlock = a[0];
    uint32_t lpSubBlock = a[1];
    uint32_t lplpBuffer = a[2];
    uint32_t puLen = a[3];

    if (pBlock == 0 || lpSubBlock == 0 || lplpBuffer == 0 || puLen == 0) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, lplpBuffer, 4u, D2R_PROT_WRITE) ||
        !guest_can(c->mem, puLen, 4u, D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    uint16_t sub[256];
    int sub_len = guest_read_wstr(c->mem, lpSubBlock, sub, 256u);
    if (sub_len < 0) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    if (!guest_can(c->mem, pBlock, 6u, D2R_PROT_READ)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0;
    }
    uint16_t root_len = d2r_load16(c->mem, pBlock, TRUST_ENV_PC);
    ver_node cur;
    if (parse_ver_node(c->mem, pBlock, pBlock + root_len, &cur) != 0) {
        d2r_SetLastError(WIN_ERROR_RESOURCE_TYPE_NOT_FOUND);
        return 0;
    }

    /* Walk path segments separated by '\' */
    size_t pos = 0;
    while (pos < (size_t)sub_len && sub[pos] == '\\') pos++;
    while (pos < (size_t)sub_len) {
        size_t seg_start = pos;
        while (pos < (size_t)sub_len && sub[pos] != '\\') pos++;
        size_t seg_len = pos - seg_start;
        while (pos < (size_t)sub_len && sub[pos] == '\\') pos++;
        if (seg_len == 0) continue;

        uint32_t child_va = cur.children_va;
        int found = 0;
        ver_node next;
        while (child_va + 6u <= cur.end_va) {
            if (parse_ver_node(c->mem, child_va, cur.end_va, &next) != 0) break;
            if (wstr_ieq_ascii_or_u16(next.key, next.key_len,
                                      sub + seg_start, seg_len)) {
                cur = next;
                found = 1;
                break;
            }
            child_va = cur.children_va + align4((next.end_va) - cur.children_va);
            if (child_va <= next.val_va - 6u) break; /* progress guard */
        }
        if (!found) {
            d2r_store32(c->mem, lplpBuffer, 0u, TRUST_ENV_PC);
            d2r_store32(c->mem, puLen, 0u, TRUST_ENV_PC);
            d2r_SetLastError(WIN_ERROR_RESOURCE_TYPE_NOT_FOUND);
            return 0;
        }
    }

    d2r_store32(c->mem, lplpBuffer, cur.val_va, TRUST_ENV_PC);
    d2r_store32(c->mem, puLen, (uint32_t)cur.wValueLength, TRUST_ENV_PC);
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return 1u;
}

/* ---- registration table -------------------------------------------------- */

static const d2r_trust_env_entry k_entries[D2R_TRUST_ENV_SHIM_COUNT] = {
    { "WINTRUST.dll", "WinVerifyTrust",              3u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CryptQueryObject",           11u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CryptMsgGetParam",            5u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CertFindCertificateInStore",  6u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CertGetNameStringW",          6u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CertFreeCertificateContext",  1u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CertCloseStore",              2u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CryptMsgClose",               1u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CryptBinaryToStringW",        5u, D2R_CONV_STDCALL },
    { "CRYPT32.dll",  "CryptStringToBinaryW",        7u, D2R_CONV_STDCALL },
    { "ADVAPI32.dll", "CryptAcquireContextW",        5u, D2R_CONV_STDCALL },
    { "ADVAPI32.dll", "CryptReleaseContext",         2u, D2R_CONV_STDCALL },
    { "ADVAPI32.dll", "CryptCreateHash",             5u, D2R_CONV_STDCALL },
    { "ADVAPI32.dll", "CryptDestroyHash",            1u, D2R_CONV_STDCALL },
    { "ADVAPI32.dll", "CryptHashData",               4u, D2R_CONV_STDCALL },
    { "ADVAPI32.dll", "CryptGetHashParam",           5u, D2R_CONV_STDCALL },
    { "VERSION.dll",  "GetFileVersionInfoSizeW",     2u, D2R_CONV_STDCALL },
    { "VERSION.dll",  "GetFileVersionInfoW",         4u, D2R_CONV_STDCALL },
    { "VERSION.dll",  "VerQueryValueW",              4u, D2R_CONV_STDCALL },
};

static const d2r_shim_fn k_fns[D2R_TRUST_ENV_SHIM_COUNT] = {
    sh_WinVerifyTrust,
    sh_CryptQueryObject,
    sh_CryptMsgGetParam,
    sh_CertFindCertificateInStore,
    sh_CertGetNameStringW,
    sh_CertFreeCertificateContext,
    sh_CertCloseStore,
    sh_CryptMsgClose,
    sh_CryptBinaryToStringW,
    sh_CryptStringToBinaryW,
    sh_CryptAcquireContextW,
    sh_CryptReleaseContext,
    sh_CryptCreateHash,
    sh_CryptDestroyHash,
    sh_CryptHashData,
    sh_CryptGetHashParam,
    sh_GetFileVersionInfoSizeW,
    sh_GetFileVersionInfoW,
    sh_VerQueryValueW,
};

static const char *const k_reasons[D2R_TRUST_ENV_SHIM_COUNT] = {
    "Authenticode PE verification over OpenSSL libcrypto (ADR-004)",
    "extracts embedded PE PKCS#7 SignedData into cert store and msg handles",
    "returns 32-bit CMSG_SIGNER_INFO (issuer DER + serial LE) from PKCS#7",
    "finds matching cert in store and builds guest CERT_CONTEXT + CERT_INFO",
    "formats X.509 subject/issuer name (attr/simple/RDN) as UTF-16LE",
    "frees guest CERT_CONTEXT allocation and host X509 reference",
    "closes CRYPT32 in-memory certificate store handle",
    "closes CRYPT32 PKCS#7 message handle",
    "encodes binary data to base64 or hex UTF-16LE string",
    "decodes base64 or hex UTF-16LE string to binary data",
    "allocates CryptoAPI provider handle for EVP hashing",
    "releases CryptoAPI provider handle",
    "creates OpenSSL EVP hash context for CALG_MD5/SHA1/SHA_256/384/512",
    "destroys CryptoAPI hash handle and frees EVP_MD_CTX",
    "updates CryptoAPI hash with guest buffer bytes",
    "reads HP_ALGID, HP_HASHSIZE, or finalized HP_HASHVAL",
    "reads PE RT_VERSION resource size from sandboxed guest file",
    "copies PE RT_VERSION resource bytes into guest buffer",
    "walks guest VS_VERSIONINFO tree for root, Translation, and StringFileInfo",
};

_Static_assert(sizeof k_entries / sizeof k_entries[0] == D2R_TRUST_ENV_SHIM_COUNT,
               "entries count drift");
_Static_assert(sizeof k_fns / sizeof k_fns[0] == D2R_TRUST_ENV_SHIM_COUNT,
               "fns count drift");
_Static_assert(sizeof k_reasons / sizeof k_reasons[0] == D2R_TRUST_ENV_SHIM_COUNT,
               "reasons count drift");

const d2r_trust_env_entry *d2r_trust_env_entries(uint32_t *count) {
    if (count) *count = D2R_TRUST_ENV_SHIM_COUNT;
    return k_entries;
}

/* -------------------------------------------------------------------------
 * Minimal CRT / Win32 shims required by translated Battle.net modules
 * (CheckRevision.dll) that Game.exe itself does not statically import.
 * ------------------------------------------------------------------------- */
extern uint32_t d2r_kernel32_sync_init_cs_spin(d2r_cpu *c, const uint32_t *a);
static uint32_t sh_EncodePointer(d2r_cpu *c, const uint32_t *a) { (void)c; return a[0]; }
static uint32_t sh_DecodePointer(d2r_cpu *c, const uint32_t *a) { (void)c; return a[0]; }
static uint32_t sh_OutputDebugStringW(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0u; }
static uint32_t sh_RtlUnwind(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0u; }
static uint32_t sh_EnumSystemLocalesW(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 1u; }
static uint32_t sh_SetEnvironmentVariableA(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 1u; }
static uint32_t sh_GetActiveWindow(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0u; }
static uint32_t sh_MessageBoxW(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (a[3] & 0xFu) == 4u /* MB_YESNO */ ? 6u /* IDYES */ : 1u /* IDOK */;
}

static uint32_t sh_IsProcessorFeaturePresent(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    /* PF_XMMI_INSTRUCTIONS_AVAILABLE (6), PF_XMMI64_INSTRUCTIONS_AVAILABLE (10) */
    return (a[0] == 6u || a[0] == 10u) ? 1u : 0u;
}

static uint32_t sh_GetStartupInfoW(d2r_cpu *c, const uint32_t *a) {
    uint32_t dst = a[0];
    if (dst && guest_can(c->mem, dst, 68u, D2R_PROT_WRITE)) {
        uint8_t z[68];
        memset(z, 0, sizeof z);
        (void)guest_write_bytes(c->mem, dst, z, 68u);
        d2r_store32(c->mem, dst, 68u, TRUST_ENV_PC);
    }
    return 0u;
}

static uint32_t sh_GetModuleFileNameW(d2r_cpu *c, const uint32_t *a) {
    uint32_t hmod = a[0], dst = a[1], cap = a[2];
    char path[0x800] = "";
    int r = -1;
    pthread_mutex_lock(&g_mu);
    d2r_trust_module_path_fn path_fn = g_mod_path_fn;
    pthread_mutex_unlock(&g_mu);
    if (path_fn) {
        r = path_fn(hmod, path, sizeof path);
    } else if (hmod == 0u || hmod == D2R_MODULE_HANDLE) {
        size_t n = d2r_shim_get_module_path(path, sizeof path);
        r = n > 0 ? (int)n : -1;
    }
    if (r < 0) {
        d2r_SetLastError(126u); /* ERROR_MOD_NOT_FOUND */
        return 0u;
    }
    if (!dst || cap == 0u) {
        d2r_SetLastError(WIN_ERROR_INSUFFICIENT_BUFFER);
        return 0u;
    }
    uint32_t len = (uint32_t)r;
    int truncated = len > cap - 1u;
    uint32_t copy = truncated ? (cap - 1u) : len;
    if (!guest_can(c->mem, dst, (copy + 1u) * 2u, D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_NOACCESS);
        return 0u;
    }
    for (uint32_t i = 0; i < copy; ++i)
        d2r_store16(c->mem, dst + i * 2u, (uint16_t)(unsigned char)path[i], TRUST_ENV_PC);
    d2r_store16(c->mem, dst + copy * 2u, 0u, TRUST_ENV_PC);
    if (truncated) {
        d2r_SetLastError(WIN_ERROR_INSUFFICIENT_BUFFER);
        return cap;
    }
    d2r_SetLastError(WIN_ERROR_SUCCESS);
    return len;
}

static uint32_t sh_GetModuleHandleExW(d2r_cpu *c, const uint32_t *a) {
    uint32_t lpName = a[1], phMod = a[2];
    if (!phMod || !guest_can(c->mem, phMod, 4u, D2R_PROT_WRITE)) {
        d2r_SetLastError(WIN_ERROR_INVALID_PARAMETER);
        return 0u;
    }
    if (lpName == 0u) {
        d2r_store32(c->mem, phMod, 0x00400000u, TRUST_ENV_PC);
        return 1u;
    }
    d2r_store32(c->mem, phMod, 0u, TRUST_ENV_PC);
    d2r_SetLastError(126u); /* ERROR_MOD_NOT_FOUND */
    return 0u;
}

static uint32_t sh_LoadLibraryExW(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    d2r_SetLastError(126u); /* ERROR_MOD_NOT_FOUND */
    return 0u;
}

static uint32_t sh_SetFilePointerEx(d2r_cpu *c, const uint32_t *a) {
    /* stdcall 20 bytes: hFile, dist_lo, dist_hi, lpNewFilePointer, dwMoveMethod */
    uint32_t hFile = a[0];
    int32_t dist_lo = (int32_t)a[1];
    int32_t dist_hi = (int32_t)a[2];
    uint32_t pNew = a[3];
    uint32_t method = a[4];
    d2r_SetLastError(0u);
    uint32_t res_lo = d2r_SetFilePointer(hFile, dist_lo, &dist_hi, method);
    if (res_lo == 0xFFFFFFFFu && d2r_GetLastError() != 0u) return 0u;
    if (pNew) {
        if (!guest_can(c->mem, pNew, 8u, D2R_PROT_WRITE)) {
            d2r_SetLastError(WIN_ERROR_NOACCESS);
            return 0u;
        }
        d2r_store32(c->mem, pNew + 0u, res_lo, TRUST_ENV_PC);
        d2r_store32(c->mem, pNew + 4u, (uint32_t)dist_hi, TRUST_ENV_PC);
    }
    return 1u;
}

static int shim_is_registered(const char *dll, const char *name) {
    uint32_t n = d2r_dispatch_shim_count();
    for (uint32_t i = 0; i < n; ++i) {
        d2r_shim_view v;
        if (d2r_dispatch_shim_view(i, &v) == 0 &&
            strcasecmp(v.dll, dll) == 0 && strcmp(v.name, name) == 0) {
            return 1;
        }
    }
    return 0;
}

int d2r_register_trust_env(void) {
    int rc = 0;
    for (uint32_t i = 0; i < D2R_TRUST_ENV_SHIM_COUNT; i++) {
        const d2r_trust_env_entry *e = &k_entries[i];
        if (d2r_register_shim_ex(e->dll, e->name, k_fns[i], e->nargs,
                                 e->conv, "trust_env", k_reasons[i],
                                 D2R_SHIM_FULL) != 0) {
            rc = -1;
        }
    }
    static const struct {
        const char *dll;
        const char *name;
        d2r_shim_fn fn;
        uint32_t nargs;
    } k_extra[] = {
        {"KERNEL32.dll", "EncodePointer",                         sh_EncodePointer,                         1u},
        {"KERNEL32.dll", "DecodePointer",                         sh_DecodePointer,                         1u},
        {"KERNEL32.dll", "InitializeCriticalSectionAndSpinCount", d2r_kernel32_sync_init_cs_spin,           2u},
        {"KERNEL32.dll", "OutputDebugStringW",        sh_OutputDebugStringW,        1u},
        {"KERNEL32.dll", "GetModuleFileNameW",        sh_GetModuleFileNameW,        3u},
        {"KERNEL32.dll", "SetFilePointerEx",          sh_SetFilePointerEx,          5u},
        {"KERNEL32.dll", "RtlUnwind",                 sh_RtlUnwind,                 4u},
        {"KERNEL32.dll", "IsProcessorFeaturePresent", sh_IsProcessorFeaturePresent, 1u},
        {"KERNEL32.dll", "GetStartupInfoW",           sh_GetStartupInfoW,           1u},
        {"KERNEL32.dll", "EnumSystemLocalesW",        sh_EnumSystemLocalesW,        2u},
        {"KERNEL32.dll", "GetModuleHandleExW",        sh_GetModuleHandleExW,        3u},
        {"KERNEL32.dll", "LoadLibraryExW",            sh_LoadLibraryExW,            3u},
        {"KERNEL32.dll", "SetEnvironmentVariableA",   sh_SetEnvironmentVariableA,   2u},
        {"USER32.dll",   "GetActiveWindow",           sh_GetActiveWindow,           0u},
        {"USER32.dll",   "MessageBoxW",               sh_MessageBoxW,               4u},
    };
    for (size_t i = 0; i < sizeof k_extra / sizeof k_extra[0]; ++i) {
        if (shim_is_registered(k_extra[i].dll, k_extra[i].name)) continue;
        if (d2r_register_shim_ex(k_extra[i].dll, k_extra[i].name, k_extra[i].fn,
                                 k_extra[i].nargs, D2R_CONV_STDCALL,
                                 "trust_env", "CheckRevision.dll CRT/Win32 support (ADR-004)",
                                 D2R_SHIM_FULL) != 0) {
            rc = -1;
        }
    }
    return rc;
}
