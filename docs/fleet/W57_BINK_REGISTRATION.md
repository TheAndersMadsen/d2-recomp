# W57 Bink-only registration implementation

Status: implementation complete and verified in the owned private build;
application to the shared source is awaiting corrected runtime file ownership.
The brief names `runtime/src/audio_stubs.c` and
`runtime/include/d2r/audio_stubs.h`, neither of which exists. The actual
registrar is `d2r_register_audio_stubs` in
`runtime/src/audio_stub_adapters.c`, declared in
`runtime/include/d2r/audio_stub_adapters.h`. The brief explicitly requires
proposing the actual paths instead of editing unowned files. No shared source
has been changed and no unresolved new API reference has been introduced.

Read FLEET.md, fleet README, W50_CINE_INSTALL.md and W51_CINE_REVIEW.md.
Recent primary review/adapter and Excel loader status records do not claim
these runtime paths; the task also states that no current worker owns them.
The existing fixture recipe is `tests/astra_wave50/cine_install_recipe.py`,
not `tests/astra_wave50/recipe.py`.

## Reviewable implementation

`build/w57-bink-registration/implementation.patch` contains the complete change
for exactly these six source files, with baseline/proposed SHA-256 recorded in
`build/w57-bink-registration/proposal-hashes.json`:

- runtime/src/audio_stub_adapters.c
- runtime/include/d2r/audio_stub_adapters.h
- platform/host/game_cine_session.c
- platform/host/game_cine_session.h
- tests/astra_wave50/cine_install_test.c
- tests/astra_wave50/cine_install_recipe.py

The new `d2r_register_bink_playback_stubs()` filters the existing registration
table by `D2R_AUDIO_SCOPE_BINK`. It registers all nine existing Bink bodies,
using their existing stdcall argument counts and callback behavior. The full
registrar uses the same helper without filtering, preserving its 17 rows and
legacy default behavior. Both attempt all selected rows and report any error;
neither changes callback tables. There are no duplicate vendor bodies.

The session consumes the focused registrar. Its approval macro name/value is
preserved for compatibility, with the narrowed effect documented in its header.
Install no longer needs to precede DirectDraw registration. Bink replacement,
externally serialized callback ownership, terminal registration failure,
uninstall-before-destroy and retryable cleanup contracts remain unchanged.

The extended authored PE/IAT fixture caches sentinels for both DirectDraw rows,
all six Smacker rows, and both DSOUND ordinals. Synthetic verified DSOUND
contracts allow those ordinal sentinels to execute. Checks preserve their
behavior/stack cleanup across rejected and successful installs, competing
sessions, failed unmap, close retry, registration failure and successful close.
All nine Bink cached sentinels are checked as replaced, including the three
non-playback default routes. Existing exact pixels/guards, two-frame timing,
EAX/stdcall, decoder ownership and callback teardown checks remain.

Failure injection now rejects BinkOpen in the middle of the real per-row shim
registration, rather than reporting failure after a fully successful registrar.
The test verifies nine attempts, the failed row's cached sentinel retained,
and the other eight rows replaced without callback publication. Dispatch is
reset before the subsequent fresh install, resolving W51's fixture clarification.
The separate existing default audio-stub fixture is compiled and run unchanged
against the same frozen runtime for GCC, Clang and Clang ASan/UBSan.

## Verification

Command (private proposal, not the unchanged live recipe):

```sh
python3 build/w57-bink-registration/draft/tests/astra_wave50/cine_install_recipe.py
```

Final saved stdout: `build/w57-bink-registration/draft-verification-final.log`.
Actual frozen evidence directory:
`build/w57-bink-registration/draft/build/w57-bink-registration/run-s_s5qw3z/`.
The recipe prints its path relative to the private draft root. It snapshots
102 inputs, hashes before compilation, retains exact argv/logs, checks drift,
and runs one nice-10 compiler at a time with C11, -Wall -Wextra -Werror.

```text
gcc-compile: exit 0
gcc: exit 0
gcc-default-compile: exit 0
gcc-default: exit 0
clang-compile: exit 0
clang: exit 0
clang-default-compile: exit 0
clang-default: exit 0
san-compile: exit 0
san: exit 0
san-default-compile: exit 0
san-default: exit 0
DRIFT []
PASS GCC + Clang + ASan/UBSan; authored installer + legacy default regression
```

Every installer executable prints:

```text
PASS RAW2+IAT: failure-stub cache replaced; 2 frames, exact pixels/guards, clock, stdcall/EAX
PASS precedence: later failure registrar wins; restoring Bink routes restores provider
PASS isolation: cached DirectDraw/Smacker/DSound routes survive install, failure, retry and close; all nine Bink rows attempted
PASS lifecycle: required services, exclusive install, uninstall before decoder close, retry, partial registration
```

Every default regression prints `audio stubs: PASS` (including its expected
unknown-import and wrong-ABI diagnostic traps). Sanitizers include leak checking.

No real movie, boot activation, aggregate build, git write, schedule or nested
agent was used. Authored RAW2 remains a decoder seam, not real codec evidence.
Shared application and a live-root frozen verification remain pending ownership
assignment for the two actual runtime paths; the private proof does not claim
that the shared-tree installer has changed.

Additional negative control:

```sh
python3 build/w57-bink-registration/check_negative.py
```

```text
PASS negative control: legacy full registrar rejected by unrelated cached-IAT sentinel assertion
```

This compiles the same frozen fixture with only the session registrar call
changed back to the full registrar. The executable fails at `check_sentinels`,
confirming the regression assertion detects the original collateral replacement.
Core dumps are disabled for the intentional failure. Its compile/run logs are
retained under the private lane. A final SHA-256 check confirmed all six shared
baselines unchanged and all six proposed files equal to the patch manifest.
