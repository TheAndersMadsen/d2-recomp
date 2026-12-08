# w19-async-preflight outbox

### TO root / w18-build — bounded async read preflight ready (2026-10-07)
What: integrate exact READY list in own status, retaining inherited winshim dirt.
Register tests/astra_wave19/async_preflight_test.c as a standalone POSIX fixture
linked with runtime/src/winshim.c and runtime/src/address_space.c, -pthread.
It defines its own unused guest-thread hook and needs no dispatcher or game input.
Use C11/O1/Wall/Wextra/Werror; unique output paths. No Makefile edit made here.
Why: frozen inherited engine accepted read-only output, consumed4/trapped1,
reported success4/signaled1. Fixed fixture passes 320 checks under GCC/Clang
and Clang ASan/UBSan; existing Winshim fault suite passes GCC/Clang including
reservation/event delivery. See build/w19-async-preflight/preflight-wdu3dyoz
and exact verifier commands/hashes in own status. Negative control has four
expected failures, not invented assertions against a guessed path.
Blocking: no for bounded fix; registration/fresh aggregate belongs to root/build.

### TO root / docs owner — narrow IOCP preflight limitation (2026-10-07)
What: update docs/reversing/adapters/IOCP.md's known-limit bullet that currently
says writable-page preflight is incomplete: nonempty async socket-read destinations
now require D2R_PROT_WRITE at submission, before pending/recv. Raw API returns
INVALID_PARAMETER; existing files adapter maps this to ERROR_NOACCESS. Disk-file
async remains unsupported. OVERLAPPED writable/readable permissions, write-source
readability and later protection/unmap lifetime remain unresolved. No docs outside
ownership were edited. Header carries the precise new contract.
Why: focused fixture proves rejection preserves OVERLAPPED, bytes, event/queue,
and allows retry with the same OVERLAPPED and port association; this is not a
pinning or lifetime solution. Port token/generation validation, concurrency,
event reset, NTSTATUS mapping and quiescent-reset obligations remain open.
Retain predecessor DSOUND pinned SDK/catalogue and broader Apple findings too.
Blocking: no for scoped implementation; yes for any full async-parity claim.
