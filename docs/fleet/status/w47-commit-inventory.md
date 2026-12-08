# w47-commit-inventory status

Task: read-only dependency-closed commit inventory after de8b899. DONE
(snapshot at de8b899, refreshed mid-pass after root landed five integration
commits; current HEAD `8ea92af`).

HEAD: snapshot `de8b899`; refreshed at `8ea92af` (5 integration commits landed
while this lane ran: dcc16 provenance, PL2 sizes, boot-runner deps, DT1
mapping + recipe). Groups G3 (pl2) and G4 (dt1) were committed by root during
the pass; the remaining open groups are G9/G1/G2/G5 (ready) and G6/G7/G8
(held). New since snapshot: dirty `tbl.c/tbl.h/tbl_test.c/
tbl_real_verify_test.py` (active tbl lanes — not candidates) and audio Make
targets in the dirty Makefile. No git writes by this lane; inherited dirty
edits preserved. Deliverable: `docs/fleet/W47_COMMIT_INVENTORY.md`.

READY TO COMMIT (root only):
- docs/fleet/W47_COMMIT_INVENTORY.md
- docs/fleet/status/w47-commit-inventory.md
- docs/fleet/outbox/w47-commit-inventory.md

VERIFY (all run 2026-10-08, serial nice-10, evidence:
build/w47-commit-inventory/inv-20261008-093025/):

```
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check          # clean, exit 0
nice -n 10 make test-excel-compile
# synthetic: PASS (primitive widths, holes, defaults, link order, rejection, 2000 malformed inputs) rc=0
nice -n 10 python3 tests/glm_wave45/tbl_real_test.py    # Ran 24 tests ... OK
nice -n 10 python3 tests/glm_wave45/dcc_tail_test.py    # OK, 3-file probe AGREE
python3 tests/glm_wave2/dcc_remainder_test.py           # OK (skipped=1)
python3 tests/glm_wave2/callee_stubs_test.py            # Ran 12 tests ... OK
# focused standalone C tests, gcc AND clang, C11 -Wall -Wextra -Werror:
#   excel_review_test.c + excel_compile.c          BUILD+RUN OK
#   dt1_shared_test.c + dt1.c + address_space.c    BUILD+RUN OK
#   d2pal_test.c + d2pal.c + address_space.c       BUILD+RUN OK
#   resource_header_test.c + {kernel32_rsrc_adapters,dispatch,pe_image,cpu,winshim,address_space}.c
#     gcc C11 BUILD+RUN OK; g++ C++17 consumer over gcc-built C objects BUILD+RUN OK
```

Key findings: resource_header_test.c's real link closure is SIX modules
(w45-resource_finish recorded three; 3-module link fails with undefined
`d2r_register_shim`/`d2r_call_guest`/`d2r_pe_thunk_lookup`); compiling the
runtime .c files as C++ fails — C++17 consumers must link gcc-built objects.
Unanswered Blocking: yes hold on kernel32_rsrc_adapters.c ownership (G6).
difftest and excel stacks held for atomic commits until their active W47
owners land; pl2/dt1/dcc16/boot-runner landed mid-pass and are recorded as
committed in the inventory.
