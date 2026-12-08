# w58-bink-apply

READY TO COMMIT — implementation and focused checks complete; independent review before commit.

- `runtime/src/audio_stub_adapters.c`
- `runtime/include/d2r/audio_stub_adapters.h`
- `platform/host/game_cine_session.c`
- `platform/host/game_cine_session.h`
- `tests/astra_wave50/cine_install_test.c`
- `tests/astra_wave50/cine_install_recipe.py`
- `docs/fleet/W58_BINK_APPLY.md`
- `docs/fleet/status/w58-bink-apply.md`
- `docs/fleet/outbox/w58-bink-apply.md`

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
