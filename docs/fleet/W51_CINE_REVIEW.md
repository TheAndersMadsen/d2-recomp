# W51 independent review of W50 cinematic installer

Decision: **ACCEPT the bounded source closure**, with one nonblocking fixture
clarification below. No blocking production defect found under the documented
host contract. This accepts explicit installation and teardown composition;
it does not accept boot activation, real codec playback, movie audio, device
presentation, concurrent producers, or arbitrary external callback users.

Reviewed `docs/FLEET.md`, `docs/fleet/README.md`, W50's contract, installer,
fixture and recipe, and the implementations of playback provider, binding,
decoder bridge, frame scheduler/copy, graphics lock, surface owner/bridge,
audio adapters, Bink/Smacker registrar, dispatch registry, file-tail capture,
and arena owner/unmap teardown. The requested `tests/astra_wave50/recipe.py`
does not exist; the actual recipe is `cine_install_recipe.py`.

## Exact accepted closure

SHA-256 at review, also stored in
`build/w51-cine-review/run-n7q_nb4e/review-closure.json`:

| File | SHA-256 |
| --- | --- |
| `platform/host/game_cine_session.c` | `5d15d2dfb24585783f4b7165459c3e96ca7db1d955799e89dc6ca8a9575e0e13` |
| `platform/host/game_cine_session.h` | `df8a98e3f92b43071772a17d7a20d0b7ab11cb3cad57b1d3b0c997679d7229f1` |
| `tests/astra_wave50/cine_install_test.c` | `2a9d0e23dadc383952f67bdeb3b581351f0f1c0e326ed08184753c3013661124` |
| `tests/astra_wave50/cine_install_recipe.py` | `79a3fd6d0a283ddf924c24b7ff9e37c933a4ba32d10a10f26179faf639a832fc` |
| `docs/fleet/W50_CINE_INSTALL.md` | `b9bd2d34bfe9bb7fc1545b90727c6d7a702b78e95b138d4dcbcbf65e17b268d7` |

The run's `inputs.json` pins all 100 recipe inputs, including dependency sources,
headers and the included authored PE/IAT fixture. Acceptance depends on that
dependency snapshot and the following host preconditions.

## Findings

1. **Ownership and global callbacks:** `game_cine_session.c:11-23` creates an
   owned provider/binding without registering routes or publishing callbacks.
   Services are copied; graphics, gate, clock context and arena are borrowed.
   `install:28-29` rejects wrong approval, non-READY state and another installed
   instance before mutation. The static slot is process-global and externally
   serialized, not an atomic ownership mechanism. Both runtime setters can
   replace the global tables; neither saves/restores previous ownership.
   Starting without external callbacks and prohibiting external setters while
   active are necessary, explicit contract requirements. Closing a READY
   sibling never calls the setter and cannot clear the active instance.

2. **Publication and partial registration:** `install:31-41` registers first,
   publishes the complete copied callback table second, then marks ACTIVE.
   `audio_stub_adapters.c:69-77` validates the entire table before mutation;
   current provider tables satisfy those checks, and NULL uninstall always
   succeeds. Registrar failure makes this session terminal without publication.
   The registrar attempts every row and has no rollback; dispatch can retain
   replacements even when another row fails. Failure does not reserve the
   global installer slot or poison dispatch automatically. The documented
   requirement to abort startup, close and reset/retire dispatch is therefore
   an obligation of the host, not an enforced recovery mechanism.

3. **Uninstall, destroy and retry:** `try_close:50-59` removes callbacks before
   provider destruction. Provider retains itself on binding-destroy failure.
   Binding `release_decoder` clears the session pointer before closing it and
   clears retained bytes after freeing; `close_entry` leaves the mapped flag
   set when unmap fails. Retry cannot close that decoder twice. The installer
   stays RETIRING and keeps its slot until destruction succeeds; another
   installer cannot publish during that retry. Success clears the caller's
   pointer; repeated close is harmless. Retry safety is not a promise that
   permanent arena failure will recover. Borrowed resources must remain alive;
   arena-first teardown is outside this installer's documented normal order.

4. **Routing and side effects:** `dispatch.c:57-92` replaces duplicate keys
   and invalidates cached bindings. Callback publication alone cannot override
   a failure registrar. The audio registrar installs 17 named rows: two
   DirectDraw, nine Bink and six Smacker; it does not install DSOUND ordinals
   or JPEG. Thus it can overwrite native DirectDraw and Smacker handlers.
   Explicit approval and ordering after failure stubs but before native
   graphics are accurately documented. Uninstall leaves these routes in place;
   the six playback routes return zero with empty global tables. A Bink-only
   registrar is a useful follow-up, not a missing requirement of this closure.

5. **Borrowed resource boundaries:** file-tail capture resolves a registered
   readable handle under the winshim lock and creates a bounded owned copy.
   The original file may close after open. Binding addresses are monotonic
   within a dedicated range; recreation at a used range remains prohibited.
   The graphics bridge delegates to the surface owner, which holds its gate
   through synchronous copy and validates arena, context, thread, allocation
   and lock identity. The installer does not synthesize capacity from guest
   descriptors. Holding that gate around copy callbacks would deadlock and is
   correctly prohibited; session setup/teardown requires it externally.

## Nonblocking test clarification

`cine_install_test.c:203-211` injects failure **after the real registrar has
completed**, closes the failed session, then successfully installs a fresh
session without resetting dispatch. This verifies terminal state, absence of
callback publication and availability of the installer slot after retirement.
It neither exercises a genuinely incomplete registration table nor validates
the documented reset-before-reuse startup recovery. The final successful
install should be labeled as an intentional contract-bypass slot probe, or
moved after dispatch reset/reinitialization. A future focused test can inject
one row failure while preserving the real registrar's remaining attempts.
This is a coverage/interpretation limit, not evidence of a production defect;
no authored defect regression was needed or added.

## Independent verification

Command: `python3 build/w51-cine-review/run_review.py`

This review-owned driver executes the original recipe with exactly one
in-memory change: its output base becomes `build/w51-cine-review`. Source,
compiler flags, fixture assertions, snapshot hashing, timeouts and drift
checks are unchanged. The original recipe is included in the frozen inputs;
the driver is retained separately. Full stdout is
`build/w51-cine-review/verification-final.log`; exact compiler/executable argv and
per-step logs are in `build/w51-cine-review/run-n7q_nb4e/`.

```text
FROZEN build/w51-cine-review/run-n7q_nb4e (100 inputs)
gcc-compile: exit 0
gcc: exit 0
clang-compile: exit 0
clang: exit 0
san-compile: exit 0
san: exit 0
DRIFT []
PASS GCC + Clang + ASan/UBSan; authored installer only
```

Each executable also printed these exact lines:

```text
PASS RAW2+IAT: failure-stub cache replaced; 2 frames, exact pixels/guards, clock, stdcall/EAX
PASS precedence: later failure registrar wins; restoring audio routes restores provider
PASS lifecycle: required services, exclusive install, uninstall before decoder close, retry, partial registration
```

GCC and Clang used C11, `-Wall -Wextra -Werror`; Clang sanitizer run used
ASan/UBSan, nonrecovering errors and leak detection. One nice-10 compiler ran
at a time. The authored RAW2 decoder and metadata seam are not real Bink
codec evidence; failure injection is synthetic. No new boots, aggregate
builds, production edits, git writes, nested agents or schedules were made.

Command: `python3 tools/repo_guard.py tree`

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Command: `python3 build/w51-cine-review/check_review.py`
checks saved results, source hashes and completed owned documents without
rebuilding. The original recipe remains the root owner's normal rerun command.

The first run (`run-b5iwdq52`) also passed with DRIFT []. A later
live-hash check failed because another lane changed the broadly snapshotted
`runtime/include/d2r/user32_text_adapters.h`; all five W50 closure hashes
still matched. The final run above was repeated against the updated tree
and passed. Both evidence directories are retained.

Final saved-evidence check output:

```text
PASS review: 100 frozen inputs + 5 closure hashes match; GCC/Clang/sanitizers pass; 3 owned documents present
```
