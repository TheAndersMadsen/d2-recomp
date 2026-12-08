# Build evidence — wave 12 (GCC/Clang gate collection)

Collected by w12-build-evidence, 2026-10-07 ~16:55Z. Method: read-only
collection from build-steward's finished background gate snapshots plus
read-only live-tree checks. No builds were started, no steward files touched,
no gate duplicated (verified: no `check_all`/`make`/compiler processes were
running at collection time). Frozen byte copies of the cited evidence and a
sha256 manifest live under `build/build-evidence-wave12/` (gitignored).

## Environment

- aarch64 Linux (Apple M1, 10 CPUs, shared fleet host), one compiler per lane.
- gcc (GCC) 16.1.1 20260430; clang version 22.1.8.
- Normal targets: `CFLAGS=-std=c11 -O0 -g -Wall -Wextra -Werror`.
- Sanitize lanes add `-O1 -fno-omit-frame-pointer -fsanitize=address,undefined
  -fno-sanitize-recover=all`.
- Runner: build-steward's isolated snapshot runner (`tools/check_all.sh`
  copies sources to private `work-N/` trees with per-run BUILD_DIR; `-k`
  keep-going aggregation). Steward-owned; not modified.

## Primary evidence: final wave-11 gate snapshot

`build/build-steward-wave11/20261007T164205Z-k6dmm5mg/`
(ran 16:42–16:46Z; console: `build/build-steward-wave11/final-snapshot-console.log`).

`RESULT 23 passed, 0 failed/incomplete` — `SNAPSHOT_EXIT=0`:

| Lane | Target | Result | Time | Owner |
|---|---|---|---|---|
| gcc | poc | PASS (exit 0) | 0.18s | lifter |
| gcc | test (python unittest) | PASS — `Ran 24 tests ... OK` | 81.43s | build-steward |
| gcc | runtime (22 modules) | PASS — 22/22 `PASS runtime/*` | 11.25s | build-steward |
| gcc | host | PASS — `user32_host_input_test: 4625 checks passed` | 1.17s | win-ui |
| gcc | runtime-sanitize | PASS (ASan+UBSan, all generic modules) | 14.75s | build-steward |
| gcc | test-kernel32-sync-sanitize | PASS — 1000 competing waits; 40000 Interlocked increments | 6.93s | adapters |
| gcc | test-kernel32-files-sanitize | PASS — `277 checks, 0 failures` | 7.13s | adapters |
| gcc | test-audio-adapters | PASS — `12916 checks, 0 failures` + WAV 4800 frames exact | 0.87s | media-maintenance |
| gcc | test-audio-adapters-sanitize | PASS | 3.62s | media-maintenance |
| gcc | test-audio-adapters-sdl | PASS (SDL3 callback 9216 frames) | 1.35s | media-maintenance |
| gcc | test-audio-adapters-sdl-sanitize | PASS | 4.18s | media-maintenance |
| clang | poc | PASS | 0.11s | lifter |
| clang | test | PASS — 24 tests OK | 83.87s | build-steward |
| clang | runtime | PASS — 22/22 modules | 9.55s | build-steward |
| clang | host | PASS — 4625 checks | 0.72s | win-ui |
| clang | runtime-sanitize | PASS | 11.71s | build-steward |
| clang | test-kernel32-sync-sanitize | PASS | 5.24s | adapters |
| clang | test-kernel32-files-sanitize | PASS | 4.94s | adapters |
| clang | test-audio-adapters | PASS — 12916 checks | 0.69s | media-maintenance |
| clang | test-audio-adapters-sanitize | PASS | 2.79s | media-maintenance |
| clang | test-audio-adapters-sdl | PASS — `12946 checks, 0 failures` | 0.98s | media-maintenance |
| clang | test-audio-adapters-sdl-sanitize | PASS | 3.18s | media-maintenance |
| python | repo-guard (`tools/repo_guard.py tree`) | PASS — `0 violations` | 0.07s | build-steward |

Runtime modules covered per lane (22): address_space, cof, cpu, animdata,
d2pal, d2gfx_driver, dc6, dcc, dispatch, ds1, dt1, d2s, mixer, mpq, pe_image,
raster, unitcomp, crt_native, wavfile, user32shim, palette, winshim.

Snapshot source freeze: 673 files hashed (`source-sha256.json`). Fixture
freeze: `fib.exe`, `fib_pcode.json`,
`glm-wave1/abi_contracts/verified_contracts.json` — 3/3 unchanged vs baseline.

Steward-recorded drift vs its 163837Z baseline: sources 633 unchanged /
29 changed / 11 added / 0 removed; fixtures 3 unchanged / 0 changed / 0 added /
0 removed.

## Regression → fix timeline (all verified green in the final snapshot)

| Symptom | First captured | Fix owner | Verified fixed |
|---|---|---|---|
| `winshim_test.c:2320` 600000-byte VirtualAlloc failure then hang in `pthread_join(t_drainer)` | 160602Z run, gcc/clang runtime | adapters (mapped scratch 0x00A00000) | final snapshot: `PASS runtime/winshim` both lanes |
| Stale kernel32 sync/files contracts (`kernel32_sync_test.c:362-368` count 27; `files_adapter_test.c:278` old table count) → runtime exit 2 | 161948Z run, gcc+clang runtime | adapter-tests (29 rows incl. 2 IOCP imports, bounds-safe loops) | final snapshot: sync 1000-wait/40000-increment PASS; files 277 checks PASS (sanitize lanes, both compilers) |
| GCC `-O1 -Werror=maybe-uninitialized` at `mixer.c:504` (`s`/`t`) → test-audio-adapters exit 2 | 161948Z run, gcc lane | media-maintenance | final snapshot: all four audio lanes PASS, gcc normal included; zero warnings in final logs (`grep -Ei 'warning'` over snapshot logs: no hits) |

Failure isolation proven in-run: `build/build-steward/20261007T160602Z-q2v_44dt/
interventions.json` records SIGTERM of only the known-hung immutable-snapshot
target (16:19:05Z gcc runtime-sanitize, 16:23:03Z clang runtime) while the rest
of the suite continued; `build/build-steward/failure-aggregation/{compile,
execution}.log` show an injected compile-error and exit-23 module each make the
aggregate exit 2 while other targets still report.

## Secondary evidence (supplemental runs, older provenance)

Latest PASS for targets not re-run in the final snapshot:

| Target | gcc | clang | Latest run (UTC) |
|---|---|---|---|
| test-winsock | PASS 1.82s | PASS 1.27s | 161948Z (16:19–16:23Z) |
| test-winsock-sanitize | PASS 7.63s | PASS 5.23s | 161948Z |
| test-xcheck | PASS 3.82s | PASS 4.23s | 161948Z |
| test-net | PASS 0.17s | PASS 0.22s | 161948Z; re-confirmed 163837Z (16:38Z) |
| test-portability | PASS 0.12s | PASS 0.17s | 161948Z; independent concurrent PASS 161511Z |
| cine | PASS 1.27s | PASS 0.97s | 161948Z |
| host, runtime-sanitize | PASS | PASS | 161948Z and final snapshot |

Summaries copied to `build/build-evidence-wave12/supplemental-*/`.

## Incomplete classifications (honest gaps)

1. **Entry probe / boot evidence — incomplete, out of scope.** No probe target
   exists in the final snapshot; last probe runs predate the winshim and
   sync/files fixes. Canonical game-input execution belongs to w12-boot alone
   (status reports bounded class-selection execution in progress). No boot,
   gameplay, or in-engine claim is made or implied by this document.
2. **Stale-provenance targets — incomplete for W12.** test-winsock(+sanitize),
   test-xcheck, test-net, test-portability, cine last verified 16:19–16:38Z,
   before the final snapshot and before further live-tree edits by wave 12
   owners. Outstanding commands if root wants them current (one compiler per
   agent, `nice -n 10`, private BUILD_DIR):
   `make CC=<cc> BUILD_DIR=build/<you>/<run> test-winsock test-winsock-sanitize
   test-xcheck test-net test-portability` (or a steward-runner supplemental
   snapshot, which is reserved infrastructure).
3. **Game-input decode inside snapshots — incomplete by design.** `pe_image`
   logs state `priv/game/1.14b/PC/Game.exe not present — skipping (CI has no
   game files)`: steward snapshots exclude `priv/`, so the real-Game.exe
   section of that module is a classified skip (module's synthetic parts PASS).
   Private game evidence stays ignored; canonical execution is w12-boot's.
4. **Sanitizer coverage — partial.** Final snapshot sanitizes all generic
   runtime modules plus kernel32-sync/files and all four audio lanes. There are
   no sanitize lanes for poc/test/host in the final snapshot (older 160602Z run
   had broader sanitize coverage but is superseded and contains the since-fixed
   regressions).

## Hash drift at collection time (~16:54Z, read-only)

Live tree vs final snapshot `source-sha256.json` (673 entries):
**646 unchanged, 27 changed, 0 removed**; plus 3 git-tracked files outside the
snapshot's hash globs (`.github/workflows/ci.yml`, `LICENSE`, `README.md` —
present in the tree, not evidence drift). Full lists in
`build/build-evidence-wave12/drift-live-vs-snapshot.json`. Changed = expected
concurrent wave-12 work + status/outbox chatter, e.g. `runtime/src/fp80.c`,
`runtime/include/d2r/fp80.h`, `runtime/src/dsound_adapters.c` (+header),
`runtime/src/crt_native_test.c`, `metadata/crt/*`, `tools/recomp/crt_match.py`
(+test), `tools/recomp/difftest/context.py`, `tools/portability/{check,scan}.py`,
`tests/astra_wave10/audio_*`, docs/status/outbox.

Interpretation: the 16:42Z gate evidence is bit-exact for the steward's frozen
snapshot, **not** for the current live tree. Root should treat it as gate
evidence for the sources frozen at 16:42Z; exact re-verification of the drifted
files happens at root's normal commit-time re-run or a future steward run.

## Live-tree guard (run by this agent, read-only)

`python3 tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard
binaries/assets tracked (0 violations)`, exit 0 (2026-10-07 ~16:50Z). Matches
the in-snapshot repo-guard PASS.

## Verification commands for root

    # gate table (23/23) and drift, machine-readable
    python3 -c "import json;d=json.load(open('build/build-evidence-wave12/final-snapshot-20261007T164205Z-k6dmm5mg/results.json'));print(sum(r['status']=='PASS' for r in d['results']),'/',len(d['results']),'PASS')"
    tail -2 build/build-steward-wave11/final-snapshot-console.log
    # artifact integrity
    (cd build/build-evidence-wave12 && sha256sum -c MANIFEST.sha256 | grep -c OK)
    # live-tree tracked-file guard
    python3 tools/repo_guard.py tree

## Non-claims

Synthetic suite evidence only. Nothing here demonstrates actual game boot,
world gameplay, multiplayer, audio/video in-game output, Apple device
execution, determinism, or any shipped emulator/JIT compliance; local native
game compatibility is owned elsewhere (w12-boot canonical boot). No Blizzard
binaries, assets, P-code or decompiled code are reproduced in this document or
the copied evidence.
