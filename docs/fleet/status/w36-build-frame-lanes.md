# w36-build-frame-lanes status

Updated: 2026-10-07T20:25Z — sole build-rules owner per FLEET_WAVE36
(successor to w34-build-media-lanes).

## Current task

Register the two completed cine frame regressions as focused stable
Makefile lanes (normal + sanitizer), extend attribution rosters through
wave 36, explicit no-aggregate wave.

## Done this wave

- `Makefile`: new `test-cine-frame-copy{,-sanitize}` and
  `test-cine-frame-session{,-sanitize}` — exact published frozen link
  sets (CINE_FRAME_COPY.md w28 / CINE_FRAME_SESSION.md w29, identical to
  `tools/run_fleet_fixture.py` specs and CINE_PORTABLE_RECIPE lanes 1/2),
  no FFmpeg/SDL/pkg-config dependency, no extra link flags, sanitizer
  twins with the owners' published flags+env. Existing media lanes
  (`test-cine-rate{,-sanitize}`, `test-audio-async{,-sanitize}`), their
  expected-fail control and all INCOMPLETE semantics untouched. No
  `game_runtime`, no wave-35 thread-barrier sources in any link set.
- `tools/check_all.sh`: roster parsing now reads `FLEET_WAVE35.md` and
  `FLEET_WAVE36.md`; new lane representatives attribute to the fixture
  owners (w28-cine-copy / w29-cine-sequence).
- `docs/BUILD.md`: wave-36 registration section; still-open list
  corrected (runner-only lanes remain runner-only; cine-frame lanes now
  registered); roster description through FLEET_WAVE36.
- `docs/fleet/FLEET_STATUS.md`: wave-36 dashboard section with the
  explicit no-aggregate claim (117/4 frozen snapshot stands; active
  w35 winshim edits in flight).
- `docs/fleet/outbox/w36-build-frame-lanes.md`: CI wiring proposal to
  w35-ci-media-preflight. **CI (`.github/workflows/ci.yml`) not edited.**

## Verified (exact commands + key output)

Focused lanes, one nice-10 compiler at a time, unique out dirs:

```text
$ out=$(mktemp -d build/w36-build-frame-lanes/focused-gcc-XXXXXX)
$ nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build" \
    test-cine-frame-copy test-cine-frame-copy-sanitize \
    test-cine-frame-session test-cine-frame-session-sanitize
cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
# (each line printed twice: plain and ASan/UBSan runs; 4/4 green)
$ out=$(mktemp -d build/w36-build-frame-lanes/focused-clang-XXXXXX)
$ nice -n 10 make --no-print-directory CC=clang BUILD_DIR="$out/build" …
# same 4/4 green, same oracle lines (build/w36-build-frame-lanes/focused-clang-LlJJXt)
```

Preserved media targets re-run live (gcc, `build/w36-build-frame-lanes/
preserved-gcc-a7ytsj`): `test-cine-rate` → structural/lifecycle/rate
PASS, `real clock: SKIP (no private sample supplied)` as published;
`test-audio-async` → stop/natural/lifecycle PASS and the `--skip-close`
expected-fail control tripped exactly as published (exit 1 +
`atomic_load(&p->active) == 0`).

Frozen-snapshot runner check (also proves wave-36 roster parsing):

```text
$ nice -n 10 tools/check_all.sh --cc gcc --target test-cine-frame-copy \
    --target test-cine-frame-session --out-parent build/w36-build-frame-lanes/check
RUN build/w36-build-frame-lanes/check/20261007T202451Z-2u2lns1l
PASS gcc    test-cine-frame-copy     0.44s owner=w28-cine-copy
PASS gcc    test-cine-frame-session  0.37s owner=w29-cine-sequence
PASS python repo-guard              0.07s owner=w36-build-frame-lanes
RESULT 3 passed, 0 failed/incomplete
```

Guards:

```text
$ nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
$ nice -n 10 python3 tools/check_test_registration.py | tail -1
RESULT 12 candidate(s), 0 gap(s)
$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave25/test_ci_lane_contract.py
Ran 16 tests … OK
$ nice -n 10 python3 tests/astra_wave35/test_ci_media_lanes.py
Ran 24 tests … OK
$ nice -n 10 python3 tools/check_doc_links.py --root .
check_doc_links: clean — no broken repository links (0 broken)
$ nice -n 10 tools/check_all.sh --list | grep cine-frame
test-cine-frame-copy / -sanitize / test-cine-frame-session / -sanitize
```

## Explicit no-aggregate claim

No full aggregate was started, collected or extended this wave:
w35-thread-membership actively owns `runtime/src/winshim.c` (+header)
and other owners are editing in flight. The latest frozen aggregate
remains `build/privatebuild/aggregate/20261007T193307Z-cvv62sc3`
(117 PASS / 0 FAIL / 4 INCOMPLETE) — nothing in it re-run or rehashed.
The four new lanes join the next aggregate (defaults 63 → 67 targets ⇒
137 rows).

## READY TO COMMIT

Files (all complete and green):
- `Makefile`
- `tools/check_all.sh`
- `docs/BUILD.md`
- `docs/fleet/FLEET_STATUS.md`
- `docs/fleet/status/w36-build-frame-lanes.md`
- `docs/fleet/outbox/w36-build-frame-lanes.md`

Orchestrator verify commands:

```sh
out=$(mktemp -d build/w36-build-frame-lanes/verify-XXXXXX)
nice -n 10 make --no-print-directory CC=gcc BUILD_DIR="$out/build" \
  test-cine-frame-copy test-cine-frame-copy-sanitize \
  test-cine-frame-session test-cine-frame-session-sanitize
nice -n 10 python3 tools/repo_guard.py tree
nice -n 10 python3 tools/check_test_registration.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave25/test_ci_lane_contract.py
nice -n 10 python3 tests/astra_wave35/test_ci_media_lanes.py
nice -n 10 python3 tools/check_doc_links.py --root .
```

Non-claims: the new lanes prove the two published focused boundaries on
authored pixels only — no decoder, playback, guest-import registration,
real-media, boot, gameplay, Apple-device or whole-game acceptance.

## Not registered (per mission)

- `game_runtime` (w33-runtime-prepare, in flight) — absent from every
  link set; no lane added.
- wave-35 thread-membership / join-barrier fixtures — no lane added.

## Next

- If w35-ci-media-preflight accepts, they wire the four lanes into CI
  (their file, their patch).
- Next build owner: run the next frozen aggregate once winshim settles;
  the four lanes plus everything after 19:33Z get measured then.
