# w18-dc6-classification

STATUS: DONE — flipped-frame oracle gap classified as explicit unsupported (exit 4)
in the differential runner; authored asymmetric regressions added; native decoders
untouched. 2026-10-07.

READY TO COMMIT (exact):
- tools/xcheck/abyss_xcheck.c        (dc6_check classification + cleanup on all paths)
- tests/xcheck/test_abyss_xcheck.py  (asymmetric 2x3 flipped=0/1 fixtures + classification regressions)
- docs/fleet/status/w18-dc6-classification.md
- docs/fleet/outbox/w18-dc6-classification.md

Other files under tools/xcheck/ and tests/xcheck/ (abyss_stages.*, abyss_inventory.py,
test_abyss_stages.py) predate this task, are unchanged, and remain untracked; the gated
suite imports them, so committing the two owned files above without them would break
`make test-xcheck` — root's call.

## What changed (per outbox proposal of w18-decoder-mismatch, implemented exactly)

`tools/xcheck/abyss_xcheck.c` `dc6_check`:
- Native decode is validated on EVERY frame BEFORE the oracle is consulted. A native
  decode error prints `frame=… flip=… native=<errstr>` and `MISMATCH native DC6 decode`
  and remains failure exit 2; a flipped frame can never mask a later broken frame.
- A frame the native decoder decodes but which has flipped != 0 is classified
  `UNSUPPORTED DC6 flipped frame: upstream DC6Frame__Decode ignores flipped; orientation
  unverifiable` and returns runner exit 4, never success — including the degenerate
  symmetric case where the mirrored pixels coincide (diff=0 is still unsupported).
  Raw diagnostics are preserved: `frame=%u flip=%u diff=<n>/<total>`.
- Unflipped comparison unchanged: pixel difference is still `MISMATCH DC6 pixels`,
  exit 2, now with the raw diff counters on stderr.
- Cleanup: both decoder objects (upstream `DC6*`, native `d2r_dc6`) and every pixel
  buffer are freed on every exit path (single `out:` label); `main` now frees
  bytes/MPQ stream/mount/native on all error paths too (single `done:` label).
- No pixel reversal is performed anywhere; upstream sources are not patched.

`tests/xcheck/test_abyss_xcheck.py`:
- New authored asymmetric 2x3 fixture `dc6_tall(flipped, rows, corrupt)`: width 2,
  height 3, all rows distinct, stored in the orientation the flag declares, so both
  variants encode the same image; no Blizzard bytes, no GPL source.
- New regressions: unflipped 2x3 passes (exit 0); flipped 2x3 classified unsupported
  (exit 4, `diff=4/6` — only the middle row maps onto itself under mirroring);
  2x2 flipped classified unsupported (exit 4, was exit 2); vertically symmetric
  flipped fixture (diff=0/6) still exit 4 (never pass); flipped malformed fixture
  (RLE run of 16 overruns width-2 canvas, parses but native decode fails) stays
  exit 2 with `native=rle overrun` and never prints UNSUPPORTED.

Historical retained results (build/abyss-harvest) and the sweep were not touched; the
raw exit-2 evidence remains in w18-decoder-mismatch's logs. New runs of the sole rc2
member classify as unsupported.

## VERIFY — actual commands and output

Focused suites, both compilers, private unique outputs (`nice -n 10` compiles,
`-Werror` on owned C; one compiler at a time):
```
XCHECK_BUILD_ROOT=$PWD/build/w18-dc6-classification python3 tools/xcheck/abyss_xcheck.py \
  --build-only --cc gcc  --out build/w18-dc6-classification/gcc-r1      # OK
XCHECK_BUILD_ROOT=$PWD/build/w18-dc6-classification python3 tools/xcheck/abyss_xcheck.py \
  --build-only --cc clang --out build/w18-dc6-classification/clang-r1   # OK
XCHECK_BUILD_ROOT=$PWD/build/w18-dc6-classification \
  ABYSS_XCHECK_BINARY=$PWD/build/w18-dc6-classification/gcc-r1/abyss_xcheck \
  python3 tests/xcheck/test_abyss_xcheck.py
  # Ran 16 tests ... OK
XCHECK_BUILD_ROOT=$PWD/build/w18-dc6-classification \
  ABYSS_XCHECK_BINARY=$PWD/build/w18-dc6-classification/clang-r1/abyss_xcheck \
  python3 tests/xcheck/test_abyss_xcheck.py
  # Ran 16 tests ... OK
XCHECK_BUILD_ROOT=$PWD/build/w18-dc6-classification CC=gcc   python3 tests/xcheck/test_abyss_stages.py
XCHECK_BUILD_ROOT=$PWD/build/w18-dc6-classification CC=clang python3 tests/xcheck/test_abyss_stages.py
  # Ran 3 tests ... OK (each)
```
Exact Makefile gate:
```
XCHECK_BUILD_ROOT=$PWD/build/w18-dc6-classification python3 -m unittest discover -s tests/xcheck -v
  # Ran 19 tests in 2.111s — OK
```
Historical sole rc2 member, read-only, both compilers (was exit 2 in retained history):
```
build/w18-dc6-classification/gcc-r1/abyss_xcheck   priv/game/1.14d/d2data.mpq 'data\global\items\inv1x1.DC6' dc6
build/w18-dc6-classification/clang-r1/abyss_xcheck priv/game/1.14d/d2data.mpq 'data\global\items\inv1x1.DC6' dc6
  # frame=0 flip=1 diff=484/784
  # UNSUPPORTED DC6 flipped frame: upstream DC6Frame__Decode ignores flipped; orientation unverifiable
  # gcc exit: 4   clang exit: 4
```
frame-0 diff 484/784 matches w18-decoder-mismatch's recorded direct_diff=484 of 784.
Archive SHA-256 before == after (read-only):
`99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431`.

Clean allocations proof (private ASan+UBSan build of the runner, gcc, leaks checked at
exit on all three new paths — pass/unsupported/malformed; rebuild recipe in
`build/w18-dc6-classification/gcc-asan/compile.log`, binary retained):
```
# pass:      exit=0    leaks: False
# flipped:   exit=4    leaks: False
# malformed: exit=2    leaks: False
# (only UBSan note is pre-existing upstream util/Crypto.c shift semantics)
```

Untouched-native proof:
```
sha256sum runtime/src/dc6.c runtime/src/dc6_test.c
# 4f4bab22d3d4e153f5dbf77c1299e169a7c42dc76c133a87d362030d5895882b  runtime/src/dc6.c
# f33d1d31daaecb266f5d3f5393ff234dedfbd3a3b8d2ba5be63c45ed44a2200e  runtime/src/dc6_test.c
# (identical to the hashes recorded by w18-decoder-mismatch)
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Scope kept

No pixel reversal, no native decoder/upstream edits, no historical corpus results or
sweep changed, no `make poc test runtime` impact (tests/xcheck is only the standalone
`make test-xcheck` target; no runtime/Makefile files touched), no installs, no
subagents, no git writes, no canonical build, one compiler at a time, frozen deps,
outputs only under ignored `build/w18-dc6-classification/`. w18-dc6-fixtures paths
(tests/astra_wave18/, docs/fleet/DC6_VERIFICATION.md) untouched.

Unexpected transient files (`clang-final.log`, `clone-AbyssEngine*.log`) appeared in
`tools/xcheck/` mid-session and disappeared again — not created by this task
(verified by mtime and absence from the session-start listing); left alone. A
`tools/xcheck/__pycache__/` produced by this task's own diagnostic import was
removed; the registered gate provably does not regenerate it.

## Limitations / NEXT

Exit 4 covers the flipped-frame gap only; Abyss also walks frames sequentially and
ignores the pointer table, so arbitrary DC6 pointer-table layouts remain outside this
oracle (explicitly deferred by the proposal — separate capability decision, no sweep).
No DCC or other-kind behavior changed. Root may now re-run sweeps seeing flipped DC6
members reported as `unsupported` instead of decoder failures.
