/* d2r/pe_image.c — PE32 loader for the emulated address space.
 * See include/d2r/pe_image.h for the contract and docs/reversing/LOADER.md
 * for the memory map this implements. Parsing mirrors tools/recomp/pe.py and
 * always reads from the raw file bytes, never from the half-built image.
 */
#include "d2r/pe_image.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Error reporting (loading is single-threaded by design)              */
/* ------------------------------------------------------------------ */

static char g_pe_err[192] = "no error";

static int pe_fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_pe_err, sizeof g_pe_err, fmt, ap);
    va_end(ap);
    return -1;
}

const char *d2r_pe_last_error(void) { return g_pe_err; }

/* ------------------------------------------------------------------ */
/* Raw file parsing                                                    */
/* ------------------------------------------------------------------ */

#define PE_MAX_SECTIONS 96
#define PE_I386         0x014Cu
#define PE32_MAGIC      0x010Bu
#define PE_NDIRS        16

/* Data directory indices (same order as pe.py DIRECTORY_NAMES). */
#define PE_DIR_EXPORT    0
#define PE_DIR_IMPORT    1
#define PE_DIR_BASERELOC 5
#define PE_DIR_TLS       9

/* Section characteristics we honor. */
#define PE_SCN_MEM_EXEC  0x20000000u
#define PE_SCN_MEM_WRITE 0x80000000u

typedef struct {
    uint32_t vsize, vaddr, rawsize, rawptr, chars;
    char     name[9];
} pesec;

typedef struct {
    const uint8_t *d;
    uint32_t       n;
    uint32_t       entry_rva, image_base, sec_align, file_align;
    uint32_t       size_of_image, size_of_headers;
    uint32_t       dir_rva[PE_NDIRS], dir_size[PE_NDIRS];
    uint32_t       nsections;
    pesec          secs[PE_MAX_SECTIONS];
} pefile;

static int in_file(const pefile *pf, uint32_t off, uint32_t len) {
    return off <= pf->n && len <= pf->n - off;
}

static int rd16(const pefile *pf, uint32_t off, uint32_t *out) {
    if (!in_file(pf, off, 2)) return 0;
    *out = (uint32_t)pf->d[off] | ((uint32_t)pf->d[off + 1] << 8);
    return 1;
}

static int rd32(const pefile *pf, uint32_t off, uint32_t *out) {
    if (!in_file(pf, off, 4)) return 0;
    *out = (uint32_t)pf->d[off] | ((uint32_t)pf->d[off + 1] << 8) |
           ((uint32_t)pf->d[off + 2] << 16) | ((uint32_t)pf->d[off + 3] << 24);
    return 1;
}

static int is_pow2(uint32_t v) { return v && !(v & (v - 1u)); }

static uint32_t section_span(const pesec *s) {
    return s->vsize > s->rawsize ? s->vsize : s->rawsize;
}

static int in_image(const pefile *pf, uint32_t rva, uint32_t len) {
    return rva <= pf->size_of_image && len <= pf->size_of_image - rva;
}

/* RVA -> raw file offset (headers and initialized section data only). */
static int rva_to_off(const pefile *pf, uint32_t rva, uint32_t *off) {
    if (rva < pf->size_of_headers) {
        *off = rva;
        return 1;
    }
    for (uint32_t i = 0; i < pf->nsections; i++) {
        const pesec *s = &pf->secs[i];
        if (s->rawsize && rva >= s->vaddr && rva - s->vaddr < s->rawsize) {
            uint32_t delta = rva - s->vaddr;
            if (s->rawptr > pf->n || delta > pf->n - s->rawptr) return 0;
            *off = s->rawptr + delta;
            return 1;
        }
    }
    return 0;
}

/* A file-backed RVA read must fit inside one header/section extent. Raw
 * adjacency in the file does not imply adjacency in the loaded image. */
static int rva_span_to_off(const pefile *pf, uint32_t rva, uint32_t len,
                            uint32_t *off) {
    if (!in_image(pf, rva, len) || !rva_to_off(pf, rva, off)) return 0;
    if (rva < pf->size_of_headers)
        return len <= pf->size_of_headers - rva && in_file(pf, *off, len);
    for (uint32_t i = 0; i < pf->nsections; i++) {
        const pesec *s = &pf->secs[i];
        if (rva >= s->vaddr && rva - s->vaddr < s->rawsize)
            return len <= s->rawsize - (rva - s->vaddr) &&
                   in_file(pf, *off, len);
    }
    return 0;
}

static int rd32_rva(const pefile *pf, uint32_t rva, uint32_t *out) {
    uint32_t off;
    if (!rva_span_to_off(pf, rva, 4, &off)) return 0;
    return rd32(pf, off, out);
}

static int rd16_rva(const pefile *pf, uint32_t rva, uint32_t *out) {
    uint32_t off;
    if (!rva_span_to_off(pf, rva, 2, &off)) return 0;
    return rd16(pf, off, out);
}

static int rdcstr_rva(const pefile *pf, uint32_t rva, char *out, size_t cap) {
    for (size_t i = 0; i < cap; i++) {
        uint32_t off;
        if ((uint64_t)rva + i > UINT32_MAX ||
            !rva_span_to_off(pf, rva, (uint32_t)i + 1, &off)) return 0;
        out[i] = (char)pf->d[off + i];
        if (!out[i]) return 1;
    }
    return 0;
}

static int parse_headers(pefile *pf, const void *bytes, uint32_t len) {
    memset(pf, 0, sizeof *pf);
    pf->d = bytes;
    pf->n = len;

    if (len < 0x40 || pf->d[0] != 'M' || pf->d[1] != 'Z')
        return pe_fail("not a PE file (missing MZ signature)");
    uint32_t e_lfanew;
    if (!rd32(pf, 0x3C, &e_lfanew) || !in_file(pf, e_lfanew, 24) ||
        pf->d[e_lfanew] != 'P' || pf->d[e_lfanew + 1] != 'E' ||
        pf->d[e_lfanew + 2] != 0 || pf->d[e_lfanew + 3] != 0)
        return pe_fail("missing PE\\0\\0 signature");

    uint32_t coff = e_lfanew + 4;
    uint32_t machine, nsections, size_of_optional, magic;
    if (!rd16(pf, coff + 0, &machine) || !rd16(pf, coff + 2, &nsections) ||
        !rd16(pf, coff + 16, &size_of_optional))
        return pe_fail("truncated COFF header");
    if (machine != PE_I386)
        return pe_fail("unsupported machine 0x%04X (only i386/PE32)",
                       machine);
    if (nsections > PE_MAX_SECTIONS)
        return pe_fail("unreasonable section count %u", nsections);
    if (size_of_optional < 96 || !in_file(pf, coff + 20, size_of_optional))
        return pe_fail("optional header truncated");
    if (!rd16(pf, coff + 20, &magic) || magic != PE32_MAGIC)
        return pe_fail("unsupported optional header magic (only PE32/0x10B)");

    uint32_t opt = coff + 20;
    uint32_t v;
    if (!rd32(pf, opt + 16, &v)) return pe_fail("optional header truncated");
    pf->entry_rva = v;
    if (!rd32(pf, opt + 28, &v)) return pe_fail("optional header truncated");
    pf->image_base = v;
    if (!rd32(pf, opt + 32, &v)) return pe_fail("optional header truncated");
    pf->sec_align = v;
    if (!rd32(pf, opt + 36, &v)) return pe_fail("optional header truncated");
    pf->file_align = v;
    if (!rd32(pf, opt + 56, &v)) return pe_fail("optional header truncated");
    pf->size_of_image = v;
    if (!rd32(pf, opt + 60, &v)) return pe_fail("optional header truncated");
    pf->size_of_headers = v;

    if (!is_pow2(pf->sec_align) || pf->sec_align < 0x1000u ||
        pf->sec_align > 0x10000u)
        return pe_fail("bad SectionAlignment 0x%X", pf->sec_align);
    if (!is_pow2(pf->file_align) || pf->file_align < 512 ||
        pf->file_align > pf->sec_align)
        return pe_fail("bad FileAlignment 0x%X", pf->file_align);
    if (pf->size_of_image == 0 || pf->size_of_headers == 0 ||
        pf->size_of_headers > pf->size_of_image ||
        !in_file(pf, 0, pf->size_of_headers) ||
        (pf->size_of_image & (pf->sec_align - 1u)) ||
        (pf->size_of_headers & (pf->file_align - 1u)))
        return pe_fail("bad SizeOfImage/SizeOfHeaders");
    if (pf->entry_rva >= pf->size_of_image)
        return pe_fail("entry RVA 0x%X outside image", pf->entry_rva);

    uint32_t nrva;
    if (!rd32(pf, opt + 92, &nrva)) return pe_fail("optional header truncated");
    if (nrva > PE_NDIRS)
        return pe_fail("unreasonable NumberOfRvaAndSizes %u", nrva);
    if (96u + 8u * nrva > size_of_optional)
        return pe_fail("data directory table exceeds optional header");
    for (uint32_t i = 0; i < nrva; i++) {
        if (!rd32(pf, opt + 96 + 8 * i, &pf->dir_rva[i]) ||
            !rd32(pf, opt + 96 + 8 * i + 4, &pf->dir_size[i]))
            return pe_fail("data directory table truncated");
        if ((i == PE_DIR_IMPORT || i == PE_DIR_EXPORT ||
             i == PE_DIR_BASERELOC || i == PE_DIR_TLS) &&
            ((pf->dir_rva[i] == 0) != (pf->dir_size[i] == 0) ||
             !in_image(pf, pf->dir_rva[i], pf->dir_size[i])))
            return pe_fail("directory %u outside image or has no extent", i);
    }

    uint32_t sect = opt + size_of_optional;
    if (!in_file(pf, sect, 40 * nsections) ||
        (uint64_t)sect + 40 * nsections > pf->size_of_headers)
        return pe_fail("section table truncated");
    pf->nsections = nsections;
    for (uint32_t i = 0; i < nsections; i++) {
        uint32_t o = sect + 40 * i;
        pesec *s = &pf->secs[i];
        memcpy(s->name, pf->d + o, 8);
        s->name[8] = '\0';
        if (!rd32(pf, o + 8, &s->vsize) || !rd32(pf, o + 12, &s->vaddr) ||
            !rd32(pf, o + 16, &s->rawsize) || !rd32(pf, o + 20, &s->rawptr) ||
            !rd32(pf, o + 36, &s->chars))
            return pe_fail("section %u header truncated", i);
        if (s->rawsize && !in_file(pf, s->rawptr, s->rawsize))
            return pe_fail("section %.8s raw data outside file", s->name);
        uint32_t span = section_span(s);
        if (!in_image(pf, s->vaddr, span))
            return pe_fail("section %.8s extends past SizeOfImage", s->name);
        if (span && ((s->vaddr & (pf->sec_align - 1u)) ||
                     s->vaddr < (((uint64_t)pf->size_of_headers + 0xFFFu) &
                                 ~(uint64_t)0xFFFu)))
            return pe_fail("section %.8s unaligned or overlaps headers", s->name);
        uint64_t end = ((uint64_t)s->vaddr + span + 0xFFFu) &
                       ~(uint64_t)0xFFFu;
        for (uint32_t j = 0; span && j < i; j++) {
            const pesec *prev = &pf->secs[j];
            uint32_t prev_span = section_span(prev);
            uint64_t prev_end = ((uint64_t)prev->vaddr + prev_span + 0xFFFu) &
                                ~(uint64_t)0xFFFu;
            if (prev_span && s->vaddr < prev_end && prev->vaddr < end)
                return pe_fail("sections %.8s and %.8s overlap", prev->name, s->name);
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Loader state                                                        */
/* ------------------------------------------------------------------ */

struct d2r_pe_image {
    d2r_mem_owner   owner; /* first: arena owns records until successful unmap */
    d2r_memory     *mem;
    uint32_t        base;
    uint32_t        size_of_image;
    uint32_t        size_of_headers;
    uint32_t        entry_va;
    uint32_t        reloc_delta;
    uint32_t        nsections;
    d2r_pe_section *sections;
    uint32_t        nthunks;
    d2r_pe_thunk   *thunks;
    uint32_t        nexports;
    d2r_pe_export  *exports;
    int             have_tls;
    d2r_pe_tls      tls;
};

static void image_release(d2r_mem_owner *owner) {
    d2r_pe_image *img = (d2r_pe_image *)owner;
    free(img->sections);
    free(img->thunks);
    free(img->exports);
    free(img);
}

/* Global bump allocator for synthetic import thunks (single-threaded). */
static uint32_t g_thunk_next = D2R_PE_THUNK_BASE;

void d2r_pe_reset_thunk_region(void) { g_thunk_next = D2R_PE_THUNK_BASE; }

static int prot_from_chars(uint32_t chars) {
    int p = D2R_PROT_READ; /* mapped implies readable, like Win32 */
    if (chars & PE_SCN_MEM_WRITE) p |= D2R_PROT_WRITE;
    if (chars & PE_SCN_MEM_EXEC) p |= D2R_PROT_EXEC;
    return p;
}

/* Dynamic import-thunk table */
typedef struct {
    d2r_pe_thunk *v;
    uint32_t      n, cap;
} thunk_vec;

static int thunk_push(thunk_vec *tv, const d2r_pe_thunk *t) {
    if (tv->n == tv->cap) {
        uint32_t cap = tv->cap ? tv->cap * 2 : 64;
        d2r_pe_thunk *nv = realloc(tv->v, cap * sizeof *nv);
        if (!nv) return 0;
        tv->v   = nv;
        tv->cap = cap;
    }
    tv->v[tv->n++] = *t;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Directory parsers (file bytes only)                                 */
/* ------------------------------------------------------------------ */

static int parse_imports(const pefile *pf, uint32_t base, thunk_vec *tv) {
    uint32_t dir = pf->dir_rva[PE_DIR_IMPORT];
    if (!dir) return 0;
    uint32_t size = pf->dir_size[PE_DIR_IMPORT];
    for (uint32_t desc = 0; desc < 4096 && (uint64_t)desc * 20 + 20 <= size;
         desc++) {
        uint32_t rva = dir + desc * 20;
        uint32_t orig, ts, fwd, name_rva, first;
        if (!rd32_rva(pf, rva, &orig) || !rd32_rva(pf, rva + 4, &ts) ||
            !rd32_rva(pf, rva + 8, &fwd) ||
            !rd32_rva(pf, rva + 12, &name_rva) ||
            !rd32_rva(pf, rva + 16, &first))
            return pe_fail("import directory truncated at RVA 0x%X", rva);
        if (!orig && !ts && !fwd && !name_rva && !first) return 0;
        if (!name_rva || !first)
            return pe_fail("import descriptor missing DLL name or IAT");

        char dll[24] = {0};
        if (!rdcstr_rva(pf, name_rva, dll, sizeof dll))
            return pe_fail("import DLL name unreadable");

        /* Names come from OriginalFirstThunk when present (the FirstThunk
         * array IS the IAT we are about to overwrite). */
        uint32_t table = orig ? orig : first;
        int terminated = 0;
        for (uint32_t idx = 0; idx < 65536; idx++) {
            uint64_t source = (uint64_t)table + 4 * idx;
            uint64_t slot = (uint64_t)first + 4 * idx;
            if (source > UINT32_MAX || slot > UINT32_MAX ||
                !in_image(pf, (uint32_t)slot, 4))
                return pe_fail("import IAT or thunk array outside image (%s)", dll);
            uint32_t val;
            if (!rd32_rva(pf, (uint32_t)source, &val))
                return pe_fail("import thunk array truncated (%s)", dll);
            if (val == 0) { terminated = 1; break; }

            d2r_pe_thunk t;
            memset(&t, 0, sizeof t);
            memcpy(t.dll, dll, sizeof t.dll);
            t.iat_slot = base + (uint32_t)slot;
            if (val & 0x80000000u) {
                t.ordinal    = (uint16_t)(val & 0xFFFFu);
                t.by_ordinal = 1;
            } else {
                uint32_t hint;
                if (!rd16_rva(pf, val, &hint) ||
                    !rdcstr_rva(pf, val + 2, t.name, sizeof t.name))
                    return pe_fail("import name unreadable (%s)", dll);
            }
            if (tv->n >= (D2R_PE_THUNK_END - g_thunk_next) / D2R_PE_THUNK_STRIDE)
                return pe_fail("synthetic thunk region exhausted");
            if (!thunk_push(tv, &t)) return pe_fail("out of memory");
        }
        if (!terminated) return pe_fail("unterminated import thunk array (%s)", dll);
    }
    return pe_fail("unterminated import directory");
}

static int parse_exports(const pefile *pf, uint32_t base, d2r_pe_image *img) {
    uint32_t dir = pf->dir_rva[PE_DIR_EXPORT];
    if (!dir) return 0;
    uint32_t off;
    if (pf->dir_size[PE_DIR_EXPORT] < 40 ||
        !rva_span_to_off(pf, dir, 40, &off))
        return pe_fail("export directory unreadable");

    /* Export directory (40 bytes): flags, timestamp, maj, min, name rva,
     * ordinal base, n_funcs, n_names, funcs rva, names rva, ords rva. */
    uint32_t name_rva, ord_base, n_funcs, n_names, funcs_rva, names_rva,
        ords_rva;
    if (!rd32(pf, off + 12, &name_rva) || !rd32(pf, off + 16, &ord_base) ||
        !rd32(pf, off + 20, &n_funcs) || !rd32(pf, off + 24, &n_names) ||
        !rd32(pf, off + 28, &funcs_rva) || !rd32(pf, off + 32, &names_rva) ||
        !rd32(pf, off + 36, &ords_rva))
        return pe_fail("export directory truncated");
    if (n_funcs > (1u << 20) || n_names > n_funcs)
        return pe_fail("unreasonable export counts (%u/%u)", n_names,
                       n_funcs);
    if (n_funcs && (uint64_t)ord_base + n_funcs - 1 > UINT32_MAX)
        return pe_fail("export ordinals wrap past 32 bits");

    uint32_t foff = 0, noff = 0, ooff = 0;
    if ((n_funcs && !rva_span_to_off(pf, funcs_rva, 4 * n_funcs, &foff)) ||
        (n_names && !rva_span_to_off(pf, names_rva, 4 * n_names, &noff)) ||
        (n_names && !rva_span_to_off(pf, ords_rva, 2 * n_names, &ooff)))
        return pe_fail("export tables unreadable");

    img->exports = calloc(n_funcs ? n_funcs : 1, sizeof *img->exports);
    if (!img->exports) return pe_fail("out of memory");
    img->nexports = n_funcs;

    for (uint32_t j = 0; j < n_names; j++) {
        uint32_t nrva, oidx;
        if (!rd32(pf, noff + 4 * j, &nrva) || !rd16(pf, ooff + 2 * j, &oidx))
            return pe_fail("export name table truncated");
        if (oidx >= n_funcs)
            return pe_fail("export name ordinal %u out of range", oidx);
        if (!rdcstr_rva(pf, nrva, img->exports[oidx].name,
                        sizeof img->exports[0].name))
            return pe_fail("export name unreadable");
    }
    for (uint32_t i = 0; i < n_funcs; i++) {
        d2r_pe_export *e = &img->exports[i];
        uint32_t frva;
        if (!rd32(pf, foff + 4 * i, &frva))
            return pe_fail("export function table truncated");
        if (frva && !in_image(pf, frva, 1))
            return pe_fail("export function RVA outside image");
        e->ordinal = ord_base + i;
        e->rva     = frva;
        e->va      = frva ? base + frva : 0;
        if (frva >= dir && (uint64_t)frva < (uint64_t)dir + pf->dir_size[PE_DIR_EXPORT])
            if (!rdcstr_rva(pf, frva, e->forwarder, sizeof e->forwarder))
                return pe_fail("export forwarder string unreadable");
    }
    return 0;
}

static int parse_tls(const pefile *pf, uint32_t delta, d2r_pe_image *img) {
    uint32_t dir = pf->dir_rva[PE_DIR_TLS];
    if (!dir) return 0;
    uint32_t off;
    if (pf->dir_size[PE_DIR_TLS] < 24 || !rva_span_to_off(pf, dir, 24, &off))
        return pe_fail("TLS directory unreadable");
    /* PE32 TLS directory (24 bytes): raw start/end VA, index VA, callbacks
     * VA, zero-fill size, characteristics. Fields are absolute VAs; report
     * them post-relocation, as the loader would see them. */
    uint32_t f[6];
    for (int k = 0; k < 6; k++)
        if (!rd32(pf, off + 4 * (uint32_t)k, &f[k]))
            return pe_fail("TLS directory truncated");
    if ((f[0] == 0) != (f[1] == 0) || (f[0] &&
        (f[0] < pf->image_base || f[1] < f[0] ||
         (uint64_t)f[1] - pf->image_base > pf->size_of_image)))
        return pe_fail("TLS template outside image");
    for (uint32_t i = 2; i < 4; i++)
        if (f[i] && (f[i] < pf->image_base ||
                     !in_image(pf, f[i] - pf->image_base, 4)))
            return pe_fail("TLS pointer outside image");
    img->have_tls            = 1;
    img->tls.raw_start_va    = f[0] ? f[0] + delta : 0;
    img->tls.raw_end_va      = f[1] ? f[1] + delta : 0;
    img->tls.index_va        = f[2] ? f[2] + delta : 0;
    img->tls.callbacks_va    = f[3] ? f[3] + delta : 0;
    img->tls.zero_fill_size  = f[4];
    img->tls.characteristics = f[5];
    return 0;
}

/* ------------------------------------------------------------------ */
/* Arena mutation phases                                               */
/* ------------------------------------------------------------------ */

static int apply_relocs(d2r_memory *mem, const pefile *pf, uint32_t base,
                        uint32_t delta) {
    uint32_t dir = pf->dir_rva[PE_DIR_BASERELOC];
    if (!delta) return 0; /* nothing to fix up at the preferred base */
    if (!dir) return pe_fail("rebased image has no base relocations");

    uint64_t end = (uint64_t)dir + pf->dir_size[PE_DIR_BASERELOC];
    uint32_t rva = dir;
    while ((uint64_t)rva < end) {
        uint32_t page, bsize;
        if (!rd32_rva(pf, rva, &page) || !rd32_rva(pf, rva + 4, &bsize))
            return pe_fail("relocation block unreadable at RVA 0x%X", rva);
        if (end - rva < 8 || bsize < 8 || (bsize & 1u) ||
            (uint64_t)rva + bsize > end)
            return pe_fail("bad relocation block size at RVA 0x%X", rva);

        uint32_t n_ent = (bsize - 8) / 2;
        for (uint32_t k = 0; k < n_ent; k++) {
            uint32_t w;
            if (!rd16_rva(pf, rva + 8 + 2 * k, &w))
                return pe_fail("relocation entry unreadable");
            uint32_t type   = w >> 12;
            if (type == 0) continue;
            uint64_t wide_target = (uint64_t)page + (w & 0xFFFu);
            if (wide_target > UINT32_MAX)
                return pe_fail("relocation target wraps past 32 bits");
            uint32_t target = (uint32_t)wide_target;
            uint32_t la     = base + target;
            switch (type) {
            case 0: /* IMAGE_REL_BASED_ABSOLUTE: padding */
                continue;
            case 1: { /* HIGH: add high 16 bits of delta */
                if (!in_image(pf, target, 2))
                    return pe_fail("relocation target outside image");
                d2r_store16(mem, la,
                            (uint16_t)(d2r_load16(mem, la, 0) +
                                       (delta >> 16)), 0);
                break;
            }
            case 2: { /* LOW: add low 16 bits of delta */
                if (!in_image(pf, target, 2))
                    return pe_fail("relocation target outside image");
                d2r_store16(mem, la,
                            (uint16_t)(d2r_load16(mem, la, 0) + delta), 0);
                break;
            }
            case 3: { /* HIGHLOW */
                if (!in_image(pf, target, 4))
                    return pe_fail("relocation target outside image");
                d2r_store32(mem, la, d2r_load32(mem, la, 0) + delta, 0);
                break;
            }
            default:
                return pe_fail("unsupported relocation type %u at RVA 0x%X",
                               type, target);
            }
        }
        rva += bsize;
    }
    return 0;
}

/* Finalize unique synthetic addresses and marker records after image
 * protection succeeds. The still-writable IAT was patched beforehand. */
static int commit_thunks(d2r_pe_image *img, thunk_vec *tv) {
    if (tv->n == 0) return 0;
    if ((uint64_t)g_thunk_next + (uint64_t)tv->n * D2R_PE_THUNK_STRIDE >
        D2R_PE_THUNK_END)
        return pe_fail("synthetic thunk region exhausted (%u imports)",
                       tv->n);

    uint32_t first = g_thunk_next;
    uint32_t span  = tv->n * D2R_PE_THUNK_STRIDE;
    /* Thunk pages stay committed read/write: later images share pages, and
     * the marker words are runtime bookkeeping, not guest data. */
    if (d2r_mem_map(img->mem, first, span, D2R_PROT_READ | D2R_PROT_WRITE))
        return pe_fail("cannot commit thunk region at 0x%08X", first);

    for (uint32_t i = 0; i < tv->n; i++) {
        uint32_t t = first + i * D2R_PE_THUNK_STRIDE;
        tv->v[i].thunk_addr = t;
        /* marker record, readable in dumps: "THNK", index, IAT slot */
        d2r_store32(img->mem, t + 0, 0x4B4E4854u /* "THNK" */, 0);
        d2r_store32(img->mem, t + 4, i, 0);
        d2r_store32(img->mem, t + 8, tv->v[i].iat_slot, 0);
        d2r_store32(img->mem, t + 12, 0, 0);
    }

    img->thunks    = tv->v; /* ownership moves to the image */
    img->nthunks   = tv->n;
    tv->v          = NULL;
    tv->n = tv->cap = 0;
    g_thunk_next    = first + span;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Load                                                                */
/* ------------------------------------------------------------------ */

int d2r_pe_load(d2r_memory *mem, const void *file_bytes, uint32_t len,
                uint32_t base, d2r_pe_image **out) {
    if (out) *out = NULL;
    if (!mem || !file_bytes || !out || len == 0)
        return pe_fail("bad arguments to d2r_pe_load");
    if (!d2r_mem_is_arena(mem))
        return pe_fail("loader requires an mmap-backed arena "
                       "(d2r_mem_reserve)");

    pefile pf;
    if (parse_headers(&pf, file_bytes, len)) return -1;

    if (base == 0) base = pf.image_base;
    if (base & (pf.sec_align - 1))
        return pe_fail("base 0x%08X not aligned to SectionAlignment 0x%X",
                       base, pf.sec_align);
    if (base < 0x00010000u)
        return pe_fail("base 0x%08X below 64 KiB", base);
    if ((uint64_t)base + pf.size_of_image > D2R_PE_THUNK_BASE)
        return pe_fail("image [0x%08X..0x%08llX) collides with the thunk "
                       "region", base, (unsigned long long)base + pf.size_of_image);
    if (!d2r_mem_is_free(mem, base, pf.size_of_image))
        return pe_fail("image range [0x%08X..0x%08X) is not free",
                       base, base + pf.size_of_image);

    uint32_t delta = base - pf.image_base;

    d2r_pe_image *img = calloc(1, sizeof *img);
    if (!img) return pe_fail("out of memory");
    img->owner.release = image_release;
    d2r_mem_attach_owner(mem, &img->owner);
    img->mem            = mem;
    img->base           = base;
    img->size_of_image  = pf.size_of_image;
    img->size_of_headers = pf.size_of_headers;
    img->entry_va       = pf.entry_rva ? base + pf.entry_rva : 0;
    img->reloc_delta    = delta;
    img->nsections      = pf.nsections;

    thunk_vec tv = {0};
    uint8_t *host = NULL;
    int ok = 0;
    int mapped = 0;

    img->sections = calloc(pf.nsections ? pf.nsections : 1,
                           sizeof *img->sections);
    if (!img->sections) { pe_fail("out of memory"); goto fail; }
    for (uint32_t i = 0; i < pf.nsections; i++) {
        d2r_pe_section *ds = &img->sections[i];
        const pesec *s = &pf.secs[i];
        memcpy(ds->name, s->name, sizeof ds->name);
        ds->rva     = s->vaddr;
        ds->vsize   = s->vsize;
        ds->rawsize = s->rawsize;
        ds->chars   = s->chars;
        ds->prot    = prot_from_chars(s->chars);
    }

    /* Phase 1: commit everything read/write, like the loader's mapping step */
    if (d2r_mem_map(mem, base, pf.size_of_image,
                    D2R_PROT_READ | D2R_PROT_WRITE)) {
        pe_fail("cannot commit image range at 0x%08X", base);
        goto fail;
    }
    mapped = 1;
    host = d2r_mem_host_ptr(mem, base, pf.size_of_image);
    if (!host) { pe_fail("image range lost its host mapping"); goto fail; }

    memcpy(host, pf.d, pf.size_of_headers);
    for (uint32_t i = 0; i < pf.nsections; i++) {
        const pesec *s = &pf.secs[i];
        uint32_t copy = s->rawsize; /* full validated initialized extent */
        if (copy) memcpy(host + s->vaddr, pf.d + s->rawptr, copy);
        if (s->vsize > copy) /* zero the virtual tail (bss etc.) */
            memset(host + s->vaddr + copy, 0, s->vsize - copy);
    }

    /* Phase 2: parse directories from the file bytes, then apply fixups in
     * Windows-loader order: relocations, then import resolution. */
    if (parse_imports(&pf, base, &tv)) goto fail;
    if (parse_exports(&pf, base, img)) goto fail;
    if (parse_tls(&pf, delta, img)) goto fail;
    if (apply_relocs(mem, &pf, base, delta)) goto fail;

    /* TLS callback count: bounded walk of the (now relocated) array */
    if (img->have_tls && img->tls.callbacks_va) {
        uint32_t va = img->tls.callbacks_va;
        for (;;) {
            if (va < base || !in_image(&pf, va - base, 4)) {
                pe_fail("TLS callback array outside image");
                goto fail;
            }
            uint32_t v = d2r_load32(mem, va, 0);
            if (v == 0) break;
            if (img->tls.callback_count == 64) {
                pe_fail("TLS callback array exceeds 64 callbacks");
                goto fail;
            }
            img->tls.callback_count++;
            va += 4;
        }
    }
    /* Patch while the image is writable. The single-threaded allocator
     * cursor stays unchanged until all final image protections succeed. */
    for (uint32_t i = 0; i < tv.n; i++)
        d2r_store32(mem, tv.v[i].iat_slot,
                    g_thunk_next + i * D2R_PE_THUNK_STRIDE, 0);

    /* Phase 4: final protections — whole image read-only, then each section
     * to its characteristic-derived protection. */
    if (d2r_mem_protect(mem, base, pf.size_of_image, D2R_PROT_READ)) {
        pe_fail("cannot protect image headers");
        goto fail;
    }
    for (uint32_t i = 0; i < pf.nsections; i++) {
        const pesec *s = &pf.secs[i];
        if (d2r_mem_protect(mem, base + s->vaddr, section_span(s),
                            img->sections[i].prot)) {
            pe_fail("cannot protect section %.8s", s->name);
            goto fail;
        }
    }

    /* Nothing can fail after thunk ownership/global allocation is committed.
     * A mapping failure rolls back in address_space without exposing markers. */
    if (commit_thunks(img, &tv)) goto fail;

    ok = 1;
fail:
    if (!ok) {
        free(tv.v);
        /* Failed cleanup remains arena-owned, including a failed initial
         * mapping whose rollback poisoned the arena. Never expose it as a
         * successfully loaded image. Arena destruction reclaims its records. */
        if (d2r_mem_failed(mem) ||
            (mapped && d2r_mem_unmap(mem, base, pf.size_of_image))) {
            pe_fail("load failed; cleanup retained until arena destruction");
            return -1;
        }
        d2r_mem_detach_owner(mem, &img->owner);
        image_release(&img->owner);
        return -1;
    }
    *out = img;
    return 0;
}

int d2r_pe_load_datafile(d2r_memory *mem, const void *bytes, uint32_t len,
                         uint32_t base, d2r_pe_image **out) {
    if (out) *out = NULL;
    if (!out || !mem || !bytes || !len || !d2r_mem_is_arena(mem) ||
        base < 0x10000u || (base & 0xffffu) ||
        (uint64_t)base + len > D2R_PE_THUNK_BASE)
        return pe_fail("bad datafile arguments");
    pefile pf;
    if (parse_headers(&pf, bytes, len)) return -1;
    if (!d2r_mem_is_free(mem, base, len))
        return pe_fail("datafile range is not free");
    d2r_pe_image *img = calloc(1, sizeof *img);
    if (!img) return pe_fail("out of memory");
    img->owner.release = image_release;
    img->mem = mem;
    img->base = base;
    img->size_of_image = len;
    d2r_mem_attach_owner(mem, &img->owner);
    int mapped = d2r_mem_map(mem, base, len, D2R_PROT_READ | D2R_PROT_WRITE) == 0;
    if (mapped) {
        void *dst = d2r_mem_host_ptr(mem, base, len);
        if (dst) {
            memcpy(dst, bytes, len);
            if (!d2r_mem_protect(mem, base, len, D2R_PROT_READ)) {
                *out = img;
                return 0;
            }
        }
    }
    if (d2r_mem_failed(mem) || (mapped && d2r_mem_unmap(mem, base, len)))
        return pe_fail("datafile cleanup retained until arena destruction");
    d2r_mem_detach_owner(mem, &img->owner);
    image_release(&img->owner);
    return pe_fail("cannot map/protect datafile");
}

int d2r_pe_destroy(d2r_pe_image *img) {
    if (!img) return 0;
    int rc = d2r_mem_unmap(img->mem, img->base, img->size_of_image);
    if (rc) {
        pe_fail("cannot unmap image; cleanup ownership retained");
        return rc;
    }
    d2r_mem_detach_owner(img->mem, &img->owner);
    image_release(&img->owner);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Accessors                                                           */
/* ------------------------------------------------------------------ */

uint32_t d2r_pe_base(const d2r_pe_image *img) { return img->base; }
uint32_t d2r_pe_size_of_image(const d2r_pe_image *img) {
    return img->size_of_image;
}
uint32_t d2r_pe_entry(const d2r_pe_image *img) { return img->entry_va; }

uint32_t d2r_pe_section_count(const d2r_pe_image *img) {
    return img->nsections;
}
const d2r_pe_section *d2r_pe_section_at(const d2r_pe_image *img, uint32_t i) {
    return i < img->nsections ? &img->sections[i] : NULL;
}

uint32_t d2r_pe_thunk_count(const d2r_pe_image *img) { return img->nthunks; }
const d2r_pe_thunk *d2r_pe_thunk_at(const d2r_pe_image *img, uint32_t i) {
    return i < img->nthunks ? &img->thunks[i] : NULL;
}
const d2r_pe_thunk *d2r_pe_thunk_lookup(const d2r_pe_image *img,
                                        uint32_t addr) {
    for (uint32_t i = 0; i < img->nthunks; i++)
        if (img->thunks[i].thunk_addr == addr) return &img->thunks[i];
    return NULL;
}

uint32_t d2r_pe_export_count(const d2r_pe_image *img) {
    return img->nexports;
}
const d2r_pe_export *d2r_pe_export_at(const d2r_pe_image *img, uint32_t i) {
    return i < img->nexports ? &img->exports[i] : NULL;
}
const d2r_pe_export *d2r_pe_export_by_name(const d2r_pe_image *img,
                                           const char *name) {
    if (!name) return NULL;
    for (uint32_t i = 0; i < img->nexports; i++)
        if (strcmp(img->exports[i].name, name) == 0)
            return &img->exports[i];
    return NULL;
}
const d2r_pe_export *d2r_pe_export_by_ordinal(const d2r_pe_image *img,
                                              uint32_t ordinal) {
    for (uint32_t i = 0; i < img->nexports; i++)
        if (img->exports[i].ordinal == ordinal) return &img->exports[i];
    return NULL;
}

int d2r_pe_tls_info(const d2r_pe_image *img, d2r_pe_tls *out) {
    if (!img || !img->have_tls) return 0;
    if (out) *out = img->tls;
    return 1;
}
