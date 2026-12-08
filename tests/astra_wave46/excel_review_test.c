/* Authored actual-API review cases. No game assets or mirrored compiler. */
#include "d2r/excel_compile.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int compile(const d2r_excel_schema *s, const char *text,
                   const d2r_excel_callbacks *cb, d2r_excel_bin *b,
                   d2r_excel_error *e) {
    return d2r_excel_compile(s, text, strlen(text), cb, b, e);
}
static void bytes(d2r_excel_bin *b, const unsigned char *expected, size_t n) {
    assert(b->data && b->count == 1 && b->size == n + 4);
    assert(b->data[0] == 1 && !b->data[1] && !b->data[2] && !b->data[3]);
    assert(!memcmp(b->data + 4, expected, n));
    d2r_excel_bin_free(b);
    assert(!b->data && !b->size && !b->count);
}
static void absent_widths(void) {
    /* A real primitive supplies nonzero bytes so excessive default writes
     * cannot hide inside the compiler's zero-initialized record. */
    static const struct {
        unsigned type, auxiliary;
        unsigned char expected[8];
    } cases[] = {
        {1, 3, {0xff,0,0xff,0xff,0xff,0xff,0xff,0xff}},
        {2, 0, {0xff,0,0,0,0,0xff,0xff,0xff}},
        {3, 0, {0xff,0,0,0xff,0xff,0xff,0xff,0xff}},
        {4, 0, {0xff,0,0xff,0xff,0xff,0xff,0xff,0xff}},
        {6, 0, {0xff,0,0xff,0xff,0xff,0xff,0xff,0xff}},
        {8, 0, {0xff,0,0,0,0,0xff,0xff,0xff}},
        {9, 0, {0xff,0,0,0,0,0xff,0xff,0xff}},
        {10,0, {0xff,0,0,0,0,0xff,0xff,0xff}},
        {17,0, {0xff,0,0,0xff,0xff,0xff,0xff,0xff}},
        {22,0, {0xff,0,0,0xff,0xff,0xff,0xff,0xff}},
        {26,9, {0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff}}
    };
    d2r_excel_column c[] = {{"a",2,0,0,0},{"b",2,0,4,0},{"absent",1,0,1,0}};
    d2r_excel_schema s = {c,3,8};
    d2r_excel_bin b;
    for (size_t i=0; i<sizeof(cases)/sizeof(*cases); ++i) {
        c[2].type=cases[i].type; c[2].auxiliary=cases[i].auxiliary;
        assert(!compile(&s,"a\tb\n-1\t-1",NULL,&b,NULL));
        bytes(&b,cases[i].expected,8);
    }
    static const struct { unsigned type; unsigned char expected[8]; } ones[] = {
        {13,{0x44,0xff,0x22,0x11,0x44,0x33,0x22,0x11}},
        {15,{0x44,0xff,0xff,0x11,0x44,0x33,0x22,0x11}},
        {19,{0x44,0xff,0xff,0xff,0xff,0x33,0x22,0x11}},
        {20,{0x44,0xff,0xff,0x11,0x44,0x33,0x22,0x11}},
        {21,{0x44,0xff,0x22,0x11,0x44,0x33,0x22,0x11}}
    };
    for (size_t i=0; i<sizeof(ones)/sizeof(*ones); ++i) {
        c[2].type=ones[i].type; c[2].auxiliary=0;
        assert(!compile(&s,"a\tb\n287454020\t287454020",NULL,&b,NULL));
        bytes(&b,ones[i].expected,8);
    }
    puts("PASS: 16 missing-type widths with nonzero overlapping sentinels");
}

typedef struct events {
    unsigned regs, lookups, filters, fail_at;
    char trace[64]; size_t used;
} events;
static int reg(void *context, const d2r_excel_column *c, uint32_t row,
               const char *cell, uint32_t *value) {
    events *e=context;
    assert(!e->lookups && row<2 && cell && strlen(cell)==1);
    assert(c->link==7 || c->link==8);
    assert(e->used+3<sizeof(e->trace));
    e->trace[e->used++]=c->name[0];
    e->trace[e->used++]=cell[0];
    e->trace[e->used++]=(char)('0'+row); e->trace[e->used]=0;
    ++e->regs; *value=0x1234;
    return e->fail_at && e->regs==e->fail_at;
}
static int resolve(void *context, const d2r_excel_column *c,
                   const char *cell, uint32_t *value) {
    events *e=context;
    assert(c->type==20 && cell && e->regs==4);
    ++e->lookups; *value=0x5678; return 0;
}
static int filter(void *context, const char *const *cells, size_t count) {
    events *e=context;
    assert(count==4 && cells && !e->regs && !e->lookups);
    ++e->filters; return !strcmp(cells[0],"omit");
}
static void pass_order(void) {
    d2r_excel_column c[] = {
        {"A",17,0,0,7},{"B",17,0,2,8},{"ref",20,0,4,7}
    };
    d2r_excel_schema s={c,3,6};
    events e={0};
    d2r_excel_callbacks cb={0};
    cb.context=&e; cb.register_link=reg; cb.resolve_link=resolve; cb.filter_row=filter;
    d2r_excel_bin b;
    assert(!compile(&s,"key\tB\tref\tA\nExpansion\tx\tx\tx\nkeep\tb\tx\ta\nomit\tx\tx\tx\nkeep\td\tx\tc",&cb,&b,NULL));
    assert(e.filters==3 && e.regs==4 && e.lookups==2);
    assert(!strcmp(e.trace,"Aa0Bb0Ac1Bd1"));
    static const unsigned char expected[]={2,0,0,0,0x34,0x12,0x34,0x12,0x78,0x56,0x34,0x12,0x34,0x12,0x78,0x56};
    assert(b.size==sizeof(expected) && !memcmp(b.data,expected,sizeof(expected)));
    d2r_excel_bin_free(&b);
    /* Registration is descriptor-later but writes first; primitive wins. */
    d2r_excel_column overlap[]={{"seed",3,0,0,0},{"A",17,0,0,7}};
    s=(d2r_excel_schema){overlap,2,2}; e=(events){0}; cb.filter_row=NULL;
    assert(!compile(&s,"seed\tA\n43981\ta",&cb,&b,NULL));
    static const unsigned char primitive_wins[]={0xcd,0xab};
    bytes(&b,primitive_wins,2);
    assert(e.regs==1);
    assert(!compile(&s,"A\na",&cb,&b,NULL));
    static const unsigned char missing_wins[]={0,0};
    bytes(&b,missing_wins,2);
    puts("OBSERVED: register Aa0 Bb0 Ac1 Bd1 before lookups; later-pass primitive/default overwrites registration");
}
static void failures(void) {
    d2r_excel_column c[]={{"n",2,0,2,0},{"A",17,0,0,7}};
    d2r_excel_schema s={c,2,6};
    events e={0}; d2r_excel_callbacks cb={0}; cb.context=&e; cb.register_link=reg;
    d2r_excel_bin b; d2r_excel_error error;
    assert(compile(&s,"n\tA\nExpansion\tx\n1\ta\nbad\tb",&cb,&b,&error)==D2R_EXCEL_NUMBER);
    assert(!b.data && !b.size && !b.count && e.regs==2);
    assert(error.status==D2R_EXCEL_NUMBER && error.row==2 && error.column==0);
    e=(events){0}; e.fail_at=2;
    assert(compile(&s,"n\tA\n1\ta\n2\tb",&cb,&b,&error)==D2R_EXCEL_CALLBACK);
    assert(!b.data && !b.size && !b.count && e.regs==2);
    assert(error.row==1 && error.column==1);
    /* Schema rejection must precede registration even if header is absent. */
    c[0].type=25; e=(events){0};
    assert(compile(&s,"A\na",&cb,&b,&error)==D2R_EXCEL_UNSUPPORTED);
    assert(!b.data && !e.regs);
    puts("PASS: failure discards bin, retains earlier callback effects; source-row error index survives filtering");
}
static int override(void *context, const d2r_excel_column *c, uint8_t *field, size_t width) {
    unsigned *calls=context; ++*calls;
    assert(c->type==26 && width==1);
    *field=0xff; return 0;
}
static void boundaries(void) {
    /* String terminator and high bit exactly at end of separate rows. */
    const d2r_excel_column c[]={{"s",1,2,0,0},{"seed",4,0,3,0},{"bit",26,31,0,0}};
    const d2r_excel_schema s={c,3,4}; d2r_excel_bin b;
    assert(!compile(&s,"s\tseed\tbit\nlong\t255\t0\nx\t1\t1",NULL,&b,NULL));
    static const unsigned char expected[]={2,0,0,0,'l','o',0,127,'x',0,0,129};
    assert(b.size==sizeof(expected) && !memcmp(b.data,expected,sizeof(expected)));
    d2r_excel_bin_free(&b);
    unsigned calls=0; d2r_excel_callbacks cb={0}; cb.context=&calls; cb.missing=override;
    assert(!compile(&s,"s\tseed\nx\t1",&cb,&b,NULL));
    static const unsigned char masked[]={ 'x',0,0,129 };
    bytes(&b,masked,4); assert(calls==1);
    puts("PASS: exact-end string/bit writes, row isolation, missing-bit override mask");
}
static void parser_profile(void) {
    const d2r_excel_column c={"x",1,2,0,0};
    const d2r_excel_schema s={&c,1,3}; d2r_excel_bin b;
    /* An ignored column is still subject to the deliberately strict parser. */
    assert(compile(&s,"x\tignored\na\t\"quoted\"",NULL,&b,NULL)==D2R_EXCEL_FORMAT);
    assert(!b.data);
    assert(!compile(&s,"x\n",NULL,&b,NULL) && b.count==0);
    d2r_excel_bin_free(&b);
    assert(!compile(&s,"x\n\n",NULL,&b,NULL) && b.count==1);
    d2r_excel_bin_free(&b);
    assert(!compile(&s,"X\r\na",NULL,&b,NULL));
    static const unsigned char last_row[]={'a',0,0}; bytes(&b,last_row,3);
    puts("PASS: quote restriction includes ignored columns; trailing newline versus blank row; unterminated row");
}
int main(void) {
    absent_widths(); pass_order(); failures(); boundaries(); parser_profile();
    puts("REVIEW: focused API observations only; original-engine overlap/linker equivalence unresolved");
    return 0;
}
