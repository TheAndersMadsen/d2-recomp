#!/usr/bin/env python3
"""Wave44 glm2-sidecar-load: characterize sidecar loading WITHOUT production changes.

Question this suite answers (docs/fleet/SIDECAR_LOADING.md is the design):
what can pe_image + dispatch already do for the three codec sidecars
(binkw32.dll / smackw32.dll / ijl11.dll) that 1.14d Game.exe statically
imports, and what is explicitly NOT there yet?

Everything here is synthetic: the "game-like" consumer image and the
"codec-like" sidecar DLL are authored byte-by-byte below. No priv/ bytes
are read, nothing boots, no production file is edited.

Groups (all run in one generated C harness, gcc AND clang, -Wall -Wextra
-Werror, unity-built with the production runtime/src/{cpu,pe_image,dispatch}
sources exactly like runtime/src/dispatch_test.c):

  G1  pe_image maps a sidecar-shaped DLL: export directory indexed by name
      AND ordinal (name<->ordinal parity), non-preferred base applies
      HIGHLOW base relocations.
  G2  A game-like image importing "binkw32.dll" by decorated NAME and
      "ijl11.dll" by ORDINAL (2/3/5, exactly the 1.14d census shape)
      yields correct d2r_pe_thunk records through the production loader.
  G3  dispatch binds fake sidecar imports to native shims today:
      d2r_register_shim("BINKW32.DLL", "_BinkOpen@8", ...) (DLL case-folded)
      and d2r_register_shim_ordinal("ijl11.dll", 5, ...) both marshal a
      guest call to the shim and back (stdcall pop included).
  G4  Failure mode: an unregistered sidecar import (ijl11!#2) traps loudly
      naming "ijl11.dll!#2 ... no registered shim"; describe() says
      "[NO SHIM]" — never a silent zero.
  G5  Contracts guard: with a catalogue whose ijl11 rows are UNKNOWN
      (exactly today's metadata/win32-import-contracts.json state), the
      binding is refused at bind time ("unverified calling convention").
  G6  A mapped sidecar image's EXPORT VAs are not dispatch-resolvable
      targets ("unresolved control transfer") — mapping a real sidecar DLL
      would add DllMain/TLS/its-own-IAT obligations without making its
      exports callable. This is the core design finding.

Documented gaps (SKIP-with-evidence — asserting today's absence, so the
test fails loudly if an owning lane lands the feature and this file must
be updated):

  S1  LoadLibraryA never maps a sidecar image: runtime/src/misc_adapters.c
      load_library() resolves only pre-registered module names.
  S2  Module-identity seeding is disconnected in production:
      d2r_misc_add_image() (which seeds GetModuleHandleA/LoadLibraryA/
      GetProcAddress for every DLL named in the main image's IAT) has no
      caller outside tests — platform/host/game_runtime.c never calls it.

Run: python3 tests/glm_wave2/sidecar_loading_test.py   (exit 0 = pass)
"""
from __future__ import annotations

import os
import shutil
import subprocess
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUTBASE = ROOT / "build" / "glm2-sidecar-load"
RUNTIME = ROOT / "runtime" / "src"
INCLUDE = ROOT / "runtime" / "include"


def unique_run_dir(label: str) -> Path:
    """Fresh per-run output dir so concurrent runs never race."""
    path = OUTBASE / f"{label}-{time.strftime('%Y%m%d-%H%M%S')}-{os.getpid()}"
    path.mkdir(parents=True, exist_ok=True)
    return path


# ---------------------------------------------------------------------------
# Minimal PE32 fixtures (same layout family runtime/src/dispatch_test.c uses).
# ---------------------------------------------------------------------------

class PeBuf:
    def __init__(self, size: int) -> None:
        self.b = bytearray(size)

    def p16(self, off: int, v: int) -> None:
        self.b[off] = v & 0xFF
        self.b[off + 1] = (v >> 8) & 0xFF

    def p32(self, off: int, v: int) -> None:
        self.p16(off, v & 0xFFFF)
        self.p16(off + 2, (v >> 16) & 0xFFFF)

    def s(self, off: int, text: str) -> None:
        self.b[off:off + len(text)] = text.encode("ascii")


def _headers(pb: PeBuf, *, base: int, entry: int, nsect: int,
             image_size: int, dd: dict) -> None:
    """DOS + PE + optional header, mirrors dispatch_test.c build_pe()."""
    pb.s(0, "MZ")
    pb.p32(0x3C, 0x40)
    pb.s(0x40, "PE\0\0")
    coff, opt, sect = 0x44, 0x58, 0x58 + 224
    pb.p16(coff, 0x014C)          # i386
    pb.p16(coff + 2, nsect)
    pb.p16(coff + 16, 224)        # size of optional header
    pb.p16(coff + 18, 0x0102)     # executable image, 32-bit
    pb.p16(opt, 0x010B)           # PE32 (not PE32+)
    pb.p32(opt + 16, entry)       # AddressOfEntryPoint (RVA)
    pb.p32(opt + 28, base)        # ImageBase
    pb.p32(opt + 32, 0x1000)      # section alignment
    pb.p32(opt + 36, 0x200)       # file alignment
    pb.p16(opt + 40, 4)           # MajorOperatingSystemVersion
    pb.p16(opt + 48, 4)           # MajorSubsystemVersion
    pb.p32(opt + 56, image_size)  # SizeOfImage
    pb.p32(opt + 60, 0x400)       # SizeOfHeaders
    pb.p16(opt + 68, 3)           # subsystem: console
    pb.p32(opt + 92, 16)          # NumberOfRvaAndSizes
    for idx in sorted(dd):
        rva, size = dd[idx]
        pb.p32(opt + 96 + 8 * idx, rva)
        pb.p32(opt + 96 + 8 * idx + 4, size)


def _section(pb: PeBuf, sect_off: int, i: int, name: str, vsize: int,
             rva: int, rawsize: int, raw: int, chars: int) -> None:
    o = sect_off + 40 * i
    pb.s(o, name)
    pb.p32(o + 8, vsize)
    pb.p32(o + 12, rva)
    pb.p32(o + 16, rawsize)
    pb.p32(o + 20, raw)
    pb.p32(o + 36, chars)


ORD_FLAG = 0x80000000  # IMAGE_ORDINAL_FLAG: import-by-ordinal thunk entry


def build_consumer() -> bytes:
    """Game-like image: imports binkw32.dll by NAME, ijl11.dll by ORDINAL.

    Exactly the 1.14d census shape: BINKW32 `_Bink*` decorated names,
    IJL11 ordinal-only #2/#3/#5 (IMPORT_CENSUS.md per-DLL table).
    """
    pb = PeBuf(0x800)
    rdata_rva, rdata_raw = 0x2000, 0x600
    _headers(pb, base=0x00400000, entry=0x1000, nsect=2, image_size=0x3000,
             dd={1: (rdata_rva, 0x3C)})  # data dir 1 = import directory
    sect = 0x58 + 224
    _section(pb, sect, 0, ".text", 0x1000, 0x1000, 0x200, 0x400, 0x60000020)
    _section(pb, sect, 1, ".rdata", 0x600, rdata_rva, 0x200, rdata_raw,
             0x40000040)
    pb.b[0x400] = 0xC3                      # entry: RET
    r = rdata_raw
    # descriptors: {OFT, 0, 0, Name, FT} x2 + terminator
    pb.p32(r + 0, rdata_rva + 0xC0)         # binkw32 OFT
    pb.p32(r + 12, rdata_rva + 0x150)       # binkw32 dll name
    pb.p32(r + 16, rdata_rva + 0x100)       # binkw32 FirstThunk (IAT)
    pb.p32(r + 20, rdata_rva + 0xE0)        # ijl11 OFT
    pb.p32(r + 32, rdata_rva + 0x160)       # ijl11 dll name
    pb.p32(r + 36, rdata_rva + 0x120)       # ijl11 FirstThunk (IAT)
    # OFT/FT entries: bink by hint/name RVA, ijl by 0x80000000|ordinal.
    hn_open, hn_close = rdata_rva + 0x180, rdata_rva + 0x198
    for base_off in (0xC0, 0x100):          # OFT0, FT0
        pb.p32(r + base_off, hn_open)
        pb.p32(r + base_off + 4, hn_close)
    for base_off in (0xE0, 0x120):          # OFT1, FT1
        for j, ordinal in enumerate((2, 3, 5)):
            pb.p32(r + base_off + 4 * j, ORD_FLAG | ordinal)
    pb.s(r + 0x150, "binkw32.dll")
    pb.s(r + 0x160, "ijl11.dll")
    pb.s(r + 0x182, "_BinkOpen@8")          # 2-byte hint, then name
    pb.s(r + 0x19A, "_BinkClose@4")
    return bytes(pb.b)


def build_sidecar() -> bytes:
    """Codec-like DLL: exports by name AND ordinal, one HIGHLOW relocation.

    Shape mirrors the real sidecars (PE32 i386, ordinal base 1): names
    `_BinkOpen@8` (ordinal 1), `_BinkClose@4` (ordinal 2), plus an
    ordinal-only export at 3. .data[0] holds an absolute VA that a rebase
    must fix up.
    """
    pb = PeBuf(0xC00)
    text_raw, rdata_raw, data_raw = 0x400, 0x600, 0xA00
    reloc_rva = 0x2380                      # inside .rdata's virtual extent
    _headers(pb, base=0x00500000, entry=0x1000, nsect=3, image_size=0x4000,
             dd={0: (0x2000, 0x28),         # export directory
                 5: (reloc_rva, 12)})       # base relocation directory
    sect = 0x58 + 224
    _section(pb, sect, 0, ".text", 0x200, 0x1000, 0x200, text_raw,
             0x60000020)
    _section(pb, sect, 1, ".rdata", 0x400, 0x2000, 0x400, rdata_raw,
             0x40000040)
    _section(pb, sect, 2, ".data", 0x200, 0x3000, 0x200, data_raw,
             0xC0000040)
    pb.b[text_raw] = 0xC3
    pb.p32(data_raw, 0x00501020)            # .data[0]: absolute, relocated
    r = rdata_raw
    # export directory (IMAGE_EXPORT_DIRECTORY at RVA 0x2000)
    pb.p32(r + 0, 0)                        # characteristics/flags
    pb.p32(r + 12, 0x2040)                  # dll name RVA "sidecar.dll"
    pb.p32(r + 16, 1)                       # ordinal base
    pb.p32(r + 20, 3)                       # address-table entries
    pb.p32(r + 24, 2)                       # name-pointer entries
    pb.p32(r + 28, 0x2050)                  # export address table RVA
    pb.p32(r + 32, 0x2060)                  # name pointer table RVA
    pb.p32(r + 36, 0x2070)                  # ordinal table RVA
    pb.p32(r + 0x50, 0x1010)                # EAT[0] RVA (ordinal 1)
    pb.p32(r + 0x54, 0x1020)                # EAT[1] RVA (ordinal 2)
    pb.p32(r + 0x58, 0x1030)                # EAT[2] RVA (ordinal 3, unnamed)
    pb.p32(r + 0x60, 0x2090)                # -> "_BinkClose@4" (sorted 1st)
    pb.p32(r + 0x64, 0x2080)                # -> "_BinkOpen@8"  (sorted 2nd)
    pb.p16(r + 0x70, 1)                     # ordinal table[0] -> EAT[1]
    pb.p16(r + 0x72, 0)                     # ordinal table[1] -> EAT[0]
    pb.s(r + 0x40, "sidecar.dll")
    pb.s(r + 0x80, "_BinkOpen@8")           # export names point at the
    pb.s(r + 0x90, "_BinkClose@4")          # string itself (no hint word)
    # reloc block @ RVA 0x2380 (file rdata_raw + 0x380): HIGHLOW @ .data+0
    rel = rdata_raw + (reloc_rva - 0x2000)
    pb.p32(rel, 0x3000)                     # PageRVA
    pb.p32(rel + 4, 12)                     # BlockSize (8 + 2 entries)
    pb.p16(rel + 8, (3 << 12) | 0)          # HIGHLOW, offset 0
    pb.p16(rel + 10, 0)                     # IMAGE_REL_BASED_ABSOLUTE pad
    return bytes(pb.b)


# ---------------------------------------------------------------------------
# Generated C harness (unity build, exactly the dispatch_test.c shape).
# ---------------------------------------------------------------------------

HARNESS_C = r"""/* GENERATED by tests/glm_wave2/sidecar_loading_test.py -- do not edit.
 * Characterizes the CURRENT pe_image+dispatch sidecar surface; see the
 * generating file's docstring for the group catalogue. */
#include "cpu.c"        /* first: carries _POSIX_C_SOURCE */
#include "pe_image.c"

#include "d2r/dispatch.h"
#include "d2r/teb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* fakes for winshim's TEB accessors (mirror dispatch_test.c) */
static _Thread_local d2r_teb *fake_teb;
d2r_teb *d2r_teb_current(void) { return fake_teb; }
d2r_teb *d2r_teb_install(d2r_teb *teb) {
    d2r_teb *prev = fake_teb;
    fake_teb = teb;
    return prev;
}

static int failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static int  ntraps;
static char first_trap[512], last_trap[512];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    if (ntraps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
    snprintf(last_trap, sizeof last_trap, "%s", what);
}

static uint8_t consumer_pe[0x2000], sidecar_pe[0x2000];

/* consumer IAT slots (ImageBase 0x00400000 + RVA) and tail-jump "fns" */
#define IAT_BINK_OPEN  (0x00400000u + 0x2100u)
#define IAT_BINK_CLOSE (0x00400000u + 0x2104u)
#define IAT_IJL2       (0x00400000u + 0x2120u)

static void jmp_thunk(d2r_cpu *c, uint32_t slot) {
    /* tail jump: the shim returns straight to our caller (dispatch_test 3) */
    d2r_dispatch(c, d2r_load32(c->mem, slot, 0), 0x00401000u);
}
static void f_bink_open (d2r_cpu *c) { jmp_thunk(c, IAT_BINK_OPEN); }
static void f_bink_close(d2r_cpu *c) { jmp_thunk(c, IAT_BINK_CLOSE); }
static void f_ijl2(d2r_cpu *c) { jmp_thunk(c, IAT_IJL2); }
static void f_ijl3(d2r_cpu *c) { jmp_thunk(c, IAT_IJL2 + 4); }
static void f_ijl5(d2r_cpu *c) { jmp_thunk(c, IAT_IJL2 + 8); }

static const d2r_target targets[] = {
    {0x00401000u, f_bink_open},  {0x00401010u, f_bink_close},
    {0x00401020u, f_ijl2},       {0x00401030u, f_ijl3},
    {0x00401040u, f_ijl5},
};

#define MAGIC_BINK_OPEN  0x600D01u
#define MAGIC_BINK_CLOSE 0x600D02u
#define MAGIC_IJL5       0x600D05u
#define MAGIC_IJL2       0x600D06u

static uint32_t shim_bink_open(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    CHECK(a[0] == 0xAABBCCDDu && a[1] == 0x11223344u);
    return MAGIC_BINK_OPEN;
}
static uint32_t shim_bink_close(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return MAGIC_BINK_CLOSE;
}
static uint32_t shim_ijl5(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    CHECK(a[0] == 0xDEAD0005u);
    return MAGIC_IJL5;
}
static uint32_t shim_ijl2(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return MAGIC_IJL2;
}

static int load_fixture(const char *path, uint8_t *buf, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, cap, f);
    fclose(f);
    return (n > 0 && n < cap) ? (int)n : -1;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: harness CONSUMER SIDECAR\n");
        return 2;
    }
    int clen = load_fixture(argv[1], consumer_pe, sizeof consumer_pe);
    int slen = load_fixture(argv[2], sidecar_pe, sizeof sidecar_pe);
    if (clen <= 0 || slen <= 0) { perror("fixture"); return 2; }
    uint32_t consumer_len = (uint32_t)clen, sidecar_len = (uint32_t)slen;

    d2r_cpu_set_trap(count_trap, NULL);
    d2r_pe_reset_thunk_region();
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;

    /* ---- G1: sidecar-shaped DLL through the production loader ---------- */
    d2r_pe_image *sc_pref = NULL, *sc_reloc = NULL;
    CHECK(d2r_pe_load(mem, sidecar_pe, sidecar_len, 0, &sc_pref) == 0);
    CHECK(sc_pref && d2r_pe_base(sc_pref) == 0x00500000u);
    const d2r_pe_export *e_open = d2r_pe_export_by_name(sc_pref,
                                                        "_BinkOpen@8");
    const d2r_pe_export *e_close = d2r_pe_export_by_name(sc_pref,
                                                         "_BinkClose@4");
    const d2r_pe_export *e_ord3 = d2r_pe_export_by_ordinal(sc_pref, 3);
    CHECK(e_open && e_open->ordinal == 1 && e_open->rva == 0x1010u &&
          e_open->va == 0x00501010u && e_open->forwarder[0] == '\0');
    CHECK(e_close && e_close->ordinal == 2 && e_close->rva == 0x1020u);
    if (e_open && e_close) {                        /* name<->ordinal parity */
        CHECK(d2r_pe_export_by_ordinal(sc_pref, 2)->rva == e_close->rva);
        CHECK(d2r_pe_export_by_ordinal(sc_pref, 1)->rva == e_open->rva);
    }
    CHECK(e_ord3 && e_ord3->name[0] == '\0' && e_ord3->rva == 0x1030u);
    CHECK(d2r_pe_export_by_name(sc_pref, "nope") == NULL);
    CHECK(d2r_pe_export_by_ordinal(sc_pref, 9) == NULL);
    /* non-preferred base: HIGHLOW relocation must move .data[0] */
    CHECK(d2r_pe_load(mem, sidecar_pe, sidecar_len, 0x00580000u,
                      &sc_reloc) == 0);
    CHECK(sc_reloc && d2r_pe_base(sc_reloc) == 0x00580000u);
    CHECK(d2r_load32(mem, 0x00580000u + 0x3000u, 0) == 0x00581020u);
    CHECK(d2r_pe_export_by_name(sc_reloc, "_BinkClose@4")->va == 0x00581020u);
    d2r_pe_destroy(sc_reloc);
    printf("PASS G1 pe_image maps sidecar DLL (name+ordinal, reloc)\n");

    /* ---- G2: game-like image imports sidecars by name and ordinal ------ */
    d2r_pe_image *img = NULL;
    CHECK(d2r_pe_load(mem, consumer_pe, consumer_len, 0, &img) == 0);
    CHECK(img && d2r_pe_base(img) == 0x00400000u);
    CHECK(d2r_pe_thunk_count(img) == 5);
    const d2r_pe_thunk *t = d2r_pe_thunk_at(img, 0);
    CHECK(t && !strcmp(t->dll, "binkw32.dll") &&
          !strcmp(t->name, "_BinkOpen@8") && !t->by_ordinal && !t->ordinal);
    t = d2r_pe_thunk_at(img, 1);
    CHECK(t && !strcmp(t->dll, "binkw32.dll") &&
          !strcmp(t->name, "_BinkClose@4"));
    static const uint16_t ijl_ordinals[3] = {2, 3, 5};
    for (uint32_t i = 2; i < 5; i++) {
        t = d2r_pe_thunk_at(img, i);
        CHECK(t && !strcmp(t->dll, "ijl11.dll") && t->by_ordinal &&
              !t->name[0] && t->ordinal == ijl_ordinals[i - 2]);
    }
    printf("PASS G2 consumer thunks: binkw32 by name, ijl11 by ordinal\n");

    /* ---- dispatch wiring ------------------------------------------------ */
    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    CHECK(d2r_dispatch_add_image(img) == 0);
    d2r_cpu c;
    CHECK(d2r_thread_setup_main(&c, mem) == 0);

    /* ---- G3: dispatch binds fake sidecar names/ordinals TODAY ----------- */
    CHECK(d2r_register_shim("BINKW32.DLL", "_BinkOpen@8", shim_bink_open, 2,
                            D2R_CONV_STDCALL) == 0);      /* DLL case-folded */
    CHECK(d2r_register_shim("binkw32.dll", "_BinkClose@4", shim_bink_close,
                            1, D2R_CONV_STDCALL) == 0);
    CHECK(d2r_register_shim_ordinal("ijl11.dll", 5, shim_ijl5, 1,
                                    D2R_CONV_STDCALL) == 0);
    const uint32_t open_args[2] = {0xAABBCCDDu, 0x11223344u};
    CHECK(d2r_call_guest(&c, 0x00401000u, open_args, 2) == MAGIC_BINK_OPEN);
    CHECK(d2r_reg_get(&c, D2R_REG_ESP, 4) == D2R_MAIN_ESP);  /* stdcall pop */
    CHECK(d2r_call_guest(&c, 0x00401010u, NULL, 0) == MAGIC_BINK_CLOSE);
    const uint32_t w_arg[1] = {0xDEAD0005u};
    CHECK(d2r_call_guest(&c, 0x00401040u, w_arg, 1) == MAGIC_IJL5);
    printf("PASS G3 dispatch binds binkw32 name + ijl11 ordinal shims\n");

    /* ---- G4: unregistered sidecar import traps loudly ------------------- */
    ntraps = 0;
    first_trap[0] = last_trap[0] = '\0';
    (void)d2r_call_guest(&c, 0x00401020u, NULL, 0);
    CHECK(ntraps >= 1);
    CHECK(strstr(first_trap, "ijl11.dll!#2") &&
          strstr(first_trap, "no registered shim"));
    {
        char desc[200];
        d2r_dispatch_describe(d2r_load32(mem, IAT_IJL2, 0), desc, sizeof desc);
        CHECK(strstr(desc, "ijl11.dll!#2") && strstr(desc, "[NO SHIM]"));
    }
    fprintf(stderr, "  (expected) trap: %s\n", first_trap);
    printf("PASS G4 unregistered ijl11!#2 traps loudly, describe [NO SHIM]\n");

    /* ---- G5: today's UNKNOWN catalogue rows refuse the binding ---------- */
    {
        static const d2r_import_contract k[] = {
            {"ijl11.dll", NULL, 2, D2R_CONTRACT_UNKNOWN, -1},
            {"ijl11.dll", NULL, 3, D2R_CONTRACT_UNKNOWN, -1},
            {"ijl11.dll", NULL, 5, D2R_CONTRACT_UNKNOWN, -1},
        };
        d2r_dispatch_set_contracts(k, 3);
        CHECK(d2r_register_shim_ordinal("ijl11.dll", 2, shim_ijl2, 1,
                                        D2R_CONV_STDCALL) == 0);
        ntraps = 0;
        first_trap[0] = '\0';
        d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
        (void)d2r_call_guest(&c, 0x00401020u, NULL, 0);
        CHECK(ntraps >= 1 &&
              strstr(first_trap, "unverified calling convention"));
        fprintf(stderr, "  (expected) trap: %s\n", first_trap);
        d2r_dispatch_set_contracts(NULL, 0);
        d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
        CHECK(d2r_call_guest(&c, 0x00401020u, NULL, 0) == MAGIC_IJL2);
    }
    printf("PASS G5 UNKNOWN contracts refuse ijl11 binding until verified\n");

    /* ---- G6: mapped-sidecar export VAs are NOT dispatch targets --------- */
    CHECK(d2r_dispatch_add_image(sc_pref) == 0);    /* 2 images <= 8 */
    CHECK(d2r_call_guest(&c, 0x00401000u, open_args, 2) == MAGIC_BINK_OPEN);
    CHECK(d2r_pe_thunk_count(sc_pref) == 0);        /* fixture has no IAT */
    ntraps = 0;
    first_trap[0] = last_trap[0] = '\0';
    d2r_reg_put(&c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    d2r_dispatch(&c, 0x00501010u, 0x00401004u);     /* sidecar export VA */
    CHECK(ntraps == 1 && strstr(last_trap, "unresolved control transfer"));
    fprintf(stderr, "  (expected) trap: %s\n", last_trap);
    d2r_dispatch_remove_image(sc_pref);
    d2r_pe_destroy(sc_pref);
    printf("PASS G6 sidecar export VA not callable (mapping adds no ABI)\n");

    /* ---- teardown (dispatch_test order) ---------------------------------- */
    d2r_shim_reset();
    d2r_pe_destroy(img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_mem_destroy(mem);
    if (failures) {
        fprintf(stderr, "sidecar harness: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("SIDECAR HARNESS: ALL PASS");
    return 0;
}
"""


def compile_harness(run: Path, cc: str) -> Path:
    src = run / "sidecar_harness.c"
    src.write_text(HARNESS_C, encoding="ascii")
    exe = run / f"sidecar_harness_{cc}"
    cmd = [cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
           f"-I{INCLUDE}", f"-I{RUNTIME}", "-o", str(exe), str(src),
           str(RUNTIME / "dispatch.c"), str(RUNTIME / "address_space.c"),
           "-pthread", "-lm"]
    proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if proc.returncode != 0:
        raise AssertionError(f"{cc} build failed:\n{proc.stdout}\n{proc.stderr}")
    if proc.stderr.strip():
        raise AssertionError(f"{cc} build warnings:\n{proc.stderr}")
    return exe


def run_harness(exe: Path, run: Path) -> str:
    consumer = run / "consumer_game.exe"
    sidecar = run / "sidecar_codec.dll"
    consumer.write_bytes(build_consumer())
    sidecar.write_bytes(build_sidecar())
    proc = subprocess.run([str(exe), str(consumer), str(sidecar)],
                          cwd=ROOT, capture_output=True, text=True,
                          timeout=120)
    if proc.returncode != 0:
        raise AssertionError(
            f"harness failed rc={proc.returncode}\n{proc.stdout}\n{proc.stderr}")
    if "SIDECAR HARNESS: ALL PASS" not in proc.stdout:
        raise AssertionError(f"no PASS marker:\n{proc.stdout}\n{proc.stderr}")
    return proc.stdout


# ---------------------------------------------------------------------------
# Documented gaps: assert today's absence with file evidence (S1/S2).
# ---------------------------------------------------------------------------

def gap_evidence() -> list:
    notes = []
    misc = (RUNTIME / "misc_adapters.c").read_text(encoding="utf-8")
    if "only present modules load" in misc:
        notes.append("S1 LoadLibraryA maps no new images: "
                     "runtime/src/misc_adapters.c load_library() comment "
                     "'only present modules load' (resolve-by-name only)")
    grt = (ROOT / "platform" / "host" / "game_runtime.c").read_text(
        encoding="utf-8")
    if "d2r_misc_add_image" not in grt:
        notes.append("S2 module seeding disconnected: "
                     "platform/host/game_runtime.c has no d2r_misc_add_image "
                     "call (sidecar module handles unseeded in production)")
    return notes


class SidecarLoadingTest(unittest.TestCase):
    def test_sidecar_surface_characterization(self) -> None:
        run = unique_run_dir("characterize")
        notes = gap_evidence()
        for note in notes:
            print(f"SKIP-WITH-EVIDENCE {note}")
        self.assertEqual(len(notes), 2,
                         "documented-gap evidence changed; "
                         "update this lane's docstring and SIDECAR_LOADING.md")
        for cc in ("gcc", "clang"):
            if shutil.which(cc) is None:
                self.skipTest(f"{cc} not installed")
            with self.subTest(compiler=cc):
                out = run_harness(compile_harness(run, cc), run)
                for line in out.splitlines():
                    if line.startswith("PASS") or "ALL PASS" in line:
                        print(f"[{cc}] {line}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
