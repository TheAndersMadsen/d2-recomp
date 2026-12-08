# W58 Bink registrar application

Status: applied to the shared source; focused verification passed. Ready for
independent review before commit. Corrected ownership authorizes the actual
runtime audio_stub_adapters.c/h and cine_install_recipe.py paths.

Before application, all 102 shared inputs matched the W57 draft base (the six
edited files were compared to proposal-hashes.json baseline hashes). All six
private proposed hashes matched, and patch dry-run passed with fuzz disabled.
Evidence: build/w58-bink-apply/preapply-comparison.json. No input drift or merge
resolution was needed. Concurrent primary/Excel/resource edits were preserved.

Applied the exact W57 six-file proposal, then changed only its recipe output
base from build/w57-bink-registration to the owned build/w58-bink-apply.
Final six hashes: build/w58-bink-apply/applied-hashes.json.

The focused registrar filters existing rows by D2R_AUDIO_SCOPE_BINK and reuses
all nine existing callback-aware bodies and stdcall contracts. The full public
registrar still installs its original 17 rows through the same helper. No body
duplication or existing ABI change. Registration attempts every selected row,
returns failure if any fails, and does not alter callback tables.

The cinematic session now invokes the focused registrar. The approval macro
name/value and lifecycle contracts stay intact. DirectDraw/Smacker/DSound cached
IAT sentinels survive rejected/successful install, competing sessions, unmap
failure, close retry, row-registration failure and successful close. Failure
injection rejects BinkOpen mid-table, proves nine attempts and eight successful
replacements without callback publication, and resets dispatch before reuse.
All nine cached Bink routes are checked as replaced after successful install.

This is authored RAW2 seam evidence, not real Bink codec or boot acceptance.
No boots, aggregate builds, git writes, schedules or nested agents were used,
as requested. Independent review and any commit remain with the orchestrator.

## Exact files

- `runtime/src/audio_stub_adapters.c`
- `runtime/include/d2r/audio_stub_adapters.h`
- `platform/host/game_cine_session.c`
- `platform/host/game_cine_session.h`
- `tests/astra_wave50/cine_install_test.c`
- `tests/astra_wave50/cine_install_recipe.py`
- `docs/fleet/W58_BINK_APPLY.md`
- `docs/fleet/status/w58-bink-apply.md`
- `docs/fleet/outbox/w58-bink-apply.md`

## Verification

```sh
python3 tests/astra_wave50/cine_install_recipe.py
```

Saved output: `build/w58-bink-apply/verification.log`. Exact argv, per-step logs,
102 SHA-256 input hashes, frozen sources and drift/result records:
`build/w58-bink-apply/run-u6p_dzop/`.

```text
FROZEN build/w58-bink-apply/run-u6p_dzop (102 inputs)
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

Each installer also reports:

```text
PASS RAW2+IAT: failure-stub cache replaced; 2 frames, exact pixels/guards, clock, stdcall/EAX
PASS precedence: later failure registrar wins; restoring Bink routes restores provider
PASS isolation: cached DirectDraw/Smacker/DSound routes survive install, failure, retry and close; all nine Bink rows attempted
PASS lifecycle: required services, exclusive install, uninstall before decoder close, retry, partial registration
```

Each unchanged default regression reports `audio stubs: PASS`; its unknown
import/wrong ABI traps are expected. C11, -Wall -Wextra -Werror, one nice-10
compiler at a time; sanitizer checks include leaks.

```sh
python3 build/w58-bink-apply/check_negative.py build/w58-bink-apply/run-u6p_dzop
```

```text
PASS negative control: legacy full registrar rejected by unrelated cached-IAT sentinel assertion
```

The negative control substitutes only the full registrar call in a private copy
of the frozen session; the fixture aborts at check_sentinels, as required.
Core dumps disabled. Exact compile argv and logs are under the owned build lane.

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check` for the six source files passed with no output.
Final evidence/live drift check: `python3 build/w58-bink-apply/check_evidence.py`.
