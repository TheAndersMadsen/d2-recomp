# W59 independent Bink-only review

Decision: **ACCEPT the exact bounded six-file source closure.** No blocking
production defect found. Required current-installation documentation correction
is a root proposal below, not an edit to historical documents.

Read FLEET.md, fleet README, W58_BINK_APPLY.md, W57_BINK_REGISTRATION.md and
W51_CINE_REVIEW.md; independently inspected the six-file diff, registrar bodies,
callback setters, dispatch cache replacement, provider destruction, binding
cleanup and authored fixture. The actual recipe is
`tests/astra_wave50/cine_install_recipe.py`; `tests/astra_wave50/recipe.py`
does not exist. Production files remained read-only.

## Findings and precise source pins

- `runtime/src/audio_stub_adapters.c:25-40,221-243,260-278`: the scope filter
  selects exactly nine Bink rows, preserving table order, function pointers,
  `stack_bytes / 4` and STDCALL. The unchanged bodies at 85-127 and 205-211
  retain playback/lifecycle behavior (six callback-backed operations and three
  default-only operations). No body duplication, invented vendor ABI, new
  parameter interpretation or stack change. `register_rows(0)` preserves all
  17 original full-registrar rows and error accumulation. DirectSound ordinal
  registration at 281-295 is untouched. Neither registrar modifies callbacks.
- `runtime/src/dispatch.c:57-92`: registration replaces only matching keys but
  invalidates the entire binding cache. Thus “cached routes intact” means
  preserved registered handlers and observable IAT behavior, not that cache
  cells stay populated. Fixture `cine_install_test.c:109-144,186-202,234-303`
  executes cached sentinels for both DirectDraw rows, all six Smacker rows and
  both DSOUND ordinals before/after install, rejection, cleanup failure/retry
  and partial registration. DSOUND contracts are explicitly authored at
  157-163; this does not promote real catalogue ordinals to verified status.
  Nine cached Bink routes are replaced, including the three default-only rows.
- `game_cine_session.c:26-42`: rejects wrong approval, non-READY state and
  competing installation before mutation; registers Bink before publishing
  callbacks. `audio_stub_adapters.c:69-76` validates complete callback tables
  before mutation. Mid-table BinkOpen rejection is injected at fixture 76-85;
  263-286 proves nine attempts, eight replacements, the failed cached route
  retained, no callback publication, terminal retry rejection, and dispatch
  reset before a fresh session. This resolves W51's fixture clarification.
  Failure has no rollback and does not itself poison/reserve dispatch: abort
  startup, close, and reset/retire dispatch remain host obligations.
- `game_cine_session.h:25-40` retains external serialization, quiescent guest
  setup/teardown, arena gate, no external callback ownership and no restoration.
  Approval name/value remain compatible. `game_cine_session.c:45-62` unpublishes
  callbacks before destruction and holds the installed slot across failed
  destruction. `cine_playback_provider.c:106-111` retains its allocation when
  binding destroy fails; `cine_binding.c:19-25,34-49,109-121` clears decoder
  ownership before close, retains failed mappings and safely retries unmap.
  Fixture 242-260 verifies one decoder close, absent callbacks, refused rival
  installation, successful retry and idempotent close. Borrowed resources must
  survive retries; this is not concurrency safety or guaranteed unmap recovery.

## Exact accepted closure

Six hashes match W58's applied manifest. The review run's `inputs.json` pins all
102 frozen inputs; acceptance is limited to that dependency snapshot. SHA-256:

- `runtime/src/audio_stub_adapters.c`: `6cac74b225c3315c59f2f0bd263ff8fc049570086c5c6b358a53bb55a71bac8d`
- `runtime/include/d2r/audio_stub_adapters.h`: `e4f73bfcd63394ef3649cd2f307e240bfe1cc4d8447eed77fff47f878bcdae1e`
- `platform/host/game_cine_session.c`: `66d8e15bec05187b2363e5b3fa9b335692edf01ccaa6e0213912f2ac51b35685`
- `platform/host/game_cine_session.h`: `0254d8a036891badca6bd9da99cc6dcc9eb4f1e92ddba3d456785ce8d2c88723`
- `tests/astra_wave50/cine_install_test.c`: `bfd21293befb109ba8fd8f0beac5aa5ee3acd6af4e0c7643a1b0abd81254663a`
- `tests/astra_wave50/cine_install_recipe.py`: `251a640be758307c1a589431e11eeb1b49f52e95767a81cc1e089996cc97e7b8`


## Independent verification

Command: `python3 build/w59-bink-review/run_review.py`

The retained driver executes the public recipe with only its output base changed
in memory from `build/w58-bink-apply` to the owned `build/w59-bink-review`.
Compiler flags, assertions, frozen inputs and drift checks are unchanged; the
original recipe is frozen too. No writes to another lane are needed.
Exact argv, logs, result/drift records and sources are in
`build/w59-bink-review/run-cs60skyy/`; complete output is
`build/w59-bink-review/verification.log`.

```text
FROZEN build/w59-bink-review/run-cs60skyy (102 inputs)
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

Each installer prints:

```text
PASS RAW2+IAT: failure-stub cache replaced; 2 frames, exact pixels/guards, clock, stdcall/EAX
PASS precedence: later failure registrar wins; restoring Bink routes restores provider
PASS isolation: cached DirectDraw/Smacker/DSound routes survive install, failure, retry and close; all nine Bink rows attempted
PASS lifecycle: required services, exclusive install, uninstall before decoder close, retry, partial registration
```

Each unchanged legacy fixture prints `audio stubs: PASS`; its unknown JPEG
import and mismatched DSOUND ABI traps are expected. All compiles use C11,
-Wall -Wextra -Werror, one nice-10 compiler at a time; sanitizers include leaks.

Command:
`python3 build/w59-bink-review/check_negative.py build/w59-bink-review/run-cs60skyy`

```text
PASS negative control: legacy full registrar rejected by unrelated cached-IAT sentinel assertion
```

Reviewed and copied W58's negative driver into this owned lane, then reran it
against the independent snapshot. It changes only the session's focused call to
the full registrar in a private C file, compiles successfully and aborts at
`check_sentinels`. Logs, command and result are retained under this lane;
core dumps disabled. This confirms detection of the original collateral bug.

Command: `python3 tools/repo_guard.py tree`

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check -- runtime/src/audio_stub_adapters.c runtime/include/d2r/audio_stub_adapters.h platform/host/game_cine_session.c platform/host/game_cine_session.h tests/astra_wave50/cine_install_test.c tests/astra_wave50/cine_install_recipe.py`
passed with no output.

Command: `python3 build/w59-bink-review/check_review.py` verifies saved results,
all frozen/live input hashes, six closure hashes and the completed owned docs.

```text
PASS review: 102 frozen/live inputs + 6 closure hashes match; GCC/Clang/sanitizers + legacy pass; negative control detected; 3 owned documents present
```

## Required root proposal and scope limits

Root should publish corrected current installation guidance, explicitly
superseding `docs/fleet/W50_CINE_INSTALL.md:23-26,52-64,68-70,91-93` and W51's
historical routing/test observations. Current sequence: dispatch and failure
registrars, focused Bink registration, callback publication. The installer no
longer needs to precede native DirectDraw and leaves DirectDraw, Smacker and
DSOUND handlers unchanged. Preserve quiescence, exclusive callback ownership,
no later Bink overwrite, uninstall-before-destroy and reset-after-failure rules.
Document actual mid-row failure injection/reset coverage and current public
recipe output lane. Keep historical evidence identifiable as historical.
This documentation action is required for a current handoff, but does not block
acceptance of the reviewed source. No historical/unowned docs edited here.

Root's normal rerun: `python3 tests/astra_wave50/cine_install_recipe.py`.
This review does not assert completion of a separate root rerun.

Authored RAW2/IAT seam only: no real movie codec, movie audio, native gameplay,
device presentation, boot activation or concurrent arbitrary setter acceptance.
No boots, aggregate builds, git writes, schedules or nested agents were used.
