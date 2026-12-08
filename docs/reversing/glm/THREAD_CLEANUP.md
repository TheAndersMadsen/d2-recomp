# Guest thread CPU cleanup

The dispatcher allocates a CPU context when a guest thread starts. Previously,
it freed that context only after the guest call returned. `ExitThread` ends
the native thread with `pthread_exit`, bypassing that free. The earlier
synchronization test observed an 8,200-byte LeakSanitizer report from this
allocation and used a suppression; the leak remained unresolved.

`d2r_thread_entry_hook` now registers a POSIX cleanup handler for the owned
CPU. Normal return executes that handler once; `pthread_exit` unwinds it.
`d2r_call_guest` also registers a handler restoring its previous thread-local
CPU context. Nested callbacks therefore unwind their contexts before the
thread-entry handler frees the allocated CPU.

Winshim continues to own guest stack, TEB and thread-handle cleanup. This
change does not provide a general cancellation or guest exception model.

## Verification

`make test-threads` runs the focused regression; `make runtime` includes it.

The existing dispatcher regression passes with a strict `-O2` build and with
ASan/UBSan/LSan. The independent regression in
`tests/glm_wave1/thread_cleanup_test.c` passes both strict Clang `-O2` and
ASan/UBSan/LSan builds with no leak suppression:

```text
thread_cleanup_test: PASS (32 normal returns, 32 ExitThread exits,
64 nested callbacks, 8 deferred cancellations)
```

It uses an authored PE and guest functions calling the production dispatcher
and winshim. Condition-variable gates keep four workers alive together; it
checks distinct CPU/TEB/stack state, LastError and registers, exact exit codes,
and nested callback restoration. `CloseHandle` joins exited native workers
before guest stack/TEB unmapping checks and arena destruction.

The cancellation cases use native workers with a manually mapped guest
TEB/stack. They verify dispatcher ownership and nested context restoration,
without establishing cancellation support for the whole winshim lifecycle.

The negative control links the saved original dispatcher and skips those
cancellation cases to isolate `ExitThread`. LeakSanitizer reports
**262,400 bytes in 32 CPU allocations**, with a nonzero exit. Source identities
remained stable during the final runs; root independently repeated the normal,
sanitized and negative-control checks.

```sh
clang -std=c11 -O1 -g -Wall -Wextra -Werror \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -fno-omit-frame-pointer -Iruntime/include \
    tests/glm_wave1/thread_cleanup_test.c runtime/src/dispatch.c \
    runtime/src/cpu.c runtime/src/address_space.c runtime/src/pe_image.c \
    runtime/src/winshim.c -pthread -lm \
    -o build/root-thread-cleanup/thread_cleanup_sanitized
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=exitcode=23 \
    UBSAN_OPTIONS=halt_on_error=1 \
    build/root-thread-cleanup/thread_cleanup_sanitized
```

Private proof artifacts are under `build/root-thread-cleanup/` and
`build/root-thread-cleanup-test/`. Clang strict builds are clean; GCC
`-O2 -Werror` currently reports an existing `key_full_path` snprintf
truncation warning in winshim, outside this dispatcher change.

The GLM implementation task failed with `Rate limit reached for requests`
before producing edits. Root implemented this change locally and delegated
independent regression construction. The separate GLM review accepted the
change with no blocking findings. Its independently authored harness also
passes unsuppressed sanitizers; linking the original dispatcher reproduces
57,400 leaked bytes in seven non-returning threads and failed context checks.
