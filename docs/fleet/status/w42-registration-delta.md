# w42-registration-delta

Updated: 2026-10-07T23:59Z. Test sub-agent; sole deliverable an exact
bounded registration delta for completed w40/w41 tests, addressed to the
active Makefile owner (w40-focused-registration) and CI owner
(w41-exit-ci). Read-only toward Makefile / host.mk / tools/check_all.sh /
ci.yml — no edit to any owner's file. No applicable AGENTS.md in owned
paths or ancestors.

## Current task

DONE. Audited registration state of all 11 completed w40/w41 tests, pinned
input hashes, extracted exact source/header closures (preprocessor-only
`gcc -MM`, no test compiled or executed), confirmed absence of all proposed
target names via make dry-run, and published the delta with minimal target
groups and a dual-compiler ledger.

## Deliverable

`docs/fleet/REGISTRATION_DELTA_W42.md` (OWNED) — census (11/11
UNREGISTERED at the pinned snapshot), Groups A/B/C Makefile proposals,
CI wiring proposal, dual-compiler ledger (no duplicate dualcompiler
executions), commit-ordering prerequisites, deliberate exclusions
(`test_exit_independent.py` stays unregistered by owner decision;
runningwave42/dispatch and gameplay excluded from all claims).

Drift addendum §0 (added 23:59Z): w40-focused-registration and w41-exit-ci
proved terminal mid-audit — w42-build-integration inherited
Makefile/check_all (per docs/FLEET_WAVE42.md) and landed Group A1
`test-user32-cooperative-exit{,-sanitize}` verbatim from my proposed
closure (audit: REGISTERED, ci=no; make -n evidence). Re-audit: 9 of the
remaining 10 candidates still UNREGISTERED. Outbox re-addressed
accordingly (TO w42-build-integration now leads; no wave-42 ci.yml owner
exists, CI items routed through build owner/root).

## Verified (exact commands + key output)

```text
$ python3 tools/check_test_registration.py --candidate <11 w40/w41 tests>
audited: Makefile, platform/host/host.mk, .github/workflows/ci.yml | make targets: 127 | ci invocations: … test-cooperative-exit …
UNREGISTERED …(each of the 11)…
RESULT 11 candidate(s), 11 gap(s)

$ tools/check_all.sh --list          # 74 default targets; none of the proposed names
$ make --no-print-directory -n test-user32-cooperative-exit
make: *** No rule to make target 'test-user32-cooperative-exit'.  Stop.   # (all 10 proposed names)
$ make --no-print-directory -n test-cooperative-exit test-cine-surface-owner
python3 tests/astra_wave38/test_cooperative_exit.py
cc -std=c11 -O0 -g -Wall -Wextra -Werror -O1 -Werror … -o build/cine_surface_owner_test …
timeout 30 build/cine_surface_owner_test

$ nice -n 10 gcc -MM …(one sequential compiler, preprocessor-only)…
evidence/mm_{crt,user32,gfxlock,pixcontract,packed,workerstop,grtsession,rtsessionreview}.d
# header closures: e.g. user32 → address_space,cpu,dispatch,pe_image,teb,user32_adapters,user32shim,winshim .h

$ sha256sum Makefile platform/host/host.mk .github/workflows/ci.yml tools/check_all.sh
6b1fa9d3…  Makefile   8e7030eb…  host.mk   4c423c1f…  ci.yml   839ac2bd…  check_all.sh (untracked)

$ git ls-files --error-unmatch <closure source>  # tracked/untracked census
# untracked closure prerequisites: crt_native.{c,h}, cine_graphics_lock.{c,h},
# cine_surface_provider_bridge.c, cine_playback_provider.c, cine_binding.c,
# cine_decoder_bridge.c, cine_packed_present.{c,h}, game_runtime.c,
# game_runtime_session.{c,h}, game_audio_binding.c, game_session.c, sdl_audio.c,
# mixer.c, dsound_adapters.c, platform/apple/{apple_session,apple_audio,
# apple_lifecycle,apple_user32_input,apple_controls}.c

$ grep -l "priv/\|assets/" tests/astra_wave4{0,1}/…   # no real dependency
# only hit: negative-assertion string literal inside test_exit_ci.py
```

Evidence frozen under `build/w42-registration-delta/evidence/`
(candidates.txt, check_all_list.txt, absence_dryrun.txt,
existing_wave40_dryrun.txt, inputs.sha256, mm_*.d,
closure_tracking.txt, registration_files_state.txt).

Not run: any make build target, any test, any aggregate, any boot; nothing
outside the owned files and the ignored `build/w42-registration-delta/`
tree was written. Inherited dirty changes everywhere preserved.

## READY TO COMMIT

- `docs/fleet/REGISTRATION_DELTA_W42.md`
- `docs/fleet/status/w42-registration-delta.md` (this file)
- `docs/fleet/outbox/w42-registration-delta.md`

Orchestrator verify commands (all read-only):

```sh
python3 tools/check_test_registration.py --candidate \
  tests/astra_wave40/user32_cooperative_exit_test.c --candidate \
  tests/astra_wave41/test_cooperative_certificates.py --candidate \
  tests/astra_wave41/worker_stop_binding_test.c        # UNREGISTERED xN, tool exit 2 = gaps exist
tools/check_all.sh --list                              # 74 targets; proposed names absent
make --no-print-directory -n test-cooperative-exit test-cine-surface-owner
python3 tools/check_doc_links.py --root .
python3 tools/repo_guard.py tree
```

## Non-claims

No lane exists yet (my delta is a proposal); no registration, CI, build,
test-pass, production-admission, boot, gameplay, Apple-device or aggregate
claim of any kind. dispatch.c/winshim remain under their owners;
runningwave42 and w41-targeted-gameplay turf untouched.

## Next

- w42-build-integration: land Groups A2–A6/B/C (or a subset) with the
  `representatives` additions; respect the §5 commit ordering; route the
  §7 CI items (no wave-42 ci.yml owner).
- Root: the next frozen aggregate owner extends the debt ledger
  (76 → 89) once the groups land; USER32/CRT review items unchanged.

## Non-claims addendum

The landed USER32 lane is w42-build-integration's work, not mine; my
dry-run of it (`user32_landed_dryrun.txt`) proves the plan matches the
proposed closure and nothing more — no execution, pass, or CI claim.
