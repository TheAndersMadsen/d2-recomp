/* d2r/authenticode.h — Authenticode verification of a PE image (ADR-004
 * condition 2: the signature is verified for real; no "trust on hash").
 *
 * Host-side C11 over OpenSSL's libcrypto; no guest memory here (the shims
 * in runtime/src/crypt32_shims.c and runtime/src/wintrust_shims.c marshal
 * between the two). Full rules, limits and evidence:
 * docs/reversing/TRUST.md.
 *
 * What is checked, in order, for every signature (WIN_CERTIFICATE) of a PE:
 *   1. the certificate table: PKCS_SIGNED_DATA (revision 0x0200, type 2);
 *   2. the message: SignedData whose content is SpcIndirectDataContent
 *      (1.3.6.1.4.1.311.2.1.4) naming the PE subject interface
 *      (1.3.6.1.4.1.311.2.1.15), a digest algorithm and a digest;
 *   3. the Authenticode image hash of the PE (checksum field, certificate
 *      entry and certificates excluded, last section padded to the file
 *      alignment) equals the signed digest;
 *   4. the signer's signed attributes (contentType = the content type,
 *      messageDigest = hash of the SpcIndirectDataContent) and the signer's
 *      signature over them with the signer certificate's public key;
 *   5. the signer certificate is the one named by issuer and serial number
 *      in the message, is a code-signing certificate, and chains — through
 *      the certificates in the message — to a root of the trust store;
 *   6. a countersignature, when present, verifies the same way over the
 *      signer's signature and chains to a root of the store; its time then
 *      is the time the signer chain must be valid at, else the clock is now.
 *
 * What is NOT checked (documented limits, not silent):
 *   - revocation: no CRL or OCSP is fetched or consulted. The result says
 *     D2R_REVOCATION_UNKNOWN; WinVerifyTrust maps that as Windows does when
 *     revocation checks are off.
 *   - time comes from the caller (`now`); the shims pass the host clock.
 *   - explicit distrust (Windows' Disallowed store) has no source here.
 */
#ifndef D2R_AUTHENTICODE_H
#define D2R_AUTHENTICODE_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- trust store -------------------------------------------------------- */

/* A set of trusted root certificates (an OpenSSL X509_STORE). Reference
 * held by the verifier only for the duration of a call; populate it at
 * process setup, then treat it as read-only. */
typedef struct d2r_trust_store d2r_trust_store;

d2r_trust_store *d2r_trust_store_new(void);
void d2r_trust_store_free(d2r_trust_store *store);

/* Add every certificate of a PEM text: "-----BEGIN CERTIFICATE-----" and
 * "-----BEGIN TRUSTED CERTIFICATE-----" blocks (the p11-kit anchor bundle
 * uses the latter); anything after a block's base64 is ignored. Returns the
 * number of certificates added, or -1 on bad arguments / no block. */
int d2r_trust_store_add_pem(d2r_trust_store *store, const char *pem, size_t len);

/* Add the certificates of a file: PEM (any number of blocks) or one DER
 * certificate. Returns the number added, or -1 when it cannot be read or
 * decoded. */
int d2r_trust_store_add_file(d2r_trust_store *store, const char *path);

/* The host's system roots. D2R_TRUST_ROOTS (a PEM file, or a directory of
 * *.pem / *.crt) replaces the defaults when set; the defaults are OpenSSL's
 * default locations and, when present, the p11-kit anchor bundle that
 * update-ca-trust maintains (/etc/ca-certificates/extracted and
 * /etc/pki/ca-trust/extracted). Returns the number of roots added (0 is a
 * valid, empty store), or -1 on bad arguments. Never opens a network
 * connection. */
int d2r_trust_store_add_default_roots(d2r_trust_store *store);

/* Number of certificates added so far. */
int d2r_trust_store_count(const d2r_trust_store *store);

/* ---- result ------------------------------------------------------------- */

typedef enum d2r_trust_status {
    D2R_TRUST_OK = 0,           /* every check passed                        */
    D2R_TRUST_NO_SIGNATURE,     /* no PKCS#7 signature in the image          */
    D2R_TRUST_BAD_DIGEST,       /* image hash differs from the signed digest */
    D2R_TRUST_BAD_SIGNATURE,    /* a signer's or countersigner's signature
                                 * does not verify                          */
    D2R_TRUST_UNTRUSTED,        /* no chain to a root of the trust store     */
    D2R_TRUST_EXPIRED,          /* a chain certificate is not valid at the
                                 * signing time                             */
    D2R_TRUST_WRONG_USAGE,      /* a chain certificate is not a code-signing
                                 * (or time-stamping) certificate            */
    D2R_TRUST_BAD_FORMAT,       /* not a PE image, or a malformed signature   */
    D2R_TRUST_IO_ERROR          /* the file could not be read                 */
} d2r_trust_status;

/* Revocation is never determined: no CRL/OCSP source is consulted. */
typedef enum d2r_revocation_state {
    D2R_REVOCATION_UNKNOWN = 0
} d2r_revocation_state;

#define D2R_TRUST_NAME_MAX 512u
#define D2R_TRUST_DIGEST_MAX 64u

typedef struct d2r_trust_result {
    d2r_trust_status status;
    int trusted;                /* 1 iff status == D2R_TRUST_OK              */
    /* Signer subject in the three Win32 string forms (UTF-8 here; the
     * CRYPT32 shim converts). Empty when no signer was identified. */
    char signer_name[D2R_TRUST_NAME_MAX];   /* X.500 name (type 6):
                                             * "C=US, S=..., O=..., CN=..." */
    char signer_simple[D2R_TRUST_NAME_MAX]; /* simple display (type 3, no
                                             * OID): the O when the subject
                                             * has none of ... see TRUST.md */
    char signer_org[D2R_TRUST_NAME_MAX];    /* RDN type 4 with 2.5.4.10 (O) */
    int has_timestamp;          /* a verified countersignature supplied the
                                 * time (else the clock was used)           */
    time_t signing_time;        /* the time the chains were validated at     */
    d2r_revocation_state revocation;
    int chain_error;            /* X509_V_ERR_* of the signer chain at the
                                 * failing depth, 0 when the chain is valid */
    int chain_depth;            /* certificates in the signer chain (0 when
                                 * none was built)                          */
    int tsa_chain_error;        /* same for the countersigner; 0 when none
                                 * or valid                                */
    int signatures;             /* WIN_CERTIFICATE entries found             */
    char digest_name[16];       /* "SHA1", "SHA256", ... of the first sig.  */
    unsigned digest_len;
    unsigned char digest[D2R_TRUST_DIGEST_MAX];  /* signed image digest      */
    char detail[256];           /* one line: the first failing step         */
} d2r_trust_result;

/* ---- verification ------------------------------------------------------- */

/* Verify the Authenticode signatures of a PE image held in memory.
 * `pe`/`len` are the file bytes as they are on disk (certificate table
 * included). Returns 0 and fills *out (status may be anything); returns -1
 * and fills *out with D2R_TRUST_BAD_FORMAT (or IO_ERROR) when an argument
 * is bad. Deterministic for a fixed store and `now`; opens no network
 * connection. */
int d2r_authenticode_verify(const uint8_t *pe, size_t len,
                            const d2r_trust_store *store, time_t now,
                            d2r_trust_result *out);

/* The same, reading `path` from the host file system. */
int d2r_authenticode_verify_file(const char *path, const d2r_trust_store *store,
                                 time_t now, d2r_trust_result *out);

/* The Authenticode image hash alone (step 3), for tooling and tests:
 * `md_name` is an OpenSSL digest name ("SHA1", "SHA256"). Returns 0, or -1
 * when the bytes are not a PE32/PE32+ image or the digest is unknown. */
int d2r_authenticode_image_hash(const uint8_t *pe, size_t len,
                                const char *md_name, unsigned char *out,
                                size_t *out_len);

/* Stable text of a status. */
const char *d2r_trust_status_str(d2r_trust_status st);

#ifdef __cplusplus
}
#endif
#endif /* D2R_AUTHENTICODE_H */
