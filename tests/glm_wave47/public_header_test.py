#!/usr/bin/env python3
"""w47-header-check: focused standalone compile/link verification of the five
public headers changed in wave 45-47 work (authored following the proven
w21/w39 public_header_verify.py harness; C++ standard raised to C++17).

Headers in scope (production sources stay read-only):
  runtime/include/d2r/d2pal.h        dirty tree: D2R_PAL_ERR_SIZE,
                                     d2r_pl2_variant, d2r_pl2_parse_variant,
                                     D2R_PL2_CLASSIC_SIZE, strict size policy
  runtime/include/d2r/dt1.h          dirty tree: d2r_dt1_tile.declared_block_count
  runtime/include/d2r/dsound_adapters.h   commit de8b899: d2r_dsound_try_shutdown
  platform/host/game_audio_binding.h      commit de8b899: d2r_game_audio_try_close
  runtime/include/d2r/excel_compile.h     commit a6d5c22: typed table compiler
                                     with persistent linker semantics
                                     (fifth module, W50_EXCEL_HEADER; was a
                                     watched-only input during W47 authoring)

For each module this proves, with BOTH gcc and clang (C11) and BOTH g++ and
clang++ (C++17):
  1. the header compiles standalone as a translation unit (-Wall -Wextra
     -Werror) and every published declaration/type/constant is usable -- the
     probe references the API, it never mirrors (re-declares) it;
  2. where the header states its extern "C" contract (all five do), a C++17
     caller links against the real published implementation objects end to
     end (a mangling mismatch fails at link with the exact undefined symbol);
     a required-contract module whose implementation closure is absent or
     does not compile FAILS fail-closed (w25 semantics), never SKIPs to PASS;
  3. the documented no-input/new-surface contract actually behaves: the C++
     link mains exercise the changed API surface only (PL2 canonical-size
     policy and explicit-variant parse, the DSOUND try-shutdown tri-state,
     the game-audio try-close tri-state, declared_block_count existence, the
     excel create-retain-compile/free linker lifecycle) over authored bytes
     -- no game assets, no guest arena, no adapter lifecycle beyond
     documented rejections, no dispatch registration, no duplication of the
     whole-function suites under tests/astra_wave45..47.

Focused scope only: the five changed headers, not the whole published
surface, and no broad default build. Compilation is sequential (one nice-10
compiler process at a time), and every run writes to a unique directory of
build/w47-header-check/.

Frozen inputs: every header and implementation source used is sha256-hashed
before the run and re-hashed after; any used-input drift FAILS the run
(green is never claimed on changed inputs). WATCHED inputs are hashed but
not in any include graph; their appearance/change/disappearance is reported
as non-gating drift so a concurrent edit can never be silently mistaken for
a verdict about them (none are currently watched; excel_compile.h graduated
from this list to a verified fifth module).

Python stdlib only. No installs, no git writes, no shared outputs.
"""

import hashlib
import json
import os
import random
import string
import subprocess
import sys
import time


def find_repo(start):
    """Walk up to the repo root (marker: docs/FLEET.md)."""
    d = os.path.abspath(start)
    while True:
        if os.path.isfile(os.path.join(d, "docs", "FLEET.md")):
            return d
        parent = os.path.dirname(d)
        if parent == d:
            raise SystemExit("repo root not found from %s" % start)
        d = parent


REPO = find_repo(os.path.dirname(os.path.abspath(__file__)))
OUTBASE = os.environ.get("D2R_HEADER_CHECK_OUT") or os.path.join(
    REPO, "build", "w47-header-check")

CFLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror"]
CXXFLAGS = ["-std=c++17", "-Wall", "-Wextra", "-Werror"]
NICE = ["nice", "-n", "10"]

INC_RUNTIME = os.path.join(REPO, "runtime", "include")
INC_HOST = os.path.join(REPO, "platform", "host")

# dsound_adapters.h/game_audio_binding.h include d2r/cpu.h and d2r/mixer.h;
# the audio binding pulls platform/host/sdl_audio.h. All resolved from the
# two include dirs above.

DSOUND_IMPL = [
    "runtime/src/dsound_adapters.c",
    "runtime/src/mixer.c",
    "runtime/src/dispatch.c",
    "runtime/src/winshim.c",
    "runtime/src/cpu.c",
    "runtime/src/pe_image.c",
    "runtime/src/address_space.c",
]
# The exact wave-26 GAME_AUDIO_BINDING.md closure (binding + SDL output
# adapter + the dsound/mixer/dispatch/winshim/cpu/pe/address-space runtime
# modules), SDL3 resolved via pkg-config with a logged -lSDL3 fallback.
GAME_AUDIO_IMPL = [
    "platform/host/game_audio_binding.c",
    "platform/host/sdl_audio.c",
] + DSOUND_IMPL

# name, header (repo-relative), include dirs, implementation closure for the
# extern "C" C++->C link proof, impl cflags, link libs. All four headers
# state the extern "C" contract themselves; a guard that appears or
# disappears by surprise is a contract mismatch and FAILS.
MODULES = [
    {
        "name": "d2pal",
        "header": "runtime/include/d2r/d2pal.h",
        "includes": [INC_RUNTIME],
        "expect_externc": True,
        "impl": ["runtime/src/d2pal.c"],
        "impl_includes": [INC_RUNTIME],
        "impl_cflags": [],
        "link_libs": [],
    },
    {
        "name": "dt1",
        "header": "runtime/include/d2r/dt1.h",
        "includes": [INC_RUNTIME],
        "expect_externc": True,
        "impl": ["runtime/src/dt1.c"],
        "impl_includes": [INC_RUNTIME],
        "impl_cflags": [],
        "link_libs": [],
    },
    {
        "name": "dsound_adapters",
        "header": "runtime/include/d2r/dsound_adapters.h",
        "includes": [INC_RUNTIME],
        "expect_externc": True,
        "impl": DSOUND_IMPL,
        "impl_includes": [INC_RUNTIME],
        "impl_cflags": [],
        "link_libs": ["-pthread", "-lm"],
    },
    {
        "name": "game_audio_binding",
        "header": "platform/host/game_audio_binding.h",
        "includes": [INC_RUNTIME, INC_HOST],
        "expect_externc": True,
        "impl": GAME_AUDIO_IMPL,
        "impl_includes": [INC_RUNTIME, INC_HOST],
        "impl_cflags": ["pkg:sdl3"],
        "link_libs": ["pkg:sdl3", "-lm", "-lpthread"],
    },
    {
        "name": "excel_compile",
        "header": "runtime/include/d2r/excel_compile.h",
        "includes": [INC_RUNTIME],
        "expect_externc": True,
        "impl": ["runtime/src/excel_compile.c"],
        "impl_includes": [INC_RUNTIME],
        "impl_cflags": [],
        "link_libs": [],
    },
]

# Watched but NOT used: nothing currently. excel_compile.h sat on this list
# while w47-excel-linkers authored it concurrently; after a6d5c22 it became
# the fifth verified module above and graduated off this list.
WATCHED = []

# Authored probe bodies: everything after the probe function's opening brace.
# Each references every published function declaration of its header plus the
# public types/constants -- including the NEW wave-45..47 surface, so a
# missing/renamed declaration fails the standalone compile. The probe uses
# the API; it never mirrors (re-declares) it.
PROBES = {
    "d2pal": r"""
    d2r_palette pal;
    d2r_pl2 p;
    const d2r_pl2 *cp = (const d2r_pl2 *)0;
    PROBE(&d2r_pal_errstr);
    PROBE(&d2r_pal_from_dat);
    PROBE(&d2r_pal_from_dat_file);
    PROBE(&d2r_pal_read_file);
    PROBE(&d2r_pl2_parse);
    PROBE(&d2r_pl2_parse_variant);
    PROBE(&d2r_pl2_from_file);
    PROBE(&d2r_pl2_base_palette);
    PROBE(&d2r_pl2_lut);
    PROBE(&d2r_pl2_blend_row);
    {
        d2r_pal_err e = D2R_PAL_ERR_SIZE;            /* new code must exist */
        d2r_pl2_variant v = D2R_PL2_VARIANT_CLASSIC; /* new enum must exist */
        uint32_t classic = D2R_PL2_CLASSIC_SIZE;     /* new macro must exist */
        (void)e; (void)v; (void)classic;
    }
    (void)pal; (void)p; (void)cp;
    return (int)(sizeof(d2r_palette) + sizeof(d2r_pl2)
               + (int)D2R_PL2_GROUP_COUNT + (int)D2R_PL2_TEXT_SHIFT);
""",
    "dt1": r"""
    d2r_dt1 d;
    d2r_dt1_tile t;
    d2r_dt1_block b;
    t.declared_block_count = 0u;  /* NEW field must exist */
    b.grid_x = 0u; b.grid_y = 0u; /* carried v7.6 subtile coords */
    PROBE(&d2r_dt1_errstr);
    PROBE(&d2r_dt1_parse);
    PROBE(&d2r_dt1_from_file);
    PROBE(&d2r_dt1_free);
    PROBE(&d2r_dt1_tile_block_extent);
    PROBE(&d2r_dt1_decode_tile);
    PROBE(&d2r_dt1_tile_find);
    (void)d; (void)t; (void)b;
    return (int)(sizeof(d2r_dt1) + sizeof(d2r_dt1_tile) + sizeof(d2r_dt1_block)
               + (int)(D2R_DT1_MAX_TOTAL_BLOCKS / (1024u * 1024u))
               + (int)D2R_DT1_ORIENT_ROOF + (int)D2R_DT1_SUBT_BLOCK_LIGHT
               + (int)D2R_DT1_ISO_BYTES);
""",
    "dsound_adapters": r"""
    d2r_memory *mem = (d2r_memory *)0;
    d2r_dsound_mode mode = D2R_DSOUND_DISABLED;
    d2r_dsound_output_hooks hooks;
    d2r_dsound_output_render_fn render = (d2r_dsound_output_render_fn)0;
    const d2r_target *targets = d2r_dsound_targets((uint32_t *)0);
    hooks.open = (void *(*)(void *, d2r_dsound_output_render_fn, void *))0;
    hooks.start = (int (*)(void *, void *))0;
    hooks.close = (void (*)(void *, void *))0;
    PROBE(&d2r_dsound_init);
    PROBE(&d2r_dsound_try_shutdown); /* NEW symbol must exist */
    PROBE(&d2r_dsound_shutdown);
    PROBE(&d2r_register_dsound_adapters);
    PROBE(&d2r_dsound_output_open);
    PROBE(&d2r_dsound_output_close);
    PROBE(&d2r_dsound_set_paused);
    PROBE(&d2r_dsound_render);
    PROBE(&d2r_dsound_render_callback);
    (void)mem; (void)mode; (void)hooks; (void)render; (void)targets;
    return (int)(sizeof(hooks) + (int)mode + (int)D2R_DSOUND_MAX_BUFFERS
               + (int)D2R_DSOUND_CREATE_VA + (int)D2R_DSOUND_ENUMERATE_VA);
""",
    "game_audio_binding": r"""
    d2r_game_audio_binding *b = (d2r_game_audio_binding *)0;
    d2r_target base;
    d2r_target *merged = (d2r_target *)0;
    uint32_t merged_count = 0u;
    d2r_game_audio_registration reg = D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED;
    PROBE(&d2r_game_audio_merge_targets);
    PROBE(&d2r_game_audio_init);
    PROBE(&d2r_game_audio_register);
    PROBE(&d2r_game_audio_attach);
    PROBE(&d2r_game_audio_attach_sdl);
    PROBE(&d2r_game_audio_detach);
    PROBE(&d2r_game_audio_try_close); /* NEW symbol must exist */
    PROBE(&d2r_game_audio_close);
    (void)b; (void)base; (void)merged; (void)merged_count; (void)reg;
    return (int)D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED;
""",
    "excel_compile": r"""
    d2r_xc_col col;
    d2r_xc_schema schema;
    d2r_xc_row row;
    d2r_xc_table table;
    d2r_xc_env env;
    d2r_xc_err err = D2R_XC_OK;
    col.name = "n"; col.type = 2u; col.aux = 0u;
    col.off = 0u; col.width = 4u; col.link = 0u; col.sel = 0u;
    PROBE(&d2r_xc_errstr);
    PROBE(&d2r_xc_schema_count);
    PROBE(&d2r_xc_schema_by_index);
    PROBE(&d2r_xc_schema_by_name);
    PROBE(&d2r_xc_compile);
    PROBE(&d2r_xc_record_count);
    (void)schema; (void)row; (void)table; (void)env;
    return (int)(sizeof(col) + sizeof(schema) + sizeof(row) + sizeof(table)
               + sizeof(env) + (int)err + (int)D2R_XC_ERR_TRUNCATED
               + (int)(D2R_XC_LINK_STRPOOL & 0xFFu)
               + (int)(D2R_XC_LINK_SKILLRNG & 0xFFu));
""",
}

HEADER_INCLUDE = {
    "d2pal": '#include "d2r/d2pal.h"\n',
    "dt1": '#include "d2r/dt1.h"\n',
    "dsound_adapters": '#include "d2r/dsound_adapters.h"\n',
    "game_audio_binding": '#include "game_audio_binding.h"\n',
    "excel_compile": '#include "d2r/excel_compile.h"\n',
}

# extern "C" C++17 link mains. Every published symbol is referenced by
# address (mangling/resolution proof); the mains then exercise documented
# no-input paths only, focused on the CHANGED surface, over authored bytes.
LINK_MAINS = {
    # The changed d2pal surface is the PL2 canonical-size policy and the
    # explicit-variant parse. All assertions run over authored zero/known
    # bytes: no game palette is read.
    "d2pal": r"""
#include "d2r/d2pal.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

int main() {
    (void)&d2r_pal_errstr; (void)&d2r_pal_from_dat;
    (void)&d2r_pal_from_dat_file; (void)&d2r_pal_read_file;
    (void)&d2r_pl2_parse; (void)&d2r_pl2_parse_variant;
    (void)&d2r_pl2_from_file; (void)&d2r_pl2_base_palette;
    (void)&d2r_pl2_lut; (void)&d2r_pl2_blend_row;

    /* errstr covers every code including the new D2R_PAL_ERR_SIZE. */
    for (int e = D2R_PAL_OK; e <= D2R_PAL_ERR_SIZE; ++e) {
        const char *s = d2r_pal_errstr(e);
        std::printf("errstr(%d)='%s'\n", e, s);
        if (s == (const char *)0 || s[0] == '\0') return 2;
    }

    /* .dat byte order is B,G,R per the header. */
    uint8_t dat[768];
    for (int i = 0; i < 256; ++i) {
        dat[i * 3 + 0] = (uint8_t)i;
        dat[i * 3 + 1] = (uint8_t)(i + 1);
        dat[i * 3 + 2] = (uint8_t)(i + 2);
    }
    d2r_palette pal;
    std::memset(&pal, 0, sizeof(pal));
    if (d2r_pal_from_dat(&pal, dat, sizeof(dat)) != D2R_PAL_OK) return 2;
    if (pal.c[7] != d2r_rgba_pack(9, 8, 7, 0xFF)) return 2; /* B first */
    if (d2r_pal_from_dat(&pal, dat, 767) != D2R_PAL_ERR_TRUNCATED) return 2;
    if (d2r_pal_from_dat((d2r_palette *)0, dat, sizeof(dat))
        != D2R_PAL_ERR_ARG) return 2;
    std::printf("from_dat byte order + rejections ok\n");

    /* PL2 size policy over authored buffers (content never read on these
     * paths; allocations exactly sized). */
    uint8_t *small = (uint8_t *)std::calloc(16, 1);
    uint8_t *classic = (uint8_t *)std::calloc(D2R_PL2_CLASSIC_SIZE, 1);
    uint8_t *classicp1 = (uint8_t *)std::calloc(D2R_PL2_CLASSIC_SIZE + 1u, 1);
    uint8_t *modern = (uint8_t *)std::calloc(D2R_PL2_SIZE, 1);
    if (!small || !classic || !classicp1 || !modern) return 2;

    d2r_pl2 p;
    std::memset(&p, 0xA5, sizeof(p));
    if (d2r_pl2_parse((d2r_pl2 *)0, classic, D2R_PL2_CLASSIC_SIZE)
        != D2R_PAL_ERR_ARG) return 2;
    if (d2r_pl2_parse(&p, (const uint8_t *)0, D2R_PL2_CLASSIC_SIZE)
        != D2R_PAL_ERR_ARG) return 2;
    if (d2r_pl2_parse(&p, small, 16) != D2R_PAL_ERR_TRUNCATED) return 2;
    if (d2r_pl2_parse(&p, classicp1, D2R_PL2_CLASSIC_SIZE + 1u)
        != D2R_PAL_ERR_SIZE) return 2; /* noncanonical intermediate */
    if (d2r_pl2_parse(&p, classic, D2R_PL2_CLASSIC_SIZE) != D2R_PAL_OK)
        return 2;
    if (p.len != D2R_PL2_CLASSIC_SIZE) return 2;
    /* classic layout: shifts at 0x6B624 (12 colours), not 0x6B627 */
    if (p.text_colors != classic + 0x6B600u) return 2;
    if (p.text_shifts != classic + 0x6B624u) return 2;
    std::printf("AUTO classic parse ok (shifts@0x6B624)\n");

    /* classic buffer through the explicit MODERN variant: never falls back */
    std::memset(&p, 0xA5, sizeof(p));
    if (d2r_pl2_parse_variant(&p, classic, D2R_PL2_CLASSIC_SIZE,
                              D2R_PL2_VARIANT_MODERN) != D2R_PAL_ERR_TRUNCATED)
        return 2; /* shorter input than the selected map */
    if (p.data != (const uint8_t *)0 || p.len != 0u) return 2; /* cleared */
    if (d2r_pl2_parse_variant(&p, modern, D2R_PL2_SIZE,
                              D2R_PL2_VARIANT_CLASSIC) != D2R_PAL_ERR_SIZE)
        return 2; /* longer input than the selected map: no fallback */
    if (d2r_pl2_parse_variant(&p, classic, D2R_PL2_CLASSIC_SIZE,
                              (d2r_pl2_variant)99) != D2R_PAL_ERR_ARG)
        return 2;
    std::printf("parse_variant rejections ok\n");

    /* modern layout: AUTO agrees with parse, shifts at 0x6B627. */
    d2r_pl2 q;
    if (d2r_pl2_parse(&q, modern, D2R_PL2_SIZE) != D2R_PAL_OK) return 2;
    std::memset(&p, 0xA5, sizeof(p));
    if (d2r_pl2_parse_variant(&p, modern, D2R_PL2_SIZE,
                              D2R_PL2_VARIANT_AUTO) != D2R_PAL_OK) return 2;
    if (p.data != q.data || p.len != q.len) return 2;
    if (q.text_colors != modern + 0x6B600u) return 2;
    if (q.text_shifts != modern + 0x6B627u) return 2;
    std::printf("AUTO modern parse ok (shifts@0x6B627)\n");

    /* RGB0 base palette through base_palette on authored bytes. */
    modern[0] = 0x11; modern[1] = 0x22; modern[2] = 0x33; modern[3] = 0x00;
    std::memset(&pal, 0xA5, sizeof(pal));
    if (d2r_pl2_base_palette(&q, &pal) != D2R_PAL_OK) return 2;
    if (pal.c[0] != d2r_rgba_pack(0x11, 0x22, 0x33, 0xFF)) return 2;
    if (d2r_pl2_base_palette((const d2r_pl2 *)0, &pal) != D2R_PAL_ERR_ARG)
        return 2;
    if (d2r_pl2_base_palette(&q, (d2r_palette *)0) != D2R_PAL_ERR_ARG) return 2;

    /* Bounds-checked accessors on both layouts. */
    if (d2r_pl2_lut((const d2r_pl2 *)0, D2R_PL2_HUE, 0) != (const uint8_t *)0)
        return 2;
    if (d2r_pl2_lut(&q, 99, 0) != (const uint8_t *)0) return 2;
    if (d2r_pl2_lut(&q, D2R_PL2_HUE, 110) == (const uint8_t *)0) return 2;
    if (d2r_pl2_lut(&q, D2R_PL2_HUE, 111) != (const uint8_t *)0) return 2;
    if (d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, 12) == (const uint8_t *)0)
        return 2; /* modern carries the 13th shift */
    if (d2r_pl2_lut(&q, D2R_PL2_TEXT_SHIFT, 13) != (const uint8_t *)0)
        return 2;
    d2r_pl2 c2;
    if (d2r_pl2_parse(&c2, classic, D2R_PL2_CLASSIC_SIZE) != D2R_PAL_OK)
        return 2;
    if (d2r_pl2_lut(&c2, D2R_PL2_TEXT_SHIFT, 11) == (const uint8_t *)0)
        return 2; /* classic carries only 12 shifts */
    if (d2r_pl2_lut(&c2, D2R_PL2_TEXT_SHIFT, 12) != (const uint8_t *)0)
        return 2; /* the 13th must fail closed, never past-the-end */
    if (d2r_pl2_blend_row(&q, 25, 0) == (const uint8_t *)0) return 2;
    if (d2r_pl2_blend_row(&q, 75, 255) == (const uint8_t *)0) return 2;
    if (d2r_pl2_blend_row(&q, 25, 256) != (const uint8_t *)0) return 2;
    if (d2r_pl2_blend_row(&q, 33, 0) != (const uint8_t *)0) return 2;
    std::printf("lut/blend_row bounds ok\n");

    std::free(small); std::free(classic); std::free(classicp1);
    std::free(modern);
    std::printf("d2pal changed-surface contract ok\n");
    return 0;
}
""",
    # The changed dt1 surface is declared_block_count (existence + zero
    # default on an authored empty 7.6 parse). NULL/truncation rejections
    # and free(NULL) round out the published contract. No real DT1 asset.
    "dt1": r"""
#include "d2r/dt1.h"
#include <cstdio>
#include <cstring>

int main() {
    (void)&d2r_dt1_errstr; (void)&d2r_dt1_parse; (void)&d2r_dt1_from_file;
    (void)&d2r_dt1_free; (void)&d2r_dt1_tile_block_extent;
    (void)&d2r_dt1_decode_tile; (void)&d2r_dt1_tile_find;

    for (int e = D2R_DT1_OK; e <= D2R_DT1_ERR_NOMEM; ++e) {
        const char *s = d2r_dt1_errstr(e);
        if (s == (const char *)0 || s[0] == '\0') return 2;
    }
    if (d2r_dt1_errstr(-999)[0] == '\0') return 2;

    d2r_dt1 d;
    std::memset(&d, 0xA5, sizeof(d));
    if (d2r_dt1_parse((d2r_dt1 *)0, (const uint8_t *)0, 276u)
        != D2R_DT1_ERR_ARG) return 2;
    if (d2r_dt1_parse(&d, (const uint8_t *)0, 276u) != D2R_DT1_ERR_ARG)
        return 2;
    if (d.data != (const uint8_t *)0 || d.tiles != (d2r_dt1_tile *)0)
        return 2; /* failure leaves it freeable/zeroed */

    uint8_t small[16];
    std::memset(small, 0, sizeof(small));
    if (d2r_dt1_parse(&d, small, sizeof(small)) != D2R_DT1_ERR_TRUNCATED)
        return 2;

    /* Authored empty v7.6 header: version fields only, zero tiles.
     * declared_block_count exists on every parsed tile and defaults to 0;
     * with no tiles the parse itself must stay clean. */
    uint8_t hdr[276];
    std::memset(hdr, 0, sizeof(hdr));
    int32_t major = 7, minor = 6;
    std::memcpy(hdr + 0, &major, 4);
    std::memcpy(hdr + 4, &minor, 4);
    if (d2r_dt1_parse(&d, hdr, sizeof(hdr)) != D2R_DT1_OK) return 2;
    if (d.version_major != 7 || d.version_minor != 6) return 2;
    if (d.tile_count != 0u || d.tiles != (d2r_dt1_tile *)0) return 2;
    std::printf("empty v7.6 parse ok (tile_count=0)\n");
    d2r_dt1_free(&d);
    d2r_dt1_free((d2r_dt1 *)0);

    int32_t lo = -7, hi = -7;
    d2r_dt1_tile_block_extent((const d2r_dt1_tile *)0, &lo, &hi);
    if (lo != 0 || hi != 0) return 2;

    uint8_t canvas[64];
    if (d2r_dt1_decode_tile((const d2r_dt1_tile *)0, canvas, sizeof(canvas),
                            32u, 2u, 0) >= 0) return 2;
    uint32_t hits[4];
    if (d2r_dt1_tile_find((const d2r_dt1 *)0, 0, 0, 0, hits, 4u) >= 0)
        return 2;

    if (d2r_dt1_from_file((d2r_dt1 *)0, "x", (uint8_t **)0,
                          (size_t *)0) != D2R_DT1_ERR_ARG) return 2;
    uint8_t *bytes = (uint8_t *)0;
    size_t blen = 0;
    if (d2r_dt1_from_file(&d, "w47-header-check-no-such-file.dt1",
                          &bytes, &blen) != D2R_DT1_ERR_TRUNCATED) return 2;
    if (bytes != (uint8_t *)0 || blen != 0u) return 2;

    /* The new field must be writable/ readable from C++ (ABI-visible). */
    d2r_dt1_tile t;
    std::memset(&t, 0, sizeof(t));
    t.declared_block_count = 5u;
    if (t.declared_block_count != 5u || t.block_count != 0u) return 2;
    std::printf("dt1 changed-surface contract ok\n");
    return 0;
}
""",
    # The changed dsound surface is d2r_dsound_try_shutdown. Its documented
    # tri-state is exercised on an uninitialized adapter (no init call with
    # a real arena ever happens); the pure target table and render silence
    # path round out the no-input contract. register_dsound_adapters is
    # referenced by address only: it mutates the process registry.
    "dsound_adapters": r"""
#include "d2r/dsound_adapters.h"
#include <cstdio>
#include <cstring>

int main() {
    (void)&d2r_dsound_init; (void)&d2r_dsound_try_shutdown;
    (void)&d2r_dsound_shutdown; (void)&d2r_register_dsound_adapters;
    (void)&d2r_dsound_output_open; (void)&d2r_dsound_output_close;
    (void)&d2r_dsound_targets; (void)&d2r_dsound_set_paused;
    (void)&d2r_dsound_render; (void)&d2r_dsound_render_callback;

    /* init rejects NULL arena / bad mode without mapping anything. */
    if (d2r_dsound_init((d2r_memory *)0, D2R_DSOUND_MIX) != -1) return 2;
    if (d2r_dsound_init((d2r_memory *)0, (d2r_dsound_mode)9) != -1) return 2;

    /* NEW: try_shutdown is complete (1) when already shut down, and
     * idempotent; the void wrapper keeps the same retry state. */
    int rc = d2r_dsound_try_shutdown();
    std::printf("try_shutdown(uninitialized)=%d\n", rc);
    if (rc != 1) return 2;
    d2r_dsound_shutdown();
    if (d2r_dsound_try_shutdown() != 1) return 2;

    /* Pure target table: sorted, contains the documented Create/Enumerate
     * entry points for synthetic tests. */
    uint32_t n = 0u;
    const d2r_target *tg = d2r_dsound_targets(&n);
    if (tg == (const d2r_target *)0 || n == 0u) return 2;
    bool create = false, enumerate = false;
    for (uint32_t i = 0; i < n; ++i) {
        if (i && tg[i - 1u].addr >= tg[i].addr) return 2;
        if (tg[i].addr == D2R_DSOUND_CREATE_VA) create = true;
        if (tg[i].addr == D2R_DSOUND_ENUMERATE_VA) enumerate = true;
    }
    if (!create || !enumerate) return 2;
    std::printf("targets(%u) sorted, Create+Enumerate present\n",
                (unsigned)n);

    /* Silence path with no adapter: render/callback zero the output. */
    float out[8];
    for (int i = 0; i < 8; ++i) out[i] = 1.0f;
    d2r_dsound_render(out, 4u);
    for (int i = 0; i < 8; ++i)
        if (out[i] != 0.0f) return 2; /* zeroed, no adapter */
    for (int i = 0; i < 8; ++i) out[i] = 1.0f;
    d2r_dsound_render_callback((void *)0, out, 4u);
    for (int i = 0; i < 4; ++i)
        if (out[i] != 0.0f) return 2;
    d2r_dsound_render((float *)0, 4u);  /* documented no-ops */
    d2r_dsound_render(out, 0u);
    d2r_dsound_set_paused(1);
    d2r_dsound_set_paused(0);

    /* Output hooks: invalid hook tables rejected, close idempotent. */
    if (d2r_dsound_output_open((const d2r_dsound_output_hooks *)0,
                               (void *)0) != -1) return 2;
    d2r_dsound_output_hooks h;
    h.open = (void *(*)(void *, d2r_dsound_output_render_fn, void *))0;
    h.start = (int (*)(void *, void *))0;
    h.close = (void (*)(void *, void *))0;
    if (d2r_dsound_output_open(&h, (void *)0) != -1) return 2;
    d2r_dsound_output_close();
    d2r_dsound_output_close();
    std::printf("dsound changed-surface contract ok\n");
    return 0;
}
""",
    # The changed game-audio surface is d2r_game_audio_try_close. Its
    # documented tri-state runs on NULL/empty handles only; the pure merge
    # contract and NULL-binding rejections are the wave-31 no-input set,
    # kept compact. init/register/attach are never activated.
    "game_audio_binding": r"""
#include "game_audio_binding.h"
#include <cstdio>
#include <cstdlib>

namespace {

void w47_probe_fn(d2r_cpu *) {}

} // namespace

int main() {
    (void)&d2r_game_audio_merge_targets; (void)&d2r_game_audio_init;
    (void)&d2r_game_audio_register; (void)&d2r_game_audio_attach;
    (void)&d2r_game_audio_attach_sdl; (void)&d2r_game_audio_detach;
    (void)&d2r_game_audio_try_close; (void)&d2r_game_audio_close;

    /* Pure union over an empty base = the published audio table alone. */
    d2r_target *merged = (d2r_target *)0;
    uint32_t merged_count = 0u;
    int rc = d2r_game_audio_merge_targets((const d2r_target *)0, 0u,
                                          &merged, &merged_count);
    std::printf("merge(empty base)=%d count=%u\n", rc,
                (unsigned)merged_count);
    if (rc != 0 || merged == (d2r_target *)0 || merged_count == 0u) return 2;
    for (uint32_t i = 1u; i < merged_count; ++i)
        if (merged[i - 1u].addr >= merged[i].addr) return 2;
    std::free(merged);

    /* Real base entries far from the dsound region: union keeps them. */
    d2r_target base[2] = { { 0x1000u, w47_probe_fn },
                           { 0x2000u, w47_probe_fn } };
    merged = (d2r_target *)0;
    merged_count = 0u;
    if (d2r_game_audio_merge_targets(base, 2u, &merged, &merged_count) != 0)
        return 2;
    if (merged_count < 3u || merged[0].addr != 0x1000u
        || merged[1].addr != 0x2000u) return 2;
    std::free(merged);

    /* Documented rejections. */
    d2r_target collide[1] = { { D2R_DSOUND_CREATE_VA, w47_probe_fn } };
    merged = (d2r_target *)0;
    if (d2r_game_audio_merge_targets(collide, 1u, &merged, &merged_count)
        != -1) return 2;
    if (d2r_game_audio_merge_targets(base, 1u, (d2r_target **)0,
                                     &merged_count) != -1) return 2;
    d2r_target *occupied = &base[0]; /* valid pointer, non-NULL value */
    uint32_t occ = 0u;
    if (d2r_game_audio_merge_targets(base, 1u, &occupied, &occ) != -1)
        return 2; /* *out must initially be NULL */
    if (occupied != &base[0]) return 2; /* rejection leaves outputs alone */

    if (d2r_game_audio_init((d2r_memory *)0, D2R_DSOUND_MIX)
        != (d2r_game_audio_binding *)0) return 2; /* NULL arena rejected */
    if (d2r_game_audio_init((d2r_memory *)0, (d2r_dsound_mode)77)
        != (d2r_game_audio_binding *)0) return 2;
    if (d2r_game_audio_register((d2r_game_audio_binding *)0,
                                D2R_GAME_AUDIO_REGISTRATION_UNDECIDED) != -1)
        return 2;
    if (d2r_game_audio_register((d2r_game_audio_binding *)0,
                                D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED) != -1)
        return 2;
    if (d2r_game_audio_attach((d2r_game_audio_binding *)0,
                              (const d2r_dsound_output_hooks *)0,
                              (void *)0) != -1) return 2;
    if (d2r_game_audio_attach_sdl((d2r_game_audio_binding *)0) != -1)
        return 2;
    d2r_game_audio_detach((d2r_game_audio_binding *)0);

    /* NEW: try_close tri-state on empty handles; *binding preserved. */
    rc = d2r_game_audio_try_close((d2r_game_audio_binding **)0);
    std::printf("try_close(NULL)=%d\n", rc);
    if (rc != 1) return 2;
    d2r_game_audio_binding *b = (d2r_game_audio_binding *)0;
    rc = d2r_game_audio_try_close(&b);
    std::printf("try_close(&null)=%d binding=%p\n", rc, (void *)b);
    if (rc != 1 || b != (d2r_game_audio_binding *)0) return 2;
    d2r_game_audio_close((d2r_game_audio_binding **)0);
    d2r_game_audio_close(&b);
    if (b != (d2r_game_audio_binding *)0) return 2;
    std::printf("game_audio changed-surface contract ok\n");
    return 0;
}
""",
    # The current d2r_xc_* excel_compile surface. The C++17 consumer proves the
    # extern "C" contract end to end against the real compiled excel_compile.o:
    # error strings, argument/truncation rejections, 36-schema registry lookup,
    # Expansion row filtering, and a two-table shared caller d2r_xc_env linker
    # pool (type 17 register -> type 19 lookup with miss=0xFFFFFFFF).
    "excel_compile": r"""
#include "d2r/excel_compile.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

uint32_t le(const uint8_t *p, unsigned n) {
    uint32_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= (uint32_t)p[i] << (8 * i);
    return v;
}

struct Pool {
    const char *keys[8];
    uint32_t count;
};

uint32_t pool_reg(void *ud, uint32_t link, const char *key) {
    Pool *p = static_cast<Pool *>(ud);
    if (link != 7u || !key) return UINT32_MAX;
    for (uint32_t i = 0; i < p->count; ++i)
        if (std::strcmp(p->keys[i], key) == 0) return i;
    if (p->count >= 8u) return UINT32_MAX;
    p->keys[p->count] = key;
    return p->count++;
}

uint32_t pool_lookup(void *ud, uint32_t link, const char *key) {
    Pool *p = static_cast<Pool *>(ud);
    if (link != 7u || !key) return UINT32_MAX;
    for (uint32_t i = 0; i < p->count; ++i)
        if (std::strcmp(p->keys[i], key) == 0) return i;
    return UINT32_MAX;
}

} // namespace

int main() {
    (void)&d2r_xc_errstr;
    (void)&d2r_xc_schema_count;
    (void)&d2r_xc_schema_by_index;
    (void)&d2r_xc_schema_by_name;
    (void)&d2r_xc_compile;
    (void)&d2r_xc_record_count;

    for (int e = D2R_XC_OK; e <= D2R_XC_ERR_TRUNCATED; ++e) {
        const char *s = d2r_xc_errstr(e);
        if (!s || !s[0]) return 2;
    }

    size_t out_len = 99u;
    uint8_t buf[64];
    if (d2r_xc_compile((const d2r_xc_table *)0, (const d2r_xc_env *)0,
                       buf, sizeof(buf), &out_len) != D2R_XC_ERR_ARG) return 2;
    if (d2r_xc_schema_by_name("no-such-table") != (const d2r_xc_schema *)0)
        return 2;
    int scount = d2r_xc_schema_count();
    if (scount <= 0 || !d2r_xc_schema_by_index(0) ||
        d2r_xc_schema_by_index(scount) != (const d2r_xc_schema *)0) return 2;
    if (!d2r_xc_schema_by_name("skills")) return 2;
    std::printf("registry (%d schemas) + rejections ok\n", scount);

    Pool pool;
    std::memset(&pool, 0, sizeof(pool));
    d2r_xc_env env = { &pool, pool_lookup, pool_reg, nullptr };

    /* Table one: type 17 registers string keys into slot 7; Expansion row is
     * filtered out and duplicate "Alpha" resolves to id 0. */
    const d2r_xc_col cols_a[] = {
        { "key", 17u, 0u, 0u, 2u, 7u, 0u },
        { nullptr, 0u, 0u, 0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema sa = { "t1", 2u, cols_a };
    const char *hdr_a[] = { "key" };
    const char *r0[] = { "Alpha" };
    const char *r1[] = { "Expansion" };
    const char *r2[] = { "Beta" };
    const char *r3[] = { "Alpha" };
    const d2r_xc_row rows_a[] = {
        { r0, 1u }, { r1, 1u }, { r2, 1u }, { r3, 1u },
    };
    const d2r_xc_table ta = { &sa, hdr_a, 1u, rows_a, 4u };
    if (d2r_xc_record_count(&ta) != 3u) return 2;
    if (d2r_xc_compile(&ta, &env, buf, 9u, &out_len) != D2R_XC_ERR_TRUNCATED)
        return 2;
    if (d2r_xc_compile(&ta, &env, buf, sizeof(buf), &out_len) != D2R_XC_OK)
        return 2;
    if (out_len != 10u || le(buf, 4) != 3u) return 2;
    if (le(buf + 4, 2) != 0u || le(buf + 6, 2) != 1u || le(buf + 8, 2) != 0u)
        return 2;
    std::printf("table one: ids 0,1,0 (dedupe + Expansion filter)\n");

    /* Table two resolves keys registered above; misses yield UINT32_MAX. */
    const d2r_xc_col cols_b[] = {
        { "use", 19u, 0u, 0u, 4u, 7u, 0u },
        { nullptr, 0u, 0u, 0u, 0u, 0u, 0u },
    };
    const d2r_xc_schema sb = { "t2", 4u, cols_b };
    const char *hdr_b[] = { "use" };
    const char *b0[] = { "Beta" };
    const char *b1[] = { "Alpha" };
    const char *b2[] = { "Gamma" };
    const d2r_xc_row rows_b[] = { { b0, 1u }, { b1, 1u }, { b2, 1u } };
    const d2r_xc_table tb = { &sb, hdr_b, 1u, rows_b, 3u };
    if (d2r_xc_compile(&tb, &env, buf, sizeof(buf), &out_len) != D2R_XC_OK)
        return 2;
    if (out_len != 16u || le(buf, 4) != 3u) return 2;
    if (le(buf + 4, 4) != 1u || le(buf + 8, 4) != 0u ||
        le(buf + 12, 4) != UINT32_MAX) return 2;
    if (pool.count != 2u) return 2;
    std::printf("excel_compile d2r_xc_* C++17 consumer ok\n");
    return 0;
}
""",
}

C_COMPILERS = [("gcc", "gcc"), ("clang", "clang")]
CXX_COMPILERS = [("g++", "g++"), ("clang++", "clang++")]


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def run(cmd, log):
    log.write("$ " + " ".join(cmd) + "\n")
    log.flush()
    p = subprocess.run(cmd, cwd=REPO, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True)
    log.write(p.stdout)
    if not p.stdout.endswith("\n"):
        log.write("\n")
    log.flush()
    return p.returncode, p.stdout


def detect_externc(header_path):
    with open(header_path, "r", encoding="utf-8", errors="replace") as f:
        return 'extern "C"' in f.read()


def pkg_config(kind, name, log):
    """Resolve 'pkg:<name>' entries via pkg-config, with logged fallback."""
    try:
        p = subprocess.run(["pkg-config", kind, name], cwd=REPO,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True)
    except OSError:
        p = None
    if p is not None and p.returncode == 0:
        flags = p.stdout.split()
        log.write("pkg-config %s %s -> %s\n"
                  % (kind, name, " ".join(flags) if flags else "(empty)"))
        return flags
    fallback = ["-l" + name.upper()]
    log.write("pkg-config %s %s unavailable -> fallback %s\n"
              % (kind, name, " ".join(fallback)))
    return fallback


def expand_flags(flags, kind, log):
    out = []
    for f in flags:
        if f.startswith("pkg:"):
            out += pkg_config(kind, f[4:], log)
        else:
            out.append(f)
    return out


def compile_tu(compiler, std_flags, src, obj, includes, log, extra=()):
    cmd = NICE + [compiler] + std_flags + ["-c", src, "-o", obj]
    for inc in includes:
        cmd += ["-I" + inc]
    cmd += list(extra)
    return run(cmd, log)


def author_probe(path, name, extern_c, cxx):
    """Write a standalone translation unit for one module."""
    fn = "d2r_pubhdr_probe_%s%s" % (name, "_cpp" if cxx else "")
    with open(path, "w", encoding="utf-8") as f:
        f.write("/* Authored by w47-header-check; frozen per-run probe. */\n")
        f.write(HEADER_INCLUDE[name])
        f.write('#define PROBE(fn) ((void)(fn))\n')
        wrap = 'extern "C" ' if (cxx and extern_c) else ""
        f.write("%sint %s(void);\n" % (wrap, fn))
        f.write("%sint %s(void) {\n" % (wrap, fn))
        f.write(PROBES[name])
        f.write("}\n")


def check_module(m, rundir, tools, frozen, log):
    name = m["name"]
    hp = os.path.join(REPO, m["header"])
    mres = {"header": m["header"], "checks": []}

    if not os.path.isfile(hp):
        mres["status"] = "FAIL"
        mres["reason"] = "header missing"
        log.write("== %s: FAIL (header missing)\n" % name)
        return mres

    mres["sha256"] = frozen[m["header"]]
    contract = detect_externc(hp)
    mres["extern_c_stated"] = contract
    if contract != m["expect_externc"]:
        mres["contract_mismatch"] = True
        mres["checks"].append({
            "lang": "contract", "compiler": "-", "status": "FAIL",
            "reason": ('header states extern "C"=%s, expected %s'
                       % (contract, m["expect_externc"]))})

    # Standalone C11 TUs, both compilers.
    csrc = os.path.join(rundir, "probe_%s.c" % name)
    author_probe(csrc, name, contract, cxx=False)
    for label, exe in C_COMPILERS:
        if not tools[exe]["available"]:
            mres["checks"].append({"lang": "C11", "compiler": label,
                                   "status": "SKIP", "reason": "no tool"})
            continue
        obj = os.path.join(rundir, "probe_%s_%s.o" % (name, label))
        rc, out = compile_tu(exe, CFLAGS, csrc, obj, m["includes"], log)
        mres["checks"].append({"lang": "C11", "compiler": label,
                               "status": "PASS" if rc == 0 else "FAIL",
                               "cmd": " ".join([exe] + CFLAGS +
                                               ["-c", csrc, "-o", obj]),
                               "output_tail": out.strip()[-2500:]})

    # C++17 TUs: the contract is stated by all four headers, so this is a
    # required check with the extern "C" wrapper applied.
    cxsrc = os.path.join(rundir, "probe_%s.cpp" % name)
    author_probe(cxsrc, name, contract, cxx=True)
    for label, exe in CXX_COMPILERS:
        if not tools[exe]["available"]:
            mres["checks"].append({"lang": "C++17", "compiler": label,
                                   "status": "SKIP", "reason": "no tool"})
            continue
        obj = os.path.join(rundir, "probe_%s_%s.cpp.o" % (name, label))
        rc, out = compile_tu(exe, CXXFLAGS, cxsrc, obj, m["includes"], log)
        mres["checks"].append({
            "lang": "C++17", "compiler": label,
            "status": ("PASS" if rc == 0 else "FAIL") if contract
                      else ("INFO" if rc == 0 else "INFO-FAIL"),
            "contract": "externc-required" if contract else "none",
            "cmd": " ".join([exe] + CXXFLAGS + ["-c", cxsrc, "-o", obj]),
            "output_tail": out.strip()[-2500:]})

    # extern "C" link check: compile the published implementation once with
    # gcc, then link a C++17 caller against it with both C++ compilers and
    # run the result. Missing/failed implementation fails closed.
    optional = False  # all four are required contract-stated modules
    link_ready = True
    impl_objs = []
    impl_cflags = expand_flags(m["impl_cflags"], "--cflags", log)
    for src in m["impl"]:
        sp = os.path.join(REPO, src)
        if not os.path.isfile(sp):
            link_ready = False
            mres["checks"].append({
                "lang": "C++ link", "compiler": "-", "stage": "prereq",
                "status": "SKIP" if optional else "FAIL",
                "reason": "impl %s absent (%s module)"
                          % (src, "optional" if optional else
                             "required contract-stated")})
            break
        obj = os.path.join(rundir, "impl_%d_%s.o"
                           % (len(impl_objs), os.path.basename(src)))
        rc, out = compile_tu("gcc", CFLAGS, sp, obj, m["impl_includes"],
                             log, extra=impl_cflags)
        if rc != 0:
            link_ready = False
            mres["checks"].append({
                "lang": "C++ link", "compiler": "gcc",
                "stage": "compile impl",
                "status": "SKIP" if optional else "FAIL",
                "reason": "impl compile failed: %s" % src,
                "output_tail": out.strip()[-1500:]})
            break
        impl_objs.append(obj)
    if link_ready:
        for label, exe in CXX_COMPILERS:
            if not tools[exe]["available"]:
                continue
            cxxmain = os.path.join(rundir, "linkmain_%s_%s.cpp" % (name, label))
            with open(cxxmain, "w", encoding="utf-8") as f:
                f.write("/* Authored by w47-header-check. */\n")
                f.write(LINK_MAINS[name])
            mobj = os.path.join(rundir, "linkmain_%s_%s.o" % (name, label))
            rc, out = compile_tu(exe, CXXFLAGS, cxxmain, mobj,
                                 m["includes"], log)
            if rc != 0:
                mres["checks"].append({"lang": "C++ link",
                                       "compiler": label,
                                       "status": "FAIL",
                                       "stage": "compile main",
                                       "output_tail": out[-1500:]})
                continue
            exeout = os.path.join(rundir, "linkcheck_%s_%s" % (name, label))
            libs = expand_flags(m["link_libs"], "--libs", log)
            lcmd = (NICE + [exe, mobj] + impl_objs + libs + ["-o", exeout])
            rc, out = run(lcmd, log)
            if rc != 0:
                mres["checks"].append({"lang": "C++ link",
                                       "compiler": label,
                                       "status": "FAIL",
                                       "stage": "link",
                                       "cmd": " ".join(lcmd),
                                       "output_tail": out[-2500:]})
                continue
            rrc, rout = run([exeout], log)
            mres["checks"].append({"lang": "C++ link", "compiler": label,
                                   "status": "PASS" if rrc == 0 else "FAIL",
                                   "stage": "run",
                                   "output_tail": rout.strip()[-2500:]})

    checks = mres["checks"]
    hard = [c for c in checks if c["status"] == "FAIL"]
    mres["status"] = "FAIL" if hard else "PASS"
    log.write("== %s: %s (extern \"C\" stated: %s)\n"
              % (name, mres["status"], contract))
    return mres


def main():
    os.makedirs(OUTBASE, exist_ok=True)
    rnd = "".join(random.choice(string.ascii_lowercase + string.digits)
                  for _ in range(8))
    rundir = os.path.join(OUTBASE, "run-%d-%d-%s"
                          % (int(time.time()), os.getpid(), rnd))
    os.makedirs(rundir)
    log_path = os.path.join(rundir, "verify.log")
    results_path = os.path.join(rundir, "results.json")
    log = open(log_path, "w", encoding="utf-8")

    # Tool availability (recorded; no installs).
    tools = {}
    for _, exe in C_COMPILERS + CXX_COMPILERS:
        rc, out = run([exe, "--version"], log)
        tools[exe] = {"available": rc == 0,
                      "version": out.splitlines()[0] if rc == 0 else None}

    # Frozen-input snapshot (headers + implementation sources used) and the
    # watched set (concurrent excel header, not in this test's include graph).
    frozen = {}
    for m in MODULES:
        for rel in [m["header"]] + m["impl"]:
            p = os.path.join(REPO, rel)
            if os.path.isfile(p):
                frozen[rel] = sha256(p)
    watched = {}
    for rel in WATCHED:
        p = os.path.join(REPO, rel)
        if os.path.isfile(p):
            watched[rel] = sha256(p)
        else:
            watched[rel] = None
    log.write("frozen inputs (sha256):\n")
    for k in sorted(frozen):
        log.write("  %s  %s\n" % (frozen[k], k))
    log.write("watched inputs (not in include graph; drift reported only):\n")
    for k in sorted(watched):
        log.write("  %s  %s\n" % (watched[k] or "(absent)", k))

    results = {"run_dir": rundir, "tools": tools, "frozen": frozen,
               "watched": watched, "modules": {}}
    for m in MODULES:
        results["modules"][m["name"]] = check_module(m, rundir, tools,
                                                     frozen, log)

    # Drift proof: used inputs byte-identical after the run (any drift fails
    # the run); watched inputs reported separately (non-gating here).
    drift = []
    for rel in sorted(frozen):
        p = os.path.join(REPO, rel)
        if not os.path.isfile(p) or sha256(p) != frozen[rel]:
            drift.append(rel)
    results["drift"] = drift
    log.write("frozen source drift: %s\n" % (drift if drift else "none"))
    watched_drift = []
    for rel in WATCHED:
        p = os.path.join(REPO, rel)
        now = sha256(p) if os.path.isfile(p) else None
        if now != watched[rel]:
            watched_drift.append({"path": rel, "before": watched[rel],
                                  "after": now})
    results["watched_drift"] = watched_drift
    log.write("watched drift (non-gating, not in include graph): %s\n"
              % (watched_drift if watched_drift else "none"))

    fails = [n for n, r in results["modules"].items()
             if r["status"] == "FAIL"]
    results["overall"] = "FAIL" if fails or drift else "PASS"
    with open(results_path, "w", encoding="utf-8") as f:
        json.dump(results, f, indent=2, sort_keys=True)
    log.write("overall: %s\nresults: %s\n"
              % (results["overall"], results_path))
    log.close()

    # Human summary to stdout.
    print("run dir: %s" % rundir)
    for name, r in results["modules"].items():
        det = []
        for c in r["checks"]:
            det.append("%s/%s=%s%s" % (c["lang"], c["compiler"],
                                       c["status"],
                                       "(%s)" % c["stage"]
                                       if c.get("stage") else ""))
        line = "%-20s %-5s externC=%-5s %s" % (
            name, r["status"], r.get("extern_c_stated", "-"),
            " ".join(det) if det else r.get("reason", ""))
        print(line)
        for c in r["checks"]:
            if "FAIL" in c["status"]:
                print("  %s detail (%s %s%s):\n%s"
                      % (c["status"], c["lang"], c["compiler"],
                         " " + c["stage"] if c.get("stage") else "",
                         c.get("output_tail") or c.get("reason", "")))
    print("frozen source drift: %s" % (drift if drift else "none"))
    if watched_drift:
        print("WATCHED drift (watched inputs changed concurrently; not in "
              "this test's include graph -- verdicts unaffected, re-run "
              "before quoting green for them):")
        for w in watched_drift:
            print("  %s: %s -> %s" % (w["path"], w["before"], w["after"]))
    print("overall: %s" % results["overall"])
    return 0 if results["overall"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
