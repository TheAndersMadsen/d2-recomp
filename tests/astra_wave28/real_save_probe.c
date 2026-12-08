/* Read-only full-save probe. Inputs must be verified private copies.
 * Usage: real_save_probe TABLE_DIR SAVE [SAVE ...]
 * Any parser rejection or roundtrip mismatch exits nonzero.
 */
#include "d2r/d2s.h"
#include "d2r/d2s_itemdb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    long n;
    unsigned char *p;
    if (!f || fseek(f, 0, SEEK_END) || (n = ftell(f)) < 0 ||
        n > 16 * 1024 * 1024 || fseek(f, 0, SEEK_SET)) {
        fprintf(stderr, "Cannot read bounded input: %s\n", path);
        exit(2);
    }
    p = malloc((size_t)n + 1);
    if (!p || fread(p, 1, (size_t)n, f) != (size_t)n || fclose(f)) exit(2);
    p[n] = 0;
    *size = (size_t)n;
    return p;
}

static int lookup(void *ud, const char code[5], d2r_d2s_item_traits *t)
{
    int known = d2r_d2s_itemdb_lookup(ud, code, t);
    printf(" lookup=%s known=%d\n", code, known);
    return known;
}

int main(int argc, char **argv)
{
    const char *names[] = {"Armor", "Weapons", "Misc", "ItemTypes", "ItemStatCost"};
    d2r_d2s_txt txt[5];
    d2r_d2s_itemdb *db = NULL;
    d2r_d2s_stat_def *defs = NULL;
    uint32_t count = 0;
    int failure = 0;
    if (argc < 3) return 2;
    for (unsigned i = 0; i < 5; i++) {
        char path[4096];
        int n = snprintf(path, sizeof(path), "%s/%s.txt", argv[1], names[i]);
        if (n < 0 || (size_t)n >= sizeof(path)) return 2;
        txt[i].data = (char *)read_file(path, &txt[i].size);
    }
    if (d2r_d2s_itemdb_create(txt[0],txt[1],txt[2],txt[3],&db) ||
        d2r_d2s_schema_from_isc(txt[4].data,txt[4].size,&defs,&count)) return 2;
    d2r_d2s_stat_schema schema = {defs, count};
    d2r_d2s_item_db view = {db, lookup};
    printf("TABLES items=%zu stats=%u\n", d2r_d2s_itemdb_count(db), count);
    for (int a = 2; a < argc; a++) {
        size_t len;
        unsigned char *buf = read_file(argv[a], &len);
        printf("SAVE %s bytes=%zu verify=%d checksum=%08x\n", argv[a], len,
               d2r_d2s_verify(buf,len), d2r_d2s_checksum(buf,len));
        for (int strict = 0; strict <= 1; strict++) {
            for (unsigned policy = 0; policy <= 2; policy++) {
                d2r_d2s_doc doc = {0};
                printf("MODE strict=%d policy=%s\n", strict,
                       policy == 0 ? "legacy" : policy == 1 ? "flags0" : "reject-unknown");
                int rc = policy == 0 ? d2r_d2s_parse(buf,len,&schema,&view,strict,&doc) :
                    d2r_d2s_parse_ex(buf,len,&schema,&view,strict,
                        policy == 2 ? D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS : 0,&doc);
                printf("RESULT rc=%d (%s) name=%s class=%u level=%u stats=%u "
                       "items=%u corpse=%u merc=%u golem=%u%s\n", rc,
                       d2r_d2s_errstr(rc), doc.hdr.name,doc.hdr.cls,doc.hdr.level,
                       doc.stat_count,doc.item_count,doc.corpse_item_count,
                       doc.merc_item_count,doc.golem_item_count, rc ? " PARTIAL" : "");
                failure |= rc != D2R_D2S_OK;
                if (!rc) {
                    int header_equal = len >= 44 &&
                        !memcmp(doc.hdr.name_raw, buf + 20, 16) &&
                        doc.hdr.cls == buf[40] && doc.hdr.level == buf[43];
                    printf("HEADER independent_equal=%d\n", header_equal);
                    failure |= !header_equal;
                    for (uint32_t i = 0; i < doc.item_count; i++)
                        printf("ITEM index=%u code=%s parent=%u sockets=%u picked_up=%u\n",
                               i, doc.items[i].code, doc.items[i].socket_of,
                               doc.items[i].sockets_filled, doc.items[i].picked_up);
                    size_t size = 0, written = 0;
                    rc = d2r_d2s_measure(&doc,&schema,&size);
                    unsigned char *out = rc ? NULL : malloc(size);
                    if (!out) exit(2);
                    rc = d2r_d2s_save(&doc,&schema,out,size,&written);
                    int equal = !rc && written == len && !memcmp(buf,out,len);
                    printf("ROUNDTRIP rc=%d bytes=%zu equal=%d\n",rc,written,equal);
                    failure |= !equal;
                    free(out);
                }
                d2r_d2s_free(&doc);
            }
        }
        free(buf);
    }
    free(defs);
    d2r_d2s_itemdb_free(db);
    for (unsigned i = 0; i < 5; i++) free((void *)txt[i].data);
    return failure;
}
