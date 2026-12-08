# ADAPTER_DEBT.md — prioritized adapter debt from frozen boot evidence

Owner: `glm2-boot-mining` (wave 44). Evidence: the frozen `report.json`
trees under `build/**` written by `tools/recomp/run_boot.py` (schema per
`docs/fleet/BOOT_REPORT_SUMMARY.md`). Nothing here was booted, re-run or
rebuilt; this is a read-only mining of runs that already happened.
Regenerate with:

```sh
python3 tools/mine_boot_reports.py --root build --out build/glm2-boot-mining
python3 tests/glm_wave2/test_mine_boot_reports.py   # guarantees, SKIP-safe
```

Sweep of 2026-10-07: **107 reports / 118 runs / 34 wave labels / 36 trees**;
outcomes guest-exit=41, trap=34, timeout=22, returned=16, unestablished=3.
365 runner self-test reports (`*test*` paths) and 1748 non-boot reports
(difftest, manifests, …) are excluded. Full tables:
`build/glm2-boot-mining/boot_mining.{json,md}`.

## Honesty notes — read before quoting any number

- **Biased sample.** Frequencies come only from *surviving* frozen runs —
  the runs someone chose to keep. They rank evidence, not truth.
- **Absence of evidence is not absence of debt.** An import never reached in
  any surviving run is still debt the first deep call will hit.
- **Static vs reached.** Preflight `none`/`rejected` states prove an import
  *has no bound adapter*; stall rings, trap lines and exit records prove it
  was *reached*. Only reached items have runtime-frequency evidence.
- **Historical traps may already be fixed.** Evidence is frozen; the live
  tree has moved (e.g. `kernel32_boot` now binds the Interlocked* pair that
  trapped in glm-wave1/astra-wave3 trees). Treat old traps as regression
  checks, not open work, unless the live preflight still lists them.
- **Never success.** No report field marks world entry; `world_success=False`
  always. A guest `exit(0)` and a watchdog timeout are not success.
- **Not all traps are adapter debt.** The dominant trap cluster
  (`cpu-trap 0x0068c9c9` → unresolved transfer to `0x0068c9fa`, 17 reports,
  8 waves: opus-wave5, astra-wave3, claude-wave4, glm-wave1, sol-*, orch-*)
  is the CRT SEH4 shared-tail entry — a lifter/seeding issue owned by the
  boot-tail recovery lane. A shim cannot fix it (BOOT_RUNNER.md §6).

## Top-10 unbound/rejected adapter surface (static, from the sweep)

| # | import | reports/waves | owner lane | sketch (one line) |
|---|---|---|---|---|
| 1 | `DSOUND!#1` | 90 / 33 | `audio_stub`; contracts: w34-audio-contracts | register #1 via the existing `d2r_register_audio_stub_dsound_ordinals` gap using `metadata/win32-import-contracts.json` shapes |
| 2 | `DSOUND!#2` | 90 / 33 | `audio_stub`; contracts: w34-audio-contracts | same registrar, ordinal #2; return failure/NULL until real DirectSoundCreate lands |
| 3 | `IJL11!#2` | 90 / 33 | none (new lane) | new `ijl11_stub` lane; ordinal adapters returning 0/NULL, decode goes through the cine lane (w34-cine-playback-adapter consumer) |
| 4 | `IJL11!#3` | 90 / 33 | none (new lane) | same lane; likely `IJL_Decode`-family — verify ordinal against the import census before binding |
| 5 | `IJL11!#5` | 90 / 33 | none (new lane) | same lane; keep ABI unverified-ordinal discipline (never invent ordinals) |
| 6 | `KERNEL32!CreateFileMappingA` | 90 / 33 | `kernel32_files`/`kernel32_memory` | fd-backed mapping over winshim files; start with anonymous+read cases the census says are reachable |
| 7 | `KERNEL32!MapViewOfFile` / `UnmapViewOfFile` | 90 / 33 | `kernel32_memory` | pair with #6: offset map into the address space, guard-fenced unmap |
| 8 | `KERNEL32!CreateProcessA` | 90 / 33 | `kernel32_process` | honest failure first (`ERROR_ACCESS_DENIED`) — no child processes in this runtime |
| 9 | `KERNEL32!ReadProcessMemory` | 90 / 33 | `kernel32_process` | self-process only: memcpy from the guest address space, refuse cross-process |
| 10 | `KERNEL32!FlushInstructionCache` | 90 / 33 | `kernel32_memory` | no-op returning TRUE once the dispatcher guarantees no self-modifying code path depends on it |

Also unbound in every catalogue-carrying report (same 90/33 band):
`KERNEL32!GetTimeFormatA`, `GetDateFormatA`, `GetFileTime`, `SetFileTime`,
`SetConsoleCtrlHandler`, `FatalAppExitA` — small shims for the owning
sublanes above; none has ever been reached in a surviving run.

## Reached at runtime — behavior hotspots at stall/exit points

| hotspot | evidence | owner lane | note |
|---|---|---|---|
| `KERNEL32!TlsGetValue` | last-calls ring of 64 runs (1958 hits, 28 waves) | winshim production: w35-thread-membership | TLS index 1 keeps returning `0xfff008e0`-style sentinels in tight loops; verify winshim TLS slots vs Windows get-last-error semantics |
| `KERNEL32!GetModuleHandleA` | ring of 57 runs | `kernel32_process` | the `mscoree.dll`→NULL probe sits on the LNG-failure exit path; a faithful `ERROR_MOD_NOT_FOUND` + `LoadLibraryExA("D2.LNG")` path is the known wave12 blocker |
| `KERNEL32!GetTickCount` | ring of 52 runs (905 hits) | `kernel32_sync`/`kernel32_process` | idle-loop spin at stall points; check message-loop wait adapters instead of busy ticks |
| `Enter/Leave/DeleteCriticalSection` | rings of 33–52 runs | `kernel32_sync` | healthy but dominant at stalls — keep on the regression radar, not debt |
| `KERNEL32!ExitProcess` (exit site) | 33 runs end here (rc=0 ×30, rc=255 ×3) | exit boundary: w35-exit-boundary-design | rc=0 is the measured LNG failure, never success |
| `KERNEL32!TerminateProcess` (exit site) | 7 runs (rc=13 ×5, rc=1 ×2) | exit boundary: w35-exit-boundary-design | rc=13 cluster looks like an assert/abort path; worth one look |
| `KERNEL32!InterlockedIncrement` | trapped (`no registered shim`) in 2 old reports; unbound in 21/7 waves | `kernel32_boot` (live) | historical; live tree binds it — keep as a preflight regression check |
| `KERNEL32!CreateDirectoryA` | trapped in opus-wave6 trees; unbound in 22/7 waves | `kernel32_files` | reached at least once historically; sandboxed `mkdir` under the run root is a small fix |

## Depth trends (progress lower bound per wave)

Two families, and the gap between them *is* the debt story:

- **Canonical-lane waves** (opus-wave5 ×13, glm-wave1, astra-wave3/5,
  claude-wave4, sol-*, orch-boot): stop at stage #1 `crt_static_init` —
  the `0x0068c9c9` lifter tail above, plus the Interlocked/`__mtinit`
  history. Depth improved #1 → 58-import-call tail only as lanes landed.
- **World waves** (w12…w41, boot-lead/boot-forecast/boot-driver, with
  install data + input scripts): reach #30 `frame_loop` (menu, character
  create), ending in guest-exit or watchdog timeout at the LNG failure.
  Intermediate stages seen: `mpq_load` #15/#18, `registry_install` #9,
  `intro` #27/#30.

All evidence mtimes are 2026-10-07 (freeze day), so time-to-depth ordering
inside the corpus is not measurable; the wave grouping above is the honest
trend. Depth is run_boot.py's *lower bound* and plans/scripts differ per
run — compare families, not individual runs.
