#include "d2r/excel_parsed_input.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) { p[i] = (uint8_t)v; v >>= 8; }
}
static d2r_excel_parsed_arena fixture(uint8_t *a, const void *h, size_t hn,
                                    const void *r, size_t rn, uint32_t rows, uint32_t cols) {
    put(a, 0x1010); put(a + 4, (uint32_t)(0x1010 + hn));
    put(a + 8, rows); put(a + 12, cols);
    memcpy(a + 16, h, hn); memcpy(a + 16 + hn, r, rn);
    return (d2r_excel_parsed_arena){a, 16 + hn + rn, 0x1000};
}
#define FIX(a,h,r,n,c) fixture(a,h,sizeof(h)-1,r,sizeof(r)-1,n,c)
static void reject(const d2r_excel_parsed_arena *a, uint32_t obj, int status) {
    d2r_excel_parsed_input out;
    memset(&out, 0xa5, sizeof(out));
    assert(d2r_excel_parsed_to_input(a, obj, &out) == status);
    assert(!out.data && !out.size && !out.rows && !out.columns);
    d2r_excel_parsed_input_free(&out);
}
static void accept(const d2r_excel_parsed_arena *a, const char *expected, uint32_t rows) {
    uint8_t *before = malloc(a->size);
    d2r_excel_parsed_input out;
    assert(before); memcpy(before, a->data, a->size);
    assert(d2r_excel_parsed_to_input(a, 0x1000, &out) == 0);
    assert(out.rows == rows && out.size == strlen(expected));
    assert(!memcmp(out.data, expected, out.size + 1));
    assert(!memcmp(before, a->data, a->size)); free(before);
    d2r_excel_parsed_input_free(&out); d2r_excel_parsed_input_free(&out);
    assert(!out.data && !out.size && !out.rows && !out.columns);
}
static int reg(void *context, const d2r_excel_column *col, uint32_t row,
               const char *s, uint32_t *v) {
    unsigned *n = context;
    (void)col; assert(!row);
    assert(!strcmp(s, *n ? "Aye" : "Bee")); *v = (*n)++; return 0;
}
static int resolve(void *context, const d2r_excel_column *col, const char *s, uint32_t *v) {
    (void)context; assert(!strcmp(col->name, "empty") && !*s); *v = 42; return 0;
}
static void authored(void) {
    uint8_t a[128], before[128];
    d2r_excel_parsed_arena ar = FIX(a, "b\0a\0empty\0\n", "Bee\0Aye\0\0\n", 1, 3);
    accept(&ar, "b\ta\tempty\nBee\tAye\t\n", 1);
    d2r_excel_parsed_input out;
    assert(!d2r_excel_parsed_to_input(&ar, 0x1000, &out));
    d2r_excel_column cols[] = {{"a",17,0,0,1}, {"b",17,0,2,1},
                             {"absent",13,0,4,2}, {"empty",13,0,5,2}};
    d2r_excel_schema schema = {cols, 4, 6};
    unsigned calls = 0;
    d2r_excel_callbacks cb = {&calls, reg, resolve, NULL, NULL};
    d2r_excel_bin bin; d2r_excel_error err;
    assert(!d2r_excel_compile_source_order(&schema, out.data, out.size, &cb, &bin, &err));
    assert(bin.count == 1 && bin.size == 10 && calls == 2);
    assert(bin.data[4] == 1 && bin.data[6] == 0 && bin.data[8] == 255 && bin.data[9] == 42);
    d2r_excel_bin_free(&bin); d2r_excel_parsed_input_free(&out);
    ar = FIX(a, "x\0y\0\n", "\0\0\nA\0\0\n", 2, 2);
    accept(&ar, "x\ty\n\t\nA\t\n", 2);
    ar = FIX(a, "x\0\n", "", 0, 1); accept(&ar, "x\n", 0);
    ar = FIX(a, "x\0\n", "expansion\0\nExpansionX\0\n Expansion\0\n", 3, 1);
    accept(&ar, "x\nexpansion\nExpansionX\n Expansion\n", 3);
    /* Count excludes compacted allocation tail; never rediscover/filter it. */
    ar = FIX(a, "x\0\n", "A\0\nExpansion\0\n", 1, 1); accept(&ar, "x\nA\n", 1);
    ar = FIX(a, "x\0\n", "Expansion\0\n", 1, 1); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    ar = FIX(a, "X\0x\0\n", "a\0b\0\n", 1, 2); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    ar = FIX(a, "\0\n", "a\0\n", 1, 1); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    const char bad[] = {'"', '\t', '\r', '\n'};
    for (size_t i = 0; i < sizeof(bad); ++i) {
        ar = FIX(a, "x\0\n", "a\0\n", 1, 1); a[19] = (uint8_t)bad[i];
        reject(&ar,0x1000,D2R_EXCEL_FORMAT);
        ar = FIX(a, "x\0\n", "a\0\n", 1, 1); a[16] = (uint8_t)bad[i];
        reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    }
    ar = FIX(a, "x\0\n", "a\0\n", 1, 1);
    memcpy(before, a, ar.size);
    size_t full = ar.size;
    /* Every strict prefix fails: object, header, terminator, row and LF bounds. */
    for (size_t n = 1; n < full; ++n) { ar.size = n; reject(&ar,0x1000,D2R_EXCEL_FORMAT); }
    ar.size = full; assert(!memcmp(a, before, full));
    reject(&ar,0xfff,D2R_EXCEL_FORMAT); reject(&ar,UINT32_MAX,D2R_EXCEL_FORMAT);
    for (unsigned field = 0; field < 4; ++field) {
        memcpy(a, before, full); put(a + field*4, UINT32_MAX);
        reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    }
    memcpy(a,before,full); put(a+12,0); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    memcpy(a,before,full); put(a+12,281); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    memcpy(a,before,full); put(a+8,4097); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    memcpy(a,before,full); put(a+8,4096); put(a+12,280); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    memcpy(a,before,full); put(a+4,0x1012); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    memcpy(a,before,full); a[18]=0; reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    memcpy(a,before,full); a[20]='a'; reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    memcpy(a,before,full); a[21]=0; reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    ar = FIX(a,"x\0y\0\n","a\0\n",1,2); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    ar = FIX(a,"x\0\n","a\0b\0\n",1,1); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    ar = FIX(a,"x\0\n","a\0\n",2,1); reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    ar = FIX(a,"x\0\n","a\0\n",1,1);
    ar.guest_base=UINT32_MAX-(uint32_t)ar.size+1;
    put(a,ar.guest_base+16); put(a+4,ar.guest_base+19);
    assert(!d2r_excel_parsed_to_input(&ar,ar.guest_base,&out));
    assert(!strcmp(out.data,"x\na\n")); d2r_excel_parsed_input_free(&out);
    put(a+4,0); reject(&ar,ar.guest_base,D2R_EXCEL_FORMAT);
    reject(NULL,0,D2R_EXCEL_ARGUMENT);
    ar.data=NULL; reject(&ar,0,D2R_EXCEL_ARGUMENT);
    ar.data=a; ar.size=0; reject(&ar,0,D2R_EXCEL_ARGUMENT);
    ar.size=SIZE_MAX; reject(&ar,0,D2R_EXCEL_ARGUMENT);
    ar.size=17; ar.guest_base=UINT32_MAX-15; reject(&ar,ar.guest_base,D2R_EXCEL_ARGUMENT);
    assert(d2r_excel_parsed_to_input(&ar,0,NULL)==D2R_EXCEL_ARGUMENT);
    d2r_excel_parsed_input_free(NULL);
    /* Numeric interpretation is delegated, without rewriting cell text. */
    ar=FIX(a,"n\0\n","4294967296\0\n",1,1);
    assert(!d2r_excel_parsed_to_input(&ar,0x1000,&out));
    d2r_excel_column nc={"n",4,0,0,0}; d2r_excel_schema ns={&nc,1,1};
    assert(d2r_excel_compile_source_order(&ns,out.data,out.size,NULL,&bin,&err)==D2R_EXCEL_NUMBER);
    assert(!bin.data && !bin.size); d2r_excel_parsed_input_free(&out);
    puts("PASS: authored order, missing/empty, blank/filter policy, malformed layout, bounds, overflow, clean failure, immutability");
}
static void limits(void) {
    size_t cap=D2R_EXCEL_PARSED_MAX_BYTES;
    uint8_t *a=malloc(cap+32); assert(a);
    put(a,0x1010); put(a+4,0x1013); put(a+8,256); put(a+12,1);
    memcpy(a+16,"x\0\n",3); size_t p=19;
    for (unsigned r=0;r<256;++r) {
        size_t n=r==255 ? 3581 : 4096;
        memset(a+p,'a',n); p+=n; a[p++]=0; a[p++]='\n';
    }
    assert(p==cap+16);
    d2r_excel_parsed_arena ar={a,p,0x1000}; d2r_excel_parsed_input out;
    assert(!d2r_excel_parsed_to_input(&ar,0x1000,&out));
    assert(out.rows==256); d2r_excel_parsed_input_free(&out);
    a[p-2]='a'; a[p-1]=0; a[p]='\n'; ar.size=p+1;
    reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    put(a+8,1); memset(a+19,'a',4097); a[4116]=0; a[4117]='\n'; ar.size=4118;
    reject(&ar,0x1000,D2R_EXCEL_FORMAT);
    put(a+8,4096); p=19;
    for (unsigned r=0;r<4096;++r) { a[p++]=0; a[p++]='\n'; }
    ar.size=p; assert(!d2r_excel_parsed_to_input(&ar,0x1000,&out));
    assert(out.rows==4096); d2r_excel_parsed_input_free(&out);
    p=16;
    for (unsigned c=0;c<280;++c) { int n=sprintf((char *)a+p,"h%u",c); p+=(size_t)n+1; }
    a[p++]='\n'; put(a+4,(uint32_t)(0x1000+p)); put(a+8,0); put(a+12,280);
    ar.size=p; assert(!d2r_excel_parsed_to_input(&ar,0x1000,&out));
    assert(out.columns==280); d2r_excel_parsed_input_free(&out);
    free(a); puts("PASS: exact byte/cell/row/column caps and cap+1 rejection");
}
static uint8_t *load(const char *path,size_t *size) {
    FILE *f=fopen(path,"rb"); assert(f); assert(!fseek(f,0,SEEK_END));
    long n=ftell(f); assert(n>0 && n<2000000); rewind(f);
    *size=(size_t)n; uint8_t *p=malloc(*size); assert(p);
    assert(fread(p,1,*size,f)==*size); assert(!fclose(f)); return p;
}
static void real_pair(char **args) {
    d2r_excel_column mode[]={ {"code",10,0,0,0x96bc5c} };
    d2r_excel_column seq[]={ {"sequence",17,0,0,0x96c7ac}, {"mode",13,0,2,0x96bc5c},
                             {"frame",4,0,3,0}, {"dir",4,0,4,0}, {"event",4,0,5,0} };
    d2r_excel_schema schemas[]={{mode,1,4},{seq,5,6}};
    const size_t sizes[]={68,6064}; const uint32_t counts[]={16,1010};
    d2r_excel_linkers *links=d2r_excel_linkers_create(); assert(links);
    d2r_excel_callbacks cb={links,d2r_excel_linkers_register,d2r_excel_linkers_resolve,NULL,NULL};
    for (unsigned i=0;i<2;++i) {
        size_t n, expected_size; uint8_t *a=load(args[i*2],&n);
        uint8_t *expected=load(args[i*2+1],&expected_size), *before=malloc(n); assert(before);
        memcpy(before,a,n);
        d2r_excel_parsed_arena ar={a,n,0x1000000}; d2r_excel_parsed_input input;
        assert(!d2r_excel_parsed_to_input(&ar,0x1000000,&input));
        assert(input.rows==counts[i]); assert(!memcmp(a,before,n));
        d2r_excel_bin bin; d2r_excel_error err;
        assert(!d2r_excel_compile_source_order(&schemas[i],input.data,input.size,&cb,&bin,&err));
        assert(bin.count==counts[i] && bin.size==sizes[i] && bin.size==expected_size);
        assert(!memcmp(bin.data,expected,bin.size));
        if (i) {
            size_t ref_size; uint8_t *ref=load(args[4],&ref_size);
            assert(ref_size==bin.size && !memcmp(ref,bin.data,ref_size)); free(ref);
        }
        printf("EXACT: parsed %s rows=%u bytes=%zu differing_bytes=0\n",i?"monseq":"monmode",bin.count,bin.size);
        d2r_excel_bin_free(&bin); d2r_excel_parsed_input_free(&input);
        free(a); free(expected); free(before);
    }
    uint32_t count;
    assert(!d2r_excel_linkers_count(links,0x96bc5c,&count) && count==16);
    assert(!d2r_excel_linkers_count(links,0x96c7ac,&count) && count==60);
    d2r_excel_linkers_free(links);
    puts("PASS: host linker counts 16/60; monseq retained reference 6064 bytes exact");
    size_t n; uint8_t *a=load(args[5],&n);
    d2r_excel_parsed_arena ar={a,n,0x1000000}; d2r_excel_parsed_input input;
    assert(!d2r_excel_parsed_to_input(&ar,0x1000000,&input));
    assert(input.rows==2 && input.columns==2 && input.size==12);
    assert(!strcmp(input.data,"x\ty\nA\t1\nB\t2\n"));
    d2r_excel_parsed_input_free(&input); free(a);
    puts("PASS: original parser removed two authored Expansion rows; bridge retains exactly two survivors");
}
int main(int argc,char **argv) {
    assert(argc==1 || argc==7); authored(); limits(); if(argc==7) real_pair(argv+1); return 0;
}
