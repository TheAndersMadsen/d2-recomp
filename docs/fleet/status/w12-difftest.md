# w12-difftest — terminal bounded handoff (2026-10-07)

STATUS: done for bounded mission; root acceptance pending. No git writes,
canonical builds/boot, installs, agents, schedules or external messages.
Inherited dirty changes preserved. Read FLEET, fleet README, waves10/11/12,
predecessor status, DIFFTEST/SEEDED_ACCEPTANCE, lifter status/outbox. Predecessor
`docs/fleet/outbox/difftest.md` does not exist; its status listed no ready files.
Old sweep and bootchain artifacts remain untouched, as do unresolved findings.

## Deliverable

Demonstrated and fixed stale whole-module indirect-entry context cache keys:
same-size base/supplement edits and replacements with restored mtime reused the
key. Added ctime/device/inode and bumped context version. Four negative cases
fail before the fix; all three regression methods pass after. Unchanged inputs
still reuse the key. This matches the index identity policy; not a guarantee
against filesystems preserving every stat field.

No C edits. Both compiler runs use private frozen sources, one compiler at a
time under nice10. Bounded corpus: five exported bodies + one interior entry,
two seeds each, 10,000 instruction / 2,000 prefix budgets, result cache disabled.
Each compiler: six passing units, ten normally returning seeds, two paired
fault/memtrap seeds (both interior entry). No true semantic divergence isolated.
Mean rounded instruction coverage 68.1%, two fully covered body units.

Selection: 0x40a3b0/0x40b340/0x40bde0 are predecessor observed boot callers
(build/difftest/w10/boot1.txt); 0x4312b0/0x42c350 are callback entries named in
lifter's confirmed-gap handoff; 0x40be97 is a known interior entry. Five-body
extraction plus explicit alt seed means reduced context, not production-module
coverage. No new hero-selection execution, gameplay, network, device or
numerical-determinism claim. Boot owner alone owns actual milestone execution.

## Verification (executed)

All commands run from repository root. Source snapshot and all generated outputs
are below build/w12-difftest. Existing build/venv is used; no installation.

```sh
# Baseline failure retained at build/w12-difftest/context-before.log;
# it was run with pre-fix context.py and the final test fixture.
nice -n 10 python3 -B build/w12-difftest/frozen/tools/recomp/difftest/test_context.py
# Ran 3 tests in 0.002s; OK (baseline: FAILED (failures=4))
CC=gcc nice -n 10 build/venv/bin/python -B build/w12-difftest/frozen/tools/recomp/difftest/test_difftest.py
# Ran 21 tests in 2.029s; OK
CC=clang nice -n 10 build/venv/bin/python -B build/w12-difftest/frozen/tools/recomp/difftest/test_difftest.py
# Ran 21 tests in 1.544s; OK
nice -n 10 python3 -B build/w12-difftest/prepare.py
# bounded corpus: 5 bodies; interior 0x40be97
CC=gcc nice -n 10 build/venv/bin/python -B build/w12-difftest/frozen/tools/recomp/difftest/run.py --pcode build/corpus/pcode.jsonl --meta build/corpus/meta.json --pe build/corpus/game.exe --supplement build/corpus/entries.json --funcs 0x40a3b0,0x40b340,0x40bde0,0x4312b0,0x42c350,alt:0x40be97 --seeds 2 --jobs 1 --insn-limit 10000 --prefix 2000 --cache-dir '' --workdir build/oracle-gcc --keep --cflags=-Werror
# [6/6] pass=6; wall 1.6 s, lifter hash 4e9f496cb8e2
CC=clang nice -n 10 build/venv/bin/python -B build/w12-difftest/frozen/tools/recomp/difftest/run.py --pcode build/corpus/pcode.jsonl --meta build/corpus/meta.json --pe build/corpus/game.exe --supplement build/corpus/entries.json --funcs 0x40a3b0,0x40b340,0x40bde0,0x4312b0,0x42c350,alt:0x40be97 --seeds 2 --jobs 1 --insn-limit 10000 --prefix 2000 --cache-dir '' --workdir build/oracle-clang --keep --cflags=-Werror
# [6/6] pass=6; lifter hash 4e9f496cb8e2
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

run.py changes cwd to the frozen root, so corpus/output flags intentionally refer
to its private build directory. prepare.py reads a matching existing canonical
index read-only, seeks only selected records, and copies inputs. Existing frozen
corpus is sufficient for report reproduction; do not regenerate it against a
changed export and describe the result as this measured run.

Logs: context-{before,after}.log, tests-{gcc,clang}.log, oracle-{gcc,clang}.log.
Reports: frozen/build/oracle-{gcc,clang}/report.json.
GCC report SHA256 58e95b3ebd27f290d7e2eef51fca3acca47e254b5a7845f5c6c64a5c517e5294.
Clang report SHA256 7c603de3ab53540d04ea639cf679647505f2f7eca9baa8e28c6d4303bf9b868d.
Both inputs_stable=true and internal live_drift=[] (against frozen sources).
Initial/tested SHA256 inventories and live-drift.json are in build/w12-difftest.
Final shared-tree drift: runtime/include/d2r/fp80.h,
runtime/include/d2r/dsound_adapters.h, tools/recomp/crt_match.py and
tools/recomp/test_crt_match.py. Results remain for the frozen inputs; peer
changes were not folded into the tested package. Used lifter
SHA256 a89260a928f6d15216873445b60ce48c6e4c7e7f22e1f1cf24f72b5bfb36f03b.

## READY TO COMMIT — exact files

- tools/recomp/difftest/context.py (inherited untracked implementation preserved;
  this wave changes only identity fields and version)
- tools/recomp/difftest/test_context.py (new)
- docs/reversing/DIFFTEST.md (appended evidence; history preserved)
- docs/fleet/status/w12-difftest.md
- docs/fleet/outbox/w12-difftest.md

Re-run the frozen commands above. After integration, root should freeze a fresh
candidate and run both synthetic suites with GCC/Clang and the bounded corpus.
This list does NOT globally accept inherited run/emu/harness/index/image/lifted/
compare/test_difftest changes or untracked boot.py. They are dependencies of the
measured candidate and require root's separate package review. No full gate run:
build-steward's reserved gate is not duplicated.

BLOCKERS remaining: inherited HL-003 incomplete references, HL-004 missing x87
stub returns, HL-005 overlapping export decode are not resolved here. No measured
new boot blocker. Production whole-module/hero-state equivalence remains unproven.
NEXT: root reviews the inherited difftest integration package; future targeted
work should supply valid guest state for the interior entry to progress beyond
matching fault stops.
