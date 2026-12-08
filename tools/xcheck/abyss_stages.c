/* MIT. Dev-only access to native static codec functions, with no runtime edits.
 * Compares intermediate Huffman bytes before ADPCM, not merely final PCM.
 * Inputs are bounded, locally extracted sectors from the owner's archives.
 */
#include "../../runtime/src/mpq.c"
#include <stdarg.h>
#include "common/Logging.h"
#include "util/Huffman.h"
#include "util/WavDecompress.h"
#include "util/Implode.h"

void Log_Message(enum LogLevel level, const char *file, int line, const char *fmt, ...) {
    if (level < LOG_LEVEL_WARN) return;
    fprintf(stderr, "%s:%d: ", file, line);
    va_list args;
    va_start(args, fmt); vfprintf(stderr, fmt, args); va_end(args);
    fputc('\n', stderr);
}
struct io { const uint8_t *in; size_t left; uint8_t *out; size_t n, cap; int overflow; };
static unsigned read_cb(char *dst, unsigned *n, void *context) {
    struct io *io = context;
    if (*n > io->left) *n = (unsigned)io->left;
    memcpy(dst, io->in, *n); io->in += *n; io->left -= *n;
    return *n;
}
static void write_cb(char *src, unsigned *n, void *context) {
    struct io *io = context;
    if (*n > io->cap - io->n) { io->overflow = 1; return; }
    memcpy(io->out + io->n, src, *n); io->n += *n;
}
static int equal(const uint8_t *a, size_t an, const uint8_t *b, size_t bn, const char *stage) {
    if (an != bn || memcmp(a, b, an)) { fprintf(stderr, "MISMATCH %s lengths %zu/%zu\n", stage, an, bn); return 2; }
    return 0;
}
int main(int argc, char **argv) {
    if (argc != 4) return 3;
    tables_init(); /* Public archive open normally initializes DCL lookup tables. */
    unsigned mask = (unsigned)strtoul(argv[2], NULL, 0);
    size_t expected = (size_t)strtoul(argv[3], NULL, 0);
    if (!expected || expected > 1024 * 1024) return 3;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 3;
    uint8_t in[65536];
    size_t n = fread(in, 1, sizeof(in), f);
    if (ferror(f) || !feof(f) || !n) return 3;
    fclose(f);
    size_t cap = expected * 4 + 4096, produced = 0;
    uint8_t *ours = malloc(cap), *upstream = NULL, *huff = NULL;
    uint32_t upstream_n = 0;
    unsigned huffman = 0, adpcm = 0, pkware = 0;
    if (!ours) return 3;
    const uint8_t *source = in;
    size_t source_n = n;
    if (mask & 1) {
        if (mpq_huffman_decompress(ours, cap, in, n, &produced)) return 3;
        huff = huffman_decompress(in, (uint32_t)n, &upstream_n);
        if (equal(ours, produced, huff, upstream_n, "Huffman")) return 2;
        source = huff; source_n = upstream_n; huffman = 1;
    }
    if (mask & 0xC0) {
        int channels = (mask & 0x80) ? 2 : 1;
        if (mpq_adpcm_decompress(ours, cap, source, source_n, channels, &produced)) return 3;
        upstream = WAV_Decompress((uint8_t *)source, (uint32_t)source_n, channels, &upstream_n);
        if (equal(ours, produced, upstream, upstream_n, "MPQ ADPCM")) return 2;
        adpcm = 1;
    } else if (mask == 8) {
        if (mpq_explode(in, n, ours, cap, &produced)) return 3;
        upstream = malloc(cap);
        char *work = calloc(1, 15000); /* matches upstream's own work allocation */
        if (!upstream || !work) return 3;
        struct io io = {in, n, upstream, 0, cap, 0};
        unsigned rc = explode(read_cb, write_cb, work, &io);
        free(work);
        if (rc || io.overflow || equal(ours, produced, upstream, io.n, "PKWARE")) return 2;
        pkware = 1;
    } else if (mask != 1) return 4;
    if (produced != expected) return 2;
    printf("{\"huffman\":%u,\"adpcm\":%u,\"pkware\":%u,\"bytes\":%zu}\n", huffman, adpcm, pkware, produced);
    free(huff); free(upstream); free(ours);
    return 0;
}
