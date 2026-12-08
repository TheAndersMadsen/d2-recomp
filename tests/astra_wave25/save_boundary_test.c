/* Authored, bounded public-API save boundary regressions; no game data.
 * Build recipe and scope: docs/fleet/SAVE_BOUNDARY_RESULTS.md. */
#include "d2r/d2s_itemdb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures, parses, partial_failures;
static const char *context;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; \
    fprintf(stderr, "FAIL %s line %d: %s\n", context, __LINE__, #x); } } while (0)
#define REQUIRE(x) do { int ok_=(x); CHECK(ok_); if (!ok_) exit(2); } while (0)
#define TXT(s) (d2r_d2s_txt){s, sizeof(s)-1}
static const d2r_d2s_stat_def defs[] = {
    {.id=0, .csv_bits=8, .save_bits=8, .chain=1}
};
static const d2r_d2s_stat_schema schema = {defs, 1};
static d2r_d2s_item_db view;

static void put32(uint8_t *b, uint32_t n)
{
    for (unsigned i=0; i<4; ++i) b[i]=(uint8_t)(n >> (8*i));
}
/* Independent arithmetic checksum oracle, including unsigned wraparound. */
static uint32_t checksum(const uint8_t *b, size_t n)
{
    uint64_t s=0;
    for (size_t i=0; i<n; ++i) {
        s = ((s*2) % UINT64_C(4294967296)) + (s/UINT64_C(2147483648));
        if (i<12 || i>=16) s += b[i];
        s %= UINT64_C(4294967296);
    }
    return (uint32_t)s;
}
static void seal(uint8_t *b, size_t n)
{
    put32(b+8, (uint32_t)n);
    put32(b+12, checksum(b,n));
    CHECK(d2r_d2s_verify(b,n)==D2R_D2S_OK);
}
static void bits(uint8_t *b, size_t at, unsigned width, unsigned value)
{
    for (unsigned i=0; i<width; ++i) {
        uint8_t mask=(uint8_t)(1u << ((at+i)%8));
        b[(at+i)/8]=(uint8_t)((b[(at+i)/8] & ~mask) |
                                   (((value>>i)&1u) ? mask : 0));
    }
}
static uint8_t *copy(const uint8_t *b, size_t n)
{
    uint8_t *p=malloc(n);
    REQUIRE(p!=NULL);
    memcpy(p,b,n);
    return p;
}
static void cleared(const d2r_d2s_doc *d)
{
    CHECK(!d->stats && !d->stat_count && !d->items && !d->item_count &&
          !d->corpse_items && !d->corpse_item_count && !d->corpse_count &&
          !d->merc_items && !d->merc_item_count && !d->golem_items &&
          !d->golem_item_count && !d->has_golem && !d->has_expansion_tail);
}
/* expected=-1 means a structural truncation error, not merely any failure.
 * Public contract allows partial ownership on failure; never consume it as
 * an accepted document. Repeated free must clear all owned roots/counts. */
static void parse(const uint8_t *b, size_t n, int strict, unsigned flags,
                  int legacy, int expected, int roundtrip)
{
    d2r_d2s_doc d={0};
    ++parses;
    int rc=legacy ? d2r_d2s_parse(b,n,&schema,&view,strict,&d) :
                   d2r_d2s_parse_ex(b,n,&schema,&view,strict,flags,&d);
    if (expected==-1)
        CHECK(rc==D2R_D2S_ERR_BIT_EOF || rc==D2R_D2S_ERR_TRUNCATED);
    else {
        if (rc!=expected) fprintf(stderr, "%s: got %s, expected %s\n",
                                  context,d2r_d2s_errstr(rc),d2r_d2s_errstr(expected));
        CHECK(rc==expected);
    }
    if (rc) {
        if (d.stats || d.items || d.corpse_items || d.merc_items || d.golem_items)
            ++partial_failures;
    } else if (roundtrip) {
        CHECK(d.item_count==2 && d.corpse_item_count==2 &&
              d.merc_item_count==2 && d.golem_item_count==2);
        d2r_d2s_item *lists[]={d.items,d.corpse_items,d.merc_items,d.golem_items};
        for (unsigned i=0; i<4; ++i) {
            REQUIRE(lists[i]!=NULL);
            CHECK(lists[i][0].socket_of==UINT32_MAX &&
                  lists[i][0].sockets_filled==1 && lists[i][1].socket_of==0);
            CHECK(lists[i][0].mod_count==1 && lists[i][1].mod_count==1);
        }
        uint8_t *out=malloc(n);
        REQUIRE(out!=NULL);
        size_t written=0;
        CHECK(d2r_d2s_save(&d,&schema,out,n,&written)==D2R_D2S_OK);
        CHECK(written==n && !memcmp(b,out,n));
        free(out);
    }
    d2r_d2s_free(&d); cleared(&d);
    d2r_d2s_free(&d); cleared(&d);
}
static void modes(const uint8_t *b, size_t n, int expected)
{
    for (int strict=0; strict<=1; ++strict) {
        parse(b,n,strict,0,1,expected,0);
        parse(b,n,strict,0,0,expected,0);
        parse(b,n,strict,D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS,0,expected,0);
    }
}
int main(void)
{
    context="setup";
    static const char empty[]="code\tstackable\ttype\n";
    static const char misc[]="code\tstackable\ttype\nzz01\t0\tnorm\n";
    static const char types[]="Code\tEquiv1\tEquiv2\nnorm\t\t\n";
    d2r_d2s_itemdb *db=NULL;
    REQUIRE(d2r_d2s_itemdb_create(TXT(empty),TXT(empty),TXT(misc),TXT(types),&db)==0);
    view=d2r_d2s_itemdb_view(db);
    d2r_d2s_mod mod={.id=0,.nvals=1,.raw={7}};
    d2r_d2s_item items[2]={{0},{0}};
    for (unsigned i=0; i<2; ++i) {
        memcpy(items[i].code,"zz01",5);
        items[i].version=101; items[i].quality=D2R_D2S_Q_NORMAL;
        items[i].ilvl=1; items[i].socket_of=i ? 0 : UINT32_MAX;
        items[i].mods=&mod; items[i].mod_count=1;
    }
    items[0].socketed=1; items[0].sockets_filled=1; items[0].total_sockets=1;
    items[1].loc=D2R_D2S_LOC_SOCKET;
    d2r_d2s_stat stat={0,9};
    d2r_d2s_doc source={0};
    source.hdr.magic=0xaa55aa55u; source.hdr.version=D2R_D2S_VERSION;
    source.hdr.status=0x20; source.hdr.merc_seed=1;
    memcpy(source.hdr.npc_tag,"w4",2);
    source.stats=&stat; source.stat_count=1;
    source.items=source.corpse_items=source.merc_items=source.golem_items=items;
    source.item_count=source.corpse_item_count=source.merc_item_count=source.golem_item_count=2;
    source.corpse_count=1; source.has_expansion_tail=1; source.has_golem=1;
    size_t n=0,written=0;
    REQUIRE(d2r_d2s_measure(&source,&schema,&n)==0);
    REQUIRE(n<2048);
    uint8_t *base=calloc(n+1,1);
    REQUIRE(base!=NULL);
    REQUIRE(d2r_d2s_save(&source,&schema,base,n,&written)==0 && written==n);
    seal(base,n);
    CHECK(d2r_d2s_checksum(base,n)==checksum(base,n));
    /* In this authored fixture no payload contains JM: assert exact topology
     * before using marker offsets; no fixed offsets into variable items. */
    size_t jm[12], count=0;
    for (size_t i=D2R_D2S_HEADER_SIZE; i+1<n; ++i) {
        if (base[i]=='J' && base[i+1]=='M') {
            REQUIRE(count<12); jm[count++]=i;
        }
    }
    REQUIRE(count==12);
    const unsigned records[]={1,2,5,6,8,9,10,11};
    const unsigned lists[]={0,4,7};
    context="valid parent/child in all containers";
    for (int strict=0; strict<=1; ++strict) {
        parse(base,n,strict,0,1,0,1);
        parse(base,n,strict,0,0,0,1);
        parse(base,n,strict,D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS,0,0,1);
    }
    context="body prefix with corrected length/checksum";
    /* Exact-sized allocations expose accidental overreads to ASan. Every
     * byte boundary from complete header through the final socket is tested. */
    for (size_t cut=D2R_D2S_HEADER_SIZE; cut<n; ++cut) {
        uint8_t *b=copy(base,cut); seal(b,cut); modes(b,cut,-1); free(b);
    }
    context="item marker boundaries";
    for (unsigned i=0; i<8; ++i) {
        uint8_t *b=copy(base,n); b[jm[records[i]]]='X'; seal(b,n);
        modes(b,n,D2R_D2S_ERR_ITEM); free(b);
    }
    context="container marker boundaries";
    const unsigned container_tags[]={0,3,4,7};
    for (unsigned i=0; i<4; ++i) {
        uint8_t *b=copy(base,n); b[jm[container_tags[i]]]='X'; seal(b,n);
        modes(b,n,D2R_D2S_ERR_MAGIC); free(b);
    }
    context="unknown socket children";
    for (unsigned i=1; i<8; i+=2) {
        uint8_t *b=copy(base,n);
        bits(b,jm[records[i]]*8+76,8,'x'); seal(b,n);
        for (int strict=0; strict<=1; ++strict) {
            parse(b,n,strict,0,1,0,1); parse(b,n,strict,0,0,0,1);
            parse(b,n,strict,D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS,0,
                  D2R_D2S_ERR_UNKNOWN_ITEM,0);
        }
        free(b);
    }
    context="container declared-count cap";
    for (unsigned i=0; i<3; ++i) {
        uint8_t *b=copy(base,n);
        bits(b,(jm[lists[i]]+2)*8,16,D2R_D2S_MAX_ITEMS+1);
        seal(b,n); modes(b,n,D2R_D2S_ERR_LIMIT); free(b);
    }
    context="corpse count and golem presence";
    uint8_t *b=copy(base,n);
    bits(b,(jm[3]+2)*8,16,2); seal(b,n); modes(b,n,D2R_D2S_ERR_LIMIT); free(b);
    b=copy(base,n); REQUIRE(base[jm[10]-3]=='k' && base[jm[10]-2]=='f');
    b[jm[10]-1]=2; seal(b,n); modes(b,n,D2R_D2S_ERR_BAD_VALUE); free(b);
    context="checksum corruption";
    b=copy(base,n); b[12]^=1;
    for (unsigned flags=0; flags<=1; ++flags) {
        parse(b,n,1,flags,0,D2R_D2S_ERR_CHECKSUM,0); parse(b,n,0,flags,0,0,0);
    }
    parse(b,n,1,0,1,D2R_D2S_ERR_CHECKSUM,0); parse(b,n,0,0,1,0,0); free(b);
    context="declared file length";
    const uint32_t lengths[]={0,(uint32_t)(n-1),(uint32_t)(n+1),UINT32_MAX};
    for (unsigned i=0; i<4; ++i) {
        b=copy(base,n); put32(b+8,lengths[i]); put32(b+12,checksum(b,n));
        for (unsigned flags=0; flags<=1; ++flags) {
            parse(b,n,1,flags,0,D2R_D2S_ERR_SIZE,0); parse(b,n,0,flags,0,0,0);
        }
        parse(b,n,1,0,1,D2R_D2S_ERR_SIZE,0); parse(b,n,0,0,1,0,0); free(b);
    }
    context="one trailing byte";
    b=copy(base,n+1); seal(b,n+1);
    for (unsigned flags=0; flags<=1; ++flags) {
        parse(b,n+1,1,flags,0,D2R_D2S_ERR_SIZE,0); parse(b,n+1,0,flags,0,0,0);
    }
    parse(b,n+1,1,0,1,D2R_D2S_ERR_SIZE,0); parse(b,n+1,0,0,1,0,0); free(b);
    context="full header minimum";
    b=copy(base,D2R_D2S_HEADER_SIZE-1);
    modes(b,D2R_D2S_HEADER_SIZE-1,D2R_D2S_ERR_ARG); free(b);
    CHECK(partial_failures>0);
    free(base); d2r_d2s_itemdb_free(db);
    printf("save_boundary: %zu bytes, %zu body prefixes, %u parses, %u partial failures cleaned, %u checks, %u failures\n",
           n,n-D2R_D2S_HEADER_SIZE,parses,partial_failures,checks,failures);
    return failures ? 1 : 0;
}
