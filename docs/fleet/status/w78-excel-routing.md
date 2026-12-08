# w78-excel-routing

Task: minimal default-off, exact-W76-image compiler routing with original fallback.
State: READY TO COMMIT — reviewed source-generation candidate; runtime admission
remains blocked. Production compile/archive/proof/cooperative opt-ins are rejected.
Real game invocation disabled/uninstalled. No W77 API dependency.

Result: public f_006bee20 routes direct and indirect callers through external
`d2r_excel_game_compile`; fallback is `d2r_excel_original_006bee20`.
Only build_game.py changed in production tooling; pcodelift.py unchanged.

Last verified: six authored routing tests pass; GCC and Clang authored direct,
CALLIND and dispatch handled/fallback paths pass with full fallback CPU comparison.
Default sources/certificates equal builder 60335ed. Existing generator/certificate
suites pass 26+5+4 tests per compiler (70 total), strictly serial, nice 10.
Repo guard clean (0 violations); diff check clean.

READY TO COMMIT exact files:

- `tools/recomp/build_game.py`
- `tests/astra_wave78/test_excel_routing.py`
- `tests/astra_wave78/run_generator_regressions.py`
- `docs/fleet/W78_EXCEL_ROUTING.md`
- `docs/fleet/status/w78-excel-routing.md`
- `docs/fleet/outbox/w78-excel-routing.md`

Re-run:

```sh
nice -n 10 python3 -B tests/astra_wave78/test_excel_routing.py
nice -n 10 python3 -B tests/astra_wave78/run_generator_regressions.py
python3 -B tools/repo_guard.py tree
git diff --check -- tools/recomp/build_game.py
```

Evidence and precise wrapper/link contract: docs/fleet/W78_EXCEL_ROUTING.md.
Retained logs: build/w78-excel-routing/{routing,generator,repo_guard}.log.
Existing suites run in a hashed private source snapshot beneath this lane.

Blocker: the current certificate/audit model has no reviewed external-wrapper,
original-body and callback-closure capability contract. Do not remove the rejection
or install a real wrapper until that owner integration and W55 lifecycle/equivalence
acceptance exist. W77 callback completion alone does not satisfy this requirement.
No aggregate build, full game export/rebuild/run/boot, shared build/game writes,
guest-world modifications, git writes or nested agents.
