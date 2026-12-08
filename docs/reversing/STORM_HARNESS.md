# Native Storm archive comparison

`platform/host/storm_harness.c` runs the statically translated 1.14b CRT
entry with a link-time replacement for WinMain. The replacement initializes
Fog and Storm, opens selected private archives, and compares Storm file reads
with `runtime/src/mpq.c` using size and `memcmp`, not CRC alone. It does not
launch the game's main loop. The lifted library and original image must be
provided locally; neither is part of this source package.

`tools/recomp/run_storm.py` builds the harness and discovered adapter lanes,
copies archives into an isolated sandbox, and writes logs, native member
dumps and `report.json` under an absent or empty `build/` output directory.
Compilation defaults to one nice-10 compiler with C11, Wall/Wextra/Werror.
For fleet work, first freeze the library, image, runner/run_boot helper,
harness, runtime sources and transitive headers. Pass the frozen runtime,
include and harness paths, or run from a frozen source tree. The runner does
not itself freeze sources or produce a source-drift manifest.

## Wave 16 correction

The inherited scratch range was `[0x7e000000, 0x82000000)`. It overlapped
worker TEB slots beginning at `0x7ffd4000`, as well as the system and driver
bands documented in [LOADER.md](LOADER.md). Worker creation requires a free
TEB page and failed with this mapping. A synchronous Storm read then waited
for work that could not start. The frozen baseline opened the patch archive
but timed out after 15 seconds in phase `file` at the wait called from
`0x416672`. A debugger snapshot contained only the main and watchdog threads.

Scratch now occupies `[0x60000000, 0x64000000)` in the free arena. No runtime
or game-code change was required. The asset-free regression maps the actual
harness scratch range and uses real winshim worker allocation, waiting and
exit-code retrieval. Its negative control maps the original range and proves
worker creation fails. Run each compiler sequentially:

```sh
CC=gcc PYTHONDONTWRITEBYTECODE=1 python3 tests/storm_harness_test.py
CC=clang PYTHONDONTWRITEBYTECODE=1 python3 tests/storm_harness_test.py
```

## Bounded private result (2026-10-07)

Frozen evidence: `build/w16-storm/verify-b1mbyghj/`. The original input
manifest is `manifest.json`; final frozen hashes and live drift are recorded
in `final-manifest.json` and `drift-final.json`. The final check found one
subsequent live change, `runtime/src/winsock_adapters.c`; frozen inputs are
unchanged. These results apply to the frozen dependency snapshot. Baseline evidence is under
`src/build/baseline/`; corrected GCC/Clang reports are under
`src/build/gcc-final/` and `src/build/clang/`.

Exactly one member was selected: `data\local\lng\eng\patchstring.tbl` from
the existing `build/drlg-harness/installer-patch_d2.mpq`. Its installer origin
is inherited from the predecessor's outbox; this wave copied and hashed that
existing archive, without repeating installer extraction or repairing data.

- Archive size: 3,915,305 bytes; SHA-256
  `81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc`.
- Original 1.14b Game.exe SHA-256:
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- Frozen native lifted library SHA-256:
  `aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d`.
- Member: 53,008 bytes, CRC32 `ae637d6b`, SHA-256
  `9a7fe7625d9a63dea3786a69d0059aa67d76831d1618ff2cd842462a72412d49`.
- Global SFileOpenFile and explicit SFileOpenFileEx both read successfully
  and match the native reader byte-for-byte; GCC and Clang harness runs pass.
  The lifted library is the same prebuilt artifact for both compiler runs.

Reproduce on the preserved frozen inputs with a fresh output name:

```sh
storm_run="$PWD/build/w16-storm/verify-b1mbyghj"
PYTHONDONTWRITEBYTECODE=1 python3 "$storm_run/src/tools/recomp/run_storm.py" \
  --cc gcc --jobs 1 --image "$storm_run/Game.exe" \
  --lib "$storm_run/libgame114b.a" --data "$storm_run/data" \
  --archive patch_d2.mpq:5000:2 --file 'data\local\lng\eng\patchstring.tbl' \
  --no-tables --timeout 15 --out "$storm_run/src/build/review-gcc"
```

Use `--cc clang` and a different fresh output for Clang. Private dumps stay
ignored. This is one archive-member comparison, not corpus coverage, table
loader verification, gameplay, multiplayer, Apple execution or determinism
proof. No canonical build or actual boot was run. Default table options are
inherited and remain unverified. A `match=1` can also mean both readers
reported absence; a positive byte-read claim requires `storm=ok`, `native=ok`
and the expected size, as observed here. Aggregate fleet gates were not run
while peers were editing; they remain the build owner's responsibility.
