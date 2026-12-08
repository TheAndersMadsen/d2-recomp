# Native MPQ reader acceptance

Verified on the Linux host on 2026-10-07. The reader is
`runtime/src/mpq.c`, its API is `runtime/include/d2r/mpq.h`, and its
synthetic suite is `runtime/src/mpq_test.c`. This establishes archive
reader behavior; running the recompiled game from CRT startup to a menu
and executing Apple builds remain separate milestones.

## API and supported behavior

The API opens an archive, looks up a named file, reports its size, and
returns the complete decoded file in an owned buffer. The extra zero byte
is outside the reported size. Call `free()` on successful read results and
close the archive after all readers and enumerators have finished.
Names use ASCII case folding and treat forward and back slashes equally.
Enumeration reads `(listfile)` and skips names absent from the hash table;
named reads work without a listfile.

```c
#include "d2r/mpq.h"
#include <stdlib.h>

int read_asset(const char *archive_path, const char *name) {
    d2r_mpq_archive *archive = NULL;
    int error = d2r_mpq_open(&archive, archive_path);
    if (error != D2R_MPQ_OK)
        return error;
    uint8_t *data = NULL;
    uint64_t size = 0;
    error = d2r_mpq_read_file(archive, name, &data, &size);
    if (error == D2R_MPQ_OK) {
        /* Consume data[0..size) here. */
        free(data);
    }
    d2r_mpq_close(archive);
    return error;
}
```

`d2r_mpq_stack_push` mounts archives in priority order; later mounts win.
A missing file falls through to lower archives. A decoding error in the
highest matching archive stops the search. An empty stack returns
`NOT_FOUND`; valid read arguments receive a null pointer and zero size on
failure. A failed mount leaves the count unchanged. Configure the stack
before sharing it between readers.

Implemented formats are v1 and v2, including the standard v2 extension:
the high block table position at `0x20`, hash position high word at `0x28`,
and block position high word at `0x2A`. Headers are found at offset zero,
at a `0x200` scan boundary, or through an `MPQ\x1b` user-data pointer.
Tables and payload words use MPQ encryption, including adjusted file keys
and sector-specific keys. Incomplete final words stay plain. Stored,
single-unit and sectored payloads are supported.

The compression methods are zlib, bzip2, PKWARE DCL binary/ASCII, MPQ
adaptive Huffman types 0–8, and MPQ ADPCM mono/stereo. Masked chains run
in the public format order: bzip2, DCL, zlib, Huffman, stereo ADPCM,
mono ADPCM. The IMPLODE flag uses a DCL stream without a mask byte.

## Repeatable synthetic verification

No game data or downloaded reference implementation is required:

```sh
make build/mpq_test
build/mpq_test
cc -std=c11 -O2 -g -Wall -Wextra -Werror -Iruntime/include \
  runtime/src/mpq_test.c runtime/src/mpq.c -lz -lbz2 -pthread \
  -o build/codex-mpq-finish/mpq_review_test
build/codex-mpq-finish/mpq_review_test
cc -std=c11 -O1 -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer -Iruntime/include \
  runtime/src/mpq_test.c runtime/src/mpq.c -lz -lbz2 -pthread \
  -o build/codex-mpq-finish/mpq_review_asan
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
  build/codex-mpq-finish/mpq_review_asan
```

Each run passes with no compiler warnings or sanitizer findings. It checks
the two published table hash constants, header placement and user-data
pointer, zero and nonzero file sizes, stored/compressed/encrypted units,
partial encrypted words, adjusted keys, multiple sectors, CRC table
layout, enumeration, stack priority and error propagation. Eight threads
exercise concurrent first opens and reads from one shared archive.
Ordinary unsupported, missing, truncated and malformed inputs return
errors. A CRC-flagged single sector requires its offset table.

Independent codec fixtures prevent a shared writer/decoder mistake from
being the sole test oracle:

- Nine Huffman streams encode 256 synthetic bytes. Each uses its matching
  distribution and has two rare bytes that exercise escape insertion.
- Six DCL streams encode a synthetic 2,048-byte pattern, covering binary
  and ASCII modes with 1,024-, 2,048- and 4,096-byte dictionaries. The
  existing published zlib `blast` example is also checked.
- Mono and stereo ADPCM expectations come from a separate reference
  decoder; the stereo case exercises channel changes and arithmetic.
- A bzip2/zlib/Huffman chain checks stage order and scratch-buffer reuse.

The suite ends with `mpq_test: all synthetic tests passed`.

## Targeted checks using private archives

The directory named `priv/game/1.14d` contains a mixed candidate patched
tree, not a certified complete 1.14d installation. Its full Game.exe
payload was independently verified; retained delta-terminal data remains
unverified. Archive-read results do not resolve that version uncertainty.

The ignored harness `build/codex-mpq-finish/verify_real.py` compared native
complete-file outputs against separately built codec decoders. All eleven
archive listfiles matched byte for byte, including d2sfx's CRC layout.
One 39-byte DCL COF and two audio samples of 4,670 and 96,808 bytes also
matched, covering Huffman with mono and stereo ADPCM. Total: **14 complete
files matched**, with private outputs kept under
`build/codex-mpq-finish/real-compare/`.
An ASan/UBSan native smoke read of d2sfx's listfile and both audio samples
also passed: three files, zero failures, 208,834 output bytes.

A second DCL decoder, zlib v1.3.1 `blast`, agreed on all six synthetic DCL
fixtures and four complete real listfiles: d2char (418,240 bytes), d2data
(457,639), d2exp (421,233), and d2xtalk (25,156). The temporary oracle
adapter caps each decoder's compared output at the declared sector size;
these second-oracle reads completed successfully.

The initial independent comparison exposed two problems in the Python
comparison path: decrypting a padded incomplete word changed encrypted
sector tails, and omitting the extra CRC offset misread d2sfx's table.
After using complete-word decryption and the CRC layout in the ignored
harness, all native comparisons passed. Production Python corrections
are owned and verified separately.

Targeted native reads can be repeated without extracting whole archives:

```sh
build/mpq_test --files priv/game/1.14d/d2sfx.mpq '(listfile)'
build/mpq_test --files priv/game/1.14d/d2data.mpq \
  'data\global\objects\15\COF\15DDHTH.COF'
python3 build/codex-mpq-finish/verify_real.py
```

`--files` reads exactly the requested names and reports a missing requested
name as a failure, even if it is absent from `(listfile)`. Passing archive
paths without `--files` reads every resolvable listfile entry. An earlier
private `real.log` records a complete extraction pass over all eleven
archives with zero file failures; final acceptance used the fresh targeted
comparisons above instead of repeating that multi-gigabyte pass.

## Provenance and remaining limits

The runtime and fixture writer are independently expressed C code using
public format constants, code tables and algorithms. Tracked fixtures
contain compressed output generated from synthetic inputs, and synthetic
expected output; no reference implementation source or game bytes were
copied into tracked files. The temporary codec oracle was built from
[StormLib commit 44ebfbfc109d76e2a85bbd5d8b0c949df7e65c6f](https://github.com/ladislav-zezula/StormLib/tree/44ebfbfc109d76e2a85bbd5d8b0c949df7e65c6f),
whose [license is MIT](https://github.com/ladislav-zezula/StormLib/blob/44ebfbfc109d76e2a85bbd5d8b0c949df7e65c6f/LICENSE).
The second oracle is the independently maintained
[zlib blast decoder](https://github.com/madler/zlib/tree/v1.3.1/contrib/blast).
Reference sources and game-derived outputs stay in ignored directories.
`python3 tools/repo_guard.py tree` reports zero tracked asset violations.

The API currently decodes whole files; it has no open-file cursor or seek
operation. A guest file-handle adapter and its read/seek tests remain to
be integrated. Sector CRC payloads are bounded but not authenticated.
Locale/platform selection is not exposed. Patch-file transforms, sparse,
LZMA and v3/v4 archive formats return `UNSUPPORTED`. The v2 synthetic
suite uses zero high offset words and does not establish reads beyond
4 GiB. Archive files must remain unchanged while mapped. The sanitizer
suite is finite validation, not an exhaustive safety proof.
