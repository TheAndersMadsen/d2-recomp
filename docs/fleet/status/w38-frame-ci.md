# w38-frame-ci status

Updated: 2026-10-07T20:40Z — CI owner per FLEET_WAVE38 (successor to
terminal w35-ci-media-preflight).

## Current task

Wire the completed dependency-free cine-frame lanes
(`test-cine-frame-copy`, `test-cine-frame-session`) into the appropriate
existing synthetic CI lane, preserving sanitizer policy, media dependency
preflight and incomplete semantics. No broad CI redesign.

## Done this wave

- `.github/workflows/ci.yml`: the two wave-36 cine-frame registrations
  (w36-build-frame-lanes; fixture owners w28-cine-copy / w29-cine-sequence)
  are appended to the existing **Synthetic C lanes** step of the
  `synthetic` job. Rationale recorded in the step comment: the lanes are
  synthetic C11 on authored pixels with **no FFmpeg/SDL/pkg-config
  dependency**, so they belong in the both-runner synthetic job — not the
  macOS-only `media` job whose brew/preflight legs exist for the
  pkg-config lanes. Nothing else moved: media job steps, preflight,
  expected-fail controls, skip/INCOMPLETE semantics, job matrix and
  invocation conventions (`nice -n 10 make -k -j3`, `tee build/ci/`) are
  byte-identical. The four `-sanitize` twins stay aggregate-only and are
  **not mentioned by literal name anywhere in ci.yml** (contract-enforced).
- `tests/astra_wave35/test_ci_media_lanes.py`: contract extended 24 → 28
  checks — new `FrameLanePlacement` class (frame lanes in the Synthetic C
  step only, never the Python step or the media job; not double-registered
  in `test:`/RUNTIME_EXTRA_TARGETS; registered `.PHONY` standalone in the
  Makefile), the frame twins joined `AGGREGATE_ONLY_TWINS` (absent from
  ci.yml + still `.PHONY` and discovered by `tools/check_all.sh --list`),
  frame lane sources added to `LANE_SOURCES`, and a new dry-run test
  proving the published dependency-free link sets (exact sources, no
  `-lav*`/`-lsw*`/`-lSDL3` flags). Inherited 24 checks unchanged in
  behaviour.
- `docs/fleet/status/w38-frame-ci.md`, `docs/fleet/outbox/w38-frame-ci.md`:
  created (owned).

## Verified (exact commands + key output)

Lanes run on this tree before wiring (GCC, one nice-10 compiler at a
time, unique out dir):

```text
$ out=build/w38-frame-ci/wire-gcc-20261007T203918Z
$ nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build" \
    test-cine-frame-copy test-cine-frame-copy-sanitize \
    test-cine-frame-session test-cine-frame-session-sanitize
cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
$ # (each oracle line printed twice: plain + ASan/UBSan) — rerun with grep -c PASS → 4, rc=0
```

CI contract suites after the edit:

```text
$ PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave25/test_ci_lane_contract.py
Ran 16 tests in 0.032s
OK
$ python3 tests/astra_wave35/test_ci_media_lanes.py
Ran 28 tests in 0.094s
OK
```

Discovery and repo guard:

```text
$ nice -n 10 tools/check_all.sh --list | grep cine-frame
test-cine-frame-copy
test-cine-frame-copy-sanitize
test-cine-frame-session
test-cine-frame-session-sanitize
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Explicit non-claims

- **No remote Actions claims**: nothing was run on, observed from or
  inferred about GitHub-hosted runners; this is local wiring + local
  contract verification only.
- The frame lanes prove the two published focused boundaries on authored
  pixels — no decoder, playback, registration, real-media, boot,
  gameplay or whole-game acceptance. Fixture-green never implies game
  completion.
- Sanitizer policy unchanged: twins stay aggregate-only; the runtime
  ASan/UBSan leg remains the Linux sanitizer coverage in CI.
- No global aggregate run; shared tree has in-flight owners' edits.

## Blockers

None.

## READY TO COMMIT

Files (complete and green):
- `.github/workflows/ci.yml`
- `tests/astra_wave35/test_ci_media_lanes.py`
- `docs/fleet/status/w38-frame-ci.md`
- `docs/fleet/outbox/w38-frame-ci.md`

Orchestrator verify commands:

```sh
out=build/w38-frame-ci/verify-$(date -u +%Y%m%dT%H%M%SZ)
nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build" \
  test-cine-frame-copy test-cine-frame-copy-sanitize \
  test-cine-frame-session test-cine-frame-session-sanitize
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave25/test_ci_lane_contract.py
nice -n 10 python3 tests/astra_wave35/test_ci_media_lanes.py
nice -n 10 tools/check_all.sh --list | grep cine-frame
nice -n 10 python3 tools/repo_guard.py tree
```

## Next

- Watch the next build-owner aggregate: the frame lanes join it
  aggregate-side (defaults 63 → 67 targets), their CI legs are now the
  synthetic job's.
- If a future lane gains a real media dependency, it belongs in
  `jobs.media` behind the pkg-config preflight — not here.
