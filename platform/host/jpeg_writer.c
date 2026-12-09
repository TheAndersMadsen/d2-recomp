/* jpeg_writer.c — clean-room ISO/IEC 10918-1 Annex K baseline DCT encoder. */
#include "jpeg_writer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const uint8_t k_zigzag[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

static const uint8_t k_std_q_lum[64] = {
    16, 11, 10, 16, 24,  40,  51,  61,
    12, 12, 14, 19, 26,  58,  60,  55,
    14, 13, 16, 24, 40,  57,  69,  56,
    14, 17, 22, 29, 51,  87,  80,  62,
    18, 22, 37, 56, 68, 109, 103,  77,
    24, 35, 55, 64, 81, 104, 113,  92,
    49, 64, 78, 87,103, 121, 120, 101,
    72, 92, 95, 98,112, 100, 103,  99
};

static const uint8_t k_std_q_chr[64] = {
    17, 18, 24, 47, 99, 99, 99, 99,
    18, 21, 26, 66, 99, 99, 99, 99,
    24, 26, 56, 99, 99, 99, 99, 99,
    47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99
};

static const uint8_t k_dc_lum_bits[17] = {
    0, 0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0
};
static const uint8_t k_dc_lum_vals[12] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
};

static const uint8_t k_dc_chr_bits[17] = {
    0, 0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0
};
static const uint8_t k_dc_chr_vals[12] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
};

static const uint8_t k_ac_lum_bits[17] = {
    0, 0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d
};
static const uint8_t k_ac_lum_vals[162] = {
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12,
    0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07,
    0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08,
    0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0,
    0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16,
    0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28,
    0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39,
    0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49,
    0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
    0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69,
    0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79,
    0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
    0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98,
    0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7,
    0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6,
    0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5,
    0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4,
    0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2,
    0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea,
    0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8,
    0xf9, 0xfa
};

static const uint8_t k_ac_chr_bits[17] = {
    0, 0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77
};
static const uint8_t k_ac_chr_vals[162] = {
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21,
    0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71,
    0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91,
    0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0,
    0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34,
    0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26,
    0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38,
    0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
    0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
    0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68,
    0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78,
    0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
    0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96,
    0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5,
    0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4,
    0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3,
    0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2,
    0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda,
    0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9,
    0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8,
    0xf9, 0xfa
};

typedef struct huff_sym {
    uint16_t code;
    uint8_t  len;
} huff_sym;

typedef struct jpeg_buf {
    uint8_t *data;
    size_t   len;
    size_t   cap;
    int      err;
    uint32_t bitbuf;
    int      bitcnt;
} jpeg_buf;

static void jbuf_put(jpeg_buf *b, uint8_t v) {
    if (b->err) return;
    if (b->len == b->cap) {
        size_t ncap = b->cap ? b->cap * 2u : 65536u;
        uint8_t *nd = realloc(b->data, ncap);
        if (!nd) { b->err = 1; return; }
        b->data = nd;
        b->cap = ncap;
    }
    b->data[b->len++] = v;
}

static void jbuf_put16(jpeg_buf *b, uint16_t v) {
    jbuf_put(b, (uint8_t)(v >> 8));
    jbuf_put(b, (uint8_t)(v & 0xffu));
}

static void jbuf_put_bytes(jpeg_buf *b, const void *p, size_t n) {
    const uint8_t *s = (const uint8_t *)p;
    for (size_t i = 0; i < n; ++i) jbuf_put(b, s[i]);
}

static void jbuf_bits(jpeg_buf *b, uint32_t bits, int nbits) {
    b->bitbuf = (b->bitbuf << nbits) | (bits & ((1u << nbits) - 1u));
    b->bitcnt += nbits;
    while (b->bitcnt >= 8) {
        b->bitcnt -= 8;
        uint8_t out = (uint8_t)((b->bitbuf >> b->bitcnt) & 0xffu);
        jbuf_put(b, out);
        if (out == 0xffu) jbuf_put(b, 0x00u);
    }
}

static void jbuf_flush_bits(jpeg_buf *b) {
    if (b->bitcnt > 0) {
        int pad = 8 - b->bitcnt;
        jbuf_bits(b, (1u << pad) - 1u, pad);
    }
}

static void build_huff(const uint8_t bits[17], const uint8_t *vals,
                       huff_sym out[256]) {
    memset(out, 0, sizeof(huff_sym) * 256u);
    uint16_t code = 0u;
    size_t k = 0u;
    for (int len = 1; len <= 16; ++len) {
        for (int i = 0; i < bits[len]; ++i) {
            uint8_t sym = vals[k++];
            out[sym].code = code;
            out[sym].len = (uint8_t)len;
            code++;
        }
        code <<= 1;
    }
}

static int bit_size(int v) {
    int av = v < 0 ? -v : v;
    int s = 0;
    while (av > 0) { av >>= 1; s++; }
    return s;
}

static uint32_t bit_repr(int v, int s) {
    return (v >= 0) ? (uint32_t)v : (uint32_t)((1 << s) - 1 + v);
}

static void write_dht(jpeg_buf *b, uint8_t cls, uint8_t id,
                      const uint8_t bits[17], const uint8_t *vals, size_t nvals) {
    jbuf_put16(b, 0xFFC4u);
    jbuf_put16(b, (uint16_t)(2u + 1u + 16u + nvals));
    jbuf_put(b, (uint8_t)((cls << 4) | id));
    jbuf_put_bytes(b, bits + 1, 16);
    jbuf_put_bytes(b, vals, nvals);
}

static void encode_block(jpeg_buf *b, const float dct_mat[8][8],
                         const float blk[64], const uint8_t qtbl[64],
                         int *prev_dc, const huff_sym dc[256],
                         const huff_sym ac[256]) {
    float tmp[64];
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            float sum = 0.0f;
            for (int k = 0; k < 8; ++k)
                sum += blk[r * 8 + k] * dct_mat[c][k];
            tmp[r * 8 + c] = sum;
        }
    }
    int qcoef[64];
    for (int u = 0; u < 8; ++u) {
        for (int v = 0; v < 8; ++v) {
            float sum = 0.0f;
            for (int k = 0; k < 8; ++k)
                sum += dct_mat[u][k] * tmp[k * 8 + v];
            int qi = (int)lrintf(sum / (float)qtbl[u * 8 + v]);
            if (qi < -1023) qi = -1023;
            if (qi > 1023) qi = 1023;
            qcoef[u * 8 + v] = qi;
        }
    }

    int zz[64];
    for (int i = 0; i < 64; ++i) zz[i] = qcoef[k_zigzag[i]];

    int diff = zz[0] - *prev_dc;
    *prev_dc = zz[0];
    int s = bit_size(diff);
    jbuf_bits(b, dc[s].code, dc[s].len);
    if (s > 0) jbuf_bits(b, bit_repr(diff, s), s);

    int last_nz = 63;
    while (last_nz > 0 && zz[last_nz] == 0) last_nz--;
    int zrun = 0;
    for (int i = 1; i <= last_nz; ++i) {
        int val = zz[i];
        if (val == 0) {
            zrun++;
            if (zrun == 16) {
                jbuf_bits(b, ac[0xF0u].code, ac[0xF0u].len);
                zrun = 0;
            }
        } else {
            int sz = bit_size(val);
            uint8_t rsym = (uint8_t)((zrun << 4) | sz);
            jbuf_bits(b, ac[rsym].code, ac[rsym].len);
            jbuf_bits(b, bit_repr(val, sz), sz);
            zrun = 0;
        }
    }
    if (last_nz < 63) {
        jbuf_bits(b, ac[0x00u].code, ac[0x00u].len);
    }
}

int d2r_jpeg_encode_rgb24(const uint8_t *pixels, uint32_t width, uint32_t height,
                          uint32_t stride_bytes, int is_bgr, int bottom_up,
                          int quality, uint8_t **out_bytes, size_t *out_len) {
    if (out_bytes) *out_bytes = NULL;
    if (out_len) *out_len = 0u;
    if (!pixels || !out_bytes || !out_len || width == 0u || height == 0u ||
        width > 8192u || height > 8192u || stride_bytes < width * 3u)
        return -1;

    int q = quality;
    if (q < 1) q = 1;
    if (q > 100) q = 100;
    int scale = (q < 50) ? (5000 / q) : (200 - 2 * q);

    uint8_t qlum[64], qchr[64];
    for (int i = 0; i < 64; ++i) {
        int l = (k_std_q_lum[i] * scale + 50) / 100;
        int c = (k_std_q_chr[i] * scale + 50) / 100;
        qlum[i] = (uint8_t)(l < 1 ? 1 : l > 255 ? 255 : l);
        qchr[i] = (uint8_t)(c < 1 ? 1 : c > 255 ? 255 : c);
    }

    huff_sym dc_lum[256], dc_chr[256], ac_lum[256], ac_chr[256];
    build_huff(k_dc_lum_bits, k_dc_lum_vals, dc_lum);
    build_huff(k_dc_chr_bits, k_dc_chr_vals, dc_chr);
    build_huff(k_ac_lum_bits, k_ac_lum_vals, ac_lum);
    build_huff(k_ac_chr_bits, k_ac_chr_vals, ac_chr);

    float dct_mat[8][8];
    const double pi = 3.14159265358979323846;
    const double inv_sqrt2 = 0.70710678118654752440;
    for (int u = 0; u < 8; ++u) {
        double alpha = (u == 0) ? inv_sqrt2 : 1.0;
        for (int x = 0; x < 8; ++x) {
            dct_mat[u][x] = (float)(0.5 * alpha * cos((2.0 * x + 1.0) * u * pi / 16.0));
        }
    }

    jpeg_buf jb;
    memset(&jb, 0, sizeof jb);

    /* SOI + APP0 (JFIF 1.01) */
    jbuf_put16(&jb, 0xFFD8u);
    jbuf_put16(&jb, 0xFFE0u);
    jbuf_put16(&jb, 16u);
    jbuf_put_bytes(&jb, "JFIF\0", 5);
    jbuf_put(&jb, 1u); jbuf_put(&jb, 1u);
    jbuf_put(&jb, 0u);
    jbuf_put16(&jb, 1u); jbuf_put16(&jb, 1u);
    jbuf_put(&jb, 0u); jbuf_put(&jb, 0u);

    /* DQT (luminance id=0, chrominance id=1 in zigzag order) */
    jbuf_put16(&jb, 0xFFDBu);
    jbuf_put16(&jb, 67u);
    jbuf_put(&jb, 0u);
    for (int i = 0; i < 64; ++i) jbuf_put(&jb, qlum[k_zigzag[i]]);

    jbuf_put16(&jb, 0xFFDBu);
    jbuf_put16(&jb, 67u);
    jbuf_put(&jb, 1u);
    for (int i = 0; i < 64; ++i) jbuf_put(&jb, qchr[k_zigzag[i]]);

    /* SOF0 (Baseline DCT, 3 components, 4:4:4 sampling 0x11) */
    jbuf_put16(&jb, 0xFFC0u);
    jbuf_put16(&jb, 17u);
    jbuf_put(&jb, 8u);
    jbuf_put16(&jb, (uint16_t)height);
    jbuf_put16(&jb, (uint16_t)width);
    jbuf_put(&jb, 3u);
    jbuf_put(&jb, 1u); jbuf_put(&jb, 0x11u); jbuf_put(&jb, 0u);
    jbuf_put(&jb, 2u); jbuf_put(&jb, 0x11u); jbuf_put(&jb, 1u);
    jbuf_put(&jb, 3u); jbuf_put(&jb, 0x11u); jbuf_put(&jb, 1u);

    /* DHT */
    write_dht(&jb, 0u, 0u, k_dc_lum_bits, k_dc_lum_vals, sizeof k_dc_lum_vals);
    write_dht(&jb, 1u, 0u, k_ac_lum_bits, k_ac_lum_vals, sizeof k_ac_lum_vals);
    write_dht(&jb, 0u, 1u, k_dc_chr_bits, k_dc_chr_vals, sizeof k_dc_chr_vals);
    write_dht(&jb, 1u, 1u, k_ac_chr_bits, k_ac_chr_vals, sizeof k_ac_chr_vals);

    /* SOS */
    jbuf_put16(&jb, 0xFFDAu);
    jbuf_put16(&jb, 12u);
    jbuf_put(&jb, 3u);
    jbuf_put(&jb, 1u); jbuf_put(&jb, 0x00u);
    jbuf_put(&jb, 2u); jbuf_put(&jb, 0x11u);
    jbuf_put(&jb, 3u); jbuf_put(&jb, 0x11u);
    jbuf_put(&jb, 0u); jbuf_put(&jb, 63u); jbuf_put(&jb, 0u);

    int prev_y = 0, prev_cb = 0, prev_cr = 0;
    for (uint32_t by = 0; by < height && !jb.err; by += 8u) {
        for (uint32_t bx = 0; bx < width && !jb.err; bx += 8u) {
            float fy[64], fcb[64], fcr[64];
            for (uint32_t y = 0; y < 8u; ++y) {
                uint32_t sy = by + y;
                if (sy >= height) sy = height - 1u;
                if (bottom_up) sy = height - 1u - sy;
                const uint8_t *row = pixels + (size_t)sy * (size_t)stride_bytes;
                for (uint32_t x = 0; x < 8u; ++x) {
                    uint32_t sx = bx + x;
                    if (sx >= width) sx = width - 1u;
                    const uint8_t *px = row + (size_t)sx * 3u;
                    float r = (float)(is_bgr ? px[2] : px[0]);
                    float g = (float)px[1];
                    float b = (float)(is_bgr ? px[0] : px[2]);
                    size_t idx = (size_t)y * 8u + x;
                    fy[idx]  =  0.299000f * r + 0.587000f * g + 0.114000f * b - 128.0f;
                    fcb[idx] = -0.168736f * r - 0.331264f * g + 0.500000f * b;
                    fcr[idx] =  0.500000f * r - 0.418688f * g - 0.081312f * b;
                }
            }
            encode_block(&jb, dct_mat, fy, qlum, &prev_y, dc_lum, ac_lum);
            encode_block(&jb, dct_mat, fcb, qchr, &prev_cb, dc_chr, ac_chr);
            encode_block(&jb, dct_mat, fcr, qchr, &prev_cr, dc_chr, ac_chr);
        }
    }

    jbuf_flush_bits(&jb);
    jbuf_put16(&jb, 0xFFD9u); /* EOI */
    if (jb.err) {
        free(jb.data);
        return -1;
    }
    *out_bytes = jb.data;
    *out_len = jb.len;
    return 0;
}
