# w12-crt outbox — wave12

Predecessor history remains in `docs/fleet/outbox/crt-native.md` and
`docs/fleet/status/crt-native.md`; no prior findings or requests were erased.
The earlier 78,574-comparison message was not the predecessor's final on-disk
state: its proof-gcc-1 report already recorded 99,115 comparisons / 34 entries.
Wave12 independently reproduced that baseline before adding boundary tests.

### TO root, w12-boot, lifter — reviewed CRT proposal; dispatch integration still required (2026-10-07)
What: `metadata/crt/overrides.json` now has 34 checked candidate records, 33
`int d2r_crtn_*(d2r_cpu*)` predicate selections plus disabled service-aware
bsearch (0x0068a788). Full integration contract is in `docs/reversing/CRT.md`.
For selected VA X, preserve `l_X` as the original body and generate
`f_X(c) { if (!try_symbol(c)) l_X(c); }`. Direct calls, external tail calls and
target-table entries must reach f_X; alternate/interior entries must bypass
the entry override. Existing guest return setup remains unchanged. A resolver
hook alone misses resolved/direct calls. `try_symbol` is not a void override.
Boot/build must verify exact image SHA256, plumb an opt-in selection and link
`runtime/src/crt_native.c`. Keep bsearch lifted until an explicit call_guest
service is wired and re-entry tested. No new CLI support is present today.
Why: Fresh frozen GCC and Clang runs each printed `crt_native: 378011
property/ABI cases, 99122 lifted comparisons, 34 proposed overrides PASS`.
The native source/header are inherited unchanged: no additional override was
shown to be necessary. Catalogue originally had only 29 native classifications;
the four secure functions and the tested _atol thunk are now reconciled.
Blocking: yes for integration, not for independent package review. Root alone
accepts/stages/commits; only boot owner may rebuild canonical game and boot.

### TO root — readiness and evidence limits (2026-10-07)
What: Exact 11-file READY package and executed commands are in
`docs/fleet/status/w12-crt.md`. No peer files, canonical build, git state or
predecessor history were written. All compiler work used private frozen inputs
and nice 10, one compiler at a time. `enabled` means proposed selection;
`review_status=candidate-tested` is not fleet acceptance.
Why: 16 Python tests validate catalogue/table/predicate agreement and reject
image/ABI/symbol/service/coverage drift. Both compilers pass the synthetic C11
boundary suite with UBSan. Final compiled dependency drift is empty; snapshot
inventory drift in unused dsound_adapters.h/fp80.h/winshim.h is explicitly
recorded. repo_guard tree is clean. Full global gate is reserved for steward.
Blocking: no. This does not prove actual override boot, performance, production
TLS initialization, arbitrary memory-fault equivalence, Apple/device execution,
networking, gameplay or determinism. The oracle is an existing lifted archive,
not a fresh relift; keep an overrides-disabled archive or original l_X entry
for future differential checks to avoid self-comparison.
