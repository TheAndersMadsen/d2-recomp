# W61 focused build registration

READY TO COMMIT: focused registration only. No aggregate or CI-coverage claim.

Makefile adds `test-primary-adapter`, `test-cine-install`, and the lightweight
`test-build-registration` gate. The first two invoke the existing accepted
recipes directly, with explicit authored C test prerequisites for census
discovery. Each recipe already runs GCC, Clang, and Clang ASan/UBSan serially;
there is no redundant sanitizer target. Primary needs pkg-config/SDL3. Cine
also runs its legacy default audio-stub regression. Neither needs proprietary
inputs. Existing ordinary test/runtime/default targets are unchanged; neither
new fixture is CI-covered. CC/CFLAGS/BUILD_DIR overrides are not consumed by
the accepted recipes; their existing behavior is preserved.

Accepted inputs (byte-identical to these commits):

- Primary: `1bca78726d5f049fdee4930d1bf305c2f3bbca14`,
  `tests/astra_wave55/recipe.py` SHA256
  `89de8898124bfafd60a6e4222043d0c8de0e6ffec9627ef17ac5f8f4804f5cca`.
- Cine: `20ffe9a3e9896e2aa11234e6de3f86d8dbffcb6a`,
  `tests/astra_wave50/cine_install_recipe.py` SHA256
  `251a640be758307c1a589431e11eeb1b49f52e95767a81cc1e089996cc97e7b8`.

Verification uses minimal authored-source snapshots because both recipes
hardcode their original build parents. Copying their declared closures, headers,
and provenance docs beneath this lane's unique private root allows unmodified
recipes and real Make targets to execute without writing to other lanes.
No production file or existing recipe was changed. The outer input manifest
checks live drift; inner recipe manifests record compiled inputs. Every subprocess
is bounded, compilation is serial, and verification runs at nice 10 or lower
priority. Logs and artifacts are retained beneath `build/w61-build-registration/`.

## Verification and evidence

Exact command:

```sh
nice -n 10 python3 -B tests/astra_wave61/registration_test.py --execute
```

Output:

```text
RUN=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w61-build-registration/verify-uqhbqrno
test-primary-adapter-invoke: exit 0 (expected 0)
test-primary-adapter-failure: exit 2 (expected 2)
test-cine-install-invoke: exit 0 (expected 0)
test-cine-install-failure: exit 2 (expected 2)
census: exit 0 (expected 0)
ordinary-test-wiring: exit 0 (expected 0)
test-primary-adapter-matrix: exit 0 (expected 0)
test-cine-install-matrix: exit 0 (expected 0)
LIVE_DRIFT=[]
INPUTS_SHA256=f1b0944768aeab38691e51fab52e9a17ecb2fcc4b93a64c1eedebe8d66677360
RESULT_SHA256=e0b66168df3f20e110239f49d30d40f287c5b622318ea2a6e5bea96a72c803a0
PASS focused registration + accepted matrices
```

The matrix logs include primary gcc/clang/san success and `LIVE_DRIFT=[]`;
cine ends with `DRIFT []` and
`PASS GCC + Clang + ASan/UBSan; authored installer + legacy default regression`.

Additional bounded compiler-failure probe, using the same private snapshot and
a private PATH gcc shim that exits 23 (no compilation or source modification):

```sh
nice -n 10 timeout 150 python3 -B build/w61-build-registration/compiler_failure.py
```

```text
test-primary-adapter: expected compiler exit 23 => make exit 2
test-cine-install: expected compiler exit 23 => make exit 2
RUN=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w61-build-registration/compiler-failure-jdiydflo
RESULT_SHA256=073b5543a3684d1a966ab92d02889128317bfe9d6530f32b86a71324a57630ef
```

Nearby verification (private runner redirects existing gates' output globals and
TMPDIR into its own unique directory; no existing test is edited):

```sh
nice -n 10 timeout 180 python3 -B build/w61-build-registration/nearby.py
```

Results in `build/w61-build-registration/nearby-_wq6hc4a/`:

```text
Ran 6 tests in 0.145s
OK
census-unit: exit 0
Ran 20 tests in 1.238s
OK
guard: exit 0
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
new-target: exit 0
PASS focused registration
```

The six selected existing tests are AudioRegistration methods 0, 4, 9 and
MediaRegistration methods 0, 4, 9: declaration, preservation, and focused census.
The 20-test suite is `tests/test_test_registration.py`. The runner invokes
`python3 -B tools/repo_guard.py tree` and
`make --no-print-directory -j1 test-build-registration`. The latter produced
`verify-xpmb55kk/result.json`, SHA256
`d0dfe3f5e7903dca4431bca3ff132dbc4fb793ce51c539e3dda978a8a8f5291f`,
with empty drift. Both new C candidates are REGISTERED with exactly their
respective target and `ci_covered: false`.

`git diff --check -- Makefile` exited 0. Removing only the new 15-line block
reproduced `git show HEAD:Makefile` byte-for-byte. This proves preservation of
existing defaults and rules at verification time, not aggregate execution.

Initial harness attempts are retained honestly: `verify-1kjdagf6` failed because
the census JSON field is `status`, not `classification`; `verify-pdoh5enw`
failed because GNU make executes recursive recipe lines even under `-n`, so its
minimal snapshot's absent ordinary-test scripts reported errors. No aggregate
pass resulted. The corrected wiring check substitutes harmless Python and
recursive-make probes; final runs above passed. No boot, archive build, broad
export, git write, or nested agent was performed.

## Exact ready file list

- `Makefile`
- `tests/astra_wave61/registration_test.py`
- `docs/fleet/W61_BUILD_REGISTRATION.md`
- `docs/fleet/status/w61-build-registration.md`
- `docs/fleet/outbox/w61-build-registration.md`

Code hashes at handoff:

```text
6390187fadcec32c8dd45316dcf8caa97a1b5d12807c5a84bd0df6393d6f1fac  Makefile
29dd4d963f15cb2a049ad37f79703b0b6a789b99fdd6152684c25b5d1c1baff8  tests/astra_wave61/registration_test.py
```

Private evidence is not part of the ready list. No cross-owner change is needed.
