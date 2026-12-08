# status — glm2-boot-mining (wave 44)

Date: 2026-10-08. Lane: turn frozen boot evidence into a prioritized
adapter-debt list. No boot, no re-run, no git writes; read-only over
`build/**` evidence.

## Done

- `tools/mine_boot_reports.py` — stdlib-only, read-only miner. Walks an
  evidence root, classifies each `report.json` (boot / runner self-test /
  not-boot / unreadable), mines per-run: outcome bucket, progress lower
  bound, blocker sites (run-level **and** the retained `first_blocker`
  fallback — 43 real reports only have the latter), unbound/rejected import
  surface, stall-ring hotspots, exit sites. Aggregates debt rows ranked by
  waves→reports→reached-evidence, trap clusters, depth trends. Writes JSON +
  markdown under `build/glm2-boot-mining/` only; never writes inside the
  evidence tree. `--include-tests` widens to runner self-test reports.
- `tests/glm_wave2/test_mine_boot_reports.py` — 15 tests: synthetic
  fixtures in the exact run_boot.py schema (authored in the test, unique
  temp dirs), CLI exit codes (2 missing root; **0 + empty aggregate on an
  evidence-free tree** — skip-not-fail), and an explicit real-tree sweep
  that snapshot-compares every `report.json` (size+mtime_ns) before/after
  and skips cleanly when `build/` has no evidence.
- `docs/fleet/ADAPTER_DEBT.md` — 91 lines; top-10 static surface, runtime
  hotspots, owner lanes (OWNER_INDEX references where they exist), one-line
  sketches, six explicit honesty notes (biased sample; absence≠absence;
  static vs reached; historical traps may be fixed; never success; the
  0x0068c9c9 trap is lifter debt, not adapter debt).
- Real sweep executed: 107 reports / 118 runs / 34 waves / 36 trees; 365
  self-test + 1748 non-boot reports excluded. Outputs frozen under
  `build/glm2-boot-mining/boot_mining.{json,md}`.

## Key findings

- 17 imports are unbound in *every* catalogue-carrying report (90/33):
  DSOUND!#1/#2, IJL11!#2/#3/#5, and the kernel32 tail (file mappings,
  CreateProcessA, ReadProcessMemory, time/file/console misc).
- Reached-evidence hotspots: TlsGetValue (64-run stall rings), the
  `GetModuleHandleA("mscoree.dll")`→LNG-failure path (57 runs), GetTickCount
  idle spin (52 runs), ExitProcess rc=0 ×33.
- Dominant trap cluster 0x0068c9c9 (17 reports, 8 waves) is the CRT SEH4
  shared-tail lifter issue — explicitly *not* adapter debt.

## Limits

- Frequencies are a biased sample of surviving runs (frozen 2026-10-07);
  mtime-based time-to-depth is degenerate for this corpus.
- Kernel32 sublane attribution stops at the DLL; the report schema does not
  carry sublane per import.
