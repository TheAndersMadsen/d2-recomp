### TO root / dispatch owner — production worker adapter required (2026-10-07)

What: Add an audited production adapter in runtime/src/dispatch.c (and its
owned header as needed) for the new d2r_thread_stop_binding entry contract.
Initialize a fresh CPU from the admitted arena and installed TEB, bind the
provided shared d2r_guest_session before any guest dispatch, enter through
`d2r_call_guest_ex`, preserve its explicit outcome, restore/free CPU on ordinary
unwind, and report RETURNED/STOPPED to the winshim trampoline. Supply the atomic
session query callback using d2r_guest_exit_code. The authored adapter in
`tests/astra_wave41/worker_stop_binding_test.c` is a tested example, not a
production registration. Preserve legacy d2r_thread_entry_hook behavior.

Why: Actual dispatch.c:489 creates an unbound CPU and calls d2r_call_guest;
winshim deliberately links standalone without dispatch/cpu. Editing that core
file or introducing a mandatory link dependency is outside this worker's scope.
The new group/trampoline contract is implemented and seven real-worker modes
pass GCC, Clang, and ASan/UBSan in
build/w41-worker-stop-binding/verified-8g0l1il8/results.txt. Existing membership
and standalone winshim checks also pass. No automatic import certificate exists.

Blocking: yes for production worker adoption; no for review of the isolated
winshim contract. No read-only core files were changed.

### TO root / session owner — opt-in and retained lifetime (2026-10-07)

What: After the production adapter exists, explicitly choose
`d2r_thread_group_begin_stop` before guest entry. Bind primary CPUs to the same
session. Retain session/adapter/arena/dispatch dependencies until group barrier
COMPLETE and group_end, including BUSY/INCOMPLETE retries. Stop publication does
not wake suspended/native-blocked workers or prove all threads stopped.

Why: Tests hold actual workers across stop, prove mapped stack/TEB retention on
BUSY, and exercise persistent unmap failure and successful retry without rejoin.
No default CreateThread certification or live activation was added.

Blocking: yes for production integration; no for this isolated deliverable.
