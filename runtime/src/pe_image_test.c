/* d2r/pe_image_test.c — self-test for the PE32 loader.
 *
 * Covers:
 *   1. build/fib.exe (generated with tools/recomp/make_fib_pe.py when
 *      missing, like the pipeline does): headers, section bytes, entry.
 *   2. a synthetic PE built in-test with imports, exports, TLS and base
 *      relocations: IAT thunk patching + lookup, relocation arithmetic,
 *      export lookups, TLS info, per-section protections (write-to-.text
 *      must trap, write-to-.data must not).
 *   3. priv/game/1.14b/PC/Game.exe when present (skipped gracefully on CI):
 *      section map, per-DLL import counts, IAT slots resolving back to
 *      e.g. KERNEL32!GetTickCount, .text byte identity, bss tail zero.
 */
#include "d2r/pe_image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

/* Traps must never fire during positive tests; the hook counts and the
 * tests assert exact counts. */
static int traps;

static void test_trap(const d2r_trap_info *info, void *user) {
    (void)info;
    (void)user;
    traps++;
}

/* ------------------------------------------------------------------ */
/* Synthetic PE with imports, exports, TLS, and base relocations        */
/* ------------------------------------------------------------------ */

#define SYN_BASE    0x00400000u
#define SYN_TEXT    0x1000u
#define SYN_RDATA   0x2000u
#define SYN_DATA    0x3000u
#define SYN_RELOC   0x4000u
#define SYN_IMAGE   0x5000u
#define SYN_HEADERS 0x400u

static uint8_t synth_file[0xC00];
static uint32_t synth_len;

static void put16(uint8_t *b, uint32_t off, uint32_t v) {
    b[off]     = v & 0xFF;
    b[off + 1] = (v >> 8) & 0xFF;
}
static void put32(uint8_t *b, uint32_t off, uint32_t v) {
    put16(b, off, v);
    put16(b, off + 2, v >> 16);
}

static uint32_t build_synthetic_pe(uint8_t *b) {
    memset(b, 0, sizeof synth_file);
    const uint32_t B = SYN_BASE; /* absolute pointers use the preferred base */

    /* --- headers ------------------------------------------------------ */
    b[0] = 'M'; b[1] = 'Z';
    put32(b, 0x3C, 0x40);
    b[0x40] = 'P'; b[0x41] = 'E'; b[0x42] = 0; b[0x43] = 0;
    uint32_t coff = 0x44;
    put16(b, coff + 0,  0x014C);   /* machine i386           */
    put16(b, coff + 2,  4);        /* 4 sections             */
    put32(b, coff + 4,  0);        /* timestamp              */
    put32(b, coff + 8,  0);        /* symbol table           */
    put32(b, coff + 12, 0);
    put16(b, coff + 16, 224);      /* size of optional       */
    put16(b, coff + 18, 0x0102);   /* EXECUTABLE_IMAGE|32BIT */

    uint32_t opt = coff + 20;
    put16(b, opt, 0x010B);         /* PE32 magic             */
    put16(b, opt + 2, 1);          /* linker                 */
    put32(b, opt + 4, 0x200);      /* SizeOfCode             */
    put32(b, opt + 16, SYN_TEXT);  /* EntryPoint RVA         */
    put32(b, opt + 20, SYN_TEXT);  /* BaseOfCode             */
    put32(b, opt + 24, SYN_DATA);  /* BaseOfData             */
    put32(b, opt + 28, B);         /* ImageBase              */
    put32(b, opt + 32, 0x1000);    /* SectionAlignment       */
    put32(b, opt + 36, 0x200);     /* FileAlignment          */
    put16(b, opt + 40, 4);         /* OS versions            */
    put16(b, opt + 48, 4);         /* subsystem versions     */
    put32(b, opt + 56, SYN_IMAGE); /* SizeOfImage            */
    put32(b, opt + 60, SYN_HEADERS);
    put16(b, opt + 68, 3);         /* subsystem console      */
    put16(b, opt + 70, 0);         /* dll characteristics    */
    put32(b, opt + 72, 0x100000);  /* stack reserve          */
    put32(b, opt + 76, 0x1000);    /* stack commit           */
    put32(b, opt + 80, 0x100000);  /* heap reserve           */
    put32(b, opt + 84, 0x1000);    /* heap commit            */
    put32(b, opt + 92, 16);        /* NumberOfRvaAndSizes    */

    put32(b, opt + 96 + 8 * 0,  SYN_RDATA + 0x90);   /* export dir   */
    put32(b, opt + 96 + 8 * 0 + 4, 0x80);
    put32(b, opt + 96 + 8 * 1,  SYN_RDATA + 0x00);   /* import dir   */
    put32(b, opt + 96 + 8 * 1 + 4, 0x40);
    put32(b, opt + 96 + 8 * 5,  SYN_RELOC);          /* basereloc    */
    put32(b, opt + 96 + 8 * 5 + 4, 0x20);
    put32(b, opt + 96 + 8 * 9,  SYN_DATA + 0x40);    /* tls          */
    put32(b, opt + 96 + 8 * 9 + 4, 24);

    static const struct {
        const char *name;
        uint32_t vsize, vaddr, rawsize, rawptr, chars;
    } secs[4] = {
        {".text",  0x1000, SYN_TEXT,  0x200, 0x400, 0x60000020u}, /* code RX */
        {".rdata", 0x1000, SYN_RDATA, 0x200, 0x600, 0x40000040u}, /* rdata R */
        {".data",  0x1000, SYN_DATA,  0x200, 0x800, 0xC0000040u}, /* data RW */
        {".reloc", 0x1000, SYN_RELOC, 0x200, 0xA00, 0x42000040u}, /* reloc   */
    };
    uint32_t sect = opt + 224;
    for (int i = 0; i < 4; i++) {
        uint32_t o = sect + 40 * (uint32_t)i;
        memcpy(b + o, secs[i].name, strlen(secs[i].name));
        put32(b, o + 8,  secs[i].vsize);
        put32(b, o + 12, secs[i].vaddr);
        put32(b, o + 16, secs[i].rawsize);
        put32(b, o + 20, secs[i].rawptr);
        put32(b, o + 36, secs[i].chars);
    }

    /* --- .text: "function" at +0, callback target at +0x10 ------------ */
    b[0x400 + 0] = 0xB8;               /* mov eax, 1  */
    put32(b, 0x400 + 1, 1);
    b[0x400 + 5] = 0xC3;               /* ret         */
    b[0x400 + 0x10] = 0xC3;            /* tls cb: ret */

    /* --- .rdata: imports, exports ------------------------------------- */
    uint32_t r = 0x600;                /* file offset of .rdata raw */
#define RR(off) (r + (off))
    /* import descriptors: KERNEL32.dll!GetTickCount + WS2_32.dll!ord 5 */
    put32(b, RR(0x00), SYN_RDATA + 0x40); /* desc0 OriginalFirstThunk */
    put32(b, RR(0x0C), SYN_RDATA + 0x60); /* desc0 Name               */
    put32(b, RR(0x10), SYN_RDATA + 0x48); /* desc0 FirstThunk (IAT)   */
    put32(b, RR(0x14), SYN_RDATA + 0x50); /* desc1 OriginalFirstThunk */
    put32(b, RR(0x20), SYN_RDATA + 0x70); /* desc1 Name               */
    put32(b, RR(0x24), SYN_RDATA + 0x58); /* desc1 FirstThunk (IAT)   */
    /* desc2 = all-zero terminator */
    put32(b, RR(0x40), SYN_RDATA + 0xC0); /* OT0: hint/name of GetTickCount */
    put32(b, RR(0x48), SYN_RDATA + 0xC0); /* FT0 = IAT slot 0 content  */
    put32(b, RR(0x4C), 0);
    put32(b, RR(0x50), 0x80000005u);      /* OT1: ordinal 5            */
    put32(b, RR(0x54), 0);
    put32(b, RR(0x58), 0x80000005u);      /* FT1 = IAT slot 1 content  */
    put32(b, RR(0x5C), 0);
    memcpy(b + RR(0x60), "KERNEL32.dll", 13);
    memcpy(b + RR(0x70), "WS2_32.dll", 11);
    /* export directory at 0x90 */
    put32(b, RR(0x9C), SYN_RDATA + 0xD0); /* Name = "synth.dll"        */
    put32(b, RR(0xA0), 1);                /* OrdinalBase               */
    put32(b, RR(0xA4), 1);                /* NumberOfFunctions         */
    put32(b, RR(0xA8), 1);                /* NumberOfNames             */
    put32(b, RR(0xAC), SYN_RDATA + 0xE0); /* AddressOfFunctions        */
    put32(b, RR(0xB0), SYN_RDATA + 0xE8); /* AddressOfNames            */
    put32(b, RR(0xB4), SYN_RDATA + 0xF0); /* AddressOfNameOrdinals     */
    put16(b, RR(0xC0), 0);                /* hint                      */
    memcpy(b + RR(0xC2), "GetTickCount", 13);
    memcpy(b + RR(0xD0), "synth.dll", 10);
    put32(b, RR(0xE0), SYN_TEXT);         /* functions[0]              */
    put32(b, RR(0xE8), SYN_RDATA + 0xF8); /* names[0]                  */
    put16(b, RR(0xF0), 0);                /* name ordinals[0]          */
    memcpy(b + RR(0xF8), "SynthFunc", 10);
#undef RR

    /* --- .data: absolute pointers, TLS directory ----------------------- */
    uint32_t d = 0x800;
#define DD(off) (d + (off))
    put32(b, DD(0x00), B + SYN_DATA + 0x100); /* abs_ptr -> data_flag   */
    put32(b, DD(0x20), B + SYN_TEXT + 0x10);  /* callbacks[0]           */
    put32(b, DD(0x24), 0);                    /* callbacks terminator   */
    put32(b, DD(0x40), B + SYN_DATA + 0x00);  /* TLS raw start          */
    put32(b, DD(0x44), B + SYN_DATA + 0x10);  /* TLS raw end            */
    put32(b, DD(0x48), B + SYN_DATA + 0x14);  /* TLS index dword        */
    put32(b, DD(0x4C), B + SYN_DATA + 0x20);  /* TLS callbacks array    */
    put32(b, DD(0x100), 0x12345678u);         /* data_flag              */
#undef DD

    /* --- .reloc: HIGHLOW fixups for the pointers above ----------------- */
    uint32_t v = 0xA00;
#define VR(off) (v + (off))
    put32(b, VR(0x00), SYN_DATA);          /* block page RVA            */
    put32(b, VR(0x04), 8 + 2 * 6);         /* block size                */
    put16(b, VR(0x08), 0x3000u | 0x000);   /* HIGHLOW abs_ptr           */
    put16(b, VR(0x0A), 0x3000u | 0x020);   /* HIGHLOW callbacks[0]      */
    put16(b, VR(0x0C), 0x3000u | 0x040);   /* HIGHLOW TLS raw start     */
    put16(b, VR(0x0E), 0x3000u | 0x044);   /* HIGHLOW TLS raw end       */
    put16(b, VR(0x10), 0x3000u | 0x048);   /* HIGHLOW TLS index         */
    put16(b, VR(0x12), 0x3000u | 0x04C);   /* HIGHLOW TLS callbacks     */
    put32(b, VR(0x14), SYN_RDATA);         /* block 2: pure padding     */
    put32(b, VR(0x18), 8 + 2 * 1 + 2);     /* size (4-aligned)          */
    put16(b, VR(0x1C), 0x0000);            /* ABSOLUTE: must be skipped */
#undef VR

    return 0x400 + 4 * 0x200; /* headers + four raw sections */
}

/* ------------------------------------------------------------------ */
/* Shared image checks (any base)                                      */
/* ------------------------------------------------------------------ */

static void check_image_layout(d2r_memory *mem, d2r_pe_image *img,
                               const uint8_t *file) {
    uint32_t base = d2r_pe_base(img);

    CHECK(d2r_load16(mem, base, 0) == 0x5A4D); /* MZ at the header page  */
    CHECK(d2r_pe_entry(img) == base + SYN_TEXT);
    CHECK(d2r_pe_size_of_image(img) == SYN_IMAGE);
    CHECK(d2r_pe_section_count(img) == 4);

    static const char *names[4] = {".text", ".rdata", ".data", ".reloc"};
    static const int prots[4] = {
        D2R_PROT_READ | D2R_PROT_EXEC,
        D2R_PROT_READ,
        D2R_PROT_READ | D2R_PROT_WRITE,
        D2R_PROT_READ,
    };
    for (uint32_t i = 0; i < 4; i++) {
        const d2r_pe_section *s = d2r_pe_section_at(img, i);
        CHECK(s && strcmp(s->name, names[i]) == 0);
        CHECK(s && s->prot == prots[i]);
    }

    /* .text raw bytes copied verbatim; rest of the virtual page zero */
    uint8_t *hp = d2r_mem_host_ptr(mem, base + SYN_TEXT, 0x200);
    CHECK(hp && memcmp(hp, file + 0x400, 0x200) == 0);
    hp = d2r_mem_host_ptr(mem, base + SYN_TEXT + 0x200, 0x20);
    CHECK(hp);
    int tail_zero = 1;
    for (uint32_t i = 0; i < 0x20; i++)
        if (hp[i] != 0) tail_zero = 0;
    CHECK(tail_zero);

    /* first instruction word and the callback slot */
    CHECK(d2r_load32(mem, base + SYN_TEXT, 0) == 0x000001B8u); /* B8 01 00 00 */

    /* absolute pointer in .data lands on data_flag at this base */
    CHECK(d2r_load32(mem, base + SYN_DATA + 0x00, 0) ==
          base + SYN_DATA + 0x100);
    CHECK(d2r_load32(mem, base + SYN_DATA + 0x100, 0) == 0x12345678u);

    /* imports: both IAT slots point at unique synthetic thunks */
    CHECK(d2r_pe_thunk_count(img) == 2);
    uint32_t iat0 = d2r_load32(mem, base + SYN_RDATA + 0x48, 0);
    uint32_t iat1 = d2r_load32(mem, base + SYN_RDATA + 0x58, 0);
    CHECK(iat0 >= D2R_PE_THUNK_BASE && iat1 == iat0 + D2R_PE_THUNK_STRIDE);
    const d2r_pe_thunk *t = d2r_pe_thunk_lookup(img, iat0);
    CHECK(t && strcmp(t->dll, "KERNEL32.dll") == 0 &&
          strcmp(t->name, "GetTickCount") == 0 && !t->by_ordinal &&
          t->iat_slot == base + SYN_RDATA + 0x48);
    t = d2r_pe_thunk_lookup(img, iat1);
    CHECK(t && strcmp(t->dll, "WS2_32.dll") == 0 && t->by_ordinal &&
          t->ordinal == 5 && t->name[0] == '\0');
    CHECK(d2r_pe_thunk_lookup(img, base + SYN_TEXT) == NULL); /* not a thunk */

    /* exports by name and ordinal */
    const d2r_pe_export *e = d2r_pe_export_by_name(img, "SynthFunc");
    CHECK(e && e->ordinal == 1 && e->rva == SYN_TEXT &&
          e->va == base + SYN_TEXT && e->forwarder[0] == '\0');
    CHECK(d2r_pe_export_by_ordinal(img, 1) == e);
    CHECK(d2r_pe_export_by_name(img, "NoSuchFunc") == NULL);
    CHECK(d2r_pe_export_by_ordinal(img, 2) == NULL);

    /* TLS directory recorded with rebased VAs and one callback */
    d2r_pe_tls tls;
    CHECK(d2r_pe_tls_info(img, &tls) == 1);
    CHECK(tls.raw_start_va == base + SYN_DATA + 0x00);
    CHECK(tls.raw_end_va == base + SYN_DATA + 0x10);
    CHECK(tls.index_va == base + SYN_DATA + 0x14);
    CHECK(tls.callbacks_va == base + SYN_DATA + 0x20);
    CHECK(tls.callback_count == 1);

    /* protections: .text and headers reject writes, .data accepts them */
    traps = 0;
    d2r_store32(mem, base + SYN_TEXT, 0xDEAD, 0);
    CHECK(traps == 1);
    d2r_store32(mem, base + 0x10, 0xDEAD, 0); /* header page            */
    CHECK(traps == 2);
    d2r_store32(mem, base + SYN_DATA + 0x104, 7, 0);
    CHECK(traps == 2);
    CHECK(d2r_load32(mem, base + SYN_DATA + 0x104, 0) == 7);
}

/* ------------------------------------------------------------------ */
/* Test drivers                                                        */
/* ------------------------------------------------------------------ */

static void test_synthetic(d2r_memory *mem, uint32_t base, const char *what) {
    d2r_pe_image *img = NULL;
    traps = 0;
    if (d2r_pe_load(mem, synth_file, synth_len, base, &img) != 0) {
        fprintf(stderr, "FAIL: synthetic load at %s: %s\n", what,
                d2r_pe_last_error());
        failures++;
        return;
    }
    CHECK(traps == 0);
    if (base != 0) CHECK(d2r_pe_base(img) == base);
    check_image_layout(mem, img, synth_file);
    d2r_pe_destroy(img);
}

static void test_negative(void) {
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    d2r_mem_set_trap(mem, test_trap, NULL);
    d2r_pe_image *img = NULL;

    /* flat fallback backend cannot host an image */
    d2r_memory *flat = d2r_mem_create_flat(0x100000u);
    CHECK(d2r_pe_load(flat, synth_file, synth_len, 0, &img) == -1);
    CHECK(img == NULL);
    d2r_mem_destroy(flat);

    /* malformed inputs */
    CHECK(d2r_pe_load(mem, "MZ", 2, 0, &img) == -1);
    CHECK(d2r_pe_load(mem, synth_file, 0x30, 0, &img) == -1); /* truncated */
    CHECK(d2r_pe_load(mem, synth_file, synth_len, 0x00400800u, &img) == -1);
    CHECK(img == NULL);

    /* rebasing onto an occupied range fails */
    CHECK(d2r_pe_load(mem, synth_file, synth_len, 0, &img) == 0);
    d2r_pe_image *img2 = NULL;
    CHECK(d2r_pe_load(mem, synth_file, synth_len, 0, &img2) == -1);
    CHECK(img2 == NULL);
    CHECK(strstr(d2r_pe_last_error(), "not free") != NULL);
    d2r_pe_destroy(img);

    d2r_mem_destroy(mem);
}

/* Independently authored malformed headers/tables; no game bytes involved. */
#define SYN_OPT 0x58u
#define SYN_SECT (SYN_OPT + 224u)
#define SYN_DIR(i) (SYN_OPT + 96u + 8u * (i))

static void reject_boundary(d2r_memory *mem, uint8_t *file, uint32_t len,
                             uint32_t base, const char *what) {
    d2r_pe_image *img = NULL;
    traps = 0;
    int rc = d2r_pe_load(mem, file, len, base, &img);
    if (rc != -1) {
        fprintf(stderr, "FAIL: accepted malformed PE (%s)\n", what);
        failures++;
    }
    CHECK(img == NULL);
    if (img) d2r_pe_destroy(img);
    CHECK(traps == 0); /* input rejection must not depend on guest traps */
    CHECK(d2r_mem_is_free(mem, SYN_BASE, SYN_IMAGE));
    CHECK(d2r_mem_is_free(mem, 0x00600000u, SYN_IMAGE));
    CHECK(d2r_load32(mem, SYN_BASE - 4, 0) == 0x11223344u);
    CHECK(d2r_load32(mem, SYN_BASE + SYN_IMAGE, 0) == 0x55667788u);
}

static void test_loader_boundaries(void) {
    uint8_t b[0x2000];
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return;
    d2r_mem_set_trap(mem, test_trap, NULL);
    CHECK(d2r_mem_map(mem, SYN_BASE - 0x1000, 0x1000,
                     D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(d2r_mem_map(mem, SYN_BASE + SYN_IMAGE, 0x1000,
                     D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store32(mem, SYN_BASE - 4, 0x11223344u, 0);
    d2r_store32(mem, SYN_BASE + SYN_IMAGE, 0x55667788u, 0);
    d2r_pe_reset_thunk_region(); /* no loaded images are alive */

#define BAD_BEGIN() do { memset(b, 0, sizeof b); memcpy(b, synth_file, synth_len); } while (0)
#define BAD_END(label) reject_boundary(mem, b, synth_len, 0, label)
    BAD_BEGIN(); put16(b, 0x44 + 16, 96);
    BAD_END("directories past optional header");
    BAD_BEGIN(); put32(b, SYN_OPT + 60, 0x200); put16(b, 0x44 + 2, 6);
    BAD_END("section table past headers");
    BAD_BEGIN(); put32(b, SYN_OPT + 56, SYN_IMAGE - 1);
    BAD_END("unaligned image size");
    BAD_BEGIN(); put32(b, SYN_SECT + 12, 0);
    BAD_END("section overlaps header page");
    BAD_BEGIN(); put32(b, SYN_SECT + 40 + 12, SYN_TEXT);
    BAD_END("section overlap");
    BAD_BEGIN(); put32(b, SYN_SECT + 12, SYN_TEXT + 0x800);
    BAD_END("section not aligned");
    BAD_BEGIN(); put32(b, SYN_SECT + 8, 0x1800);
    BAD_END("virtual extent overlaps next section");
    BAD_BEGIN(); put32(b, SYN_SECT + 3 * 40 + 8, 0);
    put32(b, SYN_SECT + 3 * 40 + 16, 0x1200);
    reject_boundary(mem, b, sizeof b, 0, "raw extent past image with zero vsize");

    BAD_BEGIN(); put32(b, SYN_DIR(1) + 4, 20);
    BAD_END("missing import descriptor terminator within directory");
    BAD_BEGIN(); put32(b, 0x610, SYN_IMAGE);
    BAD_END("IAT points into neighboring allocation");
    BAD_BEGIN(); put32(b, 0x610, 0xFFFFFFFCu);
    BAD_END("IAT address wraps at image base");
    BAD_BEGIN(); put32(b, 0x600, SYN_RDATA + 0x1FE);
    BAD_END("thunk dword straddles raw extent");
    BAD_BEGIN(); put32(b, 0x60C, SYN_RDATA + 0x1FF); b[0x7FF] = 'A';
    BAD_END("DLL name terminator outside raw extent");
    BAD_BEGIN(); put32(b, 0x6AC, SYN_RDATA + 0x1FF);
    BAD_END("export table straddles raw extent");
    BAD_BEGIN(); put32(b, 0x6E0, UINT32_MAX);
    BAD_END("export RVA wraps at image base");
    BAD_BEGIN(); put32(b, 0x84C, SYN_BASE + SYN_IMAGE - 4);
    put32(b, SYN_SECT + 3 * 40 + 16, 0x1000);
    put32(b, 0x19FC, SYN_BASE + SYN_TEXT);
    reject_boundary(mem, b, sizeof b, 0, "TLS callback array escapes image");

    BAD_BEGIN(); put32(b, SYN_DIR(5), 0); put32(b, SYN_DIR(5) + 4, 0);
    reject_boundary(mem, b, synth_len, 0x00600000u, "rebase without relocations");
    BAD_BEGIN(); put32(b, 0xA00, 0xFFFFFFFCu); put16(b, 0xA08, 0x3008);
    reject_boundary(mem, b, synth_len, 0x00600000u, "relocation target addition wraps");
    BAD_BEGIN(); put32(b, 0xA00, 0xFFFFF000u); put16(b, 0xA08, 0x3FFF);
    reject_boundary(mem, b, synth_len, 0x00600000u, "relocation width addition wraps");
    BAD_BEGIN(); put32(b, 0xA00, SYN_RELOC); put16(b, 0xA08, 0x3FFE);
    reject_boundary(mem, b, synth_len, 0x00600000u, "relocation width crosses image end");
    BAD_BEGIN(); put32(b, 0xA04, 9);
    reject_boundary(mem, b, synth_len, 0x00600000u, "odd relocation block size");
#undef BAD_END

    /* Rejection never consumes global thunk addresses, even after mapping. */
    d2r_pe_image *img = NULL;
    CHECK(d2r_pe_load(mem, synth_file, synth_len, 0, &img) == 0);
    if (img) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, 0);
        CHECK(t && t->thunk_addr == D2R_PE_THUNK_BASE);
        CHECK(d2r_pe_thunk_lookup(img, t->thunk_addr + 1) == NULL);
        CHECK(d2r_pe_thunk_lookup(img, t->thunk_addr + 16) == d2r_pe_thunk_at(img, 1));
        d2r_pe_destroy(img);
    }
    BAD_BEGIN(); put32(b, 0x610, SYN_IMAGE);
    reject_boundary(mem, b, synth_len, 0, "invalid load after live thunk allocation");
    CHECK(d2r_load32(mem, D2R_PE_THUNK_BASE, 0) == 0x4B4E4854u);
    CHECK(d2r_pe_load(mem, synth_file, synth_len, 0, &img) == 0);
    if (img) {
        CHECK(d2r_pe_thunk_at(img, 0)->thunk_addr == D2R_PE_THUNK_BASE + 32);
        CHECK(d2r_pe_thunk_lookup(img, D2R_PE_THUNK_BASE) == NULL);
        d2r_pe_destroy(img);
    }
    d2r_mem_destroy(mem);

    /* Positive edges: absent OFT uses IAT names; zero vsize retains raw data. */
    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return;
    d2r_mem_set_trap(mem, test_trap, NULL);
    BAD_BEGIN(); put32(b, 0x600, 0);
    put32(b, SYN_SECT + 8, 0);
    CHECK(d2r_pe_load(mem, b, synth_len, 0, &img) == 0);
    if (img) {
        CHECK(d2r_load8(mem, SYN_BASE + SYN_TEXT, 0) == 0xB8);
        CHECK(strcmp(d2r_pe_thunk_at(img, 0)->name, "GetTickCount") == 0);
        d2r_pe_destroy(img);
    }
    BAD_BEGIN(); put32(b, SYN_OPT + 56, 0x6000);
    put32(b, SYN_SECT + 3 * 40 + 8, 1);
    put32(b, SYN_SECT + 3 * 40 + 16, 0x1200);
    b[0x1BFF] = 0xA5;
    traps = 0;
    CHECK(d2r_pe_load(mem, b, sizeof b, 0, &img) == 0);
    if (img) {
        CHECK(d2r_load8(mem, SYN_BASE + SYN_RELOC + 0x11FF, 0) == 0xA5);
        CHECK(d2r_load8(mem, SYN_BASE + SYN_RELOC + 0x1200, 0) == 0);
        d2r_store8(mem, SYN_BASE + SYN_RELOC + 0x1100, 1, 0);
        CHECK(traps == 1); /* raw tail receives section protection too */
        d2r_pe_destroy(img);
        CHECK(d2r_mem_is_free(mem, SYN_BASE, 0x6000));
    }

    /* Empty TLS pointers stay zero on rebase; HIGH/LOW support is retained. */
    BAD_BEGIN(); memset(b + 0x840, 0, 16);
    for (uint32_t o = 0xA0C; o <= 0xA12; o += 2) put16(b, o, 0);
    put16(b, 0x900, 0x0040); put16(b, 0x902, 0x1234);
    put16(b, 0xA08, 0x1100); put16(b, 0xA0A, 0x2102);
    CHECK(d2r_pe_load(mem, b, synth_len, 0x00601000u, &img) == 0);
    if (img) {
        d2r_pe_tls tls;
        CHECK(d2r_pe_tls_info(img, &tls) == 1);
        CHECK(tls.raw_start_va == 0 && tls.raw_end_va == 0 &&
              tls.index_va == 0 && tls.callbacks_va == 0 && tls.callback_count == 0);
        CHECK(d2r_load16(mem, 0x00601000u + SYN_DATA + 0x100, 0) == 0x0060);
        CHECK(d2r_load16(mem, 0x00601000u + SYN_DATA + 0x102, 0) == 0x2234);
        d2r_pe_destroy(img);
    }
#undef BAD_BEGIN
    d2r_mem_destroy(mem);
    if (!failures) puts("pe_image: boundary suite PASS (22 malformed cases + positive edges)");
}

static uint8_t *read_whole_file(const char *path, uint32_t *len_out) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 64 * 1024 * 1024) {
        fclose(f);
        return NULL;
    }
    uint8_t *buf = malloc((size_t)size);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *len_out = (uint32_t)size;
    return buf;
}

static void test_fib(void) {
    const char *path = getenv("D2R_TEST_FIB_PATH");
    int custom_path = path != NULL;
    if (!path) path = "build/fib.exe";
    FILE *f = fopen(path, "rb");
    if (!f && custom_path) {
        fprintf(stderr, "FAIL: supplied synthetic fib fixture missing: %s\n", path);
        failures++;
        return;
    }
    if (!f) {
        int rc = system("python3 tools/recomp/make_fib_pe.py --out "
                        "build/fib.exe >/dev/null");
        if (rc != 0) {
            printf("pe_image: skipping fib test (make_fib_pe.py "
                   "unavailable)\n");
            return;
        }
        f = fopen(path, "rb");
    }
    if (!f) {
        printf("pe_image: skipping fib test (no build/fib.exe)\n");
        return;
    }
    fclose(f);

    uint32_t len = 0;
    uint8_t *file = read_whole_file(path, &len);
    CHECK(file != NULL);
    if (!file) return;

    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    d2r_mem_set_trap(mem, test_trap, NULL);

    d2r_pe_image *img = NULL;
    traps = 0;
    CHECK(d2r_pe_load(mem, file, len, 0, &img) == 0);
    CHECK(traps == 0);
    if (img) {
        CHECK(d2r_pe_base(img) == 0x00400000u);
        CHECK(d2r_pe_entry(img) == 0x00401000u);
        CHECK(d2r_pe_thunk_count(img) == 0);   /* no imports           */
        CHECK(d2r_pe_section_count(img) == 1);
        const d2r_pe_section *s = d2r_pe_section_at(img, 0);
        CHECK(s && strcmp(s->name, ".text") == 0);
        CHECK(s && s->prot == (D2R_PROT_READ | D2R_PROT_WRITE |
                               D2R_PROT_EXEC));

        /* program bytes: mov eax,10; call fib; mov [0x402000],eax; ret */
        CHECK(d2r_load8(mem, 0x00401000u, 0) == 0xB8);
        CHECK(d2r_load32(mem, 0x00401001u, 0) == 10);
        CHECK(d2r_load8(mem, 0x00401005u, 0) == 0xE8);
        CHECK(d2r_load8(mem, 0x0040100Au, 0) == 0xA3);
        CHECK(d2r_load32(mem, 0x0040100Bu, 0) == 0x00402000u);
        CHECK(d2r_load8(mem, 0x0040102Du, 0) == 0xC3);
        CHECK(d2r_load32(mem, 0x00402000u, 0) == 0); /* result slot zero */

        /* whole initialized section identical to the file */
        uint8_t *hp = d2r_mem_host_ptr(mem, 0x00401000u, 0x200);
        CHECK(hp && memcmp(hp, file + 0x400, 0x200) == 0);
        d2r_pe_destroy(img);
    }
    d2r_mem_destroy(mem);
    free(file);
    if (!failures) printf("fib.exe loader: PASS\n");
}

/* ------------------------------------------------------------------ */
/* The real thing: priv/game/1.14b/PC/Game.exe                         */
/* ------------------------------------------------------------------ */

static void test_game(void) {
    static const char *path = "priv/game/1.14b/PC/Game.exe";
    uint32_t len = 0;
    uint8_t *file = read_whole_file(path, &len);
    if (!file) {
        printf("pe_image: %s not present — skipping (CI has no game "
               "files)\n", path);
        return;
    }

    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    d2r_mem_set_trap(mem, test_trap, NULL);

    d2r_pe_image *img = NULL;
    traps = 0;
    if (d2r_pe_load(mem, file, len, 0, &img) != 0) {
        fprintf(stderr, "FAIL: Game.exe load: %s\n", d2r_pe_last_error());
        failures++;
        d2r_mem_destroy(mem);
        free(file);
        return;
    }
    CHECK(traps == 0);

    uint32_t base = d2r_pe_base(img);
    printf("Game.exe: loaded %u bytes -> base 0x%08X, size_of_image "
           "0x%X, entry 0x%08X\n",
           len, base, d2r_pe_size_of_image(img), d2r_pe_entry(img));
    CHECK(base == 0x00400000u);
    CHECK(d2r_load16(mem, base, 0) == 0x5A4D);

    printf("  sections:");
    for (uint32_t i = 0; i < d2r_pe_section_count(img); i++) {
        const d2r_pe_section *s = d2r_pe_section_at(img, i);
        printf(" %s[rva=0x%X vsize=0x%X %s%s%s]", s->name, s->rva, s->vsize,
               (s->prot & D2R_PROT_READ) ? "R" : "-",
               (s->prot & D2R_PROT_WRITE) ? "W" : "-",
               (s->prot & D2R_PROT_EXEC) ? "X" : "-");
    }
    printf("\n");

    /* per-DLL import counts */
    uint32_t dlls = 0;
    struct { char dll[24]; uint32_t n; } per[16];
    for (uint32_t i = 0; i < d2r_pe_thunk_count(img); i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
        uint32_t k;
        for (k = 0; k < dlls; k++)
            if (strcmp(per[k].dll, t->dll) == 0) break;
        if (k == dlls && dlls < 16) {
            snprintf(per[dlls].dll, sizeof per[dlls].dll, "%s", t->dll);
            per[dlls].n = 0;
            dlls++;
        }
        if (k < 16) per[k].n++;
    }
    printf("  imports patched: %u thunks across %u DLLs:",
           d2r_pe_thunk_count(img), dlls);
    for (uint32_t k = 0; k < dlls; k++) printf(" %s=%u", per[k].dll, per[k].n);
    printf("\n");

    printf("  exports: %u\n", d2r_pe_export_count(img));

    /* verify a few IAT slots resolve back to their import records */
    const d2r_pe_thunk *gtc = NULL, *cfa = NULL, *ws9 = NULL;
    for (uint32_t i = 0; i < d2r_pe_thunk_count(img); i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
        if (strcmp(t->dll, "KERNEL32.dll") == 0 &&
            strcmp(t->name, "GetTickCount") == 0) gtc = t;
        if (strcmp(t->dll, "KERNEL32.dll") == 0 &&
            strcmp(t->name, "CreateFileA") == 0) cfa = t;
        if (strcmp(t->dll, "WS2_32.dll") == 0 && t->by_ordinal &&
            t->ordinal == 9) ws9 = t;
    }
    CHECK(gtc && cfa && ws9);
    if (gtc) {
        printf("  IAT 0x%08X -> 0x%08X = KERNEL32!GetTickCount\n",
               gtc->iat_slot, gtc->thunk_addr);
        CHECK(d2r_load32(mem, gtc->iat_slot, 0) == gtc->thunk_addr);
        CHECK(d2r_pe_thunk_lookup(img, gtc->thunk_addr) == gtc);
    }
    if (cfa) CHECK(d2r_load32(mem, cfa->iat_slot, 0) == cfa->thunk_addr);
    if (ws9) CHECK(d2r_load32(mem, ws9->iat_slot, 0) == ws9->thunk_addr);

    /* .text bytes identical to the file (rawptr == RVA 0x1000 here) */
    uint8_t *hp = d2r_mem_host_ptr(mem, base + 0x1000, 0x1000);
    CHECK(hp && memcmp(hp, file + 0x1000, 0x1000) == 0);

    /* the huge .data bss tail (vsize 0x27D440, raw 0x43000) reads zero */
    CHECK(d2r_load32(mem, base + 0x306000u + 0x43000u + 0x1000u, 0) == 0);

    /* the last page of the image (alignment gap) is committed */
    CHECK(d2r_mem_is_mapped(mem, base + d2r_pe_size_of_image(img) - 4, 4));

    uint32_t image_size = d2r_pe_size_of_image(img);
    uint32_t entry_rva = d2r_pe_entry(img) - base;
    uint32_t imports = d2r_pe_thunk_count(img);
    d2r_pe_destroy(img);
    CHECK(d2r_mem_is_free(mem, base, image_size));
    /* Read-only input smoke at a different base exercises the real relocation
     * directory too. No guest instructions or TLS callbacks are executed. */
    const uint32_t rebased = 0x02000000u;
    int rc = d2r_pe_load(mem, file, len, rebased, &img);
    CHECK(rc == 0);
    if (img) {
        CHECK(d2r_pe_base(img) == rebased);
        CHECK(d2r_pe_entry(img) == rebased + entry_rva);
        CHECK(d2r_pe_thunk_count(img) == imports);
        for (uint32_t i = 0; i < imports; i++) {
            const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
            CHECK(d2r_load32(mem, t->iat_slot, 0) == t->thunk_addr);
            CHECK(d2r_pe_thunk_lookup(img, t->thunk_addr) == t);
        }
        d2r_pe_destroy(img);
        CHECK(d2r_mem_is_free(mem, rebased, image_size));
        if (!failures) puts("Game.exe rebased load/unload: PASS (base 0x02000000)");
    } else if (rc != 0) {
        fprintf(stderr, "FAIL: Game.exe rebase: %s\n", d2r_pe_last_error());
    }
    d2r_mem_destroy(mem);
    free(file);
    if (!failures) printf("Game.exe loader: PASS\n");
}

static void test_datafile(void) {
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return;
    const uint32_t base = 0x50000000u;
    d2r_pe_image *img = NULL, *bad = NULL;
    CHECK(d2r_pe_load_datafile(mem, synth_file, synth_len, base, &img) == 0);
    if (img) {
        CHECK(d2r_pe_base(img) == base);
        CHECK(d2r_pe_size_of_image(img) == synth_len);
        CHECK(d2r_pe_entry(img) == 0);
        CHECK(d2r_pe_thunk_count(img) == 0);
        CHECK(d2r_pe_export_count(img) == 0);
        CHECK(!d2r_pe_tls_info(img, NULL));
        CHECK(d2r_mem_can_access(mem, base, synth_len, D2R_PROT_READ));
        CHECK(!d2r_mem_can_access(mem, base, synth_len, D2R_PROT_WRITE));
        CHECK(!d2r_mem_can_access(mem, base, synth_len, D2R_PROT_EXEC));
        CHECK(memcmp(d2r_mem_host_ptr(mem, base, synth_len), synth_file,
                     synth_len) == 0);
        CHECK(d2r_pe_load_datafile(mem, synth_file, synth_len, base, &bad) == -1);
        CHECK(bad == NULL);
        CHECK(d2r_pe_destroy(img) == 0);
        CHECK(d2r_mem_is_free(mem, base, synth_len));
    }
    CHECK(d2r_pe_load_datafile(mem, synth_file, 32, base, &bad) == -1);
    CHECK(bad == NULL && d2r_mem_is_free(mem, base, synth_len));
    CHECK(d2r_pe_load_datafile(mem, synth_file, synth_len, base + 1, &bad) == -1);
    CHECK(d2r_pe_load_datafile(mem, synth_file, synth_len, 0xffff0000u, &bad) == -1);
    /* Data-only mapping neither requires nor applies relocation fixups. */
    uint8_t copy[sizeof synth_file];
    memcpy(copy, synth_file, sizeof copy);
    put32(copy, 0x58 + 96 + 5 * 8, 0);
    put32(copy, 0x58 + 96 + 5 * 8 + 4, 0);
    CHECK(d2r_pe_load_datafile(mem, copy, synth_len, base, &img) == 0);
    if (img) CHECK(memcmp(d2r_mem_host_ptr(mem, base, synth_len), copy,
                          synth_len) == 0);
    /* Live data-only mappings are reclaimed by arena teardown. */
    CHECK(d2r_mem_destroy(mem) == 0);
    if (!failures) puts("PE datafile raw layout/lifetime: PASS");
}

int main(void) {
    d2r_pe_reset_thunk_region();

    synth_len = build_synthetic_pe(synth_file);

    /* preferred base and a rebased load of the same file */
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    d2r_mem_set_trap(mem, test_trap, NULL);
    test_synthetic(mem, 0, "preferred base");
    test_synthetic(mem, 0x00200000u, "rebased below preferred base");
    test_synthetic(mem, 0x00600000u, "rebased 0x00600000");
    test_synthetic(mem, 0x7F000000u, "rebased 0x7F000000 (near system "
                                      "region)");
    d2r_mem_destroy(mem);

    /* A DLL with AddressOfEntryPoint=0 has no startup target. */
    put16(synth_file, 0x44 + 18, 0x2102);
    put32(synth_file, 0x58 + 16, 0);
    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    d2r_pe_image *no_entry = NULL;
    CHECK(d2r_pe_load(mem, synth_file, synth_len, 0, &no_entry) == 0);
    if (no_entry) {
        CHECK(d2r_pe_entry(no_entry) == 0);
        CHECK(d2r_pe_destroy(no_entry) == 0);
    }
    d2r_mem_destroy(mem);
    synth_len = build_synthetic_pe(synth_file);

    test_datafile();
    test_negative();
    test_loader_boundaries();
    test_fib();
    test_game();

    if (failures) {
        fprintf(stderr, "pe_image_test: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("runtime pe_image: PASS\n");
    return 0;
}
