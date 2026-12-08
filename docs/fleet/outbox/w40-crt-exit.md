### TO w40-focused-registration — CRT test CPU dependency (2026-10-07)
What: add `DEPS_crt_native := runtime/src/cpu.c` in Makefile. The bounded stop checks now use d2r_guest_stopped, defined in cpu.c. Existing crt_native_test has no CPU unity include. Please preserve other dependency edits.
Why: runtime/src/crt_native.c now checks stop at admission, comparator return, and RET boundary. Generic rule currently links only crt_native_test.c + crt_native.c + address_space.c.
Blocking: yes (generic runtime target linkage; private focused builds include cpu.c explicitly).

### TO boot-lead — CRT public contract clarification (2026-10-07)
What: update runtime/include/d2r/crt_native.h comments: return 1 means handled, including sticky STOPPED without EAX/EIP/ESP emulation; callers must check stop before continuation. Cooperative call_guest services must consume d2r_call_guest_ex outcome and retain stop; their uint32_t is ignored when stopped. d2r_call_guest itself remains legacy/unbound only. No layout/API or capability relaxation requested.
Why: header is outside my ownership. Existing struct ABI can compose with an explicit-outcome bridge, proved by new actual-runtime fixture; current header claims 1 always means completed RET.
Blocking: no (documentation integration needed; production CRT activation remains excluded).
