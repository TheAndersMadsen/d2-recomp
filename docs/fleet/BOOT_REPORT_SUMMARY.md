# BOOT_REPORT_SUMMARY.md — boot report summarizer

Owner: w16-diagnostics. Tool: `tools/summarize_boot_report.py` (Python
stdlib only). Tests: `tests/test_summarize_boot_report.py`.

The tool turns a boot-probe run directory (`tools/recomp/run_boot.py`
`--out`, containing `report.json`) into a concise, honest summary. It reads
only what previous runs already recorded; it never rebuilds, re-runs or
boots anything, and it is safe to point at the frozen wave12 evidence.

## Guarantees

* **Read-only.** Every file is opened for reading; nothing is written. The
  test suite snapshots the whole `build/w12-boot` tree (size + mtime per
  file) before/after a run and requires equality.
* **No game bytes published.** Game assets, frames and screenshots are at
  most hashed or stat'ed. Screenshots are reported by path and size only.
  Initial saves (`.d2s`) are reported by path and size only — never parsed
  (parsing belongs to the save-db owners).
* **Never success.** No report field marks world entry, so the summary
  never claims one. `world_success` is always `false`. A guest `exit(0)`
  (`guest-exit`, rc=0) is explicitly labelled NOT world success — the
  measured wave12 LNG failure terminates with exactly that exit code. A
  watchdog `timeout` run is labelled an idle-loop stop (progress, not a
  crash, and not an outcome).

## Usage

```sh
# human-readable, one run directory
python3 tools/summarize_boot_report.py build/w12-boot/frozen/build/create-world

# machine-readable
python3 tools/summarize_boot_report.py <run-dir|report.json> --json

# explicit frozen manifest, worktree root for manifest-relative paths
python3 tools/summarize_boot_report.py <run-dir> \
    --manifest build/w12-boot/manifest.json --root .

# skip hashing entirely
python3 tools/summarize_boot_report.py <run-dir> --no-drift
```

Exit codes: `0` summary produced, `2` report missing/unreadable. The
manifest is discovered by walking up from the report directory (a JSON
list of `{"path", "sha256"}` entries, as produced by the wave12 freeze);
`--no-manifest` disables that comparison.

## Fields

| field | meaning |
|---|---|
| `status` / `rc` / `timed_out` | the run outcome exactly as `run_boot.py` classified it (`guest-exit`, `blocked`, `runner-timeout`, `returned`, `setup-failed`, `sanitizer-error`, `incomplete`, …) |
| `status_meaning` | one sentence on what the outcome does and does not prove |
| `world_success` | always `false`; see guarantees |
| `world_entry_evidence` | `"none recorded in report"` until a report schema actually records world entry |
| `progress_stage` | the run_boot.py boot-path lower-bound stage (stage id, order, name) |
| `input` | `steps_total` / `steps_executed` / `complete` from the `INPUT script=…`, `INPUT <n> …` and `INPUT-STATS` protocol lines; `complete` is `null` when a run was killed before the tally |
| `initial_saves` | `*.d2s` files under the run sandbox: path + size only |
| `blocker` | by decreasing authority: the probe's first `BLOCKER` (kind/pc/import), else a probe `FAIL` line, else the guest `EXIT` record plus the last paths-log lines that logged a nonzero `err=` and the last matching adapter stderr notes |
| `screenshots` | shot files and the final frame: path + size only |
| `stats` | `import_calls` / `shim_calls` / `unresolved` from the probe's `STATS` |
| `drift.frozen_inputs` | re-hashed provenance: frozen copies that drifted or went missing inside the run package |
| `drift.live_manifest` | live worktree vs frozen `manifest.json`: files changed or deleted since the freeze (sha256 only) |

Note on `blocker.last_err_lines`: these are the last calls that *logged* a
nonzero `err=`. That includes benign misses (registry probing) and stale
last-error values on success (e.g. `RegCloseKey -> eax=0 err=2`); they are
facts for the reader to weigh, not adjudicated failures.

## Status semantics (timeout vs guest-exit vs success)

| status | what it means | success? |
|---|---|---|
| `guest-exit` (rc=0) | an adapter called `exit()`; the measured LNG failure exits 0 | **no** |
| `guest-exit` (rc≠0) | guest exit with a nonzero code | no |
| `blocked` (kind=timeout) | probe watchdog stopped an idle run — progress, not a crash | no |
| `blocked` (cpu-trap / memory-trap / signal) | first blocker recorded by the probe | no |
| `runner-timeout` | runner backstop killed the probe at the wall-clock timeout; no game outcome | no |
| `returned` | the probe plan completed its own `RESULT` check | no (not a world-entry claim) |
| `setup-failed`, `sanitizer-error`, `incomplete`, `rc-mismatch`, `late-fault` | outcome not established | no |

## Worked example (frozen wave12 evidence, read-only)

```sh
$ python3 tools/summarize_boot_report.py build/w12-boot/candidate/build/create-world
report:   build/w12-boot/candidate/build/create-world/report.json
status:   guest-exit
world:    world_success=False (none recorded in report)
build:    ok=True warnings=0
run entry: status=guest-exit rc=0 timed_out=False (timeout 65s)
  meaning:  guest called exit() with code 0; exit code 0 is NOT world success (the measured wave12 LNG failure exits 0)
  progress: stage frame_loop (#30) message loop (Peek/GetMessage, 40 ms tick) …
  input:    34/39 steps (INCOMPLETE); last: click 690 555 presents=626
  saves:    1 initial save(s): sandbox/entry/Diablo II/Save/FleetHero.d2s (335 B)
  blocker:  guest exit: process-exit in=KERNEL32!ExitProcess args=00000000
            err line: 134154655 LoadLibraryExA args=006d6eec,00000000,00000002 s0="D2.LNG" -> eax=00000000 err=126
            err line: 134155500 GetModuleHandleA args=006f3e18 s0="mscoree.dll" -> eax=00000000 err=126
            stderr: [d2r-user32] MessageBox (Diablo 2.EXE): Unable to start LNG manager.
  shots:    5 file(s): entry.frame.ppm, entry.shots/00-menu.ppm, …
  stats:    import_calls 134155502, shim_calls 134155500, unresolved 0
drift:    frozen inputs 0 drifted / 55 checked
drift:    live vs build/w12-boot/manifest.json: 37 changed, 0 missing / 181 checked
```

This is exactly the wave12 handoff story in one screen: initial save
created, 34/39 input steps executed, then `LoadLibraryExA("D2.LNG", …)`
failed with err=126 and the guest exited 0 — which is **not** world entry.

## Scope and limitations

* Summarizes only what `report.json` (and the sibling logs it references)
  already contain. It derives nothing new about the game.
* Save presence only — header/checksum validation stays with the save
  tooling (`build/w12-boot/save-evidence.json` covers the frozen run).
* Drift is sha256-based: it says *that* bytes changed, not why or by whom.
* The live-manifest comparison hashes what the manifest lists (about 60 MB
  for the wave12 freeze); use `--no-drift` when that is unwanted.
* World entry cannot be concluded from these reports today. When a future
  boot actually records world entry, the report schema must say so
  explicitly; this tool will not infer it from an exit code.
