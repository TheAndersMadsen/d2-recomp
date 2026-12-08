# w43-surface-ci — surface-owner lane wired into CI (ready)

READY TO COMMIT for the owned delta. Root alone commits; the ci.yml diff vs
HEAD still contains inherited dirty edits from earlier waves (w41-exit-ci
wiring, log tee/artifact lanes, defaults shell), preserved untouched — this
task's delta is purely additive (+20 lines: 164→184 insertions, deletions
still exactly 3).

Done: wired the already-registered dependency-free
`test-cine-surface-owner` (w40-focused-registration lane, consumed as
published — Makefile untouched, w42-build-integration's ownership
respected) into the existing `synthetic` job's "Synthetic C lanes" step
exactly once, guarded to the Linux runner. The published recipe links with
`-Wl,--wrap=d2r_mem_unmap` (GNU ld); Apple's macOS ld64 does not implement
`--wrap`, so the invocation sits behind `if [[ "$RUNNER_OS" == "Linux" ]]`
— honest placement on this Linux host, no macOS portability or remote
Actions claim. The macOS leg keeps its existing synthetic C lanes only
(proved by a local RUNNER_OS=macOS step simulation: exit 0, zero
surface-owner invocations). Sanitizer twin `test-cine-surface-owner-sanitize`
stays aggregate-only per the existing policy (runtime-matrix already
sanitizes linked cores on Linux); no sanitizer or per-compiler matrix
duplication. Cooperative-exit Python lane, media FFmpeg/SDL macOS job and
all inherited CI work byte-preserved; runtime-matrix untouched.

Pre-existing inherited failures (NOT introduced by this task, verified at
baseline before my edit): `tests/astra_wave25/test_ci_lane_contract.py`
1/16 (`test_synthetic_job_is_synthetic_only` trips on w41's inherited
comment "no priv/ access" — a negative statement inside a comment), and
`tests/astra_wave37/test_registration_census.py` 1/8 (`REGISTERED == 13`
pin stale since the w42 census curated two more entries; the w42 delta
test asserts == 15 and passed at baseline). Both documented in PROPOSALS.

FILES (exact owned delta):

- .github/workflows/ci.yml — wave-43 comment paragraph + Linux-guarded
  `test-cine-surface-owner` append inside the existing "Synthetic C lanes"
  step only
- tests/astra_wave43/test_surface_ci.py — new 22-check placement/
  preservation/failure-propagation contract, runs the actual focused target
  on this host
- docs/fleet/status/w43-surface-ci.md, docs/fleet/outbox/w43-surface-ci.md

VERIFY (all run on this tree, aarch64 Linux, this host):

`nice -n 10 make --no-print-directory -k -j3 test-cine-surface-owner`

exit 0: `surface owner: PASS allocation / bounds / context / generation /
RW / release / thread / retry / actual frame copy` … `PASS concurrent
release / protect / close / arena teardown wait for callback pin` …
`standalone opt-in proof only; no Glide integration or playback activation`

`python3 tests/astra_wave43/test_surface_ci.py`

22/22 PASS, `RESULT 0 group(s) failed` (exactly one live invocation, Linux
guard scopes only this lane, runtime-matrix/core/media clean, twin absent
from ci.yml, all inherited lanes kept, `make -n -B` plans the published
closure + wrap + timeout 30, target green on this host, exit-3/exit-0
propagation controls through the bash -eo pipefail tee pipeline).

Exact CI step simulation (unique dir, `build/w43-surface-ci/
<ts>-step-sim/step.sh`, `RUNNER_OS=Linux bash -eo pipefail step.sh`):
`LINUX_LEG_EXIT=0`; `build/ci/cine-surface-owner.log` ends with the three
surface-owner lines above. `RUNNER_OS=macOS` variant: exit 0, no
surface-owner log produced (skip proved, not claimed).

`python3 tools/check_test_registration.py --candidate tests/astra_wave38/cine_surface_owner_test.c`

`REGISTERED … [targets: test-cine-surface-owner,test-cine-surface-owner-sanitize]  ci=yes` (was ci=no)

Inherited suites after the edit:
- `python3 tests/astra_wave35/test_ci_media_lanes.py` → `Ran 28 tests … OK`
- `python3 tests/astra_wave41/test_exit_ci.py` → `RESULT 0 group(s) failed`
- `python3 tests/test_test_registration.py` → OK
- `python3 tools/repo_guard.py tree` → `repo_guard: clean (0 violations)`
- PyYAML parse of ci.yml: jobs = guard, media, runtime-matrix, synthetic, test
- `tests/astra_wave25` (1 inherited failure, above) and
  `tests/astra_wave37` (1 inherited failure, above) unchanged vs baseline;
  `tests/astra_wave42/test_registration_delta.py` now 6/7 — only
  `test_surface_owner_registered_without_any_ci_claim` fails, with the
  test's own instruction "if wiring lands, re-pin deliberately".

STATUS: done for the wiring mission. Not claimed: GitHub Actions execution,
macOS linkage of the wrapped lane, Makefile/check_all.sh changes, sanitizer
twin CI coverage, surface-owner production activation.

NEXT: root commits the owned delta and applies the census re-pin proposal;
see outbox for w42-build-integration coordination (informational) and the
two inherited-failure fixes.
