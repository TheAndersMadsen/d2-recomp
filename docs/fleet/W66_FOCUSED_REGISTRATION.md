# W66 focused registration — accepted wave-62 primary host and Apple resource-transfer lanes

2026-10-08 — w66-focused-registration. Registers the two accepted wave-62
authored regression recipes as explicit focused Make targets. Registration
wiring and provenance only: no production edit, no compiler/runtime fault
fixture re-run, no aggregate, no boot, no Apple activation. All four lane
files were read-only to this task.

Read docs/FLEET.md and docs/fleet/README.md. No git writes, nested agents,
schedules, boots, game activation or aggregate builds were performed. Only the
owned files listed at the bottom were written.

## What landed

`Makefile` gains one block after the wave-61 registration block (existing
recipes, defaults and CI untouched; `git diff Makefile` is exactly this
block):

```make
.PHONY: test-primary-host test-apple-resource-transfer
test-primary-host: tests/astra_wave62/primary_host_test.c \
                   tests/astra_wave62/primary_host_recipe.py
	$(PYTHON) -B tests/astra_wave62/primary_host_recipe.py

test-apple-resource-transfer: tests/astra_wave62/resource_transfer_test.c \
                              tests/astra_wave62/resource_transfer_recipe.py
	$(PYTHON) -B tests/astra_wave62/resource_transfer_recipe.py
```

- The authored fixtures are explicit prerequisites, so the registration census
  (`tools/check_test_registration.py`) sees direct file references and a
  vanished fixture fails the lane loudly before any recipe runs.
- `$(PYTHON)` keeps the fleet-wide `PYTHON ?= python3` override; `-B` avoids
  stray bytecode, matching `test-build-registration`.
- Nothing was added to `all:`, `test:`, `RUNTIME_EXTRA_TARGETS` or ci.yml.
  Both target names occur exactly twice in the Makefile (the `.PHONY:` line
  and their own rule), asserted by the wiring test.

## Acceptance provenance (exact hashes)

The registered recipes are the accepted bytes, pinned three ways (live file ==
landing commit == review-sealed SHA256; checked by
`tests/glm_wave66/registration_test.py` via read-only `git show`):

```text
5e26aa0  Add authored primary host lifecycle with correct stop attribution
9c4d15f2ce19429b2781d168e06a5f387bc79c4a9c9a04d6789d02860d109931  tests/astra_wave62/primary_host_recipe.py
ae6af12af74af2ea4f87ecbdc3f840d9ff0c66b4cf424890781a9b927fe80c2f  tests/astra_wave62/primary_host_test.c
  (W65 stop-origin review acceptance; W63-B1 resolved)

119e6cc  Add checked Apple arena ownership transfer
33cd8911dd6399150578f76209153355ffe2eaf6f1728ba8a0a0bf3dcbe0b138  tests/astra_wave62/resource_transfer_recipe.py
478d2d916074f38573540583afc689504b333174426d872e6257d15c8a95f087  tests/astra_wave62/resource_transfer_test.c
  (W63 independent review acceptance)
```

Provenance documents: `docs/fleet/W62_PRIMARY_HOST.md`,
`docs/fleet/W63_PRIMARY_HOST_REVIEW.md`,
`docs/fleet/W65_PRIMARY_ORIGIN_REVIEW.md`,
`docs/fleet/W62_APPLE_RESOURCE_TRANSFER.md`,
`docs/fleet/W63_RESOURCE_TRANSFER_REVIEW.md`. A future edit to any lane file
makes the live bytes drift from these pins and the registration test fails:
the lane would no longer run the accepted closure and needs a new acceptance
round.

## Command wiring and failure propagation (probe-verified)

Each target expands to exactly `$(PYTHON) -B <recipe>` — one committed,
self-contained runner. The wiring test substitutes a harmless probe for
`PYTHON` inside a frozen snapshot and proves:

- the probe receives exactly `['-B', <recipe path>]` (correct command wiring,
  nothing else executes);
- a probe exiting 23 fails `make` with exit 2 and `Error 23` (failure
  propagation through the lane);
- `make -n` prints the fully expanded command and executes nothing;
- `make -n test` (default aggregate) references neither recipe nor target.

The real recipes additionally protect themselves: they freeze their input
closures, pin `INPUTS_SHA256`, and fail loudly (`SystemExit`/`RuntimeError`)
on compile errors, missing tools, or `LIVE_DRIFT` — never a silent skip, never
an install.

## Dependencies and compiler-matrix behavior

- **Self-matrixing**: each recipe compiles and runs its own GCC **and**
  Clang (+ ASan/UBSan) lanes serially, one `nice -n 10` compiler at a time,
  inside its own unique per-run directory. There is deliberately **no
  `-sanitize` twin** and `CC`/`CFLAGS` are ignored — the same convention as
  the accepted `test-primary-adapter`, `test-cine-install` and
  `test-cooperative-exit` lanes.
- **Output locations** (unique per run, gitignored): primary host evidence
  lands under `build/w64-primary-stop-origin-fix/verify-*/`, resource
  transfer under `build/w62-apple-resource-transfer/verify-*/`. Nothing
  shared is written; concurrent runs cannot race.
- **test-primary-host** requires `pkg-config` and the `sdl3` dev package
  (the recipe queries `pkg-config --cflags --libs sdl3`); a missing toolchain
  dependency fails the lane loudly at the compile step. It compiles the full
  37-source authored primary-host closure with GNU ld wraps.
- **test-apple-resource-transfer** requires `gcc` and `clang` and links
  `-lz -lbz2 -pthread` (via the mpq/address-space core); it compiles the
  six-source authored resource-transfer closure.
- Both recipes end with a drift gate: the frozen snapshot is re-hashed against
  the live tree and any drift fails the run, so a verdict binds to the exact
  frozen closure it measured, never to drifted live bytes.

## Authored-only limitations (non-claims)

- Both lanes are authored-fixture-only. No game binaries/assets, MPQs, boots,
  guest execution, Apple application activation, media playback, native
  gameplay, terminal-child or service acceptance is exercised or proven.
- The primary-host fixture admits only its authored PE with the matching
  authored certificate (fixed entry `0x401000`, sole `KERNEL32.dll!ExitProcess`
  import); the resource-transfer fixture exercises the checked ownership
  transfer seam on synthetic inputs.
- A lane pass proves the frozen authored closure of that run only.

## No aggregate pass

No aggregate was started, collected or claimed. The two lanes are explicit
focused opt-ins: they are in neither `test:` nor `RUNTIME_EXTRA_TARGETS`, and
`make -n test` does not reference them (probe-checked). Note on the fleet
runner: `tools/check_all.sh` auto-discovers every public `test-*:` rule into
its default suite (standing convention; the same treatment as
`test-primary-adapter`/`test-cine-install`), so runner defaults grow by these
two targets. No special case was added for them — they are not in the
runner's `external`, `covered` or `single_pass` sets — so under a default
runner run each self-matrixing lane executes once per CC pass, exactly like
the other wave-55/50 registration lanes. `representatives` attribution entries
for the two targets are proposed in my outbox (that file is not mine to edit).

The compiler/runtime fault fixtures (the recipes' real matrices) were **not**
re-run by this task — text/probe scope only. Their passes at these exact bytes
were recorded during the W63 review cycle (resource transfer:
`build/w63-resource-transfer-review/review-q1j66nj3/` with nested
`build/w62-apple-resource-transfer/verify-stgy1yz5/`) and the W65 evidence
audit (primary host), plus root's acceptance processing. Re-running them is
the orchestrator's optional verify step below.

## Registration census delta

```text
before: primary_host_recipe.py / primary_host_test.c / resource_transfer_recipe.py
        / resource_transfer_test.c  -> UNREGISTERED (4 candidates, 4 gaps)
after:  all four                    -> REGISTERED
        primary pair   [targets: test-primary-host]            ci=no
        transfer pair  [targets: test-apple-resource-transfer] ci=no
default curated census: unchanged — 18 candidates, 3 known MANUAL_ONLY gaps
        (w21 public_header_verify, w33 apple_geometry_order, w35
        thread_membership); the new lanes are registration-derived, not
        curated entries. tools/check_test_registration.py was not edited.
```

`ci=no` is honest: ci.yml does not invoke these lanes, and CI wiring stays a
proposal to the CI owner (both lanes are self-matrixing and would need the
`single-pass` treatment `test-cooperative-exit` got before any CI job runs
them).

## Verification (exact commands + real output)

```text
$ nice -n 10 python3 -B tests/glm_wave66/registration_test.py
RUN=…/build/w66-focused-registration/verify-5g6on816
ACCEPTED tests/astra_wave62/primary_host_recipe.py == 5e26aa0 bytes == sealed sha256
ACCEPTED tests/astra_wave62/primary_host_test.c == 5e26aa0 bytes == sealed sha256
ACCEPTED tests/astra_wave62/resource_transfer_recipe.py == 119e6cc bytes == sealed sha256
ACCEPTED tests/astra_wave62/resource_transfer_test.c == 119e6cc bytes == sealed sha256
test-primary-host-invoke: exit 0
test-primary-host-failure: exit 2
test-primary-host-dry-run: exit 0
test-apple-resource-transfer-invoke: exit 0
test-apple-resource-transfer-failure: exit 2
test-apple-resource-transfer-dry-run: exit 0
census: exit 0
census-default: exit 2            # published 3 curated gaps, unchanged
CENSUS_DEFAULT candidates=18 gaps=3 ['tests/astra_wave21/public_header_verify.py',
  'tests/astra_wave33/apple_geometry_order_test.py',
  'tests/astra_wave35/thread_membership_test.c']
ordinary-test-wiring: exit 0
RUNNER_DEFAULTS includes ['test-apple-resource-transfer', 'test-primary-host']
  (public auto-discovery, no special case)
LIVE_DRIFT=[]
INPUTS_SHA256=c4948d02b2c435be7856de2a785f9cb5a2df965e0c102ee51164bbcb191627ca
RESULT_SHA256=9b0a9931d71e5f2d8b6d4bfe76c8b3611196ad5e9166df40f79c3cfab70f3cf0
PASS focused registration
```

Additional gates (commands and outputs in
`docs/fleet/status/w66-focused-registration.md`): the census checker on the
four candidates, the checker's own suite, the wave-37 registration-census
suite, the wave-25 CI lane-contract suite (ci.yml untouched), the wave-35 CI
media-lane suite, `tools/check_doc_links.py` and `tools/repo_guard.py tree`.

## FILES (this task)

- `Makefile` — the block above only
- `tests/glm_wave66/registration_test.py` — stdlib-only wiring/probe gate
- `docs/fleet/W66_FOCUSED_REGISTRATION.md` — this document
- `docs/fleet/status/w66-focused-registration.md`
- `docs/fleet/outbox/w66-focused-registration.md`
- `build/w66-focused-registration/verify-*/` — private per-run evidence
  (gitignored)
