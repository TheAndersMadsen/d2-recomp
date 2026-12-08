/* excel_compile_test.c — astra_wave45 focused closure for the excel
 * .txt → .bin compiler.
 *
 * HISTORY: the w45 draft compiled against a `d2r_excel_*` API. That draft
 * was superseded in-lane by the shipped `d2r_xc_*` ABI (runtime/include/
 * d2r/excel_compile.h) once the recovered per-table schemas landed
 * (docs/fleet/D2COMMON_SCHEMA.md); this file was ported to the shipped
 * ABI by the glm2-txtbin-compiler lane so the w46 build rule keeps
 * verifying the published closure.
 *
 * Asserted here, on authored fixtures (public API only, no linker env —
 * the recovered-linker real-payload sweep lives in
 * runtime/src/excel_compile_test.c):
 *   - primitive encodings: type 1 NUL pad, type 2/3/4 signed wrap,
 *     type 6/8 decimal, type 9 space-padded code, type 26 byte =
 *     offset slot + aux/8, bit = aux % 8
 *   - holes keep zero fill; no column clobbers a neighbour
 *   - absent-column classes: scalars zero, type 9 NULs, bits clear
 *   - "Expansion" first-cell rows compiled out by default; determinism;
 *     truncation and schema-geometry rejections
 *   - built-in registry geometry (36 tables, shared items schema)
 * plus the real-corpus driver mode:
 *   excel_compile_test TABLE TXT REFERENCE_BIN OUTPUT_BIN
 */
#include "d2r/excel_compile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks, g_failures;

#define CHECK(cond, ...) do {                                           \
        g_checks++;                                                     \
        if (!(cond)) {                                                  \
            g_failures++;                                               \
            printf("FAIL %s:%d: ", __func__, __LINE__);                 \
            printf(__VA_ARGS__);                                        \
            printf("\n");                                               \
        }                                                               \
    } while (0)

#ifndef XC_REPO
#define XC_REPO "."
#endif
#define TXT_DIR  XC_REPO "/build/glm2-txt-census/run-001/extract"
#define BINS_DIR XC_REPO "/build/glm2-txt-bin/run-001/bins"

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void unit_tests(void) {
    d2r_xc_col c[10];
    d2r_xc_schema s;
    const char *headers[10];
    const char *cells[10];
    d2r_xc_row row;
    d2r_xc_table tab;
    uint8_t out[64], out2[64];
    size_t len = 0, la = 0, lb = 0;
    int i;
    const uint8_t *p;

    memset(c, 0, sizeof c);
#define ADDCOL(nm, ty_, ax_, of_, wd_) \
    do { c[n].name = nm; c[n].type = (uint8_t)(ty_); \
         c[n].aux = (uint8_t)(ax_); c[n].off = (uint16_t)(of_); \
         c[n].width = (uint8_t)(wd_); n++; \
    } while (0)
    i = 0;
    (void)i;
    {
        int n = 0;
        ADDCOL("text", 1, 3, 1, 4);
        ADDCOL("long", 2, 0, 5, 4);
        ADDCOL("short", 3, 0, 9, 2);
        ADDCOL("byte", 4, 0, 11, 1);
        ADDCOL("six", 6, 0, 12, 1);
        ADDCOL("eight", 8, 0, 13, 4);
        ADDCOL("code", 9, 0, 17, 4);
        ADDCOL("bit", 26, 10, 22, 1);   /* byte 21+1, bit 2 */
        ADDCOL("clear", 26, 11, 22, 1);
        c[n].type = 0;
    }
#undef ADDCOL

    s.name = "unit";
    s.stride = 25;
    s.cols = c;
    i = 0;
    headers[i++] = "text"; headers[i++] = "long"; headers[i++] = "short";
    headers[i++] = "byte"; headers[i++] = "six"; headers[i++] = "eight";
    headers[i++] = "code"; headers[i++] = "bit"; headers[i++] = "clear";
    headers[i] = NULL;
    i = 0;
    cells[i++] = "abcdef"; cells[i++] = "4294967295"; cells[i++] = "-2";
    cells[i++] = "257"; cells[i++] = ""; cells[i++] = "010";
    cells[i++] = "xy"; cells[i++] = "1"; cells[i++] = "0";
    cells[i] = NULL;

    row.cells = cells;
    row.ncells = 9;
    tab.schema = &s;
    tab.headers = headers;
    tab.nheaders = 9;
    tab.rows = &row;
    tab.nrows = 1;

    CHECK(d2r_xc_compile(&tab, NULL, out, sizeof out, &len) == D2R_XC_OK,
          "unit compile");
    CHECK(len == 4 + 25, "len %zu", len);
    CHECK(get32(out) == 1, "count 1");
    p = out + 4;
    CHECK(p[0] == 0, "hole @0 keeps zero");
    CHECK(memcmp(p + 1, "abc\0", 4) == 0, "type 1 aux=3 truncates+NULs");
    CHECK(get32(p + 5) == 0xFFFFFFFFu, "type 2 -1 wraps");
    CHECK(p[9] == 254 && p[10] == 255, "type 3 -2 wraps");
    CHECK(p[11] == 1, "type 4 257 wraps");
    CHECK(p[12] == 0, "type 6 empty = 0");
    CHECK(get32(p + 13) == 10, "type 8 decimal 010 = 10");
    CHECK(memcmp(p + 17, "xy  ", 4) == 0, "type 9 space pad");
    CHECK(p[21] == 0 && p[22] == 4, "type 26 byte=slot+aux/8, bit=aux%%8");

    { /* absent columns keep their class defaults */
        const char *h2[] = { "text", "long", NULL };
        const char *c2[] = { "x", "5", NULL };
        row.cells = c2; row.ncells = 2;
        tab.headers = h2; tab.nheaders = 2;
        CHECK(d2r_xc_compile(&tab, NULL, out, sizeof out, &len) == D2R_XC_OK,
              "absent compile");
        CHECK(p[9] == 0 && p[10] == 0, "absent 3 = 0");
        CHECK(p[11] == 0 && p[12] == 0, "absent 4/6 = 0");
        CHECK(out[4 + 17] == 0, "absent 9 = NULs");
        CHECK(p[21] == 0 && p[22] == 0, "absent 26 = clear");
        row.cells = cells; row.ncells = 9;
        tab.headers = headers; tab.nheaders = 9;
    }

    { /* marker row filtering */
        const char *c3[] = { "Expansion", "", "", "", "", "", "", "", "",
                             NULL };
        d2r_xc_row rows3[2];
        rows3[0].cells = c3; rows3[0].ncells = 9;
        rows3[1].cells = cells; rows3[1].ncells = 9;
        tab.rows = rows3; tab.nrows = 2;
        CHECK(d2r_xc_record_count(&tab) == 1, "Expansion filtered");
        CHECK(d2r_xc_compile(&tab, NULL, out, sizeof out, &la) == D2R_XC_OK,
              "marker compile");
        CHECK(la == 4 + 25, "marker row not emitted");
        tab.rows = &row; tab.nrows = 1;
    }

    CHECK(d2r_xc_compile(&tab, NULL, out, 8, &len) == D2R_XC_ERR_TRUNCATED,
          "truncation rejected");
    {
        d2r_xc_col bad[2];
        d2r_xc_schema bs;
        memset(bad, 0, sizeof bad);
        bad[0].name = "x"; bad[0].type = 2; bad[0].off = 24;
        bad[0].width = 4;
        bs.name = "bad"; bs.stride = 25; bs.cols = bad;
        tab.schema = &bs;
        CHECK(d2r_xc_compile(&tab, NULL, out, sizeof out, &len)
              == D2R_XC_ERR_SCHEMA, "off+width past stride rejected");
        tab.schema = &s;
    }
    {
        int ra = d2r_xc_compile(&tab, NULL, out, sizeof out, &la);
        int rb = d2r_xc_compile(&tab, NULL, out2, sizeof out2, &lb);
        CHECK(ra == D2R_XC_OK && rb == D2R_XC_OK && la == lb &&
              memcmp(out, out2, la) == 0,
              "deterministic output (ra=%d rb=%d la=%zu lb=%zu)", ra, rb,
              la, lb);
    }

    CHECK(d2r_xc_schema_count() == 36, "builtin registry: 36 tables");
    CHECK(d2r_xc_schema_by_name("skills") != NULL, "builtin lookup");
    CHECK(d2r_xc_schema_by_name("misc")->cols ==
          d2r_xc_schema_by_name("armor")->cols, "items schema shared");
}

/* real-corpus driver: TABLE TXT REFERENCE_BIN OUTPUT_BIN. Public API
 * only (NULL env). Real-payload equivalence needs the recovered linker
 * wiring, carried by runtime/src/excel_compile_test.c's sweep. */
typedef struct { char *buf; char **hdr; uint16_t nhdr;
                 char ***rows; uint16_t *row_ncells; uint32_t nrows; } tsv;

static int tsv_load(tsv *t, const char *table) {
    char path[600];
    FILE *f;
    long sz;
    size_t i, n, cap;
    uint32_t nlines = 1, line = 0;
    uint16_t w = 0;
    size_t nc = 0;
    char *cellstart;

    memset(t, 0, sizeof *t);
    snprintf(path, sizeof path, TXT_DIR "/data__global__excel__%s.txt",
             table);
    f = fopen(path, "rb");
    if (f == NULL) return -1;
    if (fseek(f, 0, SEEK_END) != 0 || (sz = ftell(f)) < 0 ||
        fseek(f, 0, SEEK_SET) != 0) { fclose(f); return -1; }
    t->buf = (char *)malloc((size_t)sz + 1);
    if (t->buf == NULL) { fclose(f); return -1; }
    n = fread(t->buf, 1, (size_t)sz, f);
    fclose(f);
    t->buf[n] = '\0';
    { /* compact CRLF -> LF */
        size_t r, wr = 0;
        for (r = 0; r < n; r++) {
            if (t->buf[r] == '\r' && r + 1 < n && t->buf[r + 1] == '\n')
                continue;
            t->buf[wr++] = t->buf[r];
        }
        n = wr;
        t->buf[n] = '\0';
    }
    for (i = 0; i < n; i++) if (t->buf[i] == '\n') nlines++;
    cap = 4;
    for (i = 0; i < n; i++)
        if (t->buf[i] == '\t' || t->buf[i] == '\n') cap++;
    cap += 4;
    t->hdr = (char **)malloc(cap * sizeof *t->hdr);
    t->rows = (char ***)calloc(nlines, sizeof *t->rows);
    t->row_ncells = (uint16_t *)calloc(nlines, sizeof *t->row_ncells);
    cellstart = t->buf;
    for (i = 0; i <= n; i++) {
        int eol = (i == n) || (t->buf[i] == '\n');
        if (eol && cellstart == t->buf + i && w == 0) break;
        if (t->buf[i] == '\t' || eol) {
            t->buf[i] = '\0';
            t->hdr[nc++] = cellstart;
            cellstart = t->buf + i + 1;
            w++;
            if (eol) {
                if (line == 0) {
                    t->nhdr = w;
                } else {
                    t->rows[line - 1] = t->hdr + (nc - w);
                    t->row_ncells[line - 1] = w;
                    t->nrows = line;
                }
                line++;
                w = 0;
            }
        }
    }
    return t->nhdr ? 0 : -1;
}

static int real_corpus(int argc, char **argv) {
    const d2r_xc_schema *s = d2r_xc_schema_by_name(argv[1]);
    tsv t;
    d2r_xc_table tab;
    d2r_xc_row *rows;
    uint8_t *ref, *out;
    size_t rn = 0, out_len = 0, common, diff = 0, first = (size_t)-1;
    uint32_t r, kept;
    FILE *f, *o;
    char path[600];
    int match;

    (void)argc;
    if (s == NULL) { fprintf(stderr, "unknown table %s\n", argv[1]); return 2; }
    if (tsv_load(&t, argv[1]) != 0) { fprintf(stderr, "no txt\n"); return 2; }
    rows = (d2r_xc_row *)malloc(t.nrows * sizeof *rows);
    for (r = 0; r < t.nrows; r++) {
        rows[r].cells = (const char *const *)t.rows[r];
        rows[r].ncells = t.row_ncells[r];
    }
    tab.schema = s;
    tab.headers = (const char *const *)t.hdr;
    tab.nheaders = t.nhdr;
    tab.rows = rows;
    tab.nrows = t.nrows;
    kept = d2r_xc_record_count(&tab);
    out = (uint8_t *)calloc(4 + (size_t)kept * s->stride + 16, 1);
    if (d2r_xc_compile(&tab, NULL, out,
                       4 + (size_t)kept * s->stride + 16,
                       &out_len) != D2R_XC_OK) {
        printf("%s: compile error\n", argv[1]);
        return 1;
    }
    snprintf(path, sizeof path, BINS_DIR "/%s.bin", argv[1]);
    f = fopen(path, "rb");
    if (f == NULL) { fprintf(stderr, "no reference %s\n", path); return 2; }
    if (fseek(f, 0, SEEK_END) != 0 || (rn = (size_t)ftell(f)) == (size_t)-1 ||
        fseek(f, 0, SEEK_SET) != 0) { fclose(f); return 2; }
    ref = (uint8_t *)malloc(rn);
    if (fread(ref, 1, rn, f) != rn) { fclose(f); return 2; }
    fclose(f);
    o = fopen(argv[4], "wb");
    if (o == NULL) return 2;
    fwrite(out, 1, out_len, o);
    fclose(o);
    common = out_len < rn ? out_len : rn;
    for (size_t i = 0; i < common; i++) {
        if (out[i] != ref[i]) {
            diff++;
            if (first == (size_t)-1) first = i;
        }
    }
    match = out_len == rn && diff == 0;
    printf("%s: %s rows=%u generated=%zu reference=%zu "
           "differing_common_bytes=%zu first=%zu\n",
           argv[1], match ? "EXACT" : "MISMATCH", kept, out_len, rn, diff,
           first);
    free(out); free(rows); free(ref); free(t.buf); free(t.hdr);
    free(t.rows); free(t.row_ncells);
    return match ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 1) {
        unit_tests();
        printf("synthetic+registry: %d checks, %d failures\n", g_checks,
               g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    if (argc != 5) {
        fprintf(stderr, "usage: %s TABLE TXT REFERENCE_BIN OUTPUT_BIN\n",
                argv[0]);
        return 2;
    }
    return real_corpus(argc, argv);
}
