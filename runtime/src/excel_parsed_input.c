#include "d2r/excel_parsed_input.h"
#include <stdlib.h>
#include <string.h>

static uint32_t read32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int offset(const d2r_excel_parsed_arena *a, uint32_t address,
                  size_t length, size_t *result) {
    if (address < a->guest_base) return 0;
    uint64_t n = (uint64_t)address - a->guest_base;
    if (n > a->size || length > a->size - (size_t)n) return 0;
    *result = (size_t)n;
    return 1;
}

static unsigned fold(unsigned c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int same(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (fold((unsigned char)a[i]) != fold((unsigned char)b[i])) return 0;
    return 1;
}

void d2r_excel_parsed_input_free(d2r_excel_parsed_input *out) {
    if (out) { free(out->data); memset(out, 0, sizeof(*out)); }
}

int d2r_excel_parsed_to_input(const d2r_excel_parsed_arena *a,
                            uint32_t address, d2r_excel_parsed_input *out) {
    size_t obj, pos, rows_start, used = 0, scanned = 0;
    size_t heads[D2R_EXCEL_PARSED_MAX_COLUMNS], lengths[D2R_EXCEL_PARSED_MAX_COLUMNS];
    char *text = NULL;
    if (out) memset(out, 0, sizeof(*out));
    if (!out || !a || !a->data || !a->size ||
        (uint64_t)a->size > UINT64_C(0x100000000) - a->guest_base)
        return D2R_EXCEL_ARGUMENT;
    if (!offset(a, address, 16, &obj)) return D2R_EXCEL_FORMAT;
    uint32_t header = read32(a->data + obj), rowptr = read32(a->data + obj + 4);
    uint32_t rows = read32(a->data + obj + 8), cols = read32(a->data + obj + 12);
    if (!cols || cols > D2R_EXCEL_PARSED_MAX_COLUMNS ||
        rows > D2R_EXCEL_PARSED_MAX_ROWS ||
        !offset(a, header, 1, &pos) || !offset(a, rowptr, rows ? 1 : 0, &rows_start))
        return D2R_EXCEL_FORMAT;
    /* Each line needs cols NULs and one LF even when every cell is empty.
     * Widen before arithmetic; oversized counts never reach allocation/loops. */
    uint64_t minimum = ((uint64_t)rows + 1) * ((uint64_t)cols + 1);
    size_t capacity = a->size - pos;
    if (capacity > D2R_EXCEL_PARSED_MAX_BYTES) capacity = D2R_EXCEL_PARSED_MAX_BYTES;
    if (minimum > capacity) return D2R_EXCEL_FORMAT;
    text = malloc(capacity + 1); /* capacity <= 1 MiB, including on 32-bit hosts */
    if (!text) return D2R_EXCEL_MEMORY;
    for (uint32_t r = 0; r <= rows; ++r) {
        for (uint32_t c = 0; c < cols; ++c) {
            size_t start = used, n = 0;
            for (;;) {
                if (pos >= a->size || scanned >= capacity) goto invalid;
                unsigned ch = a->data[pos++];
                ++scanned;
                if (!ch) break;
                if (ch == '"' || ch == '\t' || ch == '\r' || ch == '\n' ||
                    n == D2R_EXCEL_PARSED_MAX_CELL) goto invalid;
                text[used++] = (char)ch;
                ++n;
            }
            if (!r) {
                if (!n) goto invalid;
                for (uint32_t j = 0; j < c; ++j)
                    if (lengths[j] == n && same(text + heads[j], text + start, n))
                        goto invalid;
                heads[c] = start; lengths[c] = n;
            } else if (!c && n == 9 && !memcmp(text + start, "Expansion", 9)) {
                goto invalid;
            }
            /* Reuse each consumed NUL as one TSV delimiter. */
            text[used++] = c + 1 == cols ? '\n' : '\t';
        }
        if (pos >= a->size || scanned >= capacity || a->data[pos++] != '\n')
            goto invalid;
        ++scanned;
        if (!r && pos != rows_start) goto invalid;
    }
    text[used] = 0;
    out->data = text; out->size = used; out->rows = rows; out->columns = cols;
    return D2R_EXCEL_OK;
invalid:
    free(text);
    return D2R_EXCEL_FORMAT;
}
