/* d2r/authenticode.c — Authenticode verification of a PE image.
 * See include/d2r/authenticode.h (what is checked and what is not) and
 * docs/reversing/TRUST.md (rules, limits, evidence).
 *
 * Authored C11 over OpenSSL's libcrypto (PKCS#7, X.509 and digest
 * primitives only; every Authenticode rule is decided here):
 *   - the PE image hash is this file's own code (the documented PE rule);
 *   - the PKCS#7 message is decoded by OpenSSL and each rule below is
 *     applied by this file: content type, signed attributes, the DER
 *     re-encoding of the authenticated attribute SET, the signer lookup by
 *     issuer and serial number, chain building against the trust store at
 *     the countersignature time, and both countersignature forms (legacy
 *     1.2.840.113549.1.9.6 and RFC 3161 inside 1.3.6.1.4.1.311.3.3.1).
 * No network access of any kind (no CRL, OCSP or AIA fetch).
 */
#define _POSIX_C_SOURCE 200809L

#include "d2r/authenticode.h"

#include <openssl/asn1.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/objects.h>
#include <openssl/pkcs7.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>
#include <openssl/x509v3.h>
#include <openssl/opensslv.h>

static size_t asn1_str_len(const ASN1_STRING *s) {
#if OPENSSL_VERSION_NUMBER >= 0x40100000L
    return ASN1_STRING_get_length(s);
#else
    int n = ASN1_STRING_length(s);
    return n > 0 ? (size_t)n : 0u;
#endif
}

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* ---- object identifiers (dotted text, so no OpenSSL table edits) -------- */

#define OID_SPC_INDIRECT_DATA   "1.3.6.1.4.1.311.2.1.4"
#define OID_SPC_SIPINFO         "1.3.6.1.4.1.311.2.1.15"
#define OID_SPC_NESTED_SIG      "1.3.6.1.4.1.311.3.3.1"
#define OID_PKCS9_COUNTERSIG    "1.2.840.113549.1.9.6"
#define OID_CT_TSTINFO          "1.2.840.113549.1.9.16.1.4"
#define OID_MS_INDIVIDUAL_CS    "1.3.6.1.4.1.311.2.1.22"
#define OID_MS_COMMERCIAL_CS    "1.3.6.1.4.1.311.2.5.1"
#define OID_KP_CODE_SIGNING     "1.3.6.1.5.5.7.3.3"
#define OID_KP_TIME_STAMPING    "1.3.6.1.5.5.7.3.8"
#define OID_ANY_EXTENDED_USAGE  "2.5.29.37.0"
#define OID_O                   "2.5.4.10"
#define OID_CN                  "2.5.4.3"

#define DETAIL_MAX 256u

/* ---- small helpers ------------------------------------------------------ */

static void set_detail(char *detail, const char *fmt, ...) {
    if (!detail) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(detail, DETAIL_MAX, fmt, ap);
    va_end(ap);
}

const char *d2r_trust_status_str(d2r_trust_status st) {
    switch (st) {
    case D2R_TRUST_OK:            return "ok";
    case D2R_TRUST_NO_SIGNATURE:  return "no signature";
    case D2R_TRUST_BAD_DIGEST:    return "bad digest";
    case D2R_TRUST_BAD_SIGNATURE: return "bad signature";
    case D2R_TRUST_UNTRUSTED:     return "untrusted chain";
    case D2R_TRUST_EXPIRED:       return "expired";
    case D2R_TRUST_WRONG_USAGE:   return "wrong usage";
    case D2R_TRUST_BAD_FORMAT:    return "bad format";
    case D2R_TRUST_IO_ERROR:      return "io error";
    }
    return "?";
}

static void result_clear(d2r_trust_result *r) {
    memset(r, 0, sizeof *r);
    r->status = D2R_TRUST_BAD_FORMAT;
    r->revocation = D2R_REVOCATION_UNKNOWN;
    r->detail[0] = '\0';
}

/* ---- trust store -------------------------------------------------------- */

struct d2r_trust_store {
    X509_STORE *st;
    /* Historical timestamp-only roots (strictly for countersignature TSAs
     * whose signing-time validity predated removal from OS CA bundles;
     * NEVER added to `st`, so primary code-signing chains never use them). */
    X509_STORE *tsa_st;
    int count;
};

d2r_trust_store *d2r_trust_store_new(void) {
    d2r_trust_store *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->st = X509_STORE_new();
    if (!s->st) { free(s); return NULL; }
    s->tsa_st = NULL;
    return s;
}

void d2r_trust_store_free(d2r_trust_store *store) {
    if (!store) return;
    X509_STORE_free(store->st);
    X509_STORE_free(store->tsa_st);
    free(store);
}

int d2r_trust_store_count(const d2r_trust_store *store) {
    return store ? store->count : 0;
}

/* Parse one DER certificate and add it. Trailing data (p11-kit appends a
 * purpose record after the certificate) is ignored by d2i_X509. Returns 1
 * when added, 0 when the bytes are not a certificate. */
static int store_add_der(d2r_trust_store *store, const unsigned char *der, size_t len) {
    const unsigned char *p = der;
    ERR_clear_error();
    X509 *x = d2i_X509(NULL, &p, (long)len);
    if (!x) return 0;
    /* A certificate already present (it came from the default locations
     * too) is not an error. */
    (void)X509_STORE_add_cert(store->st, x);
    ERR_clear_error();
    X509_free(x);
    store->count++;
    return 1;
}

static int b64val(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

/* Decode the base64 text [b, e): whitespace skipped, '=' ends the data.
 * Returns the decoded length, or -1 on bad input / no room. */
static int b64decode(const char *b, const char *e, unsigned char *out, size_t cap) {
    size_t n = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (const char *q = b; q < e; q++) {
        int c = (unsigned char)*q;
        if (c == '=') break;
        if (c == '\n' || c == '\r' || c == ' ' || c == '\t') continue;
        int v = b64val(c);
        if (v < 0) return -1;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (n >= cap) return -1;
            out[n++] = (unsigned char)((acc >> bits) & 0xFFu);
        }
    }
    return (int)n;
}

static const char *mem_find(const char *hay, size_t hlen, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0 || nlen > hlen) return NULL;
    for (size_t i = 0; i + nlen <= hlen; i++) {
        if (hay[i] == needle[0] && memcmp(hay + i, needle, nlen) == 0)
            return hay + i;
    }
    return NULL;
}

int d2r_trust_store_add_pem(d2r_trust_store *store, const char *pem, size_t len) {
    if (!store || !pem) return -1;
    int added = 0;
    const char *p = pem;
    const char *end = pem + len;
    while (p < end) {
        const char *b = mem_find(p, (size_t)(end - p), "-----BEGIN ");
        if (!b || b + 11 > end) break;
        const char *label = b + 11;
        const char *dash = mem_find(label, (size_t)(end - label), "-----");
        if (!dash || dash + 5 > end) break;
        size_t ll = (size_t)(dash - label);
        int cert = (ll == 11 && memcmp(label, "CERTIFICATE", 11) == 0) ||
                   (ll == 19 && memcmp(label, "TRUSTED CERTIFICATE", 19) == 0);
        const char *body_end = mem_find(dash + 5, (size_t)(end - (dash + 5)), "-----END ");
        if (!body_end || body_end > end) break;
        if (!cert) { p = body_end + 9; continue; }  /* key, request, ... */
        size_t cap = (size_t)(body_end - (dash + 5)) * 3u / 4u + 4u;
        unsigned char *der = malloc(cap);
        if (!der) break;
        int n = b64decode(dash + 5, body_end, der, cap);
        if (n > 0 && store_add_der(store, der, (size_t)n) == 1) added++;
        free(der);
        p = body_end + 9;
    }
    return added;
}

static int read_file(const char *path, unsigned char **data, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    long n = ftell(f);
    if (n < 0 || (unsigned long)n > 256ul * 1024ul * 1024ul) { fclose(f); return -1; }
    rewind(f);
    unsigned char *buf = malloc((size_t)n + 1u);
    if (!buf) { fclose(f); return -1; }
    size_t got = n ? fread(buf, 1, (size_t)n, f) : 0u;
    fclose(f);
    if (got != (size_t)n) { free(buf); return -1; }
    buf[got] = '\0';
    *data = buf;
    *len = got;
    return 0;
}

int d2r_trust_store_add_file(d2r_trust_store *store, const char *path) {
    if (!store || !path || !path[0]) return -1;
    unsigned char *data = NULL;
    size_t len = 0;
    if (read_file(path, &data, &len) != 0) return -1;
    int n;
    if (mem_find((const char *)data, len, "-----BEGIN ") != NULL) {
        n = d2r_trust_store_add_pem(store, (const char *)data, len);
    } else {
        n = store_add_der(store, data, len) == 1 ? 1 : -1;
    }
    free(data);
    return n;
}

/* System CA bundles checked in default mode: Linux p11-kit/Debian/RHEL paths
 * and Apple's standard macOS PEM bundle (/etc/ssl/cert.pem). */
static const char *const k_system_bundles[] = {
    "/etc/ca-certificates/extracted/ca-bundle.trust.crt",
    "/etc/pki/ca-trust/extracted/ca-bundle.trust.crt",
    "/etc/ssl/certs/ca-certificates.crt",
    "/etc/ssl/cert.pem",
    NULL
};

static int add_dir(d2r_trust_store *store, const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    int added = 0;
    const struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        const char *nm = e->d_name;
        size_t l = strlen(nm);
        if (l < 5u) continue;
        const char *ext = nm + l - 4u;
        if (strcmp(ext, ".pem") != 0 && strcmp(ext, ".crt") != 0) continue;
        char path[4096];
        if (snprintf(path, sizeof path, "%s/%s", dir, nm) >= (int)sizeof path) continue;
        int n = d2r_trust_store_add_file(store, path);
        if (n > 0) added += n;
    }
    closedir(d);
    return added;
}

/* Public Windows Trusted Root CA for pre-2021 Authenticode countersignatures
 * (from Microsoft authroot.stl):
 *   Subject/Issuer: C=ZA, ST=Western Cape, L=Durbanville, O=Thawte,
 *                   OU=Thawte Certification, CN=Thawte Timestamping CA
 *   Validity      : 1997-01-01 00:00:00Z .. 2020-12-31 23:59:59Z
 *   SHA-1         : BE:36:A4:56:2F:B2:EE:05:DB:B3:D3:23:23:AD:F4:45:08:4E:D6:56
 */
static const unsigned char k_thawte_timestamping_ca_der[677] = {
    0x30, 0x82, 0x02, 0xA1, 0x30, 0x82, 0x02, 0x0A, 0xA0, 0x03, 0x02, 0x01,
    0x02, 0x02, 0x01, 0x00, 0x30, 0x0D, 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86,
    0xF7, 0x0D, 0x01, 0x01, 0x04, 0x05, 0x00, 0x30, 0x81, 0x8B, 0x31, 0x0B,
    0x30, 0x09, 0x06, 0x03, 0x55, 0x04, 0x06, 0x13, 0x02, 0x5A, 0x41, 0x31,
    0x15, 0x30, 0x13, 0x06, 0x03, 0x55, 0x04, 0x08, 0x13, 0x0C, 0x57, 0x65,
    0x73, 0x74, 0x65, 0x72, 0x6E, 0x20, 0x43, 0x61, 0x70, 0x65, 0x31, 0x14,
    0x30, 0x12, 0x06, 0x03, 0x55, 0x04, 0x07, 0x13, 0x0B, 0x44, 0x75, 0x72,
    0x62, 0x61, 0x6E, 0x76, 0x69, 0x6C, 0x6C, 0x65, 0x31, 0x0F, 0x30, 0x0D,
    0x06, 0x03, 0x55, 0x04, 0x0A, 0x13, 0x06, 0x54, 0x68, 0x61, 0x77, 0x74,
    0x65, 0x31, 0x1D, 0x30, 0x1B, 0x06, 0x03, 0x55, 0x04, 0x0B, 0x13, 0x14,
    0x54, 0x68, 0x61, 0x77, 0x74, 0x65, 0x20, 0x43, 0x65, 0x72, 0x74, 0x69,
    0x66, 0x69, 0x63, 0x61, 0x74, 0x69, 0x6F, 0x6E, 0x31, 0x1F, 0x30, 0x1D,
    0x06, 0x03, 0x55, 0x04, 0x03, 0x13, 0x16, 0x54, 0x68, 0x61, 0x77, 0x74,
    0x65, 0x20, 0x54, 0x69, 0x6D, 0x65, 0x73, 0x74, 0x61, 0x6D, 0x70, 0x69,
    0x6E, 0x67, 0x20, 0x43, 0x41, 0x30, 0x1E, 0x17, 0x0D, 0x39, 0x37, 0x30,
    0x31, 0x30, 0x31, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x5A, 0x17, 0x0D,
    0x32, 0x30, 0x31, 0x32, 0x33, 0x31, 0x32, 0x33, 0x35, 0x39, 0x35, 0x39,
    0x5A, 0x30, 0x81, 0x8B, 0x31, 0x0B, 0x30, 0x09, 0x06, 0x03, 0x55, 0x04,
    0x06, 0x13, 0x02, 0x5A, 0x41, 0x31, 0x15, 0x30, 0x13, 0x06, 0x03, 0x55,
    0x04, 0x08, 0x13, 0x0C, 0x57, 0x65, 0x73, 0x74, 0x65, 0x72, 0x6E, 0x20,
    0x43, 0x61, 0x70, 0x65, 0x31, 0x14, 0x30, 0x12, 0x06, 0x03, 0x55, 0x04,
    0x07, 0x13, 0x0B, 0x44, 0x75, 0x72, 0x62, 0x61, 0x6E, 0x76, 0x69, 0x6C,
    0x6C, 0x65, 0x31, 0x0F, 0x30, 0x0D, 0x06, 0x03, 0x55, 0x04, 0x0A, 0x13,
    0x06, 0x54, 0x68, 0x61, 0x77, 0x74, 0x65, 0x31, 0x1D, 0x30, 0x1B, 0x06,
    0x03, 0x55, 0x04, 0x0B, 0x13, 0x14, 0x54, 0x68, 0x61, 0x77, 0x74, 0x65,
    0x20, 0x43, 0x65, 0x72, 0x74, 0x69, 0x66, 0x69, 0x63, 0x61, 0x74, 0x69,
    0x6F, 0x6E, 0x31, 0x1F, 0x30, 0x1D, 0x06, 0x03, 0x55, 0x04, 0x03, 0x13,
    0x16, 0x54, 0x68, 0x61, 0x77, 0x74, 0x65, 0x20, 0x54, 0x69, 0x6D, 0x65,
    0x73, 0x74, 0x61, 0x6D, 0x70, 0x69, 0x6E, 0x67, 0x20, 0x43, 0x41, 0x30,
    0x81, 0x9F, 0x30, 0x0D, 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D,
    0x01, 0x01, 0x01, 0x05, 0x00, 0x03, 0x81, 0x8D, 0x00, 0x30, 0x81, 0x89,
    0x02, 0x81, 0x81, 0x00, 0xD6, 0x2B, 0x58, 0x78, 0x61, 0x45, 0x86, 0x53,
    0xEA, 0x34, 0x7B, 0x51, 0x9C, 0xED, 0xB0, 0xE6, 0x2E, 0x18, 0x0E, 0xFE,
    0xE0, 0x5F, 0xA8, 0x27, 0xD3, 0xB4, 0xC9, 0xE0, 0x7C, 0x59, 0x4E, 0x16,
    0x0E, 0x73, 0x54, 0x60, 0xC1, 0x7F, 0xF6, 0x9F, 0x2E, 0xE9, 0x3A, 0x85,
    0x24, 0x15, 0x3C, 0xDB, 0x47, 0x04, 0x63, 0xC3, 0x9E, 0xC4, 0x94, 0x1A,
    0x5A, 0xDF, 0x4C, 0x7A, 0xF3, 0xD9, 0x43, 0x1D, 0x3C, 0x10, 0x7A, 0x79,
    0x25, 0xDB, 0x90, 0xFE, 0xF0, 0x51, 0xE7, 0x30, 0xD6, 0x41, 0x00, 0xFD,
    0x9F, 0x28, 0xDF, 0x79, 0xBE, 0x94, 0xBB, 0x9D, 0xB6, 0x14, 0xE3, 0x23,
    0x85, 0xD7, 0xA9, 0x41, 0xE0, 0x4C, 0xA4, 0x79, 0xB0, 0x2B, 0x1A, 0x8B,
    0xF2, 0xF8, 0x3B, 0x8A, 0x3E, 0x45, 0xAC, 0x71, 0x92, 0x00, 0xB4, 0x90,
    0x41, 0x98, 0xFB, 0x5F, 0xED, 0xFA, 0xB7, 0x2E, 0x8A, 0xF8, 0x88, 0x37,
    0x02, 0x03, 0x01, 0x00, 0x01, 0xA3, 0x13, 0x30, 0x11, 0x30, 0x0F, 0x06,
    0x03, 0x55, 0x1D, 0x13, 0x01, 0x01, 0xFF, 0x04, 0x05, 0x30, 0x03, 0x01,
    0x01, 0xFF, 0x30, 0x0D, 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D,
    0x01, 0x01, 0x04, 0x05, 0x00, 0x03, 0x81, 0x81, 0x00, 0x67, 0xDB, 0xE2,
    0xC2, 0xE6, 0x87, 0x3D, 0x40, 0x83, 0x86, 0x37, 0x35, 0x7D, 0x1F, 0xCE,
    0x9A, 0xC3, 0x0C, 0x66, 0x20, 0xA8, 0xBA, 0xAA, 0x04, 0x89, 0x86, 0xC2,
    0xF5, 0x10, 0x08, 0x0D, 0xBF, 0xCB, 0xA2, 0x05, 0x8A, 0xD0, 0x4D, 0x36,
    0x3E, 0xF4, 0xD7, 0xEF, 0x69, 0xC6, 0x5E, 0xE4, 0xB0, 0x94, 0x6F, 0x4A,
    0xB9, 0xE7, 0xDE, 0x5B, 0x88, 0xB6, 0x7B, 0xDB, 0xE3, 0x27, 0xE5, 0x76,
    0xC3, 0xF0, 0x35, 0xC1, 0xCB, 0xB5, 0x27, 0x9B, 0x33, 0x79, 0xDC, 0x90,
    0xA6, 0x00, 0x9E, 0x77, 0xFA, 0xFC, 0xCD, 0x27, 0x94, 0x42, 0x16, 0x9C,
    0xD3, 0x1C, 0x68, 0xEC, 0xBF, 0x5C, 0xDD, 0xE5, 0xA9, 0x7B, 0x10, 0x0A,
    0x32, 0x74, 0x54, 0x13, 0x31, 0x8B, 0x85, 0x03, 0x84, 0x91, 0xB7, 0x58,
    0x01, 0x30, 0x14, 0x38, 0xAF, 0x28, 0xCA, 0xFC, 0xB1, 0x50, 0x19, 0x19,
    0x09, 0xAC, 0x89, 0x49, 0xD3
};

int d2r_trust_store_add_default_roots(d2r_trust_store *store) {
    if (!store) return -1;
    const char *env = getenv("D2R_TRUST_ROOTS");
    if (env && env[0]) {
        struct stat sb;
        if (stat(env, &sb) == 0 && S_ISDIR(sb.st_mode)) return add_dir(store, env);
        return d2r_trust_store_add_file(store, env);
    }
    int added = 0;
    ERR_clear_error();
    /* OpenSSL's default file/dir (SSL_CERT_FILE, SSL_CERT_DIR, else the
     * compiled-in OPENSSLDIR). Its count is not observable; +1 when the
     * locations were accepted at all. */
    added += (X509_STORE_set_default_paths(store->st) == 1) ? 1 : 0;
    ERR_clear_error();
    for (size_t i = 0; k_system_bundles[i]; i++) {
        unsigned char *data = NULL;
        size_t len = 0;
        if (read_file(k_system_bundles[i], &data, &len) != 0) continue;
        added += d2r_trust_store_add_pem(store, (const char *)data, len);
        free(data);
    }
    /* Apple iOS/macOS app bundles stage /etc/ssl/cert.pem inside Resources as
     * d2r_roots.pem (no OpenSSL system CA directory exists inside iOS sandbox). */
    const char *bundle_roots = getenv("D2R_BUNDLE_TRUST_ROOTS");
    if (bundle_roots && bundle_roots[0]) {
        int n = d2r_trust_store_add_file(store, bundle_roots);
        if (n > 0) added += n;
    }
    /* Populate historical TSA-only store (never added to store->st). */
    if (!store->tsa_st) store->tsa_st = X509_STORE_new();
    if (store->tsa_st) {
        const unsigned char *tp = k_thawte_timestamping_ca_der;
        X509 *tx = d2i_X509(NULL, &tp, (long)sizeof k_thawte_timestamping_ca_der);
        if (tx) {
            (void)X509_STORE_add_cert(store->tsa_st, tx);
            X509_free(tx);
        }
        ERR_clear_error();
    }
    return added;
}

/* ---- PE image hash ------------------------------------------------------ */

static uint32_t rd32(const uint8_t *b, size_t off) {
    return (uint32_t)b[off] | (uint32_t)b[off + 1] << 8 |
           (uint32_t)b[off + 2] << 16 | (uint32_t)b[off + 3] << 24;
}

static uint16_t rd16(const uint8_t *b, size_t off) {
    return (uint16_t)((uint16_t)b[off] | (uint16_t)b[off + 1] << 8);
}

typedef struct {
    const uint8_t *b;
    size_t n;
    uint32_t opt;          /* file offset of the optional header           */
    int plus;              /* PE32+                                         */
    uint32_t nsec;
    uint32_t sec_table;    /* file offset of the section table              */
    uint32_t file_align;
    uint32_t size_headers;
    uint32_t sec_dir;      /* file offset of the security directory entry   */
    uint32_t cert_off;     /* certificate table: file offset and size       */
    uint32_t cert_size;
} pe_info;

/* Parse and bounds-check a PE32/PE32+ image. Returns 0, or -1. */
static int pe_open(pe_info *p, const uint8_t *b, size_t n) {
    memset(p, 0, sizeof *p);
    p->b = b;
    p->n = n;
    if (!b || n < 0x40u || b[0] != 'M' || b[1] != 'Z') return -1;
    uint32_t e = rd32(b, 0x3Cu);
    if (e < 0x40u || (uint64_t)e + 24u + 20u > n) return -1;
    if (b[e] != 'P' || b[e + 1] != 'E' || b[e + 2] || b[e + 3]) return -1;
    uint32_t opt = e + 24u;
    uint16_t magic = rd16(b, opt);
    if (magic == 0x10Bu) p->plus = 0;
    else if (magic == 0x20Bu) p->plus = 1;
    else return -1;
    uint32_t opt_min = p->plus ? 0x70u + 16u * 8u : 0x60u + 16u * 8u;
    uint32_t optsz = rd16(b, e + 20u);
    if (optsz < opt_min || (uint64_t)opt + optsz > n) return -1;
    p->opt = opt;
    p->nsec = rd16(b, e + 6u);
    p->sec_table = opt + optsz;
    if ((uint64_t)p->sec_table + (uint64_t)p->nsec * 40u > n) return -1;
    uint32_t nrv = rd32(b, opt + (p->plus ? 0x6Cu : 0x5Cu));
    if (nrv < 5u) return -1;
    p->file_align = rd32(b, opt + 36u);
    if (p->file_align == 0 || p->file_align > 0x10000u ||
        (p->file_align & (p->file_align - 1u)) != 0) return -1;
    p->size_headers = rd32(b, opt + 60u);
    if ((uint64_t)p->sec_table + (uint64_t)p->nsec * 40u > p->size_headers ||
        (uint64_t)p->size_headers > n) return -1;
    p->sec_dir = opt + (p->plus ? 0x70u : 0x60u) + 32u;
    p->cert_off = rd32(b, p->sec_dir);
    p->cert_size = rd32(b, p->sec_dir + 4u);
    if (p->cert_size) {
        if ((uint64_t)p->cert_off + p->cert_size > n) return -1;
        if (p->cert_off % 8u != 0) return -1;
        /* the table starts where the image ends: not inside a section */
        for (uint32_t i = 0; i < p->nsec; i++) {
            size_t s = p->sec_table + (size_t)i * 40u;
            uint32_t rsz = rd32(b, s + 16u), raw = rd32(b, s + 20u);
            if (rsz && (uint64_t)raw + rsz > p->cert_off) return -1;
        }
    }
    for (uint32_t i = 0; i < p->nsec; i++) {
        size_t s = p->sec_table + (size_t)i * 40u;
        uint32_t rsz = rd32(b, s + 16u), raw = rd32(b, s + 20u);
        if (rsz && (uint64_t)raw + rsz > n) return -1;
    }
    return 0;
}

typedef struct {
    uint32_t raw;
    uint32_t rsz;
} pe_sec_range;

static int sec_range_cmp(const void *a, const void *b) {
    const pe_sec_range *x = (const pe_sec_range *)a;
    const pe_sec_range *y = (const pe_sec_range *)b;
    return (x->raw > y->raw) - (x->raw < y->raw);
}

/* The Authenticode image hash, per Microsoft's PE Authenticode specification:
 * 1. Hash [0, CheckSum) — omitting the 4-byte CheckSum field;
 * 2. Hash [CheckSum+4, CertificateTableEntry) — omitting the 8-byte entry;
 * 3. Hash [CertificateTableEntry+8, SizeOfHeaders);
 * 4. Sort sections with SizeOfRawData > 0 by PointerToRawData ascending and
 *    hash each section's raw data, tracking sum_of_bytes_hashed;
 * 5. Hash any remaining overlay bytes [sum_of_bytes_hashed, file_size - cert_size). */
static int image_hash_core(const pe_info *p, const EVP_MD *md, unsigned char *out,
                           unsigned *out_len) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    if (!ctx) return -1;
    pe_sec_range *secs = NULL;
    int rc = -1;
    do {
        if (EVP_DigestInit_ex(ctx, md, NULL) != 1) break;
        if (EVP_DigestUpdate(ctx, p->b, p->opt + 64u) != 1) break;
        if (EVP_DigestUpdate(ctx, p->b + p->opt + 68u,
                             p->sec_dir - (p->opt + 68u)) != 1) break;
        if (EVP_DigestUpdate(ctx, p->b + p->sec_dir + 8u,
                             p->size_headers - (p->sec_dir + 8u)) != 1) break;
        uint64_t sum = p->size_headers;
        if (p->nsec > 0) {
            secs = malloc((size_t)p->nsec * sizeof *secs);
            if (!secs) break;
            uint32_t nvalid = 0;
            for (uint32_t i = 0; i < p->nsec; i++) {
                size_t s = p->sec_table + (size_t)i * 40u;
                uint32_t rsz = rd32(p->b, s + 16u);
                uint32_t raw = rd32(p->b, s + 20u);
                if (!rsz) continue;
                secs[nvalid].raw = raw;
                secs[nvalid].rsz = rsz;
                nvalid++;
            }
            if (nvalid > 1) qsort(secs, nvalid, sizeof *secs, sec_range_cmp);
            for (uint32_t i = 0; i < nvalid; i++) {
                if (EVP_DigestUpdate(ctx, p->b + secs[i].raw, secs[i].rsz) != 1)
                    goto finish;
                sum += secs[i].rsz;
            }
        }
        uint64_t extra_end = (uint64_t)p->n - (uint64_t)p->cert_size;
        if (extra_end > sum) {
            if (EVP_DigestUpdate(ctx, p->b + sum, (size_t)(extra_end - sum)) != 1)
                break;
        }
        unsigned len = 0;
        if (EVP_DigestFinal_ex(ctx, out, &len) != 1) break;
        *out_len = len;
        rc = 0;
    } while (0);
finish:
    free(secs);
    EVP_MD_CTX_free(ctx);
    return rc;
}

static int md_by_oid(const ASN1_OBJECT *obj, const EVP_MD **out) {
    int nid = OBJ_obj2nid(obj);
    if (nid == NID_undef) return -1;
    const EVP_MD *md = EVP_get_digestbynid(nid);
    if (!md) return -1;
    *out = md;
    return 0;
}

int d2r_authenticode_image_hash(const uint8_t *pe, size_t len, const char *md_name,
                                unsigned char *out, size_t *out_len) {
    pe_info p;
    const EVP_MD *md = NULL;
    if (!pe || !out || !out_len || !md_name) return -1;
    if (pe_open(&p, pe, len) != 0) return -1;
    md = EVP_get_digestbyname(md_name);
    if (!md) return -1;
    unsigned n = 0;
    if (image_hash_core(&p, md, out, &n) != 0) return -1;
    *out_len = n;
    return 0;
}

static int digest_buf(const EVP_MD *md, const unsigned char *data, size_t len,
                      unsigned char *out, unsigned *out_len) {
    unsigned n = 0;
    if (!EVP_Digest(data, len, out, &n, md, NULL)) return -1;
    *out_len = n;
    return 0;
}

/* ---- a small DER reader (definite lengths; the only encoding signtool
 * produces; anything else is refused as malformed) ------------------------- */

typedef struct {
    const unsigned char *p;
    const unsigned char *end;
} der;

static int der_read(der *d, unsigned *tag, const unsigned char **val, size_t *len) {
    if ((size_t)(d->end - d->p) < 2u) return -1;
    const unsigned char *q = d->p;
    unsigned t = *q++;
    if ((t & 0x1Fu) == 0x1Fu) return -1;         /* multi-byte tag numbers */
    if (q >= d->end) return -1;
    unsigned l = *q++;
    if (l & 0x80u) {
        unsigned nb = l & 0x7Fu;
        if (nb == 0 || nb > 4u || (size_t)(d->end - q) < nb) return -1;
        l = 0;
        for (unsigned i = 0; i < nb; i++) l = (l << 8) | *q++;
    }
    if ((size_t)(d->end - q) < l) return -1;
    *tag = t;
    *val = q;
    *len = l;
    d->p = q + l;
    return 0;
}

static void der_init(der *d, const unsigned char *p, size_t n) {
    d->p = p;
    d->end = p + n;
}

static int der_read_tlv(der *d, unsigned *tag, const unsigned char **tlv,
                        size_t *tlv_len, const unsigned char **val, size_t *len) {
    const unsigned char *start = d->p;
    if (der_read(d, tag, val, len) != 0) return -1;
    if (tlv) *tlv = start;
    if (tlv_len) *tlv_len = (size_t)(d->p - start);
    return 0;
}

static int oid_equals(const ASN1_OBJECT *obj, const char *dotted) {
    if (!obj || !dotted) return 0;
    char buf[128];
    int n = OBJ_obj2txt(buf, (int)sizeof buf, obj, 1);
    return n > 0 && (size_t)n < sizeof buf && strcmp(buf, dotted) == 0;
}

static int parse_alg_id_md(const unsigned char *seq_val, size_t seq_len,
                           const EVP_MD **md_out) {
    der d;
    der_init(&d, seq_val, seq_len);
    unsigned t = 0;
    const unsigned char *tlv = NULL, *v = NULL;
    size_t tlv_len = 0, vlen = 0;
    if (der_read_tlv(&d, &t, &tlv, &tlv_len, &v, &vlen) != 0 || t != 0x06u)
        return -1;
    ASN1_OBJECT *o = NULL;
    const unsigned char *pp = tlv;
    if (!d2i_ASN1_OBJECT(&o, &pp, (long)tlv_len)) return -1;
    int rc = md_by_oid(o, md_out);
    ASN1_OBJECT_free(o);
    return rc;
}

/* ---- signature verification --------------------------------------------- */

/* Verify `sig` over `tbs`. digest_alg names the hash; enc_alg the signature
 * scheme. Returns 0 when the signature verifies, -1 otherwise (the caller
 * separates "malformed" from "does not verify" with scheme_supported). */
static int scheme_supported(const X509_ALGOR *digest_alg, const X509_ALGOR *enc_alg,
                            const EVP_MD **md_out) {
    if (!digest_alg || !enc_alg) return 0;
    const EVP_MD *md = NULL;
    int dnid = OBJ_obj2nid(digest_alg->algorithm);
    if (dnid == NID_undef) return 0;
    md = EVP_get_digestbynid(dnid);
    if (!md) return 0;
    int enid = OBJ_obj2nid(enc_alg->algorithm);
    int implied = -1;
    switch (enid) {
    case NID_rsaEncryption:            /* PKCS#1 v1.5, hash from digest_alg */
        break;
    case NID_sha1WithRSAEncryption:    implied = NID_sha1; break;
    case NID_sha256WithRSAEncryption:  implied = NID_sha256; break;
    case NID_sha384WithRSAEncryption:  implied = NID_sha384; break;
    case NID_sha512WithRSAEncryption:  implied = NID_sha512; break;
    case NID_sha224WithRSAEncryption:  implied = NID_sha224; break;
    case NID_ecdsa_with_SHA1:          implied = NID_sha1; break;
    case NID_ecdsa_with_SHA224:        implied = NID_sha224; break;
    case NID_ecdsa_with_SHA256:        implied = NID_sha256; break;
    case NID_ecdsa_with_SHA384:        implied = NID_sha384; break;
    case NID_ecdsa_with_SHA512:        implied = NID_sha512; break;
    case NID_rsassaPss:
        break;
    default:
        return 0;
    }
    if (implied >= 0 && implied != dnid) return 0;   /* CMS: one hash */
    *md_out = md;
    return 1;
}

/* RFC 4055 parameters that this verifier handles: the hash of the
 * signature scheme equals the message digest algorithm, MGF1 with the same
 * hash, any salt length. Returns 1 when usable (salt length in *salt), else
 * 0. */
static int pss_params(const X509_ALGOR *enc_alg, const EVP_MD *md, int *salt) {
    *salt = EVP_MD_get_size(md);
    const ASN1_TYPE *par = enc_alg ? enc_alg->parameter : NULL;
    if (!par) return 1;                      /* defaults: SHA-1 */
    if (par->type != V_ASN1_SEQUENCE) return 0;
    der outer, d;
    der_init(&outer, ASN1_STRING_get0_data(par->value.sequence),
             (size_t)asn1_str_len(par->value.sequence));
    unsigned ot = 0;
    const unsigned char *ov = NULL;
    size_t on = 0;
    if (der_read(&outer, &ot, &ov, &on) != 0 || ot != 0x30u) return 0;
    der_init(&d, ov, on);
    while (d.p < d.end) {
        unsigned tag;
        const unsigned char *v;
        size_t n;
        if (der_read(&d, &tag, &v, &n) != 0) return 0;
        if (tag == 0xA0u) {                  /* hashAlgorithm [0] */
            der a;
            der_init(&a, v, n);
            unsigned t2;
            const unsigned char *v2;
            size_t n2;
            if (der_read(&a, &t2, &v2, &n2) != 0 || t2 != 0x30u) return 0;
            const EVP_MD *hmd = NULL;
            if (parse_alg_id_md(v2, n2, &hmd) != 0 || EVP_MD_type(hmd) != EVP_MD_type(md))
                return 0;
        } else if (tag == 0xA1u) {           /* maskGenAlgorithm [1] */
            der a, seq;
            der_init(&a, v, n);
            unsigned t2;
            const unsigned char *v2, *tlv = NULL;
            size_t n2, tlv_len = 0;
            if (der_read(&a, &t2, &v2, &n2) != 0 || t2 != 0x30u) return 0;
            der_init(&seq, v2, n2);
            if (der_read_tlv(&seq, &t2, &tlv, &tlv_len, &v2, &n2) != 0 || t2 != 0x06u)
                return 0;
            ASN1_OBJECT *mo = NULL;
            const unsigned char *pp = tlv;
            if (!d2i_ASN1_OBJECT(&mo, &pp, (long)tlv_len)) return 0;
            int is_mgf1 = oid_equals(mo, "1.2.840.113549.1.1.8");
            ASN1_OBJECT_free(mo);
            if (!is_mgf1) return 0;
            if (der_read(&seq, &t2, &v2, &n2) != 0 || t2 != 0x30u) return 0;
            const EVP_MD *mmd = NULL;
            if (parse_alg_id_md(v2, n2, &mmd) != 0 || EVP_MD_type(mmd) != EVP_MD_type(md))
                return 0;
        } else if (tag == 0xA2u) {           /* saltLength [2] EXPLICIT */
            der a;
            der_init(&a, v, n);
            unsigned t2;
            const unsigned char *v2;
            size_t n2;
            if (der_read(&a, &t2, &v2, &n2) != 0 || t2 != 0x02u || n2 == 0 || n2 > 4u)
                return 0;
            long sv = 0;
            for (size_t i = 0; i < n2; i++) sv = (sv << 8) | v2[i];
            if (sv < 0 || sv > 1024) return 0;
            *salt = (int)sv;
        } else if (tag == 0xA3u) {
            /* trailerField [3]: only the default (1) is defined */
            der a;
            der_init(&a, v, n);
            unsigned t2;
            const unsigned char *v2;
            size_t n2;
            if (der_read(&a, &t2, &v2, &n2) != 0 || t2 != 0x02u || n2 != 1u || v2[0] != 1u)
                return 0;
        } else {
            return 0;
        }
    }
    return 1;
}

static int verify_signature(X509 *cert, const X509_ALGOR *digest_alg,
                            const X509_ALGOR *enc_alg, const unsigned char *tbs,
                            size_t tbs_len, const unsigned char *sig, size_t sig_len,
                            int allow_raw_pkcs1, int *malformed) {
    const EVP_MD *md = NULL;
    *malformed = 1;
    if (!scheme_supported(digest_alg, enc_alg, &md)) return -1;
    EVP_PKEY *pkey = X509_get0_pubkey(cert);
    if (!pkey) return -1;
    int kid = EVP_PKEY_get_id(pkey);
    int enid = OBJ_obj2nid(enc_alg->algorithm);
    int is_rsa_scheme = (enid == NID_rsaEncryption || enid == NID_rsassaPss ||
                         enid == NID_sha1WithRSAEncryption ||
                         enid == NID_sha224WithRSAEncryption ||
                         enid == NID_sha256WithRSAEncryption ||
                         enid == NID_sha384WithRSAEncryption ||
                         enid == NID_sha512WithRSAEncryption);
    if (is_rsa_scheme && kid != EVP_PKEY_RSA) return -1;
    if (!is_rsa_scheme && kid != EVP_PKEY_EC) return -1;
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    EVP_PKEY_CTX *pctx = NULL;
    int rc = -1;
    ERR_clear_error();
    do {
        if (EVP_DigestVerifyInit(ctx, &pctx, md, NULL, pkey) != 1) break;
        if (enid == NID_rsassaPss) {
            int salt = 0;
            if (!pss_params(enc_alg, md, &salt)) break;
            if (EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING) <= 0) break;
            if (EVP_PKEY_CTX_set_rsa_pss_saltlen(pctx, salt) <= 0) break;
            if (EVP_PKEY_CTX_set_rsa_mgf1_md(pctx, md) <= 0) break;
        }
        *malformed = 0;
        rc = (EVP_DigestVerify(ctx, sig, sig_len, tbs, tbs_len) == 1) ? 0 : -1;
        /* Legacy VeriSign/Symantec PKCS#9 countersignatures sign the raw
         * digest with PKCS#1 v1.5 padding (omitting the DigestInfo wrapper). */
        if (rc != 0 && allow_raw_pkcs1 && enid == NID_rsaEncryption) {
            unsigned char calc[EVP_MAX_MD_SIZE];
            unsigned calc_len = 0;
            if (digest_buf(md, tbs, tbs_len, calc, &calc_len) == 0) {
                EVP_PKEY_CTX *rctx = EVP_PKEY_CTX_new(pkey, NULL);
                if (rctx) {
                    unsigned char rec[1024];
                    size_t rlen = 0;
                    /* Query call sets rlen to maximum RSA output size (e.g. 256),
                     * not the recovered raw digest length. */
                    if (EVP_PKEY_verify_recover_init(rctx) == 1 &&
                        EVP_PKEY_CTX_set_rsa_padding(rctx, RSA_PKCS1_PADDING) > 0 &&
                        EVP_PKEY_verify_recover(rctx, NULL, &rlen, sig, sig_len) == 1 &&
                        rlen <= sizeof rec) {
                        if (EVP_PKEY_verify_recover(rctx, rec, &rlen, sig, sig_len) == 1 &&
                            rlen == calc_len &&
                            CRYPTO_memcmp(rec, calc, calc_len) == 0) {
                            rc = 0;
                        }
                    }
                    EVP_PKEY_CTX_free(rctx);
                }
            }
        }
    } while (0);
    EVP_MD_CTX_free(ctx);
    ERR_clear_error();
    return rc;
}

/* ---- DER SET OF X509_ATTRIBUTE (for CMS/PKCS#7 authenticated attrs) ----- */

typedef struct {
    unsigned char *buf;
    size_t len;
} der_item;

static int der_item_cmp(const void *a, const void *b) {
    const der_item *x = (const der_item *)a;
    const der_item *y = (const der_item *)b;
    size_t m = x->len < y->len ? x->len : y->len;
    int r = memcmp(x->buf, y->buf, m);
    if (r != 0) return r;
    return (x->len > y->len) - (x->len < y->len);
}

static size_t der_len_bytes(size_t n) {
    if (n < 0x80u) return 1u;
    if (n <= 0xFFu) return 2u;
    if (n <= 0xFFFFu) return 3u;
    if (n <= 0xFFFFFFu) return 4u;
    return 5u;
}

static void der_write_len(unsigned char *p, size_t n) {
    if (n < 0x80u) {
        p[0] = (unsigned char)n;
    } else if (n <= 0xFFu) {
        p[0] = 0x81u; p[1] = (unsigned char)n;
    } else if (n <= 0xFFFFu) {
        p[0] = 0x82u; p[1] = (unsigned char)(n >> 8); p[2] = (unsigned char)n;
    } else if (n <= 0xFFFFFFu) {
        p[0] = 0x83u; p[1] = (unsigned char)(n >> 16);
        p[2] = (unsigned char)(n >> 8); p[3] = (unsigned char)n;
    } else {
        p[0] = 0x84u; p[1] = (unsigned char)(n >> 24);
        p[2] = (unsigned char)(n >> 16);
        p[3] = (unsigned char)(n >> 8); p[4] = (unsigned char)n;
    }
}

/* DER-encode `attrs` as a sorted SET OF (tag 0x31), per RFC 2315 §9.3 /
 * RFC 5652 §5.4. Caller frees *out. Returns 0 on success, -1 on error. */
static int encode_auth_attrs_set(const STACK_OF(X509_ATTRIBUTE) *attrs,
                                 unsigned char **out, size_t *out_len) {
    int n = attrs ? sk_X509_ATTRIBUTE_num(attrs) : 0;
    if (n <= 0) return -1;
    der_item *items = calloc((size_t)n, sizeof *items);
    if (!items) return -1;
    size_t body = 0;
    int ok = 1;
    for (int i = 0; i < n; i++) {
        X509_ATTRIBUTE *a = sk_X509_ATTRIBUTE_value(attrs, i);
        unsigned char *tmp = NULL;
        int l = i2d_X509_ATTRIBUTE(a, &tmp);
        if (l <= 0 || !tmp) { ok = 0; break; }
        items[i].buf = tmp;
        items[i].len = (size_t)l;
        body += (size_t)l;
    }
    unsigned char *res = NULL;
    size_t total = 0;
    if (ok) {
        qsort(items, (size_t)n, sizeof *items, der_item_cmp);
        size_t lb = der_len_bytes(body);
        total = 1u + lb + body;
        res = malloc(total);
        if (!res) {
            ok = 0;
        } else {
            res[0] = 0x31u;
            der_write_len(res + 1u, body);
            size_t off = 1u + lb;
            for (int i = 0; i < n; i++) {
                memcpy(res + off, items[i].buf, items[i].len);
                off += items[i].len;
            }
        }
    }
    for (int i = 0; i < n; i++) OPENSSL_free(items[i].buf);
    free(items);
    if (!ok) return -1;
    *out = res;
    *out_len = total;
    return 0;
}

/* ---- signer lookup, names, time, EKU, chain ----------------------------- */

static X509 *find_signer_cert(const STACK_OF(X509) *certs,
                              const PKCS7_ISSUER_AND_SERIAL *ias) {
    if (!certs || !ias || !ias->issuer || !ias->serial) return NULL;
    int n = sk_X509_num(certs);
    for (int i = 0; i < n; i++) {
        X509 *x = sk_X509_value(certs, i);
        if (X509_NAME_cmp(X509_get_issuer_name(x), ias->issuer) == 0 &&
            ASN1_INTEGER_cmp(X509_get0_serialNumber(x), ias->serial) == 0) {
            return x;
        }
    }
    return NULL;
}

static int copy_name_attr_utf8(const X509_NAME *name, const char *oid,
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

static void extract_subject_names(X509 *cert, d2r_trust_result *out) {
    const X509_NAME *subj = X509_get_subject_name(cert);
    if (!subj) return;
    /* X.500 string form via BIO */
    BIO *bio = BIO_new(BIO_s_mem());
    if (bio) {
        if (X509_NAME_print_ex(bio, subj, 0,
                               XN_FLAG_RFC2253 & ~ASN1_STRFLGS_ESC_MSB) >= 0) {
            char *p = NULL;
            long n = BIO_get_mem_data(bio, &p);
            if (p && n > 0) {
                size_t copy = (size_t)n < sizeof out->signer_name - 1u
                                  ? (size_t)n
                                  : sizeof out->signer_name - 1u;
                memcpy(out->signer_name, p, copy);
                out->signer_name[copy] = '\0';
            }
        }
        BIO_free(bio);
    }
    copy_name_attr_utf8(subj, OID_O, out->signer_org, sizeof out->signer_org);
    /* Win32 CERT_NAME_SIMPLE_DISPLAY_TYPE: CN, else OU, else O */
    if (!copy_name_attr_utf8(subj, OID_CN, out->signer_simple,
                             sizeof out->signer_simple)) {
        if (!copy_name_attr_utf8(subj, "2.5.4.11", out->signer_simple,
                                 sizeof out->signer_simple)) {
            copy_name_attr_utf8(subj, OID_O, out->signer_simple,
                                sizeof out->signer_simple);
        }
    }
}

/* Pure UTC struct tm -> time_t (avoids non-POSIX timegm). */
static time_t utc_tm_to_time(const struct tm *tm) {
    int64_t y = (int64_t)tm->tm_year + 1900;
    int64_t m = (int64_t)tm->tm_mon + 1;
    int64_t d = (int64_t)tm->tm_mday;
    if (m <= 2) { y -= 1; m += 12; }
    int64_t days = 365 * y + y / 4 - y / 100 + y / 400 +
                   (153 * (m - 3) + 2) / 5 + d - 719469;
    return (time_t)(days * 86400 + tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec);
}

static int parse_asn1_time_to_epoch(const ASN1_TIME *t, time_t *out) {
    if (!t || !out) return -1;
    struct tm tm;
    memset(&tm, 0, sizeof tm);
    if (ASN1_TIME_to_tm(t, &tm) != 1) return -1;
    *out = utc_tm_to_time(&tm);
    return 0;
}

static int cert_has_eku(X509 *cert, const char *const *allowed_oids,
                        int allow_no_eku) {
    EXTENDED_KEY_USAGE *eku = X509_get_ext_d2i(cert, NID_ext_key_usage, NULL, NULL);
    if (!eku) return allow_no_eku;
    int ok = 0;
    int n = sk_ASN1_OBJECT_num(eku);
    for (int i = 0; i < n && !ok; i++) {
        const ASN1_OBJECT *o = sk_ASN1_OBJECT_value(eku, i);
        if (oid_equals(o, OID_ANY_EXTENDED_USAGE)) { ok = 1; break; }
        for (size_t j = 0; allowed_oids[j]; j++) {
            if (oid_equals(o, allowed_oids[j])) { ok = 1; break; }
        }
    }
    EXTENDED_KEY_USAGE_free(eku);
    return ok;
}

static d2r_trust_status verify_cert_chain_in_store(X509 *leaf,
                                                   const STACK_OF(X509) *untrusted,
                                                   X509_STORE *xst,
                                                   time_t at_time,
                                                   int *err_out, int *depth_out) {
    if (err_out) *err_out = 0;
    if (depth_out) *depth_out = 0;
    if (!xst) {
        if (err_out) *err_out = X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY;
        return D2R_TRUST_UNTRUSTED;
    }
    X509_STORE_CTX *ctx = X509_STORE_CTX_new();
    if (!ctx) return D2R_TRUST_BAD_FORMAT;
    /* X509_STORE_CTX_init takes a non-const STACK_OF(X509)* (does not mutate). */
    STACK_OF(X509) *u = sk_X509_dup(untrusted);
    d2r_trust_status st = D2R_TRUST_UNTRUSTED;
    ERR_clear_error();
    if (X509_STORE_CTX_init(ctx, xst, leaf, u) == 1) {
        X509_VERIFY_PARAM *param = X509_STORE_CTX_get0_param(ctx);
        if (param) {
            X509_VERIFY_PARAM_set_time(param, at_time);
            X509_VERIFY_PARAM_set_purpose(param, X509_PURPOSE_ANY);
        }
        int rc = X509_verify_cert(ctx);
        int verr = X509_STORE_CTX_get_error(ctx);
        if (err_out) *err_out = verr;
        if (rc == 1) {
            STACK_OF(X509) *ch = X509_STORE_CTX_get1_chain(ctx);
            if (ch) {
                if (depth_out) *depth_out = sk_X509_num(ch);
                sk_X509_pop_free(ch, X509_free);
            }
            st = D2R_TRUST_OK;
        } else {
            switch (verr) {
            case X509_V_ERR_CERT_HAS_EXPIRED:
            case X509_V_ERR_CERT_NOT_YET_VALID:
                st = D2R_TRUST_EXPIRED;
                break;
            case X509_V_ERR_INVALID_PURPOSE:
            case X509_V_ERR_KEYUSAGE_NO_CERTSIGN:
                st = D2R_TRUST_WRONG_USAGE;
                break;
            default:
                st = D2R_TRUST_UNTRUSTED;
                break;
            }
        }
    }
    sk_X509_free(u);
    X509_STORE_CTX_free(ctx);
    ERR_clear_error();
    return st;
}

static d2r_trust_status verify_cert_chain(X509 *leaf,
                                          const STACK_OF(X509) *untrusted,
                                          const d2r_trust_store *store,
                                          time_t at_time,
                                          int *err_out, int *depth_out) {
    return verify_cert_chain_in_store(leaf, untrusted, store ? store->st : NULL,
                                      at_time, err_out, depth_out);
}

/* ---- authenticated attribute helpers ------------------------------------ */

static const ASN1_TYPE *find_attr_single(const STACK_OF(X509_ATTRIBUTE) *attrs,
                                         const char *oid) {
    if (!attrs) return NULL;
    int n = sk_X509_ATTRIBUTE_num(attrs);
    for (int i = 0; i < n; i++) {
        X509_ATTRIBUTE *a = sk_X509_ATTRIBUTE_value(attrs, i);
        if (oid_equals(X509_ATTRIBUTE_get0_object(a), oid)) {
            if (X509_ATTRIBUTE_count(a) >= 1)
                return X509_ATTRIBUTE_get0_type(a, 0);
        }
    }
    return NULL;
}

/* Verify `si`'s signed attributes (contentType, messageDigest of `content`)
 * and cryptographic signature using `cert`. Returns D2R_TRUST_OK or error. */
static d2r_trust_status verify_signer_info(const PKCS7_SIGNER_INFO *si,
                                           X509 *cert,
                                           const char *expected_ct_oid,
                                           const unsigned char *content,
                                           size_t content_len,
                                           int allow_raw_pkcs1,
                                           char *detail) {
    const STACK_OF(X509_ATTRIBUTE) *auth = PKCS7_get_signed_attributes((PKCS7_SIGNER_INFO *)si);
    if (!auth || sk_X509_ATTRIBUTE_num(auth) <= 0) {
        set_detail(detail, "signer info has no authenticated attributes");
        return D2R_TRUST_BAD_FORMAT;
    }
    const EVP_MD *md = NULL;
    if (!si->digest_alg || md_by_oid(si->digest_alg->algorithm, &md) != 0) {
        set_detail(detail, "unsupported signer digest algorithm");
        return D2R_TRUST_BAD_FORMAT;
    }
    /* contentType (1.2.840.113549.1.9.3) */
    if (expected_ct_oid) {
        const ASN1_TYPE *ct = find_attr_single(auth, "1.2.840.113549.1.9.3");
        if (!ct || ct->type != V_ASN1_OBJECT || !oid_equals(ct->value.object, expected_ct_oid)) {
            set_detail(detail, "signed contentType attribute mismatch");
            return D2R_TRUST_BAD_SIGNATURE;
        }
    }
    /* messageDigest (1.2.840.113549.1.9.4) */
    const ASN1_TYPE *md_attr = find_attr_single(auth, "1.2.840.113549.1.9.4");
    if (!md_attr || md_attr->type != V_ASN1_OCTET_STRING) {
        set_detail(detail, "missing signed messageDigest attribute");
        return D2R_TRUST_BAD_FORMAT;
    }
    unsigned char calc[EVP_MAX_MD_SIZE];
    unsigned calc_len = 0;
    if (digest_buf(md, content, content_len, calc, &calc_len) != 0) {
        set_detail(detail, "failed to hash signed content");
        return D2R_TRUST_BAD_FORMAT;
    }
    if ((unsigned)asn1_str_len(md_attr->value.octet_string) != calc_len ||
        CRYPTO_memcmp(ASN1_STRING_get0_data(md_attr->value.octet_string), calc, calc_len) != 0) {
        set_detail(detail, "signed messageDigest does not match content");
        return D2R_TRUST_BAD_SIGNATURE;
    }
    /* Re-encode auth_attr as DER SET OF and verify signature */
    unsigned char *set_der = NULL;
    size_t set_len = 0;
    if (encode_auth_attrs_set(auth, &set_der, &set_len) != 0) {
        set_detail(detail, "failed to DER-encode authenticated attributes");
        return D2R_TRUST_BAD_FORMAT;
    }
    int malformed = 0;
    int vrc = verify_signature(cert, si->digest_alg, si->digest_enc_alg,
                               set_der, set_len,
                               ASN1_STRING_get0_data(si->enc_digest),
                               (size_t)asn1_str_len(si->enc_digest),
                               allow_raw_pkcs1, &malformed);
    free(set_der);
    if (vrc != 0) {
        set_detail(detail, malformed ? "malformed signature parameters"
                                     : "cryptographic signature verification failed");
        return malformed ? D2R_TRUST_BAD_FORMAT : D2R_TRUST_BAD_SIGNATURE;
    }
    return D2R_TRUST_OK;
}

/* ---- countersignatures (RFC 3161 and legacy PKCS#9) --------------------- */

static const char *const k_tsa_ekus[] = { OID_KP_TIME_STAMPING, NULL };
static const char *const k_cs_ekus[]  = {
    OID_KP_CODE_SIGNING, OID_MS_INDIVIDUAL_CS, OID_MS_COMMERCIAL_CS, NULL
};

/* Parse TSTInfo SEQUENCE: extract messageImprint (hashAlg + hashedMessage)
 * and genTime (GeneralizedTime). Returns 0 on success. */
static int parse_tstinfo(const unsigned char *buf, size_t len,
                         const EVP_MD **imprint_md,
                         const unsigned char **imprint_hash,
                         size_t *imprint_hash_len,
                         time_t *gen_time) {
    der outer, d;
    der_init(&outer, buf, len);
    unsigned t = 0;
    const unsigned char *v = NULL;
    size_t n = 0;
    if (der_read(&outer, &t, &v, &n) != 0 || t != 0x30u) return -1;
    der_init(&d, v, n);
    /* version INTEGER */
    if (der_read(&d, &t, &v, &n) != 0 || t != 0x02u) return -1;
    /* policy OID */
    if (der_read(&d, &t, &v, &n) != 0 || t != 0x06u) return -1;
    /* messageImprint SEQUENCE { hashAlgorithm AlgorithmIdentifier, hashedMessage OCTET STRING } */
    if (der_read(&d, &t, &v, &n) != 0 || t != 0x30u) return -1;
    der mi;
    der_init(&mi, v, n);
    if (der_read(&mi, &t, &v, &n) != 0 || t != 0x30u) return -1;
    if (parse_alg_id_md(v, n, imprint_md) != 0) return -1;
    if (der_read(&mi, &t, &v, &n) != 0 || t != 0x04u) return -1;
    *imprint_hash = v;
    *imprint_hash_len = n;
    /* serialNumber INTEGER */
    if (der_read(&d, &t, &v, &n) != 0 || t != 0x02u) return -1;
    /* genTime GeneralizedTime (tag 0x18) */
    const unsigned char *gt_tlv = NULL;
    size_t gt_tlv_len = 0;
    if (der_read_tlv(&d, &t, &gt_tlv, &gt_tlv_len, &v, &n) != 0 || t != 0x18u)
        return -1;
    ASN1_GENERALIZEDTIME *gt = NULL;
    const unsigned char *pp = gt_tlv;
    if (!d2i_ASN1_GENERALIZEDTIME(&gt, &pp, (long)gt_tlv_len)) return -1;
    int rc = parse_asn1_time_to_epoch(gt, gen_time);
    ASN1_GENERALIZEDTIME_free(gt);
    return rc;
}

static int verify_rfc3161_attr(const ASN1_TYPE *val,
                               const unsigned char *sig_bytes, size_t sig_len,
                               const d2r_trust_store *store,
                               time_t *ts_out, int *tsa_err_out) {
    if (!val || val->type != V_ASN1_SEQUENCE) return 0;
    const unsigned char *p = ASN1_STRING_get0_data(val->value.sequence);
    long plen = asn1_str_len(val->value.sequence);
    ERR_clear_error();
    PKCS7 *ts7 = d2i_PKCS7(NULL, &p, plen);
    if (!ts7) return 0;
    int ok = 0;
    do {
        if (!PKCS7_type_is_signed(ts7) || !ts7->d.sign || !ts7->d.sign->contents) break;
        PKCS7_SIGNED *ts = ts7->d.sign;
        if (!oid_equals(ts->contents->type, OID_CT_TSTINFO)) break;
        const ASN1_TYPE *other = ts->contents->d.other;
        if (!other || other->type != V_ASN1_OCTET_STRING) break;
        const unsigned char *tst = ASN1_STRING_get0_data(other->value.octet_string);
        size_t tst_len = (size_t)asn1_str_len(other->value.octet_string);
        const EVP_MD *imp_md = NULL;
        const unsigned char *imp_hash = NULL;
        size_t imp_len = 0;
        time_t gt = 0;
        if (parse_tstinfo(tst, tst_len, &imp_md, &imp_hash, &imp_len, &gt) != 0) break;
        /* Verify messageImprint matches signer's signature */
        unsigned char calc[EVP_MAX_MD_SIZE];
        unsigned calc_len = 0;
        if (digest_buf(imp_md, sig_bytes, sig_len, calc, &calc_len) != 0) break;
        if (imp_len != calc_len || CRYPTO_memcmp(imp_hash, calc, calc_len) != 0) break;
        /* Verify TSA signer info */
        if (!ts->signer_info || sk_PKCS7_SIGNER_INFO_num(ts->signer_info) < 1) break;
        PKCS7_SIGNER_INFO *tsi = sk_PKCS7_SIGNER_INFO_value(ts->signer_info, 0);
        X509 *tcert = find_signer_cert(ts->cert, tsi->issuer_and_serial);
        if (!tcert) break;
        if (!cert_has_eku(tcert, k_tsa_ekus, 0)) break;
        if (verify_signer_info(tsi, tcert, OID_CT_TSTINFO, tst, tst_len, 0, NULL) != D2R_TRUST_OK)
            break;
        int terr = 0, tdepth = 0;
        d2r_trust_status tst_rc = verify_cert_chain(tcert, ts->cert, store, gt, &terr, &tdepth);
        if (tst_rc == D2R_TRUST_UNTRUSTED && store && store->tsa_st) {
            int herr = 0, hdepth = 0;
            if (verify_cert_chain_in_store(tcert, ts->cert, store->tsa_st, gt,
                                           &herr, &hdepth) == D2R_TRUST_OK) {
                tst_rc = D2R_TRUST_OK;
                terr = 0;
            }
        }
        if (tst_rc != D2R_TRUST_OK) {
            if (tsa_err_out) *tsa_err_out = terr;
            break;
        }
        *ts_out = gt;
        if (tsa_err_out) *tsa_err_out = 0;
        ok = 1;
    } while (0);
    PKCS7_free(ts7);
    return ok;
}

static int verify_pkcs9_countersig_attr(const ASN1_TYPE *val,
                                        const STACK_OF(X509) *outer_certs,
                                        const unsigned char *sig_bytes, size_t sig_len,
                                        const d2r_trust_store *store,
                                        time_t *ts_out, int *tsa_err_out) {
    if (!val || val->type != V_ASN1_SEQUENCE) return 0;
    const unsigned char *p = ASN1_STRING_get0_data(val->value.sequence);
    long plen = asn1_str_len(val->value.sequence);
    ERR_clear_error();
    PKCS7_SIGNER_INFO *csi = d2i_PKCS7_SIGNER_INFO(NULL, &p, plen);
    if (!csi) return 0;
    int ok = 0;
    do {
        X509 *tcert = find_signer_cert(outer_certs, csi->issuer_and_serial);
        if (!tcert) break;
        if (!cert_has_eku(tcert, k_tsa_ekus, 1)) break;
        if (verify_signer_info(csi, tcert, NULL, sig_bytes, sig_len, 1, NULL) != D2R_TRUST_OK)
            break;
        const STACK_OF(X509_ATTRIBUTE) *auth = PKCS7_get_signed_attributes(csi);
        const ASN1_TYPE *st_attr = find_attr_single(auth, "1.2.840.113549.1.9.5");
        if (!st_attr || (st_attr->type != V_ASN1_UTCTIME &&
                         st_attr->type != V_ASN1_GENERALIZEDTIME))
            break;
        time_t st = 0;
        if (parse_asn1_time_to_epoch(st_attr->value.asn1_string, &st) != 0) break;
        int terr = 0, tdepth = 0;
        d2r_trust_status tst_rc = verify_cert_chain(tcert, outer_certs, store, st, &terr, &tdepth);
        if (tst_rc == D2R_TRUST_UNTRUSTED && store && store->tsa_st) {
            int herr = 0, hdepth = 0;
            if (verify_cert_chain_in_store(tcert, outer_certs, store->tsa_st, st,
                                           &herr, &hdepth) == D2R_TRUST_OK) {
                tst_rc = D2R_TRUST_OK;
                terr = 0;
            }
        }
        if (tst_rc != D2R_TRUST_OK) {
            if (tsa_err_out) *tsa_err_out = terr;
            break;
        }
        *ts_out = st;
        if (tsa_err_out) *tsa_err_out = 0;
        ok = 1;
    } while (0);
    PKCS7_SIGNER_INFO_free(csi);
    return ok;
}

static int try_countersignature(const PKCS7_SIGNER_INFO *si,
                                const STACK_OF(X509) *outer_certs,
                                const d2r_trust_store *store,
                                time_t *ts_out, int *tsa_err_out) {
    const STACK_OF(X509_ATTRIBUTE) *unauth =
        PKCS7_get_attributes((PKCS7_SIGNER_INFO *)si);
    if (!unauth) return 0;
    const unsigned char *sig = ASN1_STRING_get0_data(si->enc_digest);
    size_t sig_len = (size_t)asn1_str_len(si->enc_digest);
    int n = sk_X509_ATTRIBUTE_num(unauth);
    for (int i = 0; i < n; i++) {
        X509_ATTRIBUTE *a = sk_X509_ATTRIBUTE_value(unauth, i);
        const ASN1_OBJECT *obj = X509_ATTRIBUTE_get0_object(a);
        if (oid_equals(obj, OID_SPC_NESTED_SIG)) {
            for (int j = 0; j < X509_ATTRIBUTE_count(a); j++) {
                if (verify_rfc3161_attr(X509_ATTRIBUTE_get0_type(a, j),
                                        sig, sig_len, store, ts_out, tsa_err_out))
                    return 1;
            }
        } else if (oid_equals(obj, OID_PKCS9_COUNTERSIG)) {
            for (int j = 0; j < X509_ATTRIBUTE_count(a); j++) {
                if (verify_pkcs9_countersig_attr(X509_ATTRIBUTE_get0_type(a, j),
                                                 outer_certs, sig, sig_len,
                                                 store, ts_out, tsa_err_out))
                    return 1;
            }
        }
    }
    return 0;
}

/* ---- SpcIndirectDataContent --------------------------------------------- */

static int parse_spc_indirect_data(const unsigned char *seq_tlv, size_t seq_tlv_len,
                                   const unsigned char **inner_val, size_t *inner_len,
                                   const EVP_MD **img_md,
                                   const unsigned char **digest_out,
                                   size_t *digest_len_out) {
    der outer, d;
    der_init(&outer, seq_tlv, seq_tlv_len);
    unsigned t = 0;
    const unsigned char *v = NULL;
    size_t n = 0;
    if (der_read(&outer, &t, &v, &n) != 0 || t != 0x30u) return -1;
    *inner_val = v;
    *inner_len = n;
    der_init(&d, v, n);
    /* data SpcAttributeTypeAndOptionalValue ::= SEQUENCE { type OID, value ANY OPTIONAL } */
    if (der_read(&d, &t, &v, &n) != 0 || t != 0x30u) return -1;
    der data_seq;
    der_init(&data_seq, v, n);
    const unsigned char *oid_tlv = NULL;
    size_t oid_tlv_len = 0;
    if (der_read_tlv(&data_seq, &t, &oid_tlv, &oid_tlv_len, &v, &n) != 0 || t != 0x06u)
        return -1;
    ASN1_OBJECT *sip = NULL;
    const unsigned char *pp = oid_tlv;
    if (!d2i_ASN1_OBJECT(&sip, &pp, (long)oid_tlv_len)) return -1;
    int is_pe = oid_equals(sip, OID_SPC_SIPINFO);
    ASN1_OBJECT_free(sip);
    if (!is_pe) return -1;
    /* messageDigest DigestInfo ::= SEQUENCE { digestAlgorithm, digest OCTET STRING } */
    if (der_read(&d, &t, &v, &n) != 0 || t != 0x30u) return -1;
    der di;
    der_init(&di, v, n);
    if (der_read(&di, &t, &v, &n) != 0 || t != 0x30u) return -1;
    if (parse_alg_id_md(v, n, img_md) != 0) return -1;
    if (der_read(&di, &t, &v, &n) != 0 || t != 0x04u) return -1;
    if (n != (size_t)EVP_MD_get_size(*img_md)) return -1;
    *digest_out = v;
    *digest_len_out = n;
    return 0;
}

/* ---- verify one PKCS#7 Authenticode blob -------------------------------- */

static void verify_one_pkcs7(const pe_info *pe,
                             const unsigned char *blob, size_t blob_len,
                             const d2r_trust_store *store, time_t now,
                             d2r_trust_result *out) {
    const unsigned char *p = blob;
    ERR_clear_error();
    PKCS7 *p7 = d2i_PKCS7(NULL, &p, (long)blob_len);
    if (!p7) {
        out->status = D2R_TRUST_BAD_FORMAT;
        set_detail(out->detail, "d2i_PKCS7 failed");
        return;
    }
    do {
        if (!PKCS7_type_is_signed(p7) || !p7->d.sign || !p7->d.sign->contents) {
            out->status = D2R_TRUST_BAD_FORMAT;
            set_detail(out->detail, "PKCS#7 is not SignedData");
            break;
        }
        PKCS7_SIGNED *s = p7->d.sign;
        if (!oid_equals(s->contents->type, OID_SPC_INDIRECT_DATA)) {
            out->status = D2R_TRUST_BAD_FORMAT;
            set_detail(out->detail, "content type is not SpcIndirectDataContent");
            break;
        }
        const ASN1_TYPE *other = s->contents->d.other;
        if (!other || other->type != V_ASN1_SEQUENCE) {
            out->status = D2R_TRUST_BAD_FORMAT;
            set_detail(out->detail, "SpcIndirectDataContent is not a SEQUENCE");
            break;
        }
        const unsigned char *spc_inner = NULL, *signed_digest = NULL;
        size_t spc_inner_len = 0, signed_digest_len = 0;
        const EVP_MD *img_md = NULL;
        if (parse_spc_indirect_data(ASN1_STRING_get0_data(other->value.sequence),
                                    (size_t)asn1_str_len(other->value.sequence),
                                    &spc_inner, &spc_inner_len,
                                    &img_md, &signed_digest, &signed_digest_len) != 0) {
            out->status = D2R_TRUST_BAD_FORMAT;
            set_detail(out->detail, "malformed SpcIndirectDataContent");
            break;
        }
        /* Record digest metadata */
        const char *mname = EVP_MD_get0_name(img_md);
        if (mname) snprintf(out->digest_name, sizeof out->digest_name, "%s", mname);
        if (signed_digest_len <= sizeof out->digest) {
            memcpy(out->digest, signed_digest, signed_digest_len);
            out->digest_len = (unsigned)signed_digest_len;
        }
        /* Find signer certificate early so subject names are populated even on failure */
        if (!s->signer_info || sk_PKCS7_SIGNER_INFO_num(s->signer_info) < 1) {
            out->status = D2R_TRUST_BAD_FORMAT;
            set_detail(out->detail, "SignedData has no SignerInfo");
            break;
        }
        PKCS7_SIGNER_INFO *si = sk_PKCS7_SIGNER_INFO_value(s->signer_info, 0);
        X509 *signer = find_signer_cert(s->cert, si->issuer_and_serial);
        if (!signer) {
            out->status = D2R_TRUST_UNTRUSTED;
            set_detail(out->detail, "signer certificate not found in SignedData");
            break;
        }
        extract_subject_names(signer, out);

        /* Step 3: PE Authenticode image hash */
        unsigned char img_hash[EVP_MAX_MD_SIZE];
        unsigned img_hash_len = 0;
        if (image_hash_core(pe, img_md, img_hash, &img_hash_len) != 0) {
            out->status = D2R_TRUST_BAD_FORMAT;
            set_detail(out->detail, "failed to compute PE Authenticode hash");
            break;
        }
        if (img_hash_len != signed_digest_len ||
            CRYPTO_memcmp(img_hash, signed_digest, signed_digest_len) != 0) {
            out->status = D2R_TRUST_BAD_DIGEST;
            set_detail(out->detail, "PE image hash does not match signed digest");
            break;
        }

        /* Step 4: Signer's authenticated attributes and signature */
        d2r_trust_status sst = verify_signer_info(si, signer, OID_SPC_INDIRECT_DATA,
                                                  spc_inner, spc_inner_len, 0,
                                                  out->detail);
        if (sst != D2R_TRUST_OK) {
            out->status = sst;
            break;
        }

        /* Step 5a: Code-signing EKU */
        if (!cert_has_eku(signer, k_cs_ekus, 1)) {
            out->status = D2R_TRUST_WRONG_USAGE;
            set_detail(out->detail, "signer certificate lacks code-signing EKU");
            break;
        }

        /* Step 6: Countersignature (optional; supplies verification time when valid) */
        time_t ts_time = now;
        int tsa_err = 0;
        if (try_countersignature(si, s->cert, store, &ts_time, &tsa_err)) {
            out->has_timestamp = 1;
            out->signing_time = ts_time;
            out->tsa_chain_error = 0;
        } else {
            out->has_timestamp = 0;
            out->signing_time = now;
            out->tsa_chain_error = tsa_err;
        }

        /* Step 5b: Signer certificate chain against trust store at signing_time */
        d2r_trust_status cst = verify_cert_chain(signer, s->cert, store,
                                                 out->signing_time,
                                                 &out->chain_error,
                                                 &out->chain_depth);
        out->status = cst;
        if (cst == D2R_TRUST_OK) {
            out->trusted = 1;
            out->detail[0] = '\0';
        } else {
            set_detail(out->detail, "signer chain: %s",
                       X509_verify_cert_error_string(out->chain_error));
        }
    } while (0);
    PKCS7_free(p7);
}

/* ---- public entry points ------------------------------------------------ */

int d2r_authenticode_verify(const uint8_t *pe, size_t len,
                            const d2r_trust_store *store, time_t now,
                            d2r_trust_result *out) {
    if (!out) return -1;
    result_clear(out);
    if (!pe || len == 0) {
        out->status = D2R_TRUST_BAD_FORMAT;
        set_detail(out->detail, "empty PE buffer");
        return -1;
    }
    pe_info info;
    if (pe_open(&info, pe, len) != 0) {
        out->status = D2R_TRUST_BAD_FORMAT;
        set_detail(out->detail, "not a valid PE32/PE32+ image");
        return -1;
    }
    if (info.cert_off == 0 || info.cert_size == 0) {
        out->status = D2R_TRUST_NO_SIGNATURE;
        set_detail(out->detail, "PE has no certificate table");
        return 0;
    }
    uint64_t pos = info.cert_off;
    uint64_t end = (uint64_t)info.cert_off + info.cert_size;
    int found_pkcs7 = 0;
    while (pos + 8u <= end) {
        uint32_t dw_len = rd32(pe, (size_t)pos);
        uint16_t w_rev = rd16(pe, (size_t)pos + 4u);
        uint16_t w_type = rd16(pe, (size_t)pos + 6u);
        if (dw_len < 8u || pos + dw_len > end) {
            out->status = D2R_TRUST_BAD_FORMAT;
            set_detail(out->detail, "truncated WIN_CERTIFICATE entry");
            return 0;
        }
        out->signatures++;
        if (w_rev == 0x0200u && w_type == 0x0002u) {
            found_pkcs7 = 1;
            verify_one_pkcs7(&info, pe + pos + 8u, (size_t)(dw_len - 8u),
                             store, now, out);
            if (out->status != D2R_TRUST_OK) return 0;
        }
        pos += ((uint64_t)dw_len + 7u) & ~7ull;
    }
    if (!found_pkcs7) {
        out->status = D2R_TRUST_NO_SIGNATURE;
        set_detail(out->detail, "no WIN_CERT_TYPE_PKCS_SIGNED_DATA entry");
    }
    return 0;
}

int d2r_authenticode_verify_file(const char *path, const d2r_trust_store *store,
                                 time_t now, d2r_trust_result *out) {
    if (!out) return -1;
    result_clear(out);
    if (!path || !path[0]) {
        out->status = D2R_TRUST_IO_ERROR;
        set_detail(out->detail, "empty path");
        return -1;
    }
    unsigned char *data = NULL;
    size_t len = 0;
    if (read_file(path, &data, &len) != 0) {
        out->status = D2R_TRUST_IO_ERROR;
        set_detail(out->detail, "unable to read file");
        return -1;
    }
    int rc = d2r_authenticode_verify(data, len, store, now, out);
    free(data);
    return rc;
}
