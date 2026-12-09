/* tests/w95/trust_env_test.c — synthetic-fixture end-to-end tests for
 * d2r/authenticode.c and d2r/trust_env_adapters.c (wave-95 lane w95-crypto).
 *
 * Zero Blizzard bytes: generates a fresh RSA-2048 test CA + code-signing leaf
 * certificate chain, builds a synthetic PE32 image with an RT_VERSION resource
 * and an Authenticode PKCS#7 signature in-test via OpenSSL, and exercises all
 * 19 Win32 shims through the real d2r_call_guest() dispatcher.
 */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/address_space.h"
#include "d2r/authenticode.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_files_adapters.h"
#include "d2r/kernel32_sync_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/trust_env_adapters.h"
#include "d2r/win32_114d_adapters.h"
#include "d2r/winshim.h"

#include <openssl/asn1.h>
#include <openssl/evp.h>
#include <openssl/objects.h>
#include <openssl/opensslv.h>
#include <openssl/pem.h>
#include <openssl/pkcs7.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static int g_failures;
static int g_traps;

#define CHECK(cond) do {                                                    \
    if (!(cond)) {                                                          \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
        g_failures++;                                                       \
    }                                                                       \
} while (0)

static void test_cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    g_traps++;
    fprintf(stderr, "UNEXPECTED CPU TRAP pc=0x%08x: %s\n", pc, what);
}

static void test_mem_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    g_traps++;
    fprintf(stderr, "UNEXPECTED MEM TRAP addr=0x%08x pc=0x%08x: %s\n",
            info->addr, info->pc, info->what);
}

static void wr16(uint8_t *b, size_t off, uint16_t v) {
    b[off] = (uint8_t)(v & 0xFFu);
    b[off + 1u] = (uint8_t)(v >> 8);
}

static void wr32(uint8_t *b, size_t off, uint32_t v) {
    b[off] = (uint8_t)(v & 0xFFu);
    b[off + 1u] = (uint8_t)((v >> 8) & 0xFFu);
    b[off + 2u] = (uint8_t)((v >> 16) & 0xFFu);
    b[off + 3u] = (uint8_t)(v >> 24);
}

/* ---- synthetic RT_VERSION resource builder ------------------------------ */

static size_t align4_sz(size_t v) { return (v + 3u) & ~3u; }

static size_t put_ver_node_hdr(uint8_t *buf, size_t off, uint16_t wValLen,
                               uint16_t wType, const char *key) {
    wr16(buf, off + 0u, 0u); /* patched later */
    wr16(buf, off + 2u, wValLen);
    wr16(buf, off + 4u, wType);
    size_t p = off + 6u;
    for (size_t i = 0; ; i++) {
        wr16(buf, p, (uint16_t)(unsigned char)key[i]);
        p += 2u;
        if (key[i] == '\0') break;
    }
    return align4_sz(p);
}

static size_t build_rt_version(uint8_t *buf, size_t cap) {
    memset(buf, 0, cap);
    /* Root: VS_VERSION_INFO with 52-byte VS_FIXEDFILEINFO */
    size_t p = put_ver_node_hdr(buf, 0u, 52u, 0u, "VS_VERSION_INFO");
    wr32(buf, p + 0u, 0xFEEF04BDu);  /* dwSignature */
    wr32(buf, p + 4u, 0x00010000u);  /* dwStrucVersion */
    wr32(buf, p + 8u, 0x0001000Eu);  /* dwFileVersionMS = 1.14 */
    wr32(buf, p + 12u, 0x00000047u); /* dwFileVersionLS = 0.71 */
    wr32(buf, p + 16u, 0x0001000Eu);
    wr32(buf, p + 20u, 0x00000047u);
    p = align4_sz(p + 52u);

    /* Child 1: StringFileInfo -> 040904B0 -> FileVersion, ProductName */
    size_t sfi_start = p;
    p = put_ver_node_hdr(buf, sfi_start, 0u, 1u, "StringFileInfo");
    size_t st_start = p;
    p = put_ver_node_hdr(buf, st_start, 0u, 1u, "040904B0");

    /* String 1: FileVersion = "1.14.0.71" */
    const char *fv = "1.14.0.71";
    size_t s1 = p;
    p = put_ver_node_hdr(buf, s1, (uint16_t)(strlen(fv) + 1u), 1u, "FileVersion");
    for (size_t i = 0; i <= strlen(fv); i++) {
        wr16(buf, p, (uint16_t)(unsigned char)fv[i]);
        p += 2u;
    }
    wr16(buf, s1, (uint16_t)(p - s1));
    p = align4_sz(p);

    /* String 2: ProductName = "Synthetic Product" */
    const char *pn = "Synthetic Product";
    size_t s2 = p;
    p = put_ver_node_hdr(buf, s2, (uint16_t)(strlen(pn) + 1u), 1u, "ProductName");
    for (size_t i = 0; i <= strlen(pn); i++) {
        wr16(buf, p, (uint16_t)(unsigned char)pn[i]);
        p += 2u;
    }
    wr16(buf, s2, (uint16_t)(p - s2));
    p = align4_sz(p);

    wr16(buf, st_start, (uint16_t)(p - st_start));
    wr16(buf, sfi_start, (uint16_t)(p - sfi_start));

    /* Child 2: VarFileInfo -> Translation = {0x0409, 0x04B0} */
    size_t vfi_start = p;
    p = put_ver_node_hdr(buf, vfi_start, 0u, 1u, "VarFileInfo");
    size_t tr_start = p;
    p = put_ver_node_hdr(buf, tr_start, 4u, 0u, "Translation");
    wr16(buf, p + 0u, 0x0409u);
    wr16(buf, p + 2u, 0x04B0u);
    p += 4u;
    wr16(buf, tr_start, (uint16_t)(p - tr_start));
    wr16(buf, vfi_start, (uint16_t)(p - vfi_start));

    wr16(buf, 0u, (uint16_t)p);
    return p;
}

/* Build a minimal valid PE32 file with .text (raw 0x200..0x400) and
 * .rsrc (raw 0x400..0x800) containing the RT_VERSION resource. */
static uint8_t *build_synthetic_pe(size_t *out_len) {
    size_t total = 0x800u;
    uint8_t *pe = calloc(1, total);
    if (!pe) return NULL;

    /* DOS header */
    pe[0] = 'M'; pe[1] = 'Z';
    wr32(pe, 0x3Cu, 0x80u); /* e_lfanew */

    /* PE signature + COFF header at 0x80 */
    pe[0x80] = 'P'; pe[0x81] = 'E';
    wr16(pe, 0x84u, 0x014Cu); /* i386 */
    wr16(pe, 0x86u, 2u);      /* NumberOfSections = 2 */
    wr16(pe, 0x94u, 0xE0u);   /* SizeOfOptionalHeader = 224 */
    wr16(pe, 0x96u, 0x0102u); /* Characteristics */

    /* Optional header PE32 at 0x98 */
    uint32_t opt = 0x98u;
    wr16(pe, opt + 0u, 0x010Bu);
    wr32(pe, opt + 16u, 0x1000u); /* AddressOfEntryPoint */
    wr32(pe, opt + 28u, 0x00400000u); /* ImageBase */
    wr32(pe, opt + 32u, 0x1000u); /* SectionAlignment */
    wr32(pe, opt + 36u, 0x0200u); /* FileAlignment */
    wr32(pe, opt + 56u, 0x3000u); /* SizeOfImage */
    wr32(pe, opt + 60u, 0x0200u); /* SizeOfHeaders */
    wr32(pe, opt + 0x5Cu, 16u);   /* NumberOfRvaAndSizes */
    /* DataDirectory[2] = Resource table at RVA 0x2000, size 0x400 */
    wr32(pe, opt + 0x60u + 16u, 0x2000u);
    wr32(pe, opt + 0x60u + 20u, 0x0400u);

    /* Section table at 0x98 + 0xE0 = 0x178 */
    uint32_t s0 = 0x178u;
    memcpy(pe + s0, ".text\0\0\0", 8u);
    wr32(pe, s0 + 8u,  0x200u);
    wr32(pe, s0 + 12u, 0x1000u);
    wr32(pe, s0 + 16u, 0x200u);
    wr32(pe, s0 + 20u, 0x200u);
    wr32(pe, s0 + 36u, 0x60000020u);

    uint32_t s1 = s0 + 40u;
    memcpy(pe + s1, ".rsrc\0\0\0", 8u);
    wr32(pe, s1 + 8u,  0x400u);
    wr32(pe, s1 + 12u, 0x2000u);
    wr32(pe, s1 + 16u, 0x400u);
    wr32(pe, s1 + 20u, 0x400u);
    wr32(pe, s1 + 36u, 0x40000040u);

    /* .text payload */
    for (size_t i = 0; i < 0x200u; i++) pe[0x200u + i] = (uint8_t)(0x90u ^ (i & 0xFFu));

    /* .rsrc: 3-level resource directory -> RT_VERSION (16) -> ID 1 -> Lang 0x0409 */
    uint8_t *r = pe + 0x400u;
    /* Level 1 at +0x00: 1 ID entry (16 -> +0x18) */
    wr16(r, 0x0Cu, 0u); wr16(r, 0x0Eu, 1u);
    wr32(r, 0x10u, 16u);
    wr32(r, 0x14u, 0x80000000u | 0x18u);
    /* Level 2 at +0x18: 1 ID entry (1 -> +0x30) */
    wr16(r, 0x18u + 0x0Cu, 0u); wr16(r, 0x18u + 0x0Eu, 1u);
    wr32(r, 0x18u + 0x10u, 1u);
    wr32(r, 0x18u + 0x14u, 0x80000000u | 0x30u);
    /* Level 3 at +0x30: 1 ID entry (0x0409 -> data entry at +0x48) */
    wr16(r, 0x30u + 0x0Cu, 0u); wr16(r, 0x30u + 0x0Eu, 1u);
    wr32(r, 0x30u + 0x10u, 0x0409u);
    wr32(r, 0x30u + 0x14u, 0x48u);
    /* Resource data at +0x60 */
    size_t ver_len = build_rt_version(r + 0x60u, 0x3A0u);
    /* IMAGE_RESOURCE_DATA_ENTRY at +0x48 */
    wr32(r, 0x48u + 0u, 0x2000u + 0x60u); /* OffsetToData (RVA) */
    wr32(r, 0x48u + 4u, (uint32_t)ver_len);

    *out_len = total;
    return pe;
}

/* ---- synthetic CA + Code-Signing cert + Authenticode PKCS#7 builder ----- */

static X509 *make_cert_eku(EVP_PKEY *key, EVP_PKEY *issuer_key, X509 *issuer_cert,
                           long serial, const char *cn, const char *org,
                           int is_ca, const char *eku_str,
                           long not_before_off, long not_after_off) {
    X509 *x = X509_new();
    if (!x) return NULL;
    X509_set_version(x, 2);
    ASN1_INTEGER_set(X509_get_serialNumber(x), serial);
    X509_gmtime_adj(X509_getm_notBefore(x), not_before_off);
    X509_gmtime_adj(X509_getm_notAfter(x), not_after_off);
    X509_set_pubkey(x, key);

    X509_NAME *subj = X509_NAME_new();
    X509_NAME_add_entry_by_txt(subj, "C", MBSTRING_ASC, (const unsigned char *)"US", -1, -1, 0);
    X509_NAME_add_entry_by_txt(subj, "O", MBSTRING_ASC, (const unsigned char *)org, -1, -1, 0);
    X509_NAME_add_entry_by_txt(subj, "CN", MBSTRING_ASC, (const unsigned char *)cn, -1, -1, 0);
    X509_set_subject_name(x, subj);
    X509_set_issuer_name(x, issuer_cert ? X509_get_subject_name(issuer_cert) : subj);
    X509_NAME_free(subj);

    X509V3_CTX vctx;
    X509V3_set_ctx_nodb(&vctx);
    X509V3_set_ctx(&vctx, issuer_cert ? issuer_cert : x, x, NULL, NULL, 0);
    X509_EXTENSION *ext = NULL;
    if (is_ca) {
        ext = X509V3_EXT_conf_nid(NULL, &vctx, NID_basic_constraints, "critical,CA:TRUE");
        if (ext) { X509_add_ext(x, ext, -1); X509_EXTENSION_free(ext); }
        ext = X509V3_EXT_conf_nid(NULL, &vctx, NID_key_usage, "critical,keyCertSign,cRLSign");
        if (ext) { X509_add_ext(x, ext, -1); X509_EXTENSION_free(ext); }
    } else {
        ext = X509V3_EXT_conf_nid(NULL, &vctx, NID_basic_constraints, "critical,CA:FALSE");
        if (ext) { X509_add_ext(x, ext, -1); X509_EXTENSION_free(ext); }
        ext = X509V3_EXT_conf_nid(NULL, &vctx, NID_key_usage, "critical,digitalSignature");
        if (ext) { X509_add_ext(x, ext, -1); X509_EXTENSION_free(ext); }
        ext = X509V3_EXT_conf_nid(NULL, &vctx, NID_ext_key_usage, eku_str ? eku_str : "codeSigning");
        if (ext) { X509_add_ext(x, ext, -1); X509_EXTENSION_free(ext); }
    }
    if (X509_sign(x, issuer_key, EVP_sha256()) <= 0) {
        X509_free(x);
        return NULL;
    }
    return x;
}

static X509 *make_cert(EVP_PKEY *key, EVP_PKEY *issuer_key, X509 *issuer_cert,
                       long serial, const char *cn, const char *org,
                       int is_ca, long not_before_off, long not_after_off) {
    return make_cert_eku(key, issuer_key, issuer_cert, serial, cn, org, is_ca,
                         "codeSigning", not_before_off, not_after_off);
}

static size_t der_put_tlv(uint8_t *out, uint8_t tag, const uint8_t *val, size_t len) {
    size_t p = 0;
    out[p++] = tag;
    if (len < 0x80u) {
        out[p++] = (uint8_t)len;
    } else if (len <= 0xFFu) {
        out[p++] = 0x81u; out[p++] = (uint8_t)len;
    } else {
        out[p++] = 0x82u; out[p++] = (uint8_t)(len >> 8); out[p++] = (uint8_t)len;
    }
    if (len > 0) memcpy(out + p, val, len);
    return p + len;
}

static void set_asn1_bytes(ASN1_STRING *s, const void *data, size_t len) {
#if OPENSSL_VERSION_NUMBER >= 0x40100000L
    ASN1_STRING_set1_data(s, data, len);
#else
    ASN1_STRING_set(s, data, (int)len);
#endif
}

/* Sign an unsigned PE buffer with Authenticode PKCS#7 (SHA-256), optionally
 * adding a legacy PKCS#9 countersignature using raw RSA PKCS#1 v1.5 digest
 * padding (without DigestInfo) and a past signingTime. */
static uint8_t *sign_synthetic_pe_ex(const uint8_t *unsigned_pe, size_t ulen,
                                     X509 *leaf, EVP_PKEY *leaf_key,
                                     X509 *tsa_cert, EVP_PKEY *tsa_key,
                                     time_t signing_time_utc,
                                     size_t *out_len) {
    unsigned char img_hash[32];
    size_t img_hash_len = 0;
    if (d2r_authenticode_image_hash(unsigned_pe, ulen, "SHA256",
                                    img_hash, &img_hash_len) != 0)
        return NULL;

    /* Build SpcIndirectDataContent DER:
     * SEQUENCE {
     *   SEQUENCE { OID 1.3.6.1.4.1.311.2.1.15, NULL }
     *   SEQUENCE { SEQUENCE { OID sha256, NULL }, OCTET STRING img_hash }
     * } */
    static const uint8_t k_sip_oid[] = {
        0x06, 0x0A, 0x2B, 0x06, 0x01, 0x04, 0x01, 0x82, 0x37, 0x02, 0x01, 0x0F,
        0x05, 0x00
    };
    static const uint8_t k_sha256_alg[] = {
        0x30, 0x0D, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01,
        0x05, 0x00
    };
    uint8_t data_seq[32];
    size_t data_seq_len = der_put_tlv(data_seq, 0x30u, k_sip_oid, sizeof k_sip_oid);

    uint8_t di_body[64];
    memcpy(di_body, k_sha256_alg, sizeof k_sha256_alg);
    size_t di_body_len = sizeof k_sha256_alg +
                         der_put_tlv(di_body + sizeof k_sha256_alg, 0x04u,
                                     img_hash, img_hash_len);
    uint8_t di_seq[80];
    size_t di_seq_len = der_put_tlv(di_seq, 0x30u, di_body, di_body_len);

    uint8_t spc_inner[128];
    memcpy(spc_inner, data_seq, data_seq_len);
    memcpy(spc_inner + data_seq_len, di_seq, di_seq_len);
    size_t spc_inner_len = data_seq_len + di_seq_len;

    uint8_t spc_tlv[160];
    size_t spc_tlv_len = der_put_tlv(spc_tlv, 0x30u, spc_inner, spc_inner_len);

    /* Build PKCS7 SignedData */
    PKCS7 *p7 = PKCS7_new();
    PKCS7_set_type(p7, NID_pkcs7_signed);
    PKCS7_add_certificate(p7, leaf);

    PKCS7 *content = PKCS7_new();
    ASN1_OBJECT *spc_obj = OBJ_txt2obj("1.3.6.1.4.1.311.2.1.4", 1);
    content->type = spc_obj;
    content->d.other = ASN1_TYPE_new();
    ASN1_STRING *seq_str = ASN1_STRING_new();
    set_asn1_bytes(seq_str, spc_tlv, spc_tlv_len);
    ASN1_TYPE_set(content->d.other, V_ASN1_SEQUENCE, seq_str);
    PKCS7_set_content(p7, content);

    PKCS7_SIGNER_INFO *si = PKCS7_add_signature(p7, leaf, leaf_key, EVP_sha256());
    if (!si) { PKCS7_free(p7); return NULL; }
    /* Signed attributes: contentType = SpcIndirectDataContent, messageDigest = SHA256(spc_inner) */
    PKCS7_add_signed_attribute(si, NID_pkcs9_contentType, V_ASN1_OBJECT,
                               OBJ_dup(spc_obj));
    unsigned char spc_md[32];
    unsigned spc_md_len = 0;
    EVP_Digest(spc_inner, spc_inner_len, spc_md, &spc_md_len, EVP_sha256(), NULL);
    ASN1_OCTET_STRING *md_os = ASN1_OCTET_STRING_new();
    ASN1_OCTET_STRING_set(md_os, spc_md, (int)spc_md_len);
    PKCS7_add_signed_attribute(si, NID_pkcs9_messageDigest, V_ASN1_OCTET_STRING, md_os);

    /* Sign DER SET OF auth_attr */
    unsigned char *attr_der = NULL;
    int attr_len = ASN1_item_i2d((ASN1_VALUE *)si->auth_attr, &attr_der,
                                 ASN1_ITEM_rptr(PKCS7_ATTR_SIGN));
    if (attr_len <= 0 || !attr_der) { PKCS7_free(p7); return NULL; }
    EVP_MD_CTX *mctx = EVP_MD_CTX_new();
    size_t sig_len = 0;
    unsigned char *sig = NULL;
    if (EVP_DigestSignInit(mctx, NULL, EVP_sha256(), NULL, leaf_key) == 1 &&
        EVP_DigestSign(mctx, NULL, &sig_len, attr_der, (size_t)attr_len) == 1) {
        sig = malloc(sig_len);
        if (sig && EVP_DigestSign(mctx, sig, &sig_len, attr_der, (size_t)attr_len) == 1) {
            set_asn1_bytes(si->enc_digest, sig, sig_len);
        } else {
            free(sig); sig = NULL;
        }
    }
    EVP_MD_CTX_free(mctx);
    OPENSSL_free(attr_der);
    if (!sig) { PKCS7_free(p7); return NULL; }

    /* Optional legacy PKCS#9 raw-digest countersignature */
    if (tsa_cert && tsa_key) {
        PKCS7_add_certificate(p7, tsa_cert);
        PKCS7_SIGNER_INFO *csi = PKCS7_SIGNER_INFO_new();
        if (!csi || PKCS7_SIGNER_INFO_set(csi, tsa_cert, tsa_key, EVP_sha1()) != 1) {
            if (csi) PKCS7_SIGNER_INFO_free(csi);
            free(sig); PKCS7_free(p7); return NULL;
        }
        PKCS7_add_signed_attribute(csi, NID_pkcs9_contentType, V_ASN1_OBJECT,
                                   OBJ_nid2obj(NID_pkcs7_data));
        ASN1_UTCTIME *ut = ASN1_UTCTIME_set(NULL, signing_time_utc);
        if (!ut) {
            PKCS7_SIGNER_INFO_free(csi); free(sig); PKCS7_free(p7); return NULL;
        }
        PKCS7_add_signed_attribute(csi, NID_pkcs9_signingTime, V_ASN1_UTCTIME, ut);

        unsigned char sig_md[20];
        unsigned sig_md_len = 0;
        EVP_Digest(sig, sig_len, sig_md, &sig_md_len, EVP_sha1(), NULL);
        ASN1_OCTET_STRING *cmd = ASN1_OCTET_STRING_new();
        ASN1_OCTET_STRING_set(cmd, sig_md, (int)sig_md_len);
        PKCS7_add_signed_attribute(csi, NID_pkcs9_messageDigest, V_ASN1_OCTET_STRING, cmd);

        unsigned char *cattr = NULL;
        int cattr_len = ASN1_item_i2d((ASN1_VALUE *)csi->auth_attr, &cattr,
                                      ASN1_ITEM_rptr(PKCS7_ATTR_SIGN));
        if (cattr_len <= 0 || !cattr) {
            PKCS7_SIGNER_INFO_free(csi); free(sig); PKCS7_free(p7); return NULL;
        }
        unsigned char c_md[20];
        unsigned c_md_len = 0;
        EVP_Digest(cattr, (size_t)cattr_len, c_md, &c_md_len, EVP_sha1(), NULL);
        OPENSSL_free(cattr);

        EVP_PKEY_CTX *sctx = EVP_PKEY_CTX_new(tsa_key, NULL);
        size_t csig_len = 0;
        unsigned char *csig = NULL;
        if (sctx && EVP_PKEY_sign_init(sctx) == 1 &&
            EVP_PKEY_CTX_set_rsa_padding(sctx, RSA_PKCS1_PADDING) > 0 &&
            EVP_PKEY_sign(sctx, NULL, &csig_len, c_md, c_md_len) == 1) {
            csig = malloc(csig_len);
            if (csig && EVP_PKEY_sign(sctx, csig, &csig_len, c_md, c_md_len) == 1) {
                set_asn1_bytes(csi->enc_digest, csig, csig_len);
            } else {
                free(csig); csig = NULL;
            }
        }
        EVP_PKEY_CTX_free(sctx);
        if (!csig) {
            PKCS7_SIGNER_INFO_free(csi); free(sig); PKCS7_free(p7); return NULL;
        }
        free(csig);

        unsigned char *csi_der = NULL;
        int csi_len = i2d_PKCS7_SIGNER_INFO(csi, &csi_der);
        PKCS7_SIGNER_INFO_free(csi);
        if (csi_len <= 0 || !csi_der) {
            free(sig); PKCS7_free(p7); return NULL;
        }
        ASN1_STRING *cs_str = ASN1_STRING_new();
        set_asn1_bytes(cs_str, csi_der, (size_t)csi_len);
        OPENSSL_free(csi_der);
        PKCS7_add_attribute(si, NID_pkcs9_countersignature, V_ASN1_SEQUENCE, cs_str);
    }
    free(sig);

    unsigned char *p7_der = NULL;
    int p7_len = i2d_PKCS7(p7, &p7_der);
    PKCS7_free(p7);
    if (p7_len <= 0 || !p7_der) return NULL;

    /* Append 8-byte-aligned WIN_CERTIFICATE */
    size_t cert_off = (ulen + 7u) & ~7u;
    size_t win_cert_len = (8u + (size_t)p7_len + 7u) & ~7u;
    size_t total = cert_off + win_cert_len;
    uint8_t *out = calloc(1, total);
    if (!out) { OPENSSL_free(p7_der); return NULL; }
    memcpy(out, unsigned_pe, ulen);
    wr32(out, cert_off + 0u, (uint32_t)win_cert_len);
    wr16(out, cert_off + 4u, 0x0200u);
    wr16(out, cert_off + 6u, 0x0002u);
    memcpy(out + cert_off + 8u, p7_der, (size_t)p7_len);
    OPENSSL_free(p7_der);

    /* Patch Security DataDirectory[4] in Optional Header (0x98 + 0x60 + 32) */
    wr32(out, 0x98u + 0x60u + 32u, (uint32_t)cert_off);
    wr32(out, 0x98u + 0x60u + 36u, (uint32_t)win_cert_len);
    *out_len = total;
    return out;
}

static uint8_t *sign_synthetic_pe(const uint8_t *unsigned_pe, size_t ulen,
                                  X509 *leaf, EVP_PKEY *leaf_key,
                                  size_t *out_len) {
    return sign_synthetic_pe_ex(unsigned_pe, ulen, leaf, leaf_key,
                                NULL, NULL, 0, out_len);
}

/* ---- guest dispatcher harness ------------------------------------------- */

#define IMG_BASE 0x00400000u
#define SCRATCH_VA 0x00500000u
#define STACK_TOP  0x0060F000u

static uint32_t call_shim(d2r_memory *mem, d2r_cpu *cpu, uint32_t thunk_va,
                          const uint32_t *args, uint32_t nargs) {
    (void)mem;
    return d2r_call_guest(cpu, thunk_va, args, nargs);
}

static void write_guest_wstr(d2r_memory *mem, uint32_t va, const char *ascii) {
    for (size_t i = 0; ; i++) {
        d2r_store16(mem, va + (uint32_t)i * 2u, (uint16_t)(unsigned char)ascii[i], 0u);
        if (ascii[i] == '\0') break;
    }
}

static void read_guest_wstr_ascii(d2r_memory *mem, uint32_t va, char *out, size_t cap) {
    size_t i = 0;
    for (; i + 1u < cap; i++) {
        uint16_t ch = d2r_load16(mem, va + (uint32_t)i * 2u, 0u);
        out[i] = (char)(ch & 0x7Fu);
        if (ch == 0) return;
    }
    out[i] = '\0';
}

/* Build a minimal PE32 in-memory image importing all 19 trust_env functions. */
static int load_harness_image(d2r_memory *mem, d2r_pe_image **img_out,
                              uint32_t thunks[D2R_TRUST_ENV_SHIM_COUNT]) {
    uint32_t cnt = 0;
    const d2r_trust_env_entry *ents = d2r_trust_env_entries(&cnt);
    /* Group by DLL */
    const char *dlls[4] = { "WINTRUST.dll", "CRYPT32.dll", "ADVAPI32.dll", "VERSION.dll" };
    uint32_t file_sz = 0x2000u;
    uint8_t *pe = calloc(1, file_sz);
    if (!pe) return -1;

    pe[0] = 'M'; pe[1] = 'Z';
    wr32(pe, 0x3Cu, 0x80u);
    pe[0x80] = 'P'; pe[0x81] = 'E';
    wr16(pe, 0x84u, 0x014Cu);
    wr16(pe, 0x86u, 1u);
    wr16(pe, 0x94u, 0xE0u);
    wr16(pe, 0x96u, 0x0102u);

    uint32_t opt = 0x98u;
    wr16(pe, opt, 0x010Bu);
    wr32(pe, opt + 16u, 0x1000u);
    wr32(pe, opt + 28u, IMG_BASE);
    wr32(pe, opt + 32u, 0x1000u);
    wr32(pe, opt + 36u, 0x0200u);
    wr32(pe, opt + 56u, 0x3000u);
    wr32(pe, opt + 60u, 0x0200u);
    wr32(pe, opt + 0x5Cu, 16u);
    /* Import directory at RVA 0x1000 */
    wr32(pe, opt + 0x60u + 8u, 0x1000u);
    wr32(pe, opt + 0x60u + 12u, 5u * 20u);

    uint32_t s0 = 0x178u;
    memcpy(pe + s0, ".rdata\0\0", 8u);
    wr32(pe, s0 + 8u,  0x1800u);
    wr32(pe, s0 + 12u, 0x1000u);
    wr32(pe, s0 + 16u, 0x1800u);
    wr32(pe, s0 + 20u, 0x0200u);
    wr32(pe, s0 + 36u, 0xC0000040u);

    /* Layout inside .rdata (raw 0x200 -> RVA 0x1000):
     * +0x000: 5 IMAGE_IMPORT_DESCRIPTORs (100 bytes)
     * +0x100: ILT/IAT arrays
     * +0x300: DLL names & Hint/Name entries */
    uint32_t rbase = 0x200u;
    uint32_t ilt_off = 0x100u;
    uint32_t str_off = 0x300u;
    uint32_t iat_slots[D2R_TRUST_ENV_SHIM_COUNT];

    for (uint32_t d = 0; d < 4u; d++) {
        uint32_t desc = rbase + d * 20u;
        uint32_t dll_rva = 0x1000u + str_off;
        size_t dl = strlen(dlls[d]) + 1u;
        memcpy(pe + rbase + str_off, dlls[d], dl);
        str_off = (uint32_t)align4_sz(str_off + dl);

        uint32_t ft_rva = 0x1000u + ilt_off;
        wr32(pe, desc + 0u,  ft_rva); /* OriginalFirstThunk */
        wr32(pe, desc + 12u, dll_rva);
        wr32(pe, desc + 16u, ft_rva); /* FirstThunk */

        for (uint32_t i = 0; i < cnt; i++) {
            if (strcmp(ents[i].dll, dlls[d]) != 0) continue;
            uint32_t hn_rva = 0x1000u + str_off;
            wr16(pe, rbase + str_off, 0u);
            size_t nl = strlen(ents[i].name) + 1u;
            memcpy(pe + rbase + str_off + 2u, ents[i].name, nl);
            str_off = (uint32_t)align4_sz(str_off + 2u + nl);

            wr32(pe, rbase + ilt_off, hn_rva);
            iat_slots[i] = IMG_BASE + 0x1000u + ilt_off;
            ilt_off += 4u;
        }
        wr32(pe, rbase + ilt_off, 0u);
        ilt_off += 4u;
    }

    int rc = d2r_pe_load(mem, pe, file_sz, 0u, img_out);
    free(pe);
    if (rc != 0 || !*img_out) return -1;
    for (uint32_t i = 0; i < cnt; i++) {
        thunks[i] = d2r_load32(mem, iat_slots[i], 0u);
    }
    return 0;
}

static int write_host_file(const char *path, const uint8_t *buf, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t w = fwrite(buf, 1, len, f);
    fclose(f);
    return w == len ? 0 : -1;
}

static int g_test_hook_calls = 0;
static int test_custom_module_path(uint32_t handle, char *out, size_t cap) {
    g_test_hook_calls++;
    if (handle == 0x12340000u) {
        int n = snprintf(out, cap, "C:\\Temp\\SynthBound.dll");
        return (n > 0 && (size_t)n < cap) ? n : -1;
    }
    if (handle == 0u || handle == D2R_MODULE_HANDLE) {
        int n = snprintf(out, cap, "C:\\CustomGame.exe");
        return (n > 0 && (size_t)n < cap) ? n : -1;
    }
    return -1;
}

static uint32_t sentinel_GetActiveWindow(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return 0x12345678u;
}

static int load_extra_dll_image(d2r_memory *mem, uint32_t img_base, const char *dll,
                                d2r_pe_image **img_out, uint32_t *thunks,
                                const char *const *names, uint32_t count) {
    uint32_t file_sz = 0x2000u;
    uint8_t *pe = calloc(1, file_sz);
    if (!pe) return -1;
    pe[0] = 'M'; pe[1] = 'Z';
    wr32(pe, 0x3Cu, 0x80u);
    pe[0x80] = 'P'; pe[0x81] = 'E';
    wr16(pe, 0x84u, 0x014Cu);
    wr16(pe, 0x86u, 1u);
    wr16(pe, 0x94u, 0xE0u);
    wr16(pe, 0x96u, 0x0102u);

    uint32_t opt = 0x98u;
    wr16(pe, opt, 0x010Bu);
    wr32(pe, opt + 16u, 0x1000u);
    wr32(pe, opt + 28u, img_base);
    wr32(pe, opt + 32u, 0x1000u);
    wr32(pe, opt + 36u, 0x0200u);
    wr32(pe, opt + 56u, 0x3000u);
    wr32(pe, opt + 60u, 0x0200u);
    wr32(pe, opt + 0x5Cu, 16u);
    wr32(pe, opt + 0x60u + 8u, 0x1000u);
    wr32(pe, opt + 0x60u + 12u, 2u * 20u);

    uint32_t s0 = 0x178u;
    memcpy(pe + s0, ".rdata\0\0", 8u);
    wr32(pe, s0 + 8u,  0x1800u);
    wr32(pe, s0 + 12u, 0x1000u);
    wr32(pe, s0 + 16u, 0x1800u);
    wr32(pe, s0 + 20u, 0x0200u);
    wr32(pe, s0 + 36u, 0xC0000040u);

    uint32_t rbase = 0x200u, ilt_off = 0x100u, str_off = 0x300u;
    uint32_t dll_rva = 0x1000u + str_off;
    size_t dl = strlen(dll) + 1u;
    memcpy(pe + rbase + str_off, dll, dl);
    str_off = (uint32_t)align4_sz(str_off + dl);
    wr32(pe, rbase + 0u, 0x1000u + ilt_off);
    wr32(pe, rbase + 12u, dll_rva);
    wr32(pe, rbase + 16u, 0x1000u + ilt_off);

    uint32_t slots[16];
    if (count > 16u) { free(pe); return -1; }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t hn_rva = 0x1000u + str_off;
        wr16(pe, rbase + str_off, 0u);
        size_t nl = strlen(names[i]) + 1u;
        memcpy(pe + rbase + str_off + 2u, names[i], nl);
        str_off = (uint32_t)align4_sz(str_off + 2u + nl);
        wr32(pe, rbase + ilt_off, hn_rva);
        slots[i] = img_base + 0x1000u + ilt_off;
        ilt_off += 4u;
    }
    wr32(pe, rbase + ilt_off, 0u);

    int rc = d2r_pe_load(mem, pe, file_sz, 0u, img_out);
    free(pe);
    if (rc != 0 || !*img_out) return -1;
    for (uint32_t i = 0; i < count; i++) thunks[i] = d2r_load32(mem, slots[i], 0u);
    return 0;
}

int main(int argc, char **argv) {
    const char *sandbox = (argc > 1 && argv[1][0]) ? argv[1]
                                                   : "build/bnet/w95-crypto/test_sandbox";
    mkdir(sandbox, 0700);

    /* 1. Generate synthetic RSA-2048 root CA and code-signing leaf cert */
    EVP_PKEY *ca_key = EVP_RSA_gen(2048);
    EVP_PKEY *leaf_key = EVP_RSA_gen(2048);
    CHECK(ca_key != NULL && leaf_key != NULL);
    X509 *ca_cert = make_cert(ca_key, ca_key, NULL, 1001,
                              "Synthetic Test Root CA", "Synthetic CA Org",
                              1, -86400 * 60, 86400 * 30);
    X509 *leaf_cert = make_cert(leaf_key, ca_key, ca_cert, 2002,
                                "Synthetic Publisher", "Synthetic Publisher",
                                0, -3600, 86400 * 10);
    CHECK(ca_cert != NULL && leaf_cert != NULL);

    /* Export CA cert to PEM and load into a d2r_trust_store */
    BIO *bio = BIO_new(BIO_s_mem());
    PEM_write_bio_X509(bio, ca_cert);
    char *pem = NULL;
    long pem_len = BIO_get_mem_data(bio, &pem);
    d2r_trust_store *store = d2r_trust_store_new();
    CHECK(d2r_trust_store_add_pem(store, pem, (size_t)pem_len) == 1);

    /* Verify D2R_BUNDLE_TRUST_ROOTS loads a bundled PEM file under default_roots */
    char p_bundle_ca[512];
    snprintf(p_bundle_ca, sizeof p_bundle_ca, "%s/bundle_ca.pem", sandbox);
    CHECK(write_host_file(p_bundle_ca, (const uint8_t *)pem, (size_t)pem_len) == 0);
    BIO_free(bio);

    /* Build unsigned, signed, and 1-byte-flipped synthetic PEs */
    size_t ulen = 0, slen = 0;
    uint8_t *unsigned_pe = build_synthetic_pe(&ulen);
    CHECK(unsigned_pe != NULL);
    uint8_t *signed_pe = sign_synthetic_pe(unsigned_pe, ulen, leaf_cert, leaf_key, &slen);
    CHECK(signed_pe != NULL);
    uint8_t *tampered_pe = malloc(slen);
    memcpy(tampered_pe, signed_pe, slen);
    tampered_pe[0x210] ^= 0xFFu;

    /* 2. Direct d2r_authenticode_verify tests */
    time_t now = time(NULL);
    d2r_trust_result tr;
    CHECK(d2r_authenticode_verify(signed_pe, slen, store, now, &tr) == 0);
    CHECK(tr.status == D2R_TRUST_OK && tr.trusted == 1);

    {
        const char *old_tr = getenv("D2R_TRUST_ROOTS");
        char *saved_tr = old_tr ? strdup(old_tr) : NULL;
        unsetenv("D2R_TRUST_ROOTS");
        setenv("D2R_BUNDLE_TRUST_ROOTS", p_bundle_ca, 1);
        d2r_trust_store *bundle_store = d2r_trust_store_new();
        CHECK(bundle_store != NULL);
        CHECK(d2r_trust_store_add_default_roots(bundle_store) >= 1);
        CHECK(d2r_authenticode_verify(signed_pe, slen, bundle_store, now, &tr) == 0);
        CHECK(tr.status == D2R_TRUST_OK && tr.trusted == 1);
        d2r_trust_store_free(bundle_store);
        unsetenv("D2R_BUNDLE_TRUST_ROOTS");
        if (saved_tr) { setenv("D2R_TRUST_ROOTS", saved_tr, 1); free(saved_tr); }
    }
    CHECK(strcmp(tr.signer_simple, "Synthetic Publisher") == 0);
    CHECK(strcmp(tr.signer_org, "Synthetic Publisher") == 0);
    CHECK(tr.chain_depth == 2);

    CHECK(d2r_authenticode_verify(tampered_pe, slen, store, now, &tr) == 0);
    CHECK(tr.status == D2R_TRUST_BAD_DIGEST && tr.trusted == 0);

    CHECK(d2r_authenticode_verify(unsigned_pe, ulen, store, now, &tr) == 0);
    CHECK(tr.status == D2R_TRUST_NO_SIGNATURE && tr.trusted == 0);

    d2r_trust_store *empty_store = d2r_trust_store_new();
    CHECK(d2r_authenticode_verify(signed_pe, slen, empty_store, now, &tr) == 0);
    CHECK(tr.status == D2R_TRUST_UNTRUSTED && tr.trusted == 0);

    CHECK(d2r_authenticode_verify(signed_pe, slen, store, now + 86400 * 60, &tr) == 0);
    CHECK(tr.status == D2R_TRUST_EXPIRED && tr.trusted == 0);

    /* Write synthetic PEs into sandbox for Win32 guest file shims */
    char p_signed[512], p_tampered[512], p_unsigned[512];
    snprintf(p_signed, sizeof p_signed, "%s/signed.dll", sandbox);
    snprintf(p_tampered, sizeof p_tampered, "%s/tampered.dll", sandbox);
    snprintf(p_unsigned, sizeof p_unsigned, "%s/unsigned.dll", sandbox);
    CHECK(write_host_file(p_signed, signed_pe, slen) == 0);
    CHECK(write_host_file(p_tampered, tampered_pe, slen) == 0);
    CHECK(write_host_file(p_unsigned, unsigned_pe, ulen) == 0);

    /* 3. Set up guest memory + dispatcher + shims */
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    d2r_mem_set_trap(mem, test_mem_trap, NULL);
    CHECK(d2r_mem_map(mem, SCRATCH_VA, 0x00020000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(d2r_mem_map(mem, 0x00600000u, 0x00010000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    d2r_cpu cpu;
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);
    d2r_cpu_set_trap(test_cpu_trap, NULL);

    d2r_shim_reset();
    d2r_dispatch_init(mem, NULL, 0u);
    d2r_file_set_root(sandbox);
    d2r_trust_env_reset();
    d2r_trust_env_set_store(store);

    /* Test registration commutativity: trust_env BEFORE win32_114d */
    CHECK(d2r_register_trust_env() == 0);
    CHECK(d2r_register_win32_114d(mem) == 0);
    {
        int found_wvt = 0;
        uint32_t n = d2r_dispatch_shim_count();
        for (uint32_t i = 0; i < n; i++) {
            d2r_shim_view v;
            if (d2r_dispatch_shim_view(i, &v) == 0 &&
                strcmp(v.name, "WinVerifyTrust") == 0) {
                CHECK(v.level == D2R_SHIM_FULL);
                CHECK(strcmp(v.lane, "trust_env") == 0);
                found_wvt = 1;
            }
        }
        CHECK(found_wvt == 1);
    }

    /* Test reverse order: win32_114d + pre-registered USER32!GetActiveWindow BEFORE trust_env */
    d2r_shim_reset();
    CHECK(d2r_register_win32_114d(mem) == 0);
    CHECK(d2r_register_shim("USER32.dll", "GetActiveWindow", sentinel_GetActiveWindow,
                            0u, D2R_CONV_STDCALL) == 0);
    CHECK(d2r_register_trust_env() == 0);

    d2r_pe_image *img = NULL;
    uint32_t th[D2R_TRUST_ENV_SHIM_COUNT];
    CHECK(load_harness_image(mem, &img, th) == 0);
    CHECK(d2r_dispatch_add_image(img) == 0);

    /* Shorthand indices matching k_entries order */
    enum {
        SH_WVT = 0, SH_CQO, SH_CMGP, SH_CFCIS, SH_CGNSW, SH_CFCC, SH_CCS, SH_CMC,
        SH_CB2SW, SH_CS2BW, SH_CACW, SH_CRC, SH_CCH, SH_CDH, SH_CHD, SH_CGHP,
        SH_GFVISW, SH_GFVIW, SH_VQVW
    };

    /* 4. WINTRUST!WinVerifyTrust */
    uint32_t guid_va = SCRATCH_VA + 0x000u;
    uint32_t wfi_va  = SCRATCH_VA + 0x020u;
    uint32_t wtd_va  = SCRATCH_VA + 0x040u;
    uint32_t path_va = SCRATCH_VA + 0x100u;

    /* WINTRUST_ACTION_GENERIC_VERIFY_V2 */
    d2r_store32(mem, guid_va + 0u, 0x00AAC56Bu, 0u);
    d2r_store32(mem, guid_va + 4u, 0x11D0CD44u, 0u);
    d2r_store32(mem, guid_va + 8u, 0xC000C28Cu, 0u);
    d2r_store32(mem, guid_va + 12u, 0xEE95C24Fu, 0u);

    /* WINTRUST_FILE_INFO */
    d2r_store32(mem, wfi_va + 0u, 0x10u, 0u);
    d2r_store32(mem, wfi_va + 4u, path_va, 0u);
    d2r_store32(mem, wfi_va + 8u, 0u, 0u);
    d2r_store32(mem, wfi_va + 12u, 0u, 0u);

    /* WINTRUST_DATA */
    d2r_store32(mem, wtd_va + 0x00u, 0x30u, 0u);
    d2r_store32(mem, wtd_va + 0x0Cu, 2u, 0u); /* WTD_UI_NONE */
    d2r_store32(mem, wtd_va + 0x14u, 1u, 0u); /* WTD_CHOICE_FILE */
    d2r_store32(mem, wtd_va + 0x18u, wfi_va, 0u);
    d2r_store32(mem, wtd_va + 0x1Cu, 0u, 0u); /* WTD_STATEACTION_IGNORE */

    uint32_t wvt_args[3] = { 0xFFFFFFFFu, guid_va, wtd_va };
    write_guest_wstr(mem, path_va, "signed.dll");
    CHECK(call_shim(mem, &cpu, th[SH_WVT], wvt_args, 3u) == 0u);

    write_guest_wstr(mem, path_va, "tampered.dll");
    CHECK(call_shim(mem, &cpu, th[SH_WVT], wvt_args, 3u) == 0x80096010u);

    write_guest_wstr(mem, path_va, "unsigned.dll");
    CHECK(call_shim(mem, &cpu, th[SH_WVT], wvt_args, 3u) == 0x800B0100u);

    d2r_trust_env_set_store(empty_store);
    write_guest_wstr(mem, path_va, "signed.dll");
    CHECK(call_shim(mem, &cpu, th[SH_WVT], wvt_args, 3u) == 0x800B0109u);
    d2r_trust_env_set_store(store);

    /* 5. CRYPT32: Game.exe + CheckRevision.dll signer extraction */
    uint32_t hstore_va = SCRATCH_VA + 0x300u;
    uint32_t hmsg_va   = SCRATCH_VA + 0x304u;
    uint32_t cqo_args[11] = {
        1u, path_va, 0x400u, 2u, 0u, 0u, 0u, 0u, hstore_va, hmsg_va, 0u
    };
    CHECK(call_shim(mem, &cpu, th[SH_CQO], cqo_args, 11u) == 1u);
    uint32_t hStore = d2r_load32(mem, hstore_va, 0u);
    uint32_t hMsg   = d2r_load32(mem, hmsg_va, 0u);
    CHECK(hStore != 0 && hMsg != 0);

    uint32_t cb_va = SCRATCH_VA + 0x308u;
    uint32_t si_va = SCRATCH_VA + 0x400u;
    uint32_t cmgp_a1[5] = { hMsg, 6u, 0u, 0u, cb_va };
    CHECK(call_shim(mem, &cpu, th[SH_CMGP], cmgp_a1, 5u) == 1u);
    uint32_t si_sz = d2r_load32(mem, cb_va, 0u);
    CHECK(si_sz >= 0x34u && si_sz < 0x400u);
    uint32_t cmgp_a2[5] = { hMsg, 6u, 0u, si_va, cb_va };
    CHECK(call_shim(mem, &cpu, th[SH_CMGP], cmgp_a2, 5u) == 1u);

    /* Build guest CERT_INFO exactly like Game.exe 0x517c30 & CheckRevision.dll */
    uint32_t ci_va = SCRATCH_VA + 0x800u;
    d2r_store32(mem, ci_va + 0x04u, d2r_load32(mem, si_va + 0x0Cu, 0u), 0u);
    d2r_store32(mem, ci_va + 0x08u, d2r_load32(mem, si_va + 0x10u, 0u), 0u);
    d2r_store32(mem, ci_va + 0x18u, d2r_load32(mem, si_va + 0x04u, 0u), 0u);
    d2r_store32(mem, ci_va + 0x1Cu, d2r_load32(mem, si_va + 0x08u, 0u), 0u);

    uint32_t cf_args[6] = { hStore, 0x10001u, 0u, 0x000B0000u, ci_va, 0u };
    uint32_t pCtx = call_shim(mem, &cpu, th[SH_CFCIS], cf_args, 6u);
    CHECK(pCtx != 0);

    /* Verify CheckRevision.dll's direct pCertContext->pCertInfo->SubjectPublicKeyInfo.PublicKey */
    uint32_t pInfo = d2r_load32(mem, pCtx + 0x0Cu, 0u);
    CHECK(pInfo != 0);
    uint32_t pub_cb = d2r_load32(mem, pInfo + 0x44u, 0u);
    uint32_t pub_pb = d2r_load32(mem, pInfo + 0x48u, 0u);
    const ASN1_BIT_STRING *leaf_pub = X509_get0_pubkey_bitstr(leaf_cert);
#if OPENSSL_VERSION_NUMBER >= 0x40100000L
    size_t want_pub_len = ASN1_STRING_get_length(leaf_pub);
#else
    size_t want_pub_len = (size_t)ASN1_STRING_length(leaf_pub);
#endif
    CHECK(pub_cb == (uint32_t)want_pub_len && pub_cb > 200u);
    const uint8_t *want_pub = ASN1_STRING_get0_data(leaf_pub);
    int pub_match = 1;
    for (uint32_t i = 0; i < pub_cb; i++) {
        if (d2r_load8(mem, pub_pb + i, 0u) != want_pub[i]) { pub_match = 0; break; }
    }
    CHECK(pub_match == 1);

    /* Verify Game.exe's CertGetNameStringW(pCtx, 3, 0, "2.5.4.10", ...) */
    uint32_t oid_va = SCRATCH_VA + 0x900u;
    const char *oid_o = "2.5.4.10";
    for (size_t i = 0; i <= strlen(oid_o); i++)
        d2r_store8(mem, oid_va + (uint32_t)i, (uint8_t)oid_o[i], 0u);
    uint32_t name_va = SCRATCH_VA + 0xA00u;
    uint32_t gn_a1[6] = { pCtx, 3u, 0u, oid_va, 0u, 0u };
    uint32_t need_cch = call_shim(mem, &cpu, th[SH_CGNSW], gn_a1, 6u);
    CHECK(need_cch == strlen("Synthetic Publisher") + 1u);
    uint32_t gn_a2[6] = { pCtx, 3u, 0u, oid_va, name_va, need_cch };
    CHECK(call_shim(mem, &cpu, th[SH_CGNSW], gn_a2, 6u) == need_cch);
    char got_name[128];
    read_guest_wstr_ascii(mem, name_va, got_name, sizeof got_name);
    CHECK(strcmp(got_name, "Synthetic Publisher") == 0);

    uint32_t cfcc_a[1] = { pCtx };
    CHECK(call_shim(mem, &cpu, th[SH_CFCC], cfcc_a, 1u) == 1u);
    uint32_t ccs_a[2] = { hStore, 0u };
    CHECK(call_shim(mem, &cpu, th[SH_CCS], ccs_a, 2u) == 1u);
    uint32_t cmc_a[1] = { hMsg };
    CHECK(call_shim(mem, &cpu, th[SH_CMC], cmc_a, 1u) == 1u);

    /* 6. CRYPT32: CryptBinaryToStringW / CryptStringToBinaryW roundtrip */
    static const uint8_t k_raw[6] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02 };
    uint32_t bin_va = SCRATCH_VA + 0x1000u;
    uint32_t str_va = SCRATCH_VA + 0x1100u;
    uint32_t dec_va = SCRATCH_VA + 0x1200u;
    uint32_t cch_va = SCRATCH_VA + 0x1300u;
    for (uint32_t i = 0; i < 6u; i++) d2r_store8(mem, bin_va + i, k_raw[i], 0u);
    /* Base64 NOCRLF */
    uint32_t b2s_a1[5] = { bin_va, 6u, 0x40000001u, 0u, cch_va };
    CHECK(call_shim(mem, &cpu, th[SH_CB2SW], b2s_a1, 5u) == 1u);
    uint32_t b64_cch = d2r_load32(mem, cch_va, 0u);
    CHECK(b64_cch == 9u); /* 8 chars + NUL */
    uint32_t b2s_a2[5] = { bin_va, 6u, 0x40000001u, str_va, cch_va };
    CHECK(call_shim(mem, &cpu, th[SH_CB2SW], b2s_a2, 5u) == 1u);
    CHECK(d2r_load32(mem, cch_va, 0u) == 8u);
    char b64_txt[32];
    read_guest_wstr_ascii(mem, str_va, b64_txt, sizeof b64_txt);
    CHECK(strcmp(b64_txt, "3q2+7wEC") == 0);

    d2r_store32(mem, cch_va, 32u, 0u);
    uint32_t s2b_a[7] = { str_va, 0u, 1u, dec_va, cch_va, 0u, 0u };
    CHECK(call_shim(mem, &cpu, th[SH_CS2BW], s2b_a, 7u) == 1u);
    CHECK(d2r_load32(mem, cch_va, 0u) == 6u);
    for (uint32_t i = 0; i < 6u; i++) CHECK(d2r_load8(mem, dec_va + i, 0u) == k_raw[i]);

    /* HexRaw roundtrip */
    uint32_t h2s_a1[5] = { bin_va, 6u, 0x4000000Cu, 0u, cch_va };
    CHECK(call_shim(mem, &cpu, th[SH_CB2SW], h2s_a1, 5u) == 1u);
    uint32_t h2s_a2[5] = { bin_va, 6u, 0x4000000Cu, str_va, cch_va };
    CHECK(call_shim(mem, &cpu, th[SH_CB2SW], h2s_a2, 5u) == 1u);
    read_guest_wstr_ascii(mem, str_va, b64_txt, sizeof b64_txt);
    CHECK(strcmp(b64_txt, "deadbeef0102") == 0);
    d2r_store32(mem, cch_va, 32u, 0u);
    uint32_t hs2b_a[7] = { str_va, 0u, 0xCu, dec_va, cch_va, 0u, 0u };
    CHECK(call_shim(mem, &cpu, th[SH_CS2BW], hs2b_a, 7u) == 1u);
    CHECK(d2r_load32(mem, cch_va, 0u) == 6u);
    for (uint32_t i = 0; i < 6u; i++) CHECK(d2r_load8(mem, dec_va + i, 0u) == k_raw[i]);

    /* 7. ADVAPI32 CryptoAPI hashing: MD5, SHA-1, SHA-256 of "abc" */
    uint32_t prov_va = SCRATCH_VA + 0x2000u;
    uint32_t hash_va = SCRATCH_VA + 0x2004u;
    uint32_t msg_va  = SCRATCH_VA + 0x2010u;
    uint32_t out_va  = SCRATCH_VA + 0x2020u;
    uint32_t len_va  = SCRATCH_VA + 0x2080u;
    d2r_store8(mem, msg_va + 0u, 'a', 0u);
    d2r_store8(mem, msg_va + 1u, 'b', 0u);
    d2r_store8(mem, msg_va + 2u, 'c', 0u);

    uint32_t ac_a[5] = { prov_va, 0u, 0u, 1u, 0xF0000000u };
    CHECK(call_shim(mem, &cpu, th[SH_CACW], ac_a, 5u) == 1u);
    uint32_t hProv = d2r_load32(mem, prov_va, 0u);
    CHECK(hProv != 0);

    static const struct {
        uint32_t alg;
        uint32_t sz;
        uint8_t  want[32];
    } k_vecs[3] = {
        { 0x8003u, 16u, { 0x90,0x01,0x50,0x98,0x3c,0xd2,0x4f,0xb0,
                          0xd6,0x96,0x3f,0x7d,0x28,0xe1,0x7f,0x72 } },
        { 0x8004u, 20u, { 0xa9,0x99,0x3e,0x36,0x47,0x06,0x81,0x6a,
                          0xba,0x3e,0x25,0x71,0x78,0x50,0xc2,0x6c,
                          0x9c,0xd0,0xd8,0x9d } },
        { 0x800Cu, 32u, { 0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,
                          0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
                          0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,
                          0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad } },
    };
    for (int v = 0; v < 3; v++) {
        uint32_t ch_a[5] = { hProv, k_vecs[v].alg, 0u, 0u, hash_va };
        CHECK(call_shim(mem, &cpu, th[SH_CCH], ch_a, 5u) == 1u);
        uint32_t hHash = d2r_load32(mem, hash_va, 0u);
        uint32_t hd_a[4] = { hHash, msg_va, 3u, 0u };
        CHECK(call_shim(mem, &cpu, th[SH_CHD], hd_a, 4u) == 1u);

        d2r_store32(mem, len_va, 4u, 0u);
        uint32_t gs_a[5] = { hHash, 4u /* HP_HASHSIZE */, out_va, len_va, 0u };
        CHECK(call_shim(mem, &cpu, th[SH_CGHP], gs_a, 5u) == 1u);
        CHECK(d2r_load32(mem, out_va, 0u) == k_vecs[v].sz);

        d2r_store32(mem, len_va, 64u, 0u);
        uint32_t gv_a[5] = { hHash, 2u /* HP_HASHVAL */, out_va, len_va, 0u };
        CHECK(call_shim(mem, &cpu, th[SH_CGHP], gv_a, 5u) == 1u);
        CHECK(d2r_load32(mem, len_va, 0u) == k_vecs[v].sz);
        for (uint32_t i = 0; i < k_vecs[v].sz; i++)
            CHECK(d2r_load8(mem, out_va + i, 0u) == k_vecs[v].want[i]);

        uint32_t dh_a[1] = { hHash };
        CHECK(call_shim(mem, &cpu, th[SH_CDH], dh_a, 1u) == 1u);
    }
    uint32_t rc_a[2] = { hProv, 0u };
    CHECK(call_shim(mem, &cpu, th[SH_CRC], rc_a, 2u) == 1u);

    /* 8. VERSION: GetFileVersionInfoSizeW / GetFileVersionInfoW / VerQueryValueW */
    write_guest_wstr(mem, path_va, "signed.dll");
    uint32_t vhdl_va = SCRATCH_VA + 0x3000u;
    uint32_t vbuf_va = SCRATCH_VA + 0x3100u;
    uint32_t vsub_va = SCRATCH_VA + 0x3800u;
    uint32_t vptr_va = SCRATCH_VA + 0x3900u;
    uint32_t vlen_va = SCRATCH_VA + 0x3904u;

    uint32_t vsz_a[2] = { path_va, vhdl_va };
    uint32_t vsz = call_shim(mem, &cpu, th[SH_GFVISW], vsz_a, 2u);
    CHECK(vsz > 64u && vsz < 0x700u);
    CHECK(d2r_load32(mem, vhdl_va, 0u) == 0u);

    uint32_t vget_a[4] = { path_va, 0u, vsz, vbuf_va };
    CHECK(call_shim(mem, &cpu, th[SH_GFVIW], vget_a, 4u) == 1u);

    /* Root "\" -> VS_FIXEDFILEINFO */
    write_guest_wstr(mem, vsub_va, "\\");
    uint32_t vq_a[4] = { vbuf_va, vsub_va, vptr_va, vlen_va };
    CHECK(call_shim(mem, &cpu, th[SH_VQVW], vq_a, 4u) == 1u);
    uint32_t ffi_va = d2r_load32(mem, vptr_va, 0u);
    CHECK(d2r_load32(mem, vlen_va, 0u) == 52u);
    CHECK(d2r_load32(mem, ffi_va + 0u, 0u) == 0xFEEF04BDu);
    CHECK(d2r_load32(mem, ffi_va + 8u, 0u) == 0x0001000Eu);
    CHECK(d2r_load32(mem, ffi_va + 12u, 0u) == 0x00000047u);

    /* "\VarFileInfo\Translation" */
    write_guest_wstr(mem, vsub_va, "\\VarFileInfo\\Translation");
    CHECK(call_shim(mem, &cpu, th[SH_VQVW], vq_a, 4u) == 1u);
    uint32_t tr_va = d2r_load32(mem, vptr_va, 0u);
    CHECK(d2r_load32(mem, vlen_va, 0u) == 4u);
    CHECK(d2r_load16(mem, tr_va + 0u, 0u) == 0x0409u);
    CHECK(d2r_load16(mem, tr_va + 2u, 0u) == 0x04B0u);

    /* "\StringFileInfo\040904B0\FileVersion" and ProductName */
    write_guest_wstr(mem, vsub_va, "\\StringFileInfo\\040904B0\\FileVersion");
    CHECK(call_shim(mem, &cpu, th[SH_VQVW], vq_a, 4u) == 1u);
    char sbuf[64];
    read_guest_wstr_ascii(mem, d2r_load32(mem, vptr_va, 0u), sbuf, sizeof sbuf);
    CHECK(strcmp(sbuf, "1.14.0.71") == 0);

    write_guest_wstr(mem, vsub_va, "\\StringFileInfo\\040904B0\\ProductName");
    CHECK(call_shim(mem, &cpu, th[SH_VQVW], vq_a, 4u) == 1u);
    read_guest_wstr_ascii(mem, d2r_load32(mem, vptr_va, 0u), sbuf, sizeof sbuf);
    CHECK(strcmp(sbuf, "Synthetic Product") == 0);

    /* 9. Legacy PKCS#9 raw-digest countersignature on an expired leaf */
    EVP_PKEY *tsa_key = EVP_RSA_gen(2048);
    CHECK(tsa_key != NULL);
    X509 *tsa_cert = make_cert_eku(tsa_key, ca_key, ca_cert, 3003,
                                   "Synthetic TSA Signer", "Synthetic TSA Org",
                                   0, "timeStamping", -86400 * 30, 86400 * 30);
    X509 *exp_leaf = make_cert_eku(leaf_key, ca_key, ca_cert, 4004,
                                   "Expired Publisher", "Expired Org",
                                   0, "codeSigning", -86400 * 20, -86400 * 2);
    CHECK(tsa_cert != NULL && exp_leaf != NULL);
    size_t cslen = 0;
    uint8_t *cs_pe = sign_synthetic_pe_ex(unsigned_pe, ulen, exp_leaf, leaf_key,
                                          tsa_cert, tsa_key, now - 86400 * 10, &cslen);
    CHECK(cs_pe != NULL);
    CHECK(d2r_authenticode_verify(cs_pe, cslen, store, now, &tr) == 0);
    if (!(tr.status == D2R_TRUST_OK && tr.trusted == 1 && tr.has_timestamp == 1)) {
        fprintf(stderr, "PKCS9 debug: status=%d (%s) ts=%d chain_err=%d tsa_err=%d detail=%s\n",
                (int)tr.status, d2r_trust_status_str(tr.status), tr.has_timestamp,
                tr.chain_error, tr.tsa_chain_error, tr.detail);
    }
    CHECK(tr.status == D2R_TRUST_OK && tr.trusted == 1 && tr.has_timestamp == 1);
    CHECK(tr.tsa_chain_error == 0);
    X509_free(tsa_cert);
    X509_free(exp_leaf);
    EVP_PKEY_free(tsa_key);
    free(cs_pe);

    /* 10. Extra CRT / Win32 shims (EncodePointer, SetFilePointerEx, GetModuleFileNameW, ...) */
    static const char *const k_extra_names[12] = {
        "EncodePointer", "DecodePointer", "InitializeCriticalSectionAndSpinCount",
        "EnterCriticalSection", "LeaveCriticalSection", "DeleteCriticalSection",
        "SetFilePointerEx", "GetModuleFileNameW", "GetStartupInfoW",
        "IsProcessorFeaturePresent", "CreateFileA", "CloseHandle"
    };
    CHECK(d2r_register_kernel32_files() == 0);
    CHECK(d2r_register_kernel32_sync() > 0);
    d2r_pe_image *k32_img = NULL;
    uint32_t kth[12];
    CHECK(load_extra_dll_image(mem, 0x00700000u, "KERNEL32.dll", &k32_img, kth,
                               k_extra_names, 12u) == 0);
    CHECK(d2r_dispatch_add_image(k32_img) == 0);

    static const char *const k_u32_names[2] = { "GetActiveWindow", "MessageBoxW" };
    d2r_pe_image *u32_img = NULL;
    uint32_t uth[2];
    CHECK(load_extra_dll_image(mem, 0x00710000u, "USER32.dll", &u32_img, uth,
                               k_u32_names, 2u) == 0);
    CHECK(d2r_dispatch_add_image(u32_img) == 0);

    /* Verify pre-registered GetActiveWindow was preserved and MessageBoxW honors MB_YESNO */
    CHECK(call_shim(mem, &cpu, uth[0], NULL, 0u) == 0x12345678u);
    uint32_t mb_yesno[4] = { 0u, 0u, 0u, 4u /* MB_YESNO */ };
    uint32_t mb_ok[4] = { 0u, 0u, 0u, 0u /* MB_OK */ };
    CHECK(call_shim(mem, &cpu, uth[1], mb_yesno, 4u) == 6u /* IDYES */);
    CHECK(call_shim(mem, &cpu, uth[1], mb_ok, 4u) == 1u /* IDOK */);

    {
        uint32_t a1[1] = { 0xCAFEBABEu };
        uint32_t enc = call_shim(mem, &cpu, kth[0], a1, 1u);
        uint32_t dec = call_shim(mem, &cpu, kth[1], &enc, 1u);
        CHECK(dec == 0xCAFEBABEu);

        uint32_t cs_va = SCRATCH_VA + 0x4000u;
        uint32_t cs_a[2] = { cs_va, 4000u };
        CHECK(call_shim(mem, &cpu, kth[2], cs_a, 2u) == 1u);
        CHECK(d2r_load32(mem, cs_va + 20u, 0u) == 4000u);
        CHECK(call_shim(mem, &cpu, kth[3], &cs_va, 1u) == 0u);
        CHECK(call_shim(mem, &cpu, kth[4], &cs_va, 1u) == 0u);
        CHECK(call_shim(mem, &cpu, kth[5], &cs_va, 1u) == 0u);

        /* IsProcessorFeaturePresent(6=SSE, 99=unused) */
        uint32_t pf6 = 6u, pf99 = 99u;
        CHECK(call_shim(mem, &cpu, kth[9], &pf6, 1u) == 1u);
        CHECK(call_shim(mem, &cpu, kth[9], &pf99, 1u) == 0u);

        /* GetStartupInfoW sets cb=68 */
        uint32_t si_out = SCRATCH_VA + 0x4100u;
        CHECK(call_shim(mem, &cpu, kth[8], &si_out, 1u) == 0u);
        CHECK(d2r_load32(mem, si_out, 0u) == 68u);

        /* GetModuleFileNameW fallback (hmod=0), unknown non-zero handle, and custom hook */
        d2r_shim_set_module_path("C:\\UnitGame.exe");
        uint32_t gm_buf = SCRATCH_VA + 0x4200u;
        uint32_t gm0[3] = { 0u, gm_buf, 128u };
        uint32_t gml = call_shim(mem, &cpu, kth[7], gm0, 3u);
        char gm_s[128];
        read_guest_wstr_ascii(mem, gm_buf, gm_s, sizeof gm_s);
        CHECK(gml == strlen("C:\\UnitGame.exe") && strcmp(gm_s, "C:\\UnitGame.exe") == 0);

        uint32_t gmbad[3] = { 0x10000000u, gm_buf, 128u };
        d2r_SetLastError(0u);
        CHECK(call_shim(mem, &cpu, kth[7], gmbad, 3u) == 0u);
        CHECK(d2r_GetLastError() == 126u);

        d2r_trust_env_set_module_path_fn(test_custom_module_path);
        uint32_t gmhk[3] = { 0x12340000u, gm_buf, 128u };
        gml = call_shim(mem, &cpu, kth[7], gmhk, 3u);
        read_guest_wstr_ascii(mem, gm_buf, gm_s, sizeof gm_s);
        CHECK(g_test_hook_calls == 1);
        CHECK(gml == strlen("C:\\Temp\\SynthBound.dll") && strcmp(gm_s, "C:\\Temp\\SynthBound.dll") == 0);
        d2r_trust_env_set_module_path_fn(NULL);

        /* SetFilePointerEx on signed.dll via CreateFileA/CloseHandle */
        uint32_t afn = SCRATCH_VA + 0x4400u;
        const char *sfn = "signed.dll";
        for (size_t i = 0; i <= strlen(sfn); i++)
            d2r_store8(mem, afn + (uint32_t)i, (uint8_t)sfn[i], 0u);
        uint32_t cf_a[7] = { afn, 0x80000000u, 1u, 0u, 3u, 0x80u, 0u };
        uint32_t fh = call_shim(mem, &cpu, kth[10], cf_a, 7u);
        CHECK(fh != 0xFFFFFFFFu && fh != 0u);
        uint32_t new_pos = SCRATCH_VA + 0x4500u;
        uint32_t sfp_end[5] = { fh, 0u, 0u, new_pos, 2u /* FILE_END */ };
        CHECK(call_shim(mem, &cpu, kth[6], sfp_end, 5u) == 1u);
        CHECK(d2r_load32(mem, new_pos, 0u) == (uint32_t)slen);
        CHECK(d2r_load32(mem, new_pos + 4u, 0u) == 0u);
        uint32_t sfp_seek[5] = { fh, 128u, 0u, new_pos, 0u /* FILE_BEGIN */ };
        CHECK(call_shim(mem, &cpu, kth[6], sfp_seek, 5u) == 1u);
        CHECK(d2r_load32(mem, new_pos, 0u) == 128u);
        CHECK(call_shim(mem, &cpu, kth[11], &fh, 1u) == 1u);
    }

    /* Cleanup */
    d2r_kernel32_sync_reset();
    d2r_kernel32_files_reset();
    d2r_trust_env_reset();
    d2r_file_set_root(NULL);
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    CHECK(d2r_pe_destroy(u32_img) == 0);
    CHECK(d2r_pe_destroy(k32_img) == 0);
    CHECK(d2r_pe_destroy(img) == 0);
    CHECK(d2r_mem_destroy(mem) == 0);
    d2r_trust_store_free(store);
    d2r_trust_store_free(empty_store);
    X509_free(ca_cert);
    X509_free(leaf_cert);
    EVP_PKEY_free(ca_key);
    EVP_PKEY_free(leaf_key);
    free(unsigned_pe);
    free(signed_pe);
    free(tampered_pe);

    CHECK(g_traps == 0);
    if (g_failures == 0) {
        printf("PASS tests/w95/trust_env_test (all 19 shims + synthetic Authenticode)\n");
        return 0;
    }
    fprintf(stderr, "FAIL tests/w95/trust_env_test (%d failures, %d traps)\n",
            g_failures, g_traps);
    return 1;
}
