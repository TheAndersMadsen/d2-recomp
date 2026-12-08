# w40-crt-exit

STATUS: bounded implementation and focused acceptance done; shared Makefile
CPU dependency and public-header comment integration pending with their owners.
No production CRT admission, whole-session exit or gameplay completion claimed.

Implemented stopped admission, BSEARCH pre/post-callback checks before result
interpretation, handled return to suppress fallback, and pre-RET guard. Audited
47 native operations: BSEARCH is the only guest callback site. Preserved the
inherited untracked crt_native.c except these additions.

READY TO COMMIT (root only, after dependency integration):
- runtime/src/crt_native.c
- tests/astra_wave40/crt_cooperative_exit_test.c
- docs/fleet/CRT_COOPERATIVE_EXIT.md
- docs/fleet/status/w40-crt-exit.md
- docs/fleet/outbox/w40-crt-exit.md

Verification command actually run:

```sh
python3 build/w40-crt-exit/verify.py
```

Final frozen output: `build/w40-crt-exit/frozen-5bohrnxe/`.
Both GCC and Clang, serial nice-10 C11/O1/Wall/Wextra/Werror builds:

```text
gcc crt_native compile 0
crt_native: 378011 property/ABI cases, 0 lifted comparisons, 34 proposed overrides PASS
gcc crt_cooperative_exit compile 0
crt_cooperative_exit: 6 normal + 12 stop compositions PASS; no later comparison/fallback/RET/EAX; admission and nested cleanup PASS
clang crt_native compile 0
crt_native: 378011 property/ABI cases, 0 lifted comparisons, 34 proposed overrides PASS
clang crt_cooperative_exit compile 0
crt_cooperative_exit: 6 normal + 12 stop compositions PASS; no later comparison/fallback/RET/EAX; admission and nested cleanup PASS
LIVE SOURCE DRIFT: []
```

Root rerun: same runner (creates another unique frozen directory); exact
standalone compiler commands and closure are in CRT_COOPERATIVE_EXIT.md and
snapshot commands.txt. Snapshot retains SHA-256 manifest, logs and drift.json.
No private game input or derived game code. No aggregate/canonical rebuild.

PROPOSALS: outbox requests `DEPS_crt_native := runtime/src/cpu.c` from
w40-focused-registration and comment-only CRT header contract updates from
boot-lead. Production callers still require an explicit-outcome service bridge;
legacy d2r_call_guest remains forbidden for bound CPUs. No gate relaxation.

NEXT: root integrate the dependency/comments, rerun focused tests, then review
CRT admission separately with complete callback/native closure evidence.
