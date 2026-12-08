/* d2r/pe_image.h — PE32 loader for the emulated address space.
 *
 * Loads a 32-bit Windows executable image into a d2r_memory arena exactly the
 * way the Windows loader would (docs/reversing/LOADER.md):
 *
 *   - SizeOfImage bytes committed at the image base (headers + section raw
 *     data copied, virtual tails zero),
 *   - base relocations applied when a non-preferred base is requested,
 *   - per-section protections applied from section characteristics,
 *   - every import's IAT slot overwritten with a unique synthetic "thunk
 *     address" allocated from the reserved region at 0xFFF00000; the loader
 *     records thunk_addr -> {dll, name or ordinal} so the dispatcher can map
 *     an indirect call target to a native shim,
 *   - export directory indexed by name and ordinal,
 *   - TLS directory recorded (raw range, index, callbacks).
 *
 * All parsing happens on the raw file bytes (never on the in-progress image),
 * mirroring tools/recomp/pe.py. Only PE32 / i386 images are accepted.
 */
#ifndef D2R_PE_IMAGE_H
#define D2R_PE_IMAGE_H

#include "d2r/address_space.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Reserved synthetic-import (IAT thunk) region, top of the 32-bit space.
 * Thunk addresses are 16-byte spaced; each allocated thunk holds a small
 * marker record (magic "THNK", index, IAT slot) readable from the arena. */
#define D2R_PE_THUNK_BASE   0xFFF00000u
#define D2R_PE_THUNK_STRIDE 16u
#define D2R_PE_THUNK_END    0xFFFFFFF0u /* final 16 bytes are never allocated */

typedef struct d2r_pe_section {
    char     name[9];   /* NUL-padded (8-char max, like the PE table)      */
    uint32_t rva;
    uint32_t vsize;
    uint32_t rawsize;
    uint32_t chars;     /* section characteristics (raw)                   */
    int      prot;      /* D2R_PROT_* applied after load                   */
} d2r_pe_section;

typedef struct d2r_pe_thunk {
    uint32_t thunk_addr; /* synthetic address written into the IAT slot    */
    uint32_t iat_slot;   /* linear address of the patched IAT slot         */
    char     dll[24];    /* importing DLL name from the import descriptor  */
    char     name[64];   /* import name, "" when imported by ordinal       */
    uint16_t ordinal;    /* ordinal (also set for name imports: 0)         */
    uint16_t by_ordinal;
} d2r_pe_thunk;

typedef struct d2r_pe_export {
    uint32_t ordinal;      /* export ordinal (OrdinalBase + index)         */
    uint32_t rva;          /* RVA inside the image                         */
    uint32_t va;           /* linear address at the base we loaded at      */
    char     name[64];     /* "" when exported by ordinal only             */
    char     forwarder[64];/* forwarder string, "" when none               */
} d2r_pe_export;

typedef struct d2r_pe_tls {
    uint32_t raw_start_va; /* TLS template start (linear, post-relocation) */
    uint32_t raw_end_va;   /* TLS template end (linear)                    */
    uint32_t index_va;     /* dword that receives the TLS index            */
    uint32_t callbacks_va; /* VA-terminated callback array (0 when absent) */
    uint32_t zero_fill_size;
    uint32_t characteristics;
    uint32_t callback_count; /* bounded walk of the callback array         */
} d2r_pe_tls;

typedef struct d2r_pe_image d2r_pe_image;

/* Load `file_bytes` into `mem`. `base` selects the linear base: 0 keeps the
 * image's preferred ImageBase, anything else must be section-aligned and is
 * rebased (base relocations applied). Requires an arena (d2r_mem_reserve /
 * d2r_mem_create) — the flat fallback backend cannot host an image.
 * Returns 0 and sets *out on success; -1 on malformed input or layout
 * conflicts (d2r_pe_last_error() says why). Non-preferred loads require a
 * base-relocation directory. Sections must not overlap each other or the
 * headers, and their full max(VirtualSize, SizeOfRawData) extent must fit.
 * Failure leaves *out NULL. If cleanup cannot unmap, its records and mapping
 * remain owned by mem until arena destruction; last_error identifies this. */
int d2r_pe_load(d2r_memory *mem, const void *file_bytes, uint32_t len,
                uint32_t base, d2r_pe_image **out);

/* Map a validated PE32 file in raw file layout, read-only and non-executable.
 * No import, relocation, export or TLS initialization is performed. The caller
 * chooses a free 64-KiB-aligned base; size_of_image reports mapped file length.
 * Use base | 1 for a Win32 LOAD_LIBRARY_AS_DATAFILE handle. Normal destroy and
 * arena ownership rules apply. This is not an executable module. */
int d2r_pe_load_datafile(d2r_memory *mem, const void *bytes, uint32_t len,
                         uint32_t base, d2r_pe_image **out);

const char *d2r_pe_last_error(void);

/* Unmaps the image region and frees loader records. Thunk marker pages stay
 * committed (they are process-global, shared across images). Returns 0 on
 * success, -1 on retryable unmap failure, D2R_MEM_FAILED for a terminal arena.
 * On failure img stays valid and arena-owned: retry or destroy the arena.
 * Arena destruction invalidates every image handle, including live images. */
int d2r_pe_destroy(d2r_pe_image *img);

uint32_t d2r_pe_base(const d2r_pe_image *img);        /* loaded base       */
uint32_t d2r_pe_size_of_image(const d2r_pe_image *img);
uint32_t d2r_pe_entry(const d2r_pe_image *img);       /* linear VA, or 0 when absent */

uint32_t d2r_pe_section_count(const d2r_pe_image *img);
const d2r_pe_section *d2r_pe_section_at(const d2r_pe_image *img, uint32_t i);

/* Imports: dense [0, count) table + lookup by synthetic thunk address. */
uint32_t d2r_pe_thunk_count(const d2r_pe_image *img);
const d2r_pe_thunk *d2r_pe_thunk_at(const d2r_pe_image *img, uint32_t i);
const d2r_pe_thunk *d2r_pe_thunk_lookup(const d2r_pe_image *img,
                                        uint32_t addr);

/* Exports: dense table + lookups. Name lookup is exact strcmp. */
uint32_t d2r_pe_export_count(const d2r_pe_image *img);
const d2r_pe_export *d2r_pe_export_at(const d2r_pe_image *img, uint32_t i);
const d2r_pe_export *d2r_pe_export_by_name(const d2r_pe_image *img,
                                           const char *name);
const d2r_pe_export *d2r_pe_export_by_ordinal(const d2r_pe_image *img,
                                              uint32_t ordinal);

/* 1 and fills *out when the image has a TLS directory, else 0. */
int d2r_pe_tls_info(const d2r_pe_image *img, d2r_pe_tls *out);

/* Tests/tools: rewind the global thunk bump allocator so repeated runs get
 * deterministic addresses. Only legal when no loaded image is still alive. */
void d2r_pe_reset_thunk_region(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_PE_IMAGE_H */
