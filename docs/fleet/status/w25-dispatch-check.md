# w25-dispatch-check — done

READY TO COMMIT (new files only; no git writes performed):

- `tests/astra_wave25/dispatch_integration_test.c`
- `docs/fleet/DISPATCH_INTEGRATION_GAPS.md`
- `docs/fleet/status/w25-dispatch-check.md`
- `docs/fleet/outbox/w25-dispatch-check.md`

Implemented three sequential actual host sessions with real dispatch/PE/Winshim,
two-image removal isolation, copied registration names, shim reset retaining ABI
contracts, convention rebind, worker TEB unbind, shutdown, borrowed-contract free,
arena-owned image release and repeated thunk addresses. No new defect proven;
the invariant passes and the stale-removal negative control fails as intended.
Inherited dirty work, runtime/CPU and canonical game builds were untouched.

Frozen evidence: `build/w25-dispatch-check/run-euythiwq/`; 52 SHA-pinned inputs,
no live drift at completion. GCC 16.1.1 / Clang 22.1.8, Linux ARM64 16 KiB pages.

Verification run:

```sh
python3 build/w25-dispatch-check/run-euythiwq/verify.py clang san negative-remove
```

```text
clang compile exit=0
clang run exit=0
PASS dispatch integration: sessions=3 checked_transfers=27 shim_calls=12
san compile exit=0
san run exit=0
PASS dispatch integration: sessions=3 checked_transfers=27 shim_calls=12
negative-remove compile exit=0
negative-remove run exit=1
FAIL line 99: traps == (pop < 0 ? 1u : 0u)
PASS negative control rejected stale binding before image release
PASS frozen input hashes=52
```

Initial GCC normal compile/run both exit 0 with the same PASS summary; exact
argv/output in `initial-results.json`. Follow-up exact argv/output/env in
`verification-results.json`. All compilation sequential, `nice -n 10`,
`-std=c11 -Wall -Wextra -Werror`. ASan/UBSan/leak detection clean.

Orchestrator rerun command (all four variants):

```sh
python3 build/w25-dispatch-check/run-euythiwq/verify.py
```

The durable report gives the source/link set for clean-machine registration.
Product callbacks still need their own teardown integration; this fixture owns
its cleanup explicitly. No product restart, game, Apple, concurrent mutation,
fault recovery or aggregate claim. No runtime repair proposed.
