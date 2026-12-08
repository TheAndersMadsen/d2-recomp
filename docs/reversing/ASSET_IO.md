# Native asset I/O overlay (`asset_io`)

Status: host-side library with a synthetic test suite. **Not wired into the
recompiled game.** No original Storm function addresses, ordinals or calling
conventions are claimed, replaced or emulated by this module.

- API: `runtime/include/d2r/asset_io.h`
- Implementation: `runtime/src/asset_io.c` (depends only on `d2r/mpq.h`)
- Tests: `tests/claude_wave4/asset_io_test.c` (independently authored MPQ v1
  fixtures written at test time under `build/claude-wave4/asset_io/`)

## What it adds over `d2r/mpq.h`

`d2r_mpq_read_file` returns a whole decoded file. `asset_io` layers a small
virtual file system on top of it:

| Feature | Behavior |
|---|---|
| Mount priority | `d2r_asset_vfs_mount(v, path, priority, ...)`. Higher priority is searched first; on equal priority the later mount wins (same as `d2r_mpq_stack`). |
| Setup / freeze | Mount and unmount only before `d2r_asset_vfs_freeze`; `stat`/`open` only after it (`ERR_NOT_FROZEN` / `ERR_FROZEN`). The mount list is then read-only, so lookups need no lock. |
| Stable opaque handles | 32-bit, never 0: low 12 bits = slot + 1, high 20 bits = generation bumped on close. Closed or stale handles return `ERR_BAD_HANDLE`, including after the slot is reused. Generation wraps after 2^20-1 reuses of one slot, so this is a diagnostic aid, not a security boundary. |
| Cursor | Per-handle position. `read` returns short counts at EOF and then succeeds with 0 bytes. `seek` (SET/CUR/END) accepts targets in `[0, size]`; anything else, including `INT64_MIN`/`INT64_MAX` overflow, returns `ERR_SEEK` and leaves the cursor and `*pos_out` unchanged. |
| Close / cleanup | `close` frees the decoded buffer. `destroy` frees any open handles and closes all archives. |
| Error propagation | Only `D2R_MPQ_ERR_NOT_FOUND` falls through to lower mounts. Any other archive error (`DECOMPRESS`, `UNSUPPORTED` patch file, `TRUNCATED`, ...) stops the search and is returned as `ERR_ARCHIVE` with `origin = {mount_id, mpq_err}`. **There is no fallback to a lower archive on a codec error.** |
| Limits | Handle table capacity is chosen at create time (default 256, max 4095); a full table returns `ERR_LIMIT` with no leak. 64 mounts max. |

`d2r_asset_stat` resolves metadata only: the name lookup and the
block-table size. It does not read or decode the file and does not validate
that it is readable. A patch-flagged entry (`UNSUPPORTED`), an entry whose
bytes extend past the archive (`TRUNCATED`) and a codec error (`DECOMPRESS`)
can all return OK from `stat` and first fail at `open`. A caller that needs
"exists and is readable" (for example a future `GetFileSize`-style adapter)
must open the file. Making `stat` stricter would need `d2r_mpq_file_size`
to apply the same patch-flag and byte-range checks as the read path; that is
a change to `mpq.c` and is not made here.

Delete markers (`EXISTS|DELETE`) are `NOT_FOUND` in the archive that holds
them, so a lower archive's copy is still found. This is the same rule as
`d2r_mpq_stack`. Whether Storm 1.14 hides lower copies in this case has not
been checked; do not depend on either behavior until it is verified against
the lifted Storm code.

## Threading

After freeze, `open/read/seek/tell/size/handle_mount/close/open_count` may
run on any thread. Decoding in `open` happens without the lock. The
handle table is guarded by a C11 `atomic_flag` spinlock, and `read` copies
while holding it, so very large single reads from many threads are
serialized. All operations on one handle share its cursor, like a shared
Win32 file handle. `destroy` needs exclusive ownership. TSan runs a
six-thread open/seek/read/close stress test.

## Memory

Each open handle holds its full decoded file. Opening a large stream
(music, video) costs that much host memory until the handle is closed.
Streaming sector decoding would require a new `mpq.h` API and is not
proposed here.

## Data provenance

Tests use only synthetic archives created by the test's own MPQ writer. It
covers stored, zlib, corrupt zlib, patch-flag, delete-marker, truncated and
empty entries. No game data is read. Real archives (`priv/game/1.14b/...`,
and 1.14d candidates whose delta-terminal provenance is still uncertain) stay
under `priv/` and are not part of this acceptance.

## Proposed wiring (not done)

ADR-002 is still open. Statically linked Storm inside `Game.exe` is lifted
with the rest of the game, and BOOT.md B11 expects it to open
`d2data`/`d2exp` through the Winshim file shims (`CreateFileA`, `ReadFile`,
`SetFilePointer`, `GetFileSize`). On that path `asset_io` is not involved.
The proposed ways to use it, in order of risk:

1. **Host tooling / oracle (safe now).** `platform/host/asset_view.c` and
   difftests can use `asset_io` instead of `d2r_mpq_stack` to get handle and
   cursor semantics plus mount origin. For B11, compare bytes from lifted
   Storm with `d2r_asset_open` for the same name and the same mount order.
2. **Winshim file adapter (needs Winshim/User32 owner and import registry).**
   Guest `CreateFileA` on a configured archive path keeps mapping to the
   host file. `asset_io` does not handle these calls because Storm parses
   the raw archive itself. No change is needed here unless ADR-002 picks the
   native path.
3. **Storm HLE replacement (blocked).** This would replace Storm's
   `SFileOpenFileEx`/`SFileReadFile`/`SFileSetFilePointer`/`SFileCloseFile`
   equivalents inside `Game.exe` with thunks into `asset_io`. It needs:
   (a) proven addresses and stack contracts for each function from Ghidra
   plus difftest, recorded in `metadata/win32-import-contracts.json` style
   with exact `stack_bytes`, without guessing; (b) registration through
   `d2r_register_shim` during frozen process setup, before guest threads;
   (c) a guest-handle mapping, because Storm hands its own handle structs to
   game code, so a `d2r_asset_handle` cannot be passed in their place unless
   callers treat the handle as opaque, which is unproven; (d) the async
   reader thread at 0x415CD0 accounted for. Until (a) through (d) are
   evidenced, this module must not be described as a Storm replacement.

## Verify

`make runtime` includes the portable synthetic overlay suite. It can also be
run alone with `make test-asset-io`, or with unsuppressed ASan/UBSan and leak
checking using `make test-asset-io-sanitize`. The tests pin `stat` success
followed by `open` failure for corrupt, patch-flagged and truncated entries.

```sh
mkdir -p build/claude-wave4/asset_io
SRC="tests/claude_wave4/asset_io_test.c runtime/src/asset_io.c runtime/src/mpq.c"
# strict
gcc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
    -o build/claude-wave4/asset_io/asset_io_test $SRC -lz -lbz2 -pthread
build/claude-wave4/asset_io/asset_io_test build/claude-wave4/asset_io/fixtures
# ASan + UBSan
gcc -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Iruntime/include -o build/claude-wave4/asset_io/asset_io_test_asan \
    $SRC -lz -lbz2 -pthread
build/claude-wave4/asset_io/asset_io_test_asan build/claude-wave4/asset_io/fixtures
# TSan
gcc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=thread -Iruntime/include \
    -o build/claude-wave4/asset_io/asset_io_test_tsan $SRC -lz -lbz2 -pthread
build/claude-wave4/asset_io/asset_io_test_tsan build/claude-wave4/asset_io/fixtures
```
