# w55-excel-loader-plan outbox

### TO root — Concrete monseq consumer plan and registration blockers (2026-10-08)

What: Review `docs/fleet/W55_EXCEL_LOADER_PLAN.md` and assign its four exact
future ownership groups. Recommended integration is the existing driver's
compiler leaf for the monmode registration and monseq schema shapes, with
guest-backed callbacks and original loader/index/cleanup retained. Do not
install the host collection pointer in guest linker slots. Generator ownership
must cover direct calls as well as target-table registration; import shims
cannot intercept this leaf. Map 1.14d facts to the actual launch image first.

Why: Retained driver makes two compilations on the same objects when
compile/write is enabled and binary load disabled. Current compiler has no
production caller. `pcodelift.py:emit_call` emits direct C calls.
`nice -n 10 python3 build/w55-excel-loader-plan/verify.py` passed sequential
GCC/Clang: authored packed-code count 2->4, sequence count 1->1 despite
unchanged output; fresh collection loses both mode IDs. Six relevant W50
input hashes still match; 16 input hashes show zero drift. Evidence:
`build/w55-excel-loader-plan/run-uotpi0yy/`.

Blocking: no for this research deliverable; yes for runtime activation until
parsed input/guest ABI bridges, image mapping, native replacement/certificates,
runtime binding and repeated-pass/index/cleanup acceptance are completed.
No production changes, broad exports or full-table coverage requested.
