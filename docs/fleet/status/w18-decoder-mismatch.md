# w18-decoder-mismatch

STATUS: DONE — bounded investigation; oracle limitation confirmed, no decoder repair warranted. 2026-10-07.

FILES / READY TO COMMIT (exact):
- docs/fleet/status/w18-decoder-mismatch.md
- docs/fleet/outbox/w18-decoder-mismatch.md

Only these two documentation files are ready. Private ignored evidence is under
`build/w18-decoder-mismatch/`; no runtime, xcheck, or test source changed.
Inherited dirt preserved. No git writes, downloads, delegation, canonical build,
broad corpus sweep, or aggregate gates.

## Finding

Read FLEET.md, fleet/README.md, FLEET_WAVE18.md, and both w15-xcheck-sample reports.
The sole numeric returncode=2 in retained real-final history is **DC6**, not DCC:
`d2data.mpq`, `data\global\items\inv1x1.DC6`. The w15 bounded sample did not include
this failure and made no verdict about it.

Retained historical binary and newly built frozen-current runner both return:
```
frame=0 flip=1
MISMATCH DC6 pixels
exit: 2
```
A private diagnostic preserves raw failure and compares every frame of this one
member. All 50 frames have flipped=1, dimensions 28x28; count, dimensions, and
offsets agree. Native output versus upstream output has 20,452 different pixels
out of 39,200. Reversing upstream rows yields **zero differences in all 50 frames**.
Thus the complete observed discrepancy is vertical orientation.

`reference/prior-art/abyss/AbyssEngine/src/types/DC6Frame.c`,
`DC6Frame__Decode`, always starts at height-1 and decrements y; the loaded
flipped field is never consulted. Native `runtime/src/dc6.c`,
`d2r_dc6_decode_frame`, honors top-down flipped frames. This agrees with the
existing native header contract and docs/reversing/GFX_FORMATS.md. Existing
`runtime/src/dc6_test.c:test_flipped` independently checks an authored asymmetric
4x3 top-down image and passes with both compilers. No native bug was demonstrated;
changing native output to match this oracle would violate that contract.

## Evidence and provenance

Private frozen run: `build/w18-decoder-mismatch/one-member-kckan_8v/`.
- `inputs.json`: 100 source/header/history input hashes, frozen before compilation.
- `frozen/`: copied dependencies and historical executable; all builds use these.
- `member.dc6`: private member only, 23,881 bytes.
- `diagnostic.c`, `diagnostic-all`: bounded per-frame row comparison.
- `current-gcc/compile.log`: exact current runner build commands.
- Parent `analysis.log`: baseline reproduction and GCC/Clang native test output.
- Parent `all-frames.log`: all 50 comparisons; raw exit remains 2.

Archive SHA-256 (before and after):
`99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431`

Member SHA-256:
`ccab7a132c437b3872aea57dd31f519694f6d01987fc3549c338b7d529a73320`

Current native dc6.c SHA-256:
`4f4bab22d3d4e153f5dbf77c1299e169a7c42dc76c133a87d362030d5895882b`

Current dc6_test.c SHA-256:
`f33d1d31daaecb266f5d3f5393ff234dedfbd3a3b8d2ba5be63c45ed44a2200e`

Drift check after tests: `snapshotted inputs=100 drift=[]`. This is current-session
stability, not proof the retained historical binary was built from current sources.
Historical sources were not reconstructed; historical and current behavior were
reproduced separately. Current tests contain inherited additional boundary and
multidirection coverage; no authorship of those tests is claimed.

## VERIFY — actual commands and output

Initial private analysis (completed, exit 0):
```
python3 build/w18-decoder-mismatch/run_analysis.py > build/w18-decoder-mismatch/analysis.log 2>&1
```
This script records the exact one-member commands, extraction/hash, sequential
nice10 build, and frozen GCC/Clang `-std=c11 -Wall -Wextra -Werror` test builds.
It asserts expected exit 2 for raw mismatches. It is the initial analysis driver;
the later diagnostic-all executable extends its first-frame probe to all frames.

Read-only focused commands for root to re-run:
```
build/w18-decoder-mismatch/one-member-kckan_8v/diagnostic-all priv/game/1.14d/d2data.mpq 'data\global\items\inv1x1.DC6' dc6
# frame=0 count=50 flip=1 width=28 height=28 pixels=784 direct_diff=484 reversed_diff=0
# ... all 50 frames: reversed_diff=0 ...
# member compared: mismatched=50 direct_equal=0
# exit 2 (expected; not a differential pass)

build/w18-decoder-mismatch/one-member-kckan_8v/dc6-test-gcc
build/w18-decoder-mismatch/one-member-kckan_8v/dc6-test-clang
# each prints:
# dc6: basic decode exact
# dc6: shared frame pointer decodes through both entries
# dc6: flipped (top-down) storage decodes exact
# dc6: row boundaries, transparent runs, output guards and negative errors exact
# dc6: two directions, reordered pointers, signed extrema and output reuse exact
# dc6: malformed input (truncation+garble at every byte) handled
# runtime dc6: PASS
# exit 0 each

python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
Private diagnostic C also compiled warning-clean under GCC and Clang; the
executed diagnostic links the GCC-built frozen oracle/native objects.

## PROPOSALS

See own outbox: preserve native orientation, record flipped DC6 as unsupported
oracle semantics through an explicit future runner classification and synthetic
regression; do not silently reverse pixels and call that independent proof.
No unowned native DC6 source edit is requested.

## Limitations / NEXT

No shared classifier or historical summary was changed: current raw runner still
returns rc2. The semantic verdict is oracle limitation; it is not a newly passing
corpus member. Abyss also walks frames sequentially rather than honoring pointer
layout; this member's outputs align after reversal, but arbitrary pointer layouts
remain outside this oracle proof. No DCC coverage, other member coverage, sanitizer
claim, gameplay, macOS/iOS execution, or full integration claim. The D2.LNG boot
blocker is unrelated and remains w17-world's scope. Aggregate verification remains
w18-build's scope. Root should accept this bounded finding and route the precise
classifier follow-up; native decoder work should target a separately proved gap.
