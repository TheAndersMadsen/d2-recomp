# w34-commit-closure-check

STATUS: DONE — packaging closure of the IP1 gameplay-input-generator
package verified with HEAD-vs-modified dependency distinction. Full
evidence: `docs/fleet/PACKAGING_CLOSURE_CHECK.md`.

Result in one line: the 3-file package
(`tools/recomp/make_gameplay_input_plan.py`,
`tests/astra_wave29/test_gameplay_input_plan.py`,
`docs/fleet/GAMEPLAY_INPUT_PLANS.md`, live bytes == W32 IP1 pins, drift 0)
commits cleanly as a file set, but its owner suite is 19/19 green **only**
in trees carrying the boot lineage's modified `platform/host/boot_probe.c`
(schema facts exist only there; HEAD `89b8d88d…` has no `input_load()` at
all) — proven by two temp trees: HEAD-base+package → `Ran 19 tests …
FAILED (failures=2)` (SchemaCrossCheckTests only); +modified parser →
`Ran 19 tests … OK`; shared tree → `Ran 19 tests in 0.229s OK`. Doc-level
runner recipe additionally needs the modified `run_boot.py`
(`--input`/`--state-dir` absent at HEAD `32abda0d…`); nothing in the
package executes it. Doc's frozen hash table regenerates 10/10
byte-identical through the doc's exact CLI recipe. `repo_guard tree`
clean; package UNREGISTERED ×3. w33-combat-observation has READY: none, so
the parser cannot be staged today — root picks: Option A stage the 3 files
now (committed suite 17/19 until the parser lands, only the 2 named
schema-cross-check tests) or Option B stage with/after the boot parser
commit (19/19 immediately; recommended).

Delivered: `tests/astra_wave34/test_packaging_closure.py` — committed
companion gate (7 tests): pins package bytes, re-derives the doc hash
table via the generator, checks all doc recipe CLI flags, gates on the
owner suite `Ran 19 tests … OK`, pins the boot_probe schema facts —
failures name the missing dependency instead of failing cryptically
(verified: shared tree `Ran 7 tests … OK`; HEAD-base tree `FAILED
(failures=4)` with the 32 missing schema pins, `--input`/`--state-dir`,
and the 17/19 gate each spelled out). And `docs/fleet/PACKAGING_CLOSURE_CHECK.md`
— the closure doc with exact commands, outputs, dependency table and
staging options.

READY TO COMMIT (files complete and green now):

- `tests/astra_wave34/test_packaging_closure.py` (new,
  `27d748388b618c96fa047a0221db52f7802d3dda396fa6ba6998413fd5e4e82f`)
- `docs/fleet/PACKAGING_CLOSURE_CHECK.md` (new)
- (status/outbox of my own name ride by convention)

Verify commands for the orchestrator (from repo root):

```sh
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave34/test_packaging_closure.py   # → Ran 7 tests ... OK
PYTHONDONTWRITEBYTECODE=1 nice -n 10 python3 -B \
  tests/astra_wave29/test_gameplay_input_plan.py # → Ran 19 tests ... OK
python3 tools/repo_guard.py tree                 # → clean — 0 violations
```

(Both suites pass in the current shared tree because the boot lineage's
modified parser is present here; the 17/19-at-HEAD-base caveat is a
staging-order fact, documented and enforced with named failures, not a
defect.)

No git writes, no staging, no compilers run, no production files touched,
no `privatebuild` file touched, no aggregate run. Temp evidence trees under
`/tmp/opencode/w34-commit-closure-check/` are disposable; all outputs are
quoted in the closure doc.
