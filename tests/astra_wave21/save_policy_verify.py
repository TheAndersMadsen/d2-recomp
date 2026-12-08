"""Independent verification runner for the w20-save-strict opt-in item policy
(w21-save-policy-check).

Read-only with respect to runtime/: the current d2s/d2s_itemdb sources and
headers are frozen (copied + SHA256-hashed) into a unique per-run directory
under build/w21-save-policy-check/ BEFORE anything is compiled, so concurrent
fleet agents can keep editing runtime/ without changing what is tested. One
compiler per invocation (nice -n 10); pass --cc clang for the second lane as
a separate run.

Lanes and the published contract (docs/fleet/status/w20-save-strict.md,
docs/reversing/D2S.md "Opt-in item-code coverage", 2026-10-07):

    save                     d2s.c + d2s_test.c                  199 checks
    save-san                 ... under ASan+UBSan                199 checks
    itemdb-integration       d2s_itemdb_test.c -D..._INTEGRATION
                             + d2s.c                             139 checks
    itemdb-integration-san   ... under ASan+UBSan                139 checks
    itemdb-unit              d2s_itemdb.c + its test             119 checks
    policy-negative          AUTHORED negative cases below
                             (save_policy_negative.c)            NEGATIVE_CHECKS
    policy-negative-san      ... under ASan+UBSan                NEGATIVE_CHECKS

The policy-negative helper is authored C materialized only inside the run
directory (never runtime/) against the frozen public API. It adds bounded
negative cases the inherited suites do not cover, all synthetic:

  1. Callback contract: the opt-in policy requires lookup result EXACTLY 1
     (a result of 2 is rejected); the legacy path (flags=0) discards the
     result but keeps returned traits; an existing callback answering 0 is
     still "unknown"; unknown codes carry no optional fields and round trip
     byte-exact under fallback.
  2. Rejection ordering: an unknown socket parent is rejected before its
     children are looked up or read (call counter proves the child is never
     reached); fallback keeps the socket link.
  3. Fallback fidelity: unknown codes in main, corpse, mercenary and golem
     containers parse under flags=0, preserve raw code padding bytes and
     re-save byte-exact; opt-in rejects the same document.
  4. Item-db-backed integration: the REAL frozen d2s_itemdb implementation
     (authored TXT fixtures, quest trait via Equiv inheritance) drives the
     policy; opt-in accepts every known code (traits-driven fields parsed,
     byte-exact round trip) and rejects unknown/case-different codes in
     main, corpse, mercenary and golem containers, while flags=0 falls back.
  5. Argument handling: unknown flag bits, NULL output/buffer and sub-765
     lengths reject with ERR_ARG and leave the document freeable.

Any other count or a nonzero exit fails the run. Inherited counts (199,
139, 119) are asserted exactly so upstream drift is caught here.

Drift policy: frozen inputs are re-hashed after the run and MUST be
unchanged ("Frozen source drift: 0"), or the run fails (exit 1). The live
runtime/ tree is re-hashed too; a change there is reported ("live tree
drift") but does not invalidate the frozen evidence.

Writes only inside its run directory plus build/w21-save-policy-check/current-<cc>.
No runtime/, Makefile, user-save or header edits. All test data is authored
fixtures; no Blizzard bytes, no real saves, no boot/gameplay/multiplayer
claim, and no claim of full real-save compatibility.

Usage:
    python3 tests/astra_wave21/save_policy_verify.py               # gcc lane
    python3 tests/astra_wave21/save_policy_verify.py --cc clang    # clang lane
    python3 tests/astra_wave21/save_policy_verify.py --out DIR     # explicit dir

Python stdlib only.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

FROZEN_HEADERS = ("d2s.h", "d2s_itemdb.h")
FROZEN_SOURCES = ("d2s.c", "d2s_test.c", "d2s_itemdb.c", "d2s_itemdb_test.c")

# Authored negative helper: check count pinned here so any helper edit
# without updating the expectation fails the run (and vice versa).
NEGATIVE_CHECKS = 45

BASE_FLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror"]
SAN_FLAGS = ["-O1", "-g", "-fno-omit-frame-pointer", "-fsanitize=address,undefined"]

# lane -> (extra flags, compile units, expected test label, expected checks)
LANES = (
    ("save", [], ("d2s.c", "d2s_test.c"), "d2s_test", 199),
    ("save-san", SAN_FLAGS, ("d2s.c", "d2s_test.c"), "d2s_test", 199),
    ("itemdb-integration", ["-DD2R_D2S_ITEMDB_INTEGRATION"],
     ("d2s_itemdb.c", "d2s_itemdb_test.c", "d2s.c"), "d2s_itemdb_test", 139),
    ("itemdb-integration-san",
     ["-DD2R_D2S_ITEMDB_INTEGRATION"] + SAN_FLAGS,
     ("d2s_itemdb.c", "d2s_itemdb_test.c", "d2s.c"), "d2s_itemdb_test", 139),
    ("itemdb-unit", [], ("d2s_itemdb.c", "d2s_itemdb_test.c"),
     "d2s_itemdb_test", 119),
    ("policy-negative", [],
     ("d2s.c", "d2s_itemdb.c", "save_policy_negative.c"),
     "save_policy_negative", NEGATIVE_CHECKS),
    ("policy-negative-san", SAN_FLAGS,
     ("d2s.c", "d2s_itemdb.c", "save_policy_negative.c"),
     "save_policy_negative", NEGATIVE_CHECKS),
)

RUN_RE = re.compile(r"^(\S+): (\d+) checks, (\d+) failures$")
RUN_ENV = {"ASAN_OPTIONS": "detect_leaks=1", "UBSAN_OPTIONS": "halt_on_error=1"}

# ---------------------------------------------------------------------------
# Authored negative helper (C11). Compiled only inside the run directory
# against the frozen public headers; uses the public API exclusively.
# ---------------------------------------------------------------------------
NEGATIVE_C = r"""/* save_policy_negative.c — authored negative cases for the opt-in
 * unknown-item rejection policy (D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS).
 *
 * Materialized and compiled ONLY under build/w21-save-policy-check/ by
 * tests/astra_wave21/save_policy_verify.py, against frozen copies of
 * runtime/src/d2s.c + runtime/src/d2s_itemdb.c and the public headers.
 * Never part of runtime/ or any shared build target. Synthetic data only:
 * authored ItemStatCost/TXT fixtures, no Blizzard bytes, no real saves.
 *
 * Adds bounded negative coverage the inherited suites (199/139/119) do not
 * provide; see the runner header for the case list. */
#include "d2r/d2s.h"
#include "d2r/d2s_itemdb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(cond, msg)                                                     \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__);           \
            failures++;                                                      \
        }                                                                    \
    } while (0)
#define TXT(s) (d2r_d2s_txt){ s, sizeof(s) - 1 }

static d2r_d2s_stat_schema g_schema = { NULL, 0 };

/* Authored ItemStatCost fixture (synthetic ids/widths). */
static const char ISC[] =
    "Stat\tID\tCSvBits\tCSvSigned\tValShift\tSave Bits\tSave Add\tSave Param Bits\n"
    "strength\t0\t10\t0\t0\t8\t32\t0\n"
    "defense\t31\t0\t0\t0\t11\t10\t0\n"
    "durability\t72\t0\t0\t0\t9\t0\t0\n"
    "maxdurability\t73\t0\t0\t0\t8\t0\t0\n"
    "questdifficulty\t356\t0\t0\t0\t2\t0\t0\n";

/* Authored TXT fixtures. Distinct codes from the w17 suite; "deep"/"qsub"
 * exercise quest inheritance through Equiv1/Equiv2 (independent of the db
 * core, which only sees the resulting traits). */
static const char TYPES_TXT[] =
    "ItemType\tEquiv2\tCode\tEquiv1\n"
    "Quest type\t\tques\t\n"
    "Normal type\t\tnorm\t\n"
    "Quest sub\tques\tqsub\tnorm\n"
    "Deep quest\t\tdeep\tqsub\n";
static const char ARMOR_TXT[] =
    "name\tcode\tstackable\ttype\ttype2\n"
    "Authored plate\tar1\t0\tnorm\t\n";
static const char WEAPONS_TXT[] =
    "name\tcode\tstackable\ttype\ttype2\n"
    "Authored sword\twp1\t1\tnorm\t\n"
    "Authored club\twp0\t\tnorm\t\n";
static const char MISC_TXT[] =
    "name\tcode\tstackable\ttype\ttype2\n"
    "Authored tome\ttbk\t1\tnorm\t\n"
    "Deep quest bit\tqit\t0\tdeep\t\n"
    "Sub quest bit\tqn2\t0\tnorm\tqsub\n"
    "Plain bit\tpln\t0\tnorm\t";

/* Item pool for authored documents; parsed documents own heap copies and
 * are released with d2r_d2s_free, authored ones are never freed. */
static d2r_d2s_item pool[16];
static unsigned pool_n;
static d2r_d2s_stat g_stat = { 0, 123 };

static d2r_d2s_item *new_item(const char *code)
{
    d2r_d2s_item *it;
    if (pool_n >= sizeof(pool) / sizeof(pool[0]))
        abort();
    it = &pool[pool_n++];
    memset(it, 0, sizeof(*it));
    it->socket_of = 0xFFFFFFFFu;
    it->version = 101;
    it->quality = D2R_D2S_Q_NORMAL;
    it->ilvl = 1;
    strcpy(it->code, code); /* fixture codes are <= 4 chars */
    return it;
}

static void base_doc(d2r_d2s_doc *doc)
{
    memset(doc, 0, sizeof(*doc));
    doc->hdr.magic = 0xAA55AA55u;
    doc->hdr.version = D2R_D2S_VERSION;
    memcpy(doc->hdr.npc_tag, "w4", 2);
    doc->hdr.status = 0x20;      /* expansion: merc + golem containers */
    doc->hdr.merc_seed = 0x1234; /* nonzero: merc list present */
    doc->stat_count = 1;
    doc->stats = &g_stat;
}

static uint8_t *serialize(const d2r_d2s_doc *doc, size_t *len)
{
    size_t written = 0;
    uint8_t *buf;
    if (d2r_d2s_measure(doc, &g_schema, len) != D2R_D2S_OK)
        abort();
    buf = malloc(*len ? *len : 1);
    if (!buf)
        abort();
    if (d2r_d2s_save(doc, &g_schema, buf, *len, &written) != D2R_D2S_OK ||
        written != *len || d2r_d2s_fix_checksum(buf, *len) != D2R_D2S_OK)
        abort();
    return buf;
}

static int resave_matches(const d2r_d2s_doc *doc, const uint8_t *buf, size_t len)
{
    size_t n = 0, written = 0;
    uint8_t *out;
    int same;
    if (d2r_d2s_measure(doc, &g_schema, &n) != D2R_D2S_OK || n != len)
        return 0;
    out = malloc(n ? n : 1);
    if (!out)
        abort();
    if (d2r_d2s_save(doc, &g_schema, out, n, &written) != D2R_D2S_OK ||
        written != len || d2r_d2s_fix_checksum(out, n) != D2R_D2S_OK) {
        free(out);
        return 0;
    }
    same = memcmp(out, buf, len) == 0;
    free(out);
    return same;
}

/* Contract probe: a code acknowledged with a result that is NOT exactly 1,
 * plus an explicit-0 unknown. Counts every invocation. */
static unsigned two_calls;
static int two_lookup(void *ud, const char code[5], d2r_d2s_item_traits *out)
{
    (void)ud;
    two_calls++;
    memset(out, 0, sizeof(*out));
    if (strcmp(code, "aaaa") == 0) {
        out->weapon = 1;
        return 2; /* claimed known with a non-1 result */
    }
    return 0;
}

/* Ordering probe: recognizes only "cccc", counts invocations. */
static unsigned order_calls;
static int order_lookup(void *ud, const char code[5], d2r_d2s_item_traits *out)
{
    (void)ud;
    order_calls++;
    memset(out, 0, sizeof(*out));
    return strcmp(code, "cccc") == 0;
}

/* 1. Callback result contract. */
static void test_callback_result_contract(void)
{
    const unsigned reject = D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS;
    d2r_d2s_item_db db = { NULL, two_lookup };
    d2r_d2s_doc doc, back = { 0 };
    d2r_d2s_item *items;
    uint8_t *buf;
    size_t len;

    pool_n = 0;
    base_doc(&doc);
    items = pool + pool_n;
    {
        d2r_d2s_item *it = new_item("aaaa");
        it->has_durability = 1;
        it->max_durability = 27;
        it->durability = 11;
    }
    doc.items = items;
    doc.item_count = 1;
    buf = serialize(&doc, &len);

    two_calls = 0;
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, reject, &back) ==
          D2R_D2S_ERR_UNKNOWN_ITEM,
          "contract: non-1 lookup result rejected under opt-in policy");
    CHECK(two_calls == 1, "contract: exactly one lookup before rejection");
    CHECK(back.item_count == 0 && !back.items,
          "contract: rejected record not appended");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, 0, &back) == 0,
          "contract: legacy path ignores the callback result");
    CHECK(back.item_count == 1 && back.items &&
          back.items[0].has_durability &&
          back.items[0].max_durability == 27 &&
          back.items[0].durability == 11,
          "contract: legacy path keeps returned traits");
    d2r_d2s_free(&back);
    d2r_d2s_free(&back); /* a reset document is safe to free twice */
    free(buf);

    /* An existing callback answering 0 is still unknown for the policy. */
    pool_n = 0;
    base_doc(&doc);
    items = pool + pool_n;
    (void)new_item("bbbb");
    doc.items = items;
    doc.item_count = 1;
    buf = serialize(&doc, &len);
    two_calls = 0;
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 0, reject, &back) ==
          D2R_D2S_ERR_UNKNOWN_ITEM,
          "contract: explicit 0 rejected in lenient mode too");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 0, 0, &back) == 0,
          "contract: legacy fallback parses explicit-0 unknown");
    CHECK(back.item_count == 1 && back.items &&
          !back.items[0].has_durability && !back.items[0].has_defense &&
          strcmp(back.items[0].code, "bbbb") == 0,
          "contract: fallback unknown code has no optional fields");
    CHECK(resave_matches(&back, buf, len),
          "contract: fallback unknown code round trips byte-exact");
    d2r_d2s_free(&back);
    free(buf);
}

/* 2. Rejection ordering: children are not consumed after an unknown parent. */
static void test_rejection_ordering(void)
{
    const unsigned reject = D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS;
    d2r_d2s_item_db db = { NULL, order_lookup };
    d2r_d2s_doc doc, back = { 0 };
    d2r_d2s_item *items;
    uint8_t *buf;
    size_t len;

    pool_n = 0;
    base_doc(&doc);
    items = pool + pool_n;
    {
        d2r_d2s_item *parent = new_item("bbbb");
        parent->socketed = 1;
        parent->total_sockets = 1;
        parent->sockets_filled = 1;
        (void)new_item("cccc"); /* simple socket child, known code */
    }
    doc.items = items;
    doc.item_count = 2;
    buf = serialize(&doc, &len);

    order_calls = 0;
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, reject, &back) ==
          D2R_D2S_ERR_UNKNOWN_ITEM,
          "ordering: unknown socket parent rejected");
    CHECK(order_calls == 1,
          "ordering: socket child never looked up after parent rejection");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, 0, &back) == 0,
          "ordering: legacy fallback parses parent and child");
    CHECK(back.item_count == 2 && back.items &&
          back.items[1].socket_of == 0 &&
          strcmp(back.items[1].code, "cccc") == 0,
          "ordering: fallback keeps the socket link");
    d2r_d2s_free(&back);
    free(buf);
}

/* 3. Fallback fidelity with unknown codes in every container. */
static void test_container_fallback(void)
{
    const unsigned reject = D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS;
    d2r_d2s_item_db db = { NULL, two_lookup }; /* knows nothing used here */
    d2r_d2s_doc doc, back = { 0 };
    uint8_t *buf;
    size_t len;

    pool_n = 0;
    base_doc(&doc);
    {
        d2r_d2s_item *m = new_item("zz");
        m->code_raw[0] = 'z';
        m->code_raw[1] = 'z';
        m->code_raw[2] = ' ';
        m->code_raw[3] = 0x01; /* odd padding byte, still spells "zz" */
        doc.items = m;
        doc.item_count = 1;
    }
    {
        d2r_d2s_item *c = new_item("ww");
        c->simple = 1;
        doc.corpse_count = 1;
        doc.corpse_items = c;
        doc.corpse_item_count = 1;
    }
    {
        d2r_d2s_item *v = new_item("yy");
        v->simple = 1;
        doc.merc_items = v;
        doc.merc_item_count = 1;
    }
    {
        d2r_d2s_item *g = new_item("gx");
        g->simple = 1;
        doc.has_golem = 1;
        doc.golem_items = g;
        doc.golem_item_count = 1;
    }
    buf = serialize(&doc, &len);

    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, 0, &back) == 0,
          "containers: legacy fallback parses unknown in every container");
    CHECK(back.item_count == 1 && back.corpse_item_count == 1 &&
          back.merc_item_count == 1 && back.golem_item_count == 1,
          "containers: all four containers populated");
    CHECK(back.items && back.items[0].code_raw[3] == 0x01,
          "containers: unknown code padding bytes preserved");
    CHECK(resave_matches(&back, buf, len),
          "containers: fallback re-save is byte-exact");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, reject, &back) ==
          D2R_D2S_ERR_UNKNOWN_ITEM,
          "containers: opt-in rejects the same document");
    d2r_d2s_free(&back);
    free(buf);
}

/* 4. Policy driven by the real frozen item-db implementation. */
static void test_itemdb_policy(void)
{
    const unsigned reject = D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS;
    d2r_d2s_itemdb *db = NULL;
    d2r_d2s_item_db view;
    d2r_d2s_doc doc, back = { 0 };
    d2r_d2s_item *items, *plain;
    uint8_t *buf, *buf2;
    size_t len, len2;
    int i;

    CHECK(d2r_d2s_itemdb_create(TXT(ARMOR_TXT), TXT(WEAPONS_TXT),
                                TXT(MISC_TXT), TXT(TYPES_TXT), &db) ==
          D2R_D2S_OK,
          "itemdb: authored fixture tables load");
    if (!db) {
        CHECK(d2r_d2s_itemdb_count(db) == 7, "itemdb: seven fixture codes");
        return;
    }
    CHECK(d2r_d2s_itemdb_count(db) == 7, "itemdb: seven fixture codes");
    view = d2r_d2s_itemdb_view(db);

    /* Every container, every trait, all codes known to the db. */
    pool_n = 0;
    base_doc(&doc);
    items = pool + pool_n;
    {
        d2r_d2s_item *armor = new_item("ar1");
        armor->has_defense = 1;
        armor->defense = 137;
        armor->has_durability = 1;
        armor->max_durability = 27;
        armor->durability = 19;
        armor->socketed = 1;
        armor->total_sockets = 1;
        armor->sockets_filled = 1;
        {
            d2r_d2s_item *child = new_item("tbk");
            child->simple = 1; /* compact records carry no trait fields */
        }
        {
            d2r_d2s_item *w = new_item("wp1");
            w->has_durability = 1;
            w->max_durability = 32;
            w->durability = 11;
            w->has_quantity = 1;
            w->quantity = 177;
        }
        {
            d2r_d2s_item *q = new_item("qit");
            q->simple = 1;
            q->has_quest_diff = 1;
            q->quest_diff = 2;
        }
        plain = new_item("pln"); /* extended, no optional fields */
    }
    doc.items = items;
    doc.item_count = 5;
    {
        d2r_d2s_item *c = new_item("qn2");
        c->has_quest_diff = 1;
        c->quest_diff = 1;
        doc.corpse_count = 1;
        doc.corpse_items = c;
        doc.corpse_item_count = 1;
    }
    {
        d2r_d2s_item *m = new_item("wp0");
        m->has_durability = 1; /* max 0: current durability absent */
        doc.merc_items = m;
        doc.merc_item_count = 1;
    }
    {
        d2r_d2s_item *g = new_item("tbk");
        g->has_tome = 1;
        g->tome_bits = 7;
        g->has_quantity = 1;
        g->quantity = 9;
        doc.has_golem = 1;
        doc.golem_items = g;
        doc.golem_item_count = 1;
    }
    buf = serialize(&doc, &len);

    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &view, 1, reject, &back) == 0,
          "itemdb: opt-in accepts every code the database knows");
    CHECK(back.item_count == 5 && back.corpse_item_count == 1 &&
          back.merc_item_count == 1 && back.golem_item_count == 1,
          "itemdb: container counts preserved");
    CHECK(back.items && back.items[0].has_defense &&
          back.items[0].defense == 137 &&
          back.items[0].max_durability == 27 &&
          back.items[0].durability == 19,
          "itemdb: armor trait fields parsed");
    CHECK(back.item_count == 5 && back.items[1].socket_of == 0 &&
          strcmp(back.items[1].code, "tbk") == 0,
          "itemdb: socket child recognized");
    CHECK(back.items[2].has_quantity && back.items[2].quantity == 177 &&
          back.items[2].durability == 11,
          "itemdb: weapon stackable traits parsed");
    CHECK(back.items[3].simple && back.items[3].has_quest_diff &&
          back.items[3].quest_diff == 2,
          "itemdb: inherited quest trait parsed (Equiv1 chain)");
    CHECK(back.corpse_items && back.corpse_items[0].has_quest_diff &&
          back.corpse_items[0].quest_diff == 1,
          "itemdb: corpse quest trait parsed (Equiv2)");
    CHECK(back.merc_items && back.merc_items[0].has_durability &&
          back.merc_items[0].max_durability == 0 &&
          !back.merc_items[0].has_quantity,
          "itemdb: zero max durability skips current durability");
    CHECK(back.golem_items && back.golem_items[0].has_tome &&
          back.golem_items[0].tome_bits == 7 &&
          back.golem_items[0].quantity == 9,
          "itemdb: golem tome traits parsed");
    CHECK(resave_matches(&back, buf, len),
          "itemdb: opt-in round trip is byte-exact");
    d2r_d2s_free(&back);
    free(buf);

    /* Swap one plain main code for an unknown one: policy rejects, legacy
     * fallback preserves the record byte-exactly. */
    strcpy(plain->code, "nope");
    buf2 = serialize(&doc, &len2);
    CHECK(d2r_d2s_parse_ex(buf2, len2, &g_schema, &view, 1, reject, &back) ==
          D2R_D2S_ERR_UNKNOWN_ITEM,
          "itemdb: unknown main code rejected");
    d2r_d2s_free(&back);
    CHECK(d2r_d2s_parse_ex(buf2, len2, &g_schema, &view, 1, 0, &back) == 0,
          "itemdb: legacy fallback tolerates the unknown code");
    CHECK(resave_matches(&back, buf2, len2),
          "itemdb: fallback unknown code round trip byte-exact");
    d2r_d2s_free(&back);
    free(buf2);

    /* Codes are case-sensitive in the db. */
    strcpy(plain->code, "AR1");
    buf2 = serialize(&doc, &len2);
    CHECK(d2r_d2s_parse_ex(buf2, len2, &g_schema, &view, 1, reject, &back) ==
          D2R_D2S_ERR_UNKNOWN_ITEM,
          "itemdb: case-different code rejected");
    d2r_d2s_free(&back);
    free(buf2);

    /* Walk one unknown through main -> corpse -> merc -> golem. */
    pool_n = 0;
    base_doc(&doc);
    items = pool + pool_n;
    (void)new_item("nope");
    doc.items = items;
    doc.item_count = 1;
    {
        d2r_d2s_item *c = new_item("nope");
        c->simple = 1;
        doc.corpse_count = 1;
        doc.corpse_items = c;
        doc.corpse_item_count = 1;
    }
    {
        d2r_d2s_item *m = new_item("nope");
        m->simple = 1;
        doc.merc_items = m;
        doc.merc_item_count = 1;
    }
    {
        d2r_d2s_item *g = new_item("nope");
        g->simple = 1;
        doc.has_golem = 1;
        doc.golem_items = g;
        doc.golem_item_count = 1;
    }
    buf2 = serialize(&doc, &len2);
    CHECK(d2r_d2s_parse_ex(buf2, len2, &g_schema, &view, 1, 0, &back) == 0,
          "itemdb: all-unknown simple fallback parses");
    CHECK(resave_matches(&back, buf2, len2),
          "itemdb: all-unknown simple fallback byte-exact");
    d2r_d2s_free(&back);
    for (i = 0; i < 4; i++) {
        free(buf2);
        buf2 = serialize(&doc, &len2);
        CHECK(d2r_d2s_parse_ex(buf2, len2, &g_schema, &view, 1, reject,
                               &back) == D2R_D2S_ERR_UNKNOWN_ITEM,
              i == 0 ? "itemdb: unknown rejected in main"
              : i == 1 ? "itemdb: unknown rejected in corpse"
              : i == 2 ? "itemdb: unknown rejected in merc"
                       : "itemdb: unknown rejected in golem");
        d2r_d2s_free(&back);
        if (i == 0)
            strcpy(items[0].code, "pln");
        else if (i == 1)
            strcpy(doc.corpse_items[0].code, "pln");
        else if (i == 2)
            strcpy(doc.merc_items[0].code, "pln");
    }
    free(buf2);

    d2r_d2s_itemdb_free(db);
}

/* 5. Argument handling. */
static void test_argument_handling(void)
{
    const unsigned reject = D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS;
    d2r_d2s_item_db db = { NULL, two_lookup };
    d2r_d2s_doc doc, back = { 0 };
    uint8_t *buf;
    size_t len;

    pool_n = 0;
    base_doc(&doc);
    doc.items = pool + pool_n;
    {
        d2r_d2s_item *m = new_item("zz");
        m->simple = 1;
    }
    doc.item_count = 1;
    buf = serialize(&doc, &len);

    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, reject | 0x2u,
                           &back) == D2R_D2S_ERR_ARG,
          "args: unknown flag bit rejected");
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, 0x80000000u,
                           &back) == D2R_D2S_ERR_ARG,
          "args: high flag bit rejected");
    d2r_d2s_free(&back);
    d2r_d2s_free(&back); /* ERR_ARG output stays freeable */
    CHECK(d2r_d2s_parse_ex(buf, len, &g_schema, &db, 1, reject, NULL) ==
          D2R_D2S_ERR_ARG,
          "args: NULL output rejected");
    CHECK(d2r_d2s_parse_ex(NULL, len, &g_schema, &db, 1, reject, &back) ==
          D2R_D2S_ERR_ARG,
          "args: NULL buffer rejected");
    CHECK(d2r_d2s_parse_ex(buf, 100, &g_schema, &db, 1, reject, &back) ==
          D2R_D2S_ERR_ARG,
          "args: below the 765-byte minimum rejected");
    d2r_d2s_free(&back);
    free(buf);
}

int main(void)
{
    d2r_d2s_stat_def *defs = NULL;
    uint32_t count = 0;

    if (d2r_d2s_schema_from_isc(ISC, sizeof(ISC) - 1, &defs, &count) !=
        D2R_D2S_OK)
        return 2;
    g_schema.defs = defs;
    g_schema.count = count;

    test_callback_result_contract();
    test_rejection_ordering();
    test_container_fallback();
    test_itemdb_policy();
    test_argument_handling();

    free(defs);
    printf("save_policy_negative: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
"""


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def shell(cmd: list[str]) -> str:
    return " ".join(shlex.quote(c) for c in cmd)


class Runner:
    def __init__(self, cc: str, out: Path):
        self.cc = cc
        self.out = out
        self.lines: list[str] = []
        self.results: list[dict] = []

    def say(self, text: str = "") -> None:
        print(text, flush=True)
        self.lines.append(text)

    def live_inputs(self) -> dict[str, str]:
        spec: dict[str, str] = {}
        for name in FROZEN_HEADERS:
            spec[f"runtime/include/d2r/{name}"] = sha256(
                REPO / "runtime/include/d2r" / name)
        for name in FROZEN_SOURCES:
            spec[f"runtime/src/{name}"] = sha256(REPO / "runtime/src" / name)
        return spec

    def freeze(self) -> dict[str, str]:
        (self.out / "include/d2r").mkdir(parents=True)
        (self.out / "src").mkdir()
        for name in FROZEN_HEADERS:
            shutil.copyfile(REPO / "runtime/include/d2r" / name,
                            self.out / "include/d2r" / name)
        for name in FROZEN_SOURCES:
            shutil.copyfile(REPO / "runtime/src" / name, self.out / "src" / name)
        (self.out / "save_policy_negative.c").write_text(NEGATIVE_C)
        rels = [f"src/{n}" for n in FROZEN_SOURCES]
        rels += [f"include/d2r/{n}" for n in FROZEN_HEADERS]
        rels.append("save_policy_negative.c")
        manifest = {r: sha256(self.out / r) for r in rels}
        (self.out / "inputs.sha256").write_text(
            "".join(f"{h}  {r}\n" for r, h in sorted(manifest.items())))
        (self.out / "inputs.json").write_text(json.dumps({
            "frozen": manifest,
            "live_at_freeze": self.live_inputs(),
            "cc": self.cc,
            "negative_checks_expected": NEGATIVE_CHECKS,
        }, indent=2) + "\n")
        return manifest

    def drift(self, frozen: dict[str, str]) -> bool:
        bad = False
        self_drift = [r for r, h in frozen.items()
                      if not (self.out / r).exists()
                      or sha256(self.out / r) != h]
        if self_drift:
            bad = True
            self.say("FROZEN SOURCE DRIFT (run dir changed during verification):")
            for r in self_drift:
                self.say(f"  {r}")
        else:
            self.say("Frozen source drift: 0")
        live_now = self.live_inputs()
        moved = {p: (h, live_now.get(p)) for p, h in
                 json.loads(
                     (self.out / "inputs.json").read_text())["live_at_freeze"].items()
                 if live_now.get(p) != h}
        if moved:
            self.say("live tree drift (runtime/ changed after freeze; "
                     "frozen evidence stands, hashes above no longer "
                     "describe the tree):")
            for p, (was, now) in sorted(moved.items()):
                self.say(f"  {p}: {was[:12]} -> {(now or 'gone')[:12]}")
        (self.out / "drift.json").write_text(json.dumps({
            "frozen_drift": self_drift,
            "live_drift": sorted(moved),
        }, indent=2) + "\n")
        return bad

    def lane(self, mode: str, extra: list[str], units: tuple[str, ...],
             label: str, expect: int) -> bool:
        binary = self.out / f"{mode}-{self.cc}"
        if binary.exists():  # single-use, never replace evidence binaries
            self.say(f"REFUSING: {binary} already exists")
            return False
        cmd = ["nice", "-n", "10", self.cc, *BASE_FLAGS, *extra,
               "-I" + str(self.out / "include")]
        for u in units:
            if u == "save_policy_negative.c":
                cmd.append(str(self.out / u))
            else:
                cmd.append(str(self.out / "src" / u))
        cmd += ["-o", str(binary)]
        self.say(f"$ {shell(cmd)}")
        proc = subprocess.run(cmd, cwd=REPO, text=True, capture_output=True)
        if proc.stdout:
            self.say(proc.stdout.rstrip())
        if proc.stderr:
            self.say(proc.stderr.rstrip())
        if proc.returncode != 0:
            self.say(f"BUILD FAILED ({mode}, exit {proc.returncode})")
            return False
        env = dict(os.environ, **RUN_ENV)
        run = subprocess.run([str(binary)], env=env, text=True,
                             capture_output=True)
        if run.stdout:
            self.say(run.stdout.rstrip())
        if run.stderr:
            self.say("stderr: " + run.stderr.rstrip())
        ok = run.returncode == 0
        matches = [RUN_RE.match(l) for l in run.stdout.splitlines()]
        matches = [m for m in matches if m]
        if not matches:
            self.say(f"COUNT FAIL ({mode}): no 'N checks, M failures' line")
            ok = False
        for m in matches:
            name, n_checks, n_failures = m.group(1), int(m.group(2)), int(m.group(3))
            if name != label or n_checks != expect or n_failures != 0:
                self.say(f"COUNT FAIL ({mode}): got {name} {n_checks} checks, "
                         f"{n_failures} failures; want {label} {expect} "
                         f"checks, 0")
                ok = False
        self.results.append({
            "lane": mode, "command": cmd, "exit": run.returncode,
            "binary_sha256": sha256(binary),
            "stdout": run.stdout, "stderr": run.stderr,
        })
        (self.out / "results.json").write_text(
            json.dumps(self.results, indent=2) + "\n")
        return ok


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cc", default="gcc", choices=("gcc", "clang"),
                    help="one compiler per run (default: gcc)")
    ap.add_argument("--out", type=Path, default=None,
                    help="explicit new run directory (default: unique under "
                         "build/w21-save-policy-check/)")
    args = ap.parse_args()

    if shutil.which(args.cc) is None:
        print(f"no {args.cc} on PATH", file=sys.stderr)
        return 3
    for rel in ("runtime/src/d2s.c", "runtime/src/d2s_itemdb.c",
                "runtime/include/d2r/d2s.h",
                "runtime/include/d2r/d2s_itemdb.h"):
        if not (REPO / rel).is_file():
            print(f"missing {rel}", file=sys.stderr)
            return 3

    out = args.out
    if out is None:
        stamp = time.strftime("%Y%m%dT%H%M%S")
        out = (REPO / "build/w21-save-policy-check" /
               f"run-{stamp}-{os.getpid()}")
    else:
        out = out if out.is_absolute() else REPO / out
    if out.exists():
        print(f"REFUSING: {out} already exists (unique per-run dirs only)",
              file=sys.stderr)
        return 3

    r = Runner(args.cc, out)
    r.say(f"# save_policy_verify cc={args.cc} run={out}")
    frozen = r.freeze()
    r.say("frozen inputs (sha256):")
    for rel, h in sorted(frozen.items()):
        r.say(f"  {h}  {rel}")

    ok = True
    for mode, extra, units, label, expect in LANES:
        ok = r.lane(mode, extra, units, label, expect) and ok

    if r.drift(frozen):
        ok = False

    (r.out / "verify.log").write_text("\n".join(r.lines) + "\n")
    marker = REPO / "build/w21-save-policy-check" / f"current-{args.cc}"
    marker.parent.mkdir(parents=True, exist_ok=True)
    marker.write_text(str(out) + "\n")
    r.say(f"run dir: {out}")
    if not ok:
        r.say("VERIFY: FAILED")
        return 1
    r.say("VERIFY: PASS (save 199 / itemdb-integration 139 / itemdb-unit 119 "
          f"/ policy-negative {NEGATIVE_CHECKS}, 0 failures)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
