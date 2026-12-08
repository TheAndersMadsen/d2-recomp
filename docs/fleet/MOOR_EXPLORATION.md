# Blood Moor exploration — bounded result and endpoint variability

2026-10-11, root with waypoint_resume and save_state_check. Starting revision
d5b93a98. Four ordinary clicks at(600,380), each followed by120 presents and a
capture, advance through Blood Moor. A final automap still labels Blood Moor
v1.14b EXPANSION. No Cold Plains transition, waypoint or identified cave name.

Root and reviewer inspected frames27–32. Stationary terrain shifts across
legs, corroborating movement rather than merely consumed input. Reviewer
measured leg3→4 landmark displacement about(-81,-43) pixels; smaller movement
but not a complete stall. Creatures appear beside the hero; their effect on
motion is unproven. No runtime/pathfinding repair is justified by these frames.

Crucial limit: run1 and run2 execute identical baseline command prefixes, but
shot26 shows materially different hero-relative cave/tree framing. They both
reach Blood Moor. Neither exact endpoint replay nor complete RNG-state/timing
equivalence is established. Longer blind coordinate sequences are a poor next
experiment; use current-run state/captures before selecting subsequent moves.

## Exact execution

```sh
nice -n 10 python3 build/moor-resume/run_explore.py run2 build/moor-resume/explore.txt
```

Private runner differs from run.py only in guest230/host240 second limits.
Reflink sandbox and documented seed11 source bundle as MOOR_BASELINE_RESUME.md;
no original-save writes or new shared build. Script is tracked as
`metadata/boot/single-player-moor-explore.txt`; comments/blank lines trimmed,
executable command order identical. Use a NEW private run directory.

- Frozen1.14b PE SHA256 `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- Retained walkfix probe SHA256 `5d2f782d4320376b9f28a3d70dc9330869cf3fcc825fd5a5d33c0019789d0b8f`.
- Seed d2s SHA256 `94214825e58ea0a89ae49ad5a6aa6066fd24b4670e86e2d852178e3104979369`.
- Started10:20:06UTC, PID1319496, load0.85/0.72/0.87,
 free65,433,255,936 bytes. Session27565 finished; no jobs remain.
- Guest watchdog4 at230.088s, outer runner0;256/256 steps,33 captures,
 input complete at3842 presents, final5488 presents, unresolved0.
- Root audited actual image/probe/input hashes and four actual save files
 against both manifest and documented source bundle: all unchanged. No
 save-and-exit tail, no new save-execution claim.

Evidence under `build/moor-resume/run2/`:

| File | SHA256 |
|---|---|
| manifest.json | `1a9304d9a221a8b2daff49ae0564189e9eb34c63d3b29f11e9a752730c50878c` |
| map.png | `7a2a4f590f2b179fe457a45c8222c99323f87465b2865f0fd1c723c2c50447cc` |
| leg1.png | `6308d5fa2c5fc24236f92dae14dcde8e817c992b67d0e196bb4c09d63a7fcc1c` |
| leg4.png | `09343241bfc3aeded1740c36f25a088a48162d6041565bb1c912cfa5be79ebfa` |
| input.txt | `92b30985ef31b73bc789c2f111a3316eaff17bb9fc2b5e6730db85f0bfa04f15` |

## Optional historical fixture check

Provenance review found no regression in d5b93a98. Three seed tests passed.
The optional W12 initial-save test previously failed because the report survived
but its sandbox was absent. Only this assertion now skips when its resolved
sandbox is unavailable. If the sandbox exists, the expected save is still
required. Added synthetic empty-sandbox coverage; no game data manufactured.

Root reran `python3 -B tests/test_summarize_boot_report.py`:37 tests OK,1 skip
with exact missing-sandbox reason. Root separately instantiated the historical
assertion against a temporary existing empty sandbox and confirmed failure,
not skip. Required aggregate passed atd5b93a98; no production change this tick.

Next: establish bounded frame-driven input or validated position checkpoints
using existing tools before extending exploration. Keep original lifted code,
original assets, retained Linux evidence and target1.14d/Apple acceptance distinct.
