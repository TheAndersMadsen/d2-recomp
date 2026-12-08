# W51 excel gate repair — scoped registration assertion

2026-10-08, lane `w51-excel-gate-repair`, starting HEAD
`00943ca` ("Register focused media and data verification targets").
Test-gate repair lane for
`tests/glm_wave46/excel_registration_test.py` (sole owned source file).
Production code read-only; **no Makefile edit, no git writes, no nested
agents, no boots, no aggregate run**.

Background — why the aggregate's comment-only proposal was insufficient
-----------------------------------------------------------------------

The frozen W50 aggregate (docs/fleet/W50_AGGREGATE.md, base `e8efe46`) came
out 9/10 with exactly one red: command 6,
`tests/glm_wave46/excel_registration_test.py`, 6/7 — `test_2` rejecting
`Makefile:1111 mentions excel outside the registration block` (the W47 audio
block's comment `## succeeding terminal w46-excel_register per FLEET_WAVE47)`).

The aggregate proposed a comment-only Makefile reword (its §8, proposal 1).
That repair class is now fundamentally insufficient: the live Makefile has
since gained the legitimate W50 `test-excel-linkers` /
`test-excel-linkers-sanitize` target pair plus W50 comments mentioning excel
outside the W46 block. Banning the substring "excel" outside the W46
registration block rejects required, independent later registration — every
future wave that touches Excel would re-break the gate. The gate's
anti-smuggling intent had to be re-derived from what it actually protects.

The repair
----------

`test_2` (and only the assertion layer; no Makefile or production change)
now polices the W46 recipes' **actual invocations** instead of global
wording, via one shared predicate `gate_violations(make_text)`:

- The `test-excel-compile` default recipe must be byte-exact
  `\t$(BUILD_DIR)/excel_compile_test` — the authored no-argument synthetic
  fixture, no arguments of any kind.
- The `test-excel-compile-sanitize` run line must be byte-exact the
  env-prefixed bare `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
  UBSAN_OPTIONS=halt_on_error=1 $(BUILD_DIR)/excel_compile_test_san`.
- No tab-indented recipe line inside the W46 registration block may contain
  the private five-arg mode markers `REFERENCE_BIN`, `OUTPUT_BIN` or
  `priv/` — the manual TABLE TXT REFERENCE_BIN OUTPUT_BIN comparison mode
  stays unregistered (manual opt-in per docs/fleet/EXCEL_COMPILE.md).
- Missing target recipes or moved block markers fail loudly with named
  violations.

Excel mentions **outside** the W46 block — later independent targets such as
`test-excel-linkers` (whose recipe runs `tests/glm_wave50/media_recipe.py`
and builds its own `linkers` binaries, never the W46 ones) and all comments —
are out of scope by design and never rejected.

Preserved checks (all seven originals remain)
---------------------------------------------

`test_0` targets declared/.PHONY, `test_1` exact two-file link set with
header dependency and no address_space, `test_2` asset-free default
(repaired), `test_3` sanitizer twin convention with no suppression,
`test_4` focused gcc run asserting `synthetic: PASS`, `test_5` focused clang
run, `test_6` stubbed-binary failure propagation (probe exits 3 → make
Error 3). The gate now runs nine checks: the seven originals plus the two
mutation checks below. Run artifacts moved to the owning lane's
`build/w51-excel-gate-repair/run-<ns>/` (manifest lane renamed accordingly).

Mutation checks (focused, no parser mirroring)
----------------------------------------------

`test_7_mutations_reject_private_recipe_args` feeds realistic mutated
Makefile text through the *same* `gate_violations` predicate `test_2` uses
(single source of truth — no second, mirrored parser) and must reject:
(a) default recipe smuggling `excel_table.txt priv/game/excel_reference.bin
out.bin` args; (b) the sanitizer run line gaining a private reference arg;
(c) an extra W46 recipe line wiring `TABLE ... REFERENCE_BIN OUTPUT_BIN`.
The untouched live file is the clean control.

`test_8_later_excel_targets_and_comments_allowed` asserts the live Makefile
really does contain independent excel lines outside the W46 block —
including the historically offending `w46-excel_register per FLEET_WAVE47`
comment — plus the `test-excel-linkers` pair, and that the gate stays green
with all of them present.

Verification
------------

```sh
python3 tests/glm_wave46/excel_registration_test.py -v
python3 tools/repo_guard.py tree
# read-only cross-check: repaired predicate against the frozen aggregate base
git show e8efe4616f5ef7f64f4f063b7c79f688257ef1bf:Makefile > /tmp/opencode/mk_e8efe46.txt
python3 - <<'EOF'
import importlib.util
spec = importlib.util.spec_from_file_location(
    'gate', 'tests/glm_wave46/excel_registration_test.py')
mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
for name, path in (('frozen e8efe46', '/tmp/opencode/mk_e8efe46.txt'),
                   ('live', 'Makefile')):
    print(name, 'violations:', mod.gate_violations(open(path).read()))
EOF
```

Observed output (2026-10-08):

```text
test_0_targets_declared ... ok
test_1_exact_link_set ... ok
test_2_default_invocation_is_synthetic_and_asset_free ... ok
test_3_sanitizer_twin_convention ... ok
test_4_focused_run_default_compiler ... ok
test_5_focused_run_clang ... ok
test_6_failure_propagates_from_lane_recipe ... ok
test_7_mutations_reject_private_recipe_args ... ok
test_8_later_excel_targets_and_comments_allowed ... ok
Ran 9 tests in 0.795s

OK
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
frozen e8efe46 violations: []
live violations: []
```

Focused runs inside the gate (from its manifest,
`build/w51-excel-gate-repair/run-1791447125237725007/manifest.json`):
`focused_default rc=0`, `focused_clang rc=0`, `probe_build rc=0`,
`probe_failure rc=2` (expected stub failure) — five closure inputs hashed.
Pre-repair red was reproduced first (test_2 failing on
`Makefile:1111 mentions excel outside the registration block`), matching the
frozen aggregate's diagnosis.

No broad rerun was performed: no `make poc/test/runtime`, no aggregate, no
boots — root owns integration and the aggregate succession.

Scope limits
------------

The gate polices the W46 block's own recipes only. It deliberately does not
police hypothetical future *non-W46* targets that might invoke the W46
binaries with private args — distinguishing compiler from run lines would
require mirroring make's parser, which the brief forbids; the registration
census (tools/check_test_registration.py) and review lanes cover new
targets. Nothing here weakens the gate to unconditional success: the exact
invocation bytes, private-mode markers, sanitizer convention and failure
propagation all still fail the lane loudly, and `test_7` proves the
rejections bite. No 36-table equivalence, real-linker, boot, gameplay or
whole-project claim is made or implied.
