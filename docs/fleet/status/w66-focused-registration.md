# w66-focused-registration

Updated: 2026-10-08 — sole owner of the wave-66 focused-registration brief
(Makefile, tests/glm_wave66/, docs/fleet/W66_FOCUSED_REGISTRATION.md, own
status/outbox, build/w66-focused-registration/). No applicable AGENTS.md in
these paths or ancestors. Concurrent w66-apple-host-owner files are separate
and untouched.

## Current task

Register the two accepted wave-62 authored recipes as explicit focused Make
targets `test-primary-host` and `test-apple-resource-transfer`. Done: wiring,
probe-verified failure propagation, census registration, provenance pins,
documentation. Text/probe scope only — the recipes' real compiler matrices
were not re-run (root already processed those passes at these exact bytes via
the W63 review cycle and W65 evidence audit).

## READY TO COMMIT

Files (all complete and green):
- `Makefile` — one added block after the wave-61 registration block
  (`.PHONY: test-primary-host test-apple-resource-transfer`, authored-fixture
  prerequisites, `$(PYTHON) -B <recipe>` lines). `git diff Makefile` is
  exactly this block; defaults/CI/all existing recipes untouched.
- `tests/glm_wave66/registration_test.py` — new stdlib-only wiring/probe gate
- `docs/fleet/W66_FOCUSED_REGISTRATION.md` — new registration document
- `docs/fleet/status/w66-focused-registration.md` — this file
- `docs/fleet/outbox/w66-focused-registration.md`

Commit-ordering note for root: the new targets reference committed files only
(`tests/astra_wave62/*` landed in 5e26aa0 / 119e6cc), so no ordering
dependency. `tests/glm_wave66/registration_test.py` and the doc must land in
the same commit as the Makefile block or the census' REGISTERED verdicts
reference an absent gate from a clean checkout.

## Verified (exact commands + key output)

```text
$ nice -n 10 python3 -B tests/glm_wave66/registration_test.py
RUN=…/build/w66-focused-registration/verify-5g6on816
ACCEPTED tests/astra_wave62/primary_host_recipe.py == 5e26aa0 bytes == sealed sha256
ACCEPTED tests/astra_wave62/primary_host_test.c == 5e26aa0 bytes == sealed sha256
ACCEPTED tests/astra_wave62/resource_transfer_recipe.py == 119e6cc bytes == sealed sha256
ACCEPTED tests/astra_wave62/resource_transfer_test.c == 119e6cc bytes == sealed sha256
test-primary-host-invoke: exit 0            # probe receives ['-B', <recipe>]
test-primary-host-failure: exit 2           # probe exit 23 -> make Error 23
test-primary-host-dry-run: exit 0
test-apple-resource-transfer-invoke: exit 0
test-apple-resource-transfer-failure: exit 2
test-apple-resource-transfer-dry-run: exit 0
census: exit 0                              # all 4 files REGISTERED, exact targets, ci=no
census-default: exit 2                      # published 3 curated gaps, unchanged
CENSUS_DEFAULT candidates=18 gaps=3 ['tests/astra_wave21/public_header_verify.py',
  'tests/astra_wave33/apple_geometry_order_test.py',
  'tests/astra_wave35/thread_membership_test.c']
ordinary-test-wiring: exit 0                # make -n test references neither lane
RUNNER_DEFAULTS includes ['test-apple-resource-transfer', 'test-primary-host']
LIVE_DRIFT=[]
INPUTS_SHA256=c4948d02b2c435be7856de2a785f9cb5a2df965e0c102ee51164bbcb191627ca
RESULT_SHA256=9b0a9931d71e5f2d8b6d4bfe76c8b3611196ad5e9166df40f79c3cfab70f3cf0
PASS focused registration

$ make -n test-primary-host
python3 -B tests/astra_wave62/primary_host_recipe.py
$ make -n test-apple-resource-transfer
python3 -B tests/astra_wave62/resource_transfer_recipe.py

$ nice -n 10 python3 tools/check_test_registration.py --candidate \
>   tests/astra_wave62/primary_host_recipe.py --candidate tests/astra_wave62/primary_host_test.c \
>   --candidate tests/astra_wave62/resource_transfer_recipe.py --candidate tests/astra_wave62/resource_transfer_test.c
REGISTERED     tests/astra_wave62/primary_host_recipe.py  [targets: test-primary-host]  ci=no
REGISTERED     tests/astra_wave62/primary_host_test.c  [targets: test-primary-host]  ci=no
REGISTERED     tests/astra_wave62/resource_transfer_recipe.py  [targets: test-apple-resource-transfer]  ci=no
REGISTERED     tests/astra_wave62/resource_transfer_test.c  [targets: test-apple-resource-transfer]  ci=no
RESULT 4 candidate(s), 0 gap(s)
```

Nearby registration gates (all green):

```text
$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/test_test_registration.py
Ran 20 tests … OK
$ PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 tests/astra_wave25/test_ci_lane_contract.py
Ran 16 tests … OK                        # ci.yml untouched
$ nice -n 10 python3 tests/astra_wave35/test_ci_media_lanes.py
Ran 28 tests … OK
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Pre-existing failures, NOT introduced by this task (evidence: my Makefile diff
adds no curated census entries; the default curated census was captured before
the edit with the identical 18 candidates / same 3 MANUAL_ONLY gaps):

- `tests/astra_wave37/test_registration_census.py` — 1 failure: expects 13
  REGISTERED curated entries, live table has 15 (the wave-40 registrations of
  `test-cooperative-exit` and `test-cine-surface-owner` superseded two curated
  MANUAL_ONLY entries; suite last touched at wave 35). Proposal in my outbox.
- `python3 tools/check_doc_links.py --root .` — 1 broken reference:
  `docs/fleet/outbox/glm2-dt1-v41.md:29` (`[u32 len]` parsed as a reference
  id). That file is another owner's committed outbox, unmodified by me.

## Explicit non-claims

No aggregate run or pass; no compiler/runtime fault fixture re-run; no boot,
game/Apple activation, media, gameplay or production-admission acceptance.
Registration proves Make wiring, census classification and byte-level
provenance only. Lane passes (when the lanes are actually run) prove each
run's own frozen authored closure only — authored fixtures, no game inputs.

## Limits / honest state

- `ci=no` for both lanes: ci.yml does not invoke them (not mine to edit);
  before any CI wiring the lanes need the `single-pass` treatment
  `test-cooperative-exit` got (they self-matrix gcc+clang internally).
- Fleet runner defaults grow by these two public targets via standing
  auto-discovery (no check_all.sh edit; not mine). `representatives`
  attribution entries proposed in my outbox.
- The orchestrator may optionally re-run the real matrices as the acceptance
  re-verify (commands in W66_FOCUSED_REGISTRATION.md); each lane is serial,
  nice-10, minutes-scale, unique per-run output dirs.

## Next

- Orchestrator commits the five owned files.
- Next build owner adds the two `representatives` entries (outbox proposal)
  and, when CI wiring is wanted, the ci.yml + single-pass work.
- w37 census-suite owner refreshes the pinned REGISTERED count (outbox
  proposal).
