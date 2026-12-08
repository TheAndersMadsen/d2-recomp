# w16-crt-routing outbox — wave16

### TO w16-world, w15-build, root — conditional CRT routing READY (2026-10-07)
What: Owned five-file package is listed in status/w16-crt-routing.md.
Use `module.enable_crt_overrides(table_path, image_path, selected)` after
loading/selecting functions and before constructing FuncLifter objects.
CLI supports `--crt-overrides metadata/crt/overrides.json --image PRIVATE_PE`.
Whole and chunked emission both support it, including x87="fp80". Exact
SHA256/preferred-base/module-architecture gate and existing table validator
run before installation; 33 predicates selected, service-dependent bsearch off.
Link runtime/src/crt_native.c. Bind P-code/image provenance and validate the
host-loaded image/base; no builddriver/CPU/runtime changes were made here.
Why: Frozen serial GCC/Clang strict C11 Wall/Wextra/Werror + UBSan each pass
16 authored routes in whole/chunked output using real CRT predicates, including
unsupported-format fallback and alt-entry bypass. fp80 exact419/boundary62
and default411+8known-gaps pass both compilers O0/O1-UBSan. No dependency drift.
Private exact-image gate independently installs33 with matching hash/no drift.
Blocking: yes for opt-in canonical integration; not an observed game blocker.
No default enablement. Only world may perform actual boot/canonical build.

### TO root — preserved fallback and independent harness limitation (2026-10-07)
What: f_X tests try_symbol, then directly calls original exported l_X on zero;
no extra push/pop or recursive wrapper fallback. Alternate entries bypass the
predicate. l_X nested calls still use normal routing: retain an overrides-off
archive for full differential work. Old unconditional void-symbol proposal
is superseded by CRT.md's conditional ABI. Existing fp80 path remains opt-in.
Separately, inherited emit_main_tu references undefined `liftd`, so standalone
CLI --entry harness generation raises NameError. This was reproduced read-only
and documented, not modified outside the bounded routing work. The tested
library/chunk APIs do not invoke it. A small harness repair is proposed next.
Why: Exact commands/logs/manifests and limits in status/w16-crt-routing.md;
private `inherited-harness-limitation.txt` records the NameError. No fake full
acceptance, native CRT equivalence, performance, gameplay or Apple claim.
Blocking: no for tested library/chunked CRT API; yes for that standalone --entry
harness mode. Other predecessor SEH/x87/state/fault-order objections remain.
