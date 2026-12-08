#include "d2r/excel_schema_input.h"
#include <stdlib.h>
#include <string.h>

static uint32_t read32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int offset(const d2r_excel_schema_arena *a, uint32_t address,
                  size_t *result) {
    if (address < a->guest_base) return 0;
    uint64_t n = (uint64_t)address - a->guest_base;
    if (n >= a->size) return 0;
    *result = (size_t)n;
    return 1;
}

void d2r_excel_schema_input_free(d2r_excel_schema_input *out) {
    if (out) {
        free(out->owned_columns);
        free(out->owned_names);
        memset(out, 0, sizeof(*out));
    }
}

int d2r_excel_schema_to_input(const d2r_excel_schema_arena *a,
    uint32_t address, uint32_t stride, d2r_excel_schema_input *out) {
    d2r_excel_schema_input tmp = {0};
    size_t pos, used = 0, charged = 0;
    int status = D2R_EXCEL_FORMAT;
    if (out) memset(out, 0, sizeof(*out));
    if (!out || !a || !a->data || !a->size || !stride ||
        (uint64_t)a->size > UINT64_C(0x100000000) - a->guest_base)
        return D2R_EXCEL_ARGUMENT;
    if (!offset(a, address, &pos)) return D2R_EXCEL_FORMAT;
    tmp.owned_columns = calloc(D2R_EXCEL_SCHEMA_MAX_COLUMNS,
                               sizeof(*tmp.owned_columns));
    tmp.owned_names = calloc(D2R_EXCEL_SCHEMA_MAX_BYTES, 1);
    if (!tmp.owned_columns || !tmp.owned_names) {
        status = D2R_EXCEL_MEMORY;
        goto done;
    }
    for (size_t count = 0; count <= D2R_EXCEL_SCHEMA_MAX_COLUMNS; ++count) {
        size_t namepos, start = used, length = 0;
        /* pos is an arena offset, never a wrapping guest-address addition. */
        if (pos > a->size || a->size - pos < 20 ||
            D2R_EXCEL_SCHEMA_MAX_BYTES - charged < 20) goto done;
        const uint8_t *p = a->data + pos;
        uint32_t name = read32(p), type = read32(p + 4);
        uint32_t aux = read32(p + 8), dest = read32(p + 12);
        uint32_t link = read32(p + 16);
        charged += 20;
        if (type && count == D2R_EXCEL_SCHEMA_MAX_COLUMNS) goto done;
        if (!offset(a, name, &namepos)) goto done;
        for (;;) {
            if (namepos >= a->size || charged == D2R_EXCEL_SCHEMA_MAX_BYTES)
                goto done;
            unsigned ch = a->data[namepos++];
            ++charged;
            if (ch && length == D2R_EXCEL_SCHEMA_MAX_NAME) goto done;
            tmp.owned_names[used++] = (char)ch;
            if (!ch) break;
            ++length;
        }
        if (!type) {
            if (strcmp(tmp.owned_names + start, "end") || aux || dest || link)
                goto done;
            tmp.schema.columns = tmp.owned_columns;
            tmp.schema.column_count = count;
            tmp.schema.stride = stride;
            *out = tmp;
            return D2R_EXCEL_OK;
        }
        if (!length) goto done;
        tmp.owned_columns[count] = (d2r_excel_column){
            tmp.owned_names + start, type, aux, dest, link};
        /* At most 257 records: no size_t overflow even on 32-bit hosts. */
        pos += 20;
    }
done:
    d2r_excel_schema_input_free(&tmp);
    return status;
}
