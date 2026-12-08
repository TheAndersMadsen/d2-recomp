# w46-dt1_shared — partial, verified handoff

No missing tile recovered: 171 count-populated, 5 partial, 76 empty out of 252.
Added declared_block_count metadata; preserved provisional pixel assignment.
All five partial tiles return positive decode counts. Bounded original 1.14b
loader path rejects major != 7 and supplies no v4.1 mapping oracle.

Reviewable files (metadata/accounting only; mission remains partial):
- runtime/src/dt1.c
- runtime/include/d2r/dt1.h
- tests/astra_wave46/dt1_shared_test.c
- docs/fleet/W46_DT1_SHARED.md
- docs/fleet/status/w46-dt1_shared.md
- docs/fleet/outbox/w46-dt1_shared.md

VERIFY:
`nice -n 10 python3 build/w46-dt1_shared/20261008-085524-d16457ff/verify.py`
Output: GCC/Clang/ASan+UBSan: PASS; baseline canvas/count drift=0;
frozen source drift=0. Existing runtime dt1: PASS. All six private v4.1 files
required; one modern control. Evidence: build/w46-dt1_shared/verify-20261008-085846-dd79d606/.
`python3 tools/repo_guard.py tree`
Output: repo_guard: clean — no Blizzard binaries/assets tracked (0 violations).

W45 sealed evidence/test/report untouched; current source hashes changed for
metadata. Struct size changes: consumers must rebuild. No git writes,
aggregate, installs, nested agents, schedules, or game boots.

NEXT: independent v4.1-era loader/exporter mapping before any pixel reassignment.
