# BOOT_RUNNER.md — native startup probe for the lifted Game.exe

Status: **bring-up tool, wave 4; hardened in GLM wave 1 and Opus wave 5**
(frozen-input provenance bound by compiler depfiles, atomic first-report
retention, rc-checked statuses, sanitizer gating, fresh confined outputs).
It runs real lifted CRT startup code
natively with the production loader, dispatcher, import ABI contracts,
winshim TEB/process state and whichever import adapter lanes currently
exist. Then it reports where startup stops. It does **not** claim gameplay,
a main menu or a complete boot. A blocker it reports is a measured fact
about the current tree.

| piece | path |
|---|---|
| probe (C11) | `platform/host/boot_probe.c` |
| build + run + annotate (stdlib Python) | `tools/recomp/run_boot.py` |
| synthetic tests (wave 4) | `tests/claude_wave4/boot_runner_test.py` |
| focused E2E tests: provenance, late signals, statuses, sanitizers, confinement | `tests/glm_wave1/boot_probe_test.py` |
| outputs (ignored) | `build/claude-wave4/boot_runner/` (default), `build/opus-wave5/boot_runner_fixes/` (wave 5 measurements) |

## 1. Usage

```sh
python3 tools/recomp/run_boot.py                      # plans: cookie, entry
python3 tools/recomp/run_boot.py --plan entry --timeout 60 --trace
python3 tools/recomp/run_boot.py --no-run             # build + IAT preflight
python3 tools/recomp/run_boot.py --sanitize --out build/claude-wave4/boot_runner/asan
python3 tools/recomp/run_boot.py --plan custom --entry 0x68E58E --arg 0x1
python3 tools/recomp/run_boot.py --lib build/<private>/libgame114b.a --out build/<private>/boot
python3 tests/claude_wave4/boot_runner_test.py        # synthetic, no game bytes
python3 tests/glm_wave1/boot_probe_test.py            # provenance/status/confinement
```

Other options: `--runtime-dir` / `--runtime-inc-dir` (runtime sources and
headers, default `runtime/src` and `runtime/include`), `--extra-src`
(compiled and frozen like every other unit), `--call-registrar FN` (see
§2), `--strict` (see §4).

Inputs, which are checked before anything is built:

* `priv/game/1.14b/PC/Game.exe`
* `build/game/libgame114b.a` from `make game`, with `targets.c` and `contracts.c`
* the runtime sources
* `metadata/boot/boot_path.toml` and `required_imports.txt`

These metadata files are used only for annotation. Missing image, library
or runtime inputs give exit code 2 and `report.json` status
`missing-inputs`. Nothing is run in that case. Missing stage metadata is
reported, and the run then has no stage annotation.

Exit codes:

* 0: the runner worked. A recorded blocker is a result, not a runner
  failure.
* 1: `--strict` and at least one strict condition failed (§4); also a
  failed `--no-run` preflight.
* 2: missing inputs, or a bad output/sandbox path. Outputs must be under
  `build/`.
* 3: build or link failure. The report lists the undefined symbols.

Plans:

* `cookie`: `__security_init_cookie` (0x68E662)
* `entry`: process entry 0x6854F2, BOOT.md §1, which goes on to WinMain
* `custom`: any `--entry` with dword `--arg`s

The guest command line is `Game.exe -w -ns`, the BOOT.md §2 bring-up
configuration. Each plan gets its own fresh guest file sandbox
(`d2r_file_set_root`): `<out>/sandbox/<plan>/`, recreated on every run, so
the guest never writes into `priv/` and never sees an earlier run's files.
An explicit `--root DIR` must be under `build/`, must not contain `--out`,
and must be absent or empty; plans then use `DIR/<plan>/`.

## 2. Adapter lanes

`run_boot.py` looks for `runtime/src/<lane>_adapters.c` for each expected
lane:

* `kernel32_memory`, `kernel32_process`, `kernel32_files`, `kernel32_sync`, `kernel32_text`
* `advapi`, `user32`, `gdi32`, `misc`

It also picks up any other `*_adapters.c`, such as `audio_stub` and
`socket_stub`, and marks those `[extra lane]`. A lane's register function
is `d2r_register_<lane>` or `d2r_register_<lane>s`, taken from
`runtime/include/d2r/<lane>_adapters.h`, or from the source if there is no
header. The accepted signatures are `int|void f(void)` and
`int|void f(d2r_memory *)`. Empty `f()` declarations are rejected as
unspecified arity, and the report preserves their empty parameter list.
C11 distinguishes an explicit `void` parameter list from an empty
non-definition declarator; the runner conservatively requires a prototype.
See [WG14 N1570 §6.7.6.3 paragraphs 10 and 14](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1570.pdf).

| status | meaning |
|---|---|
| `linked` | compiled, linked, and its register function was called during frozen setup in lane order |
| `absent` | no source file |
| `header-only` | a header exists but there is no source yet |
| `no-register-function` | a source file exists but declares no matching function |
| `unsupported-signature` | parameters other than none or `d2r_memory *`; never guessed |

Other `d2r_register_*` functions in a lane header are **reported gaps**
(`registrar_gaps` in the report, `registrar gap:` on stdout), never called
silently. Currently that is `d2r_register_user32_extras(void)` (SDK shapes
1.14b does not import) and
`d2r_register_audio_stub_dsound_ordinals(uint32_t, uint32_t)` (DSOUND #1/#2
are `unverified` in the import catalogue). `--call-registrar FN` calls an
additional registrar after the primary lanes, but only one taking `void`
or `d2r_memory *`; one that needs arguments is refused (exit 2), because
the probe never invents an adapter ABI or ordinal. A requested registrar
shows as `LANE <lane>:<fn> requested rc=…`.

**No API is stubbed by the probe.** An import with no registered shim traps
in the dispatcher (`has no registered shim`), and that trap is reported as
the blocker. A shim whose arity or convention disagrees with
`metadata/win32-import-contracts.json` shows as `rejected` in the preflight
and traps when called.

Call tracing: lane sources are compiled with
`-Dd2r_register_shim=d2r_boot_traced_register_shim` (and the `_ordinal`
variant). The probe records each registration in a `REG` line. If a later
lane replaces an earlier lane's import, an `OVERRIDE` line is printed. The
probe then registers one of 1000 fixed trampolines with **the same nargs
and convention**. Each trampoline counts calls, keeps a 64-entry ring
(return address, first 4 argument dwords, EAX) and, with `--trace`, writes
every call to `<plan>.trace.txt` (capped by the probe's `--trace-max`). The
registered body is called unchanged. Header declarations, or bodies that
exist, are not ABI coverage. Only `IMPORT … shim` lines in the preflight
(dispatcher binding under the contracts) count as coverage.

## 3. Probe protocol (stdout)

```
IMAGE base=… entry=… thunks=N targets=N contracts=N
PROCESS cmdline="Game.exe -w -ns" module=… root=…
LANE <lane> <status> rc=<n|-> registered=<k>
REG <lane> <DLL>!<name|#ord> nargs=<n> conv=<stdcall|cdecl>
OVERRIDE <lane> replaces <lane> for <DLL>!<name|#ord>
IMPORT <DLL>!<name|#ord> <shim|rejected|none> lane=<lane|->
PREFLIGHT imports=N bound=N unbound=N
RUN entry=<hex> nargs=<n> timeout=<s>
BLOCKER kind=<cpu-trap|memory-trap|signal|timeout> pc=… where=… what=…
LATE kind=<cpu-trap|memory-trap|signal|process-exit|guest-return> …
LAST <seq> <DLL>!<name> ret=<guest return address> args=… ret_eax=<hex|pending>
COUNT <DLL>!<name> <calls>
STATS import_calls=… shim_calls=… unresolved=…
WARN …
RESULT returned eax=<hex>
EXIT process-exit in=<DLL>!<name>|- args=<hex,...>
END
```

`EXIT` is printed when an adapter calls `exit()`. `in=` names the traced
import call that was in flight on the exiting thread, with its first
argument dwords. The probe does not interpret them. The host exit status
(`rc`) keeps only the low 8 bits of the code passed to `exit()`.

The probe's exit codes are:

* 0: returned
* 1: setup failed
* 2: usage error (also when more than 16 `--arg` dwords are given — the
  limit is `D2R_SHIM_MAX_ARGS`; extra args are never dropped silently)
* 3: trap
* 4: timeout (`alarm`)
* 5: fatal signal
* a guest `exit()` keeps the code the adapter passed to it

**The first report is authoritative.** `RESULT`, `EXIT` and every
`BLOCKER` claim a single lock-free atomic integer that also contains the
winner's exit code. Only the winner prints its line; a separate publication
bit records that its first line has been emitted. Later events are handled like this:

* The probe's own timeout alarm, arriving late, returns silently. The
  winner then finishes and exits with its own code.
* Any other late trap or fatal signal prints one `LATE` line. Never a
  second `BLOCKER`.
  * If it happened on another thread, it waits up to 5 s for the winner
    to finish its report.
  * It then exits with the winner's code. If the winner was `RESULT` or
    `EXIT`, it exits with its own code, so a fault after `RESULT` can
    never leave exit status 0.

A same-thread fatal reentry before first-line publication cannot wait for
the interrupted reporter. It emits `LATE` and an explicit incomplete-report
warning, then exits with the atomically claimed code (3 for a CPU/memory
trap). A concurrent late reporter waits for END for at most five seconds;
if publication never completed it also warns. Such a run may lack BLOCKER
or END and is not successful. Signal injection immediately after the claim
CAS exercises this policy. Formatting itself remains best effort.

`run_boot.py` likewise keeps the FIRST `BLOCKER` line of a plan.

Other signal-path rules:

* After `RUN`, every probe line goes to fd 1 through `write()`. No stdio
  lock is taken, so a report cannot deadlock on a stdout lock held by an
  interrupted thread.
* Ring records are read and the trace file is flushed only after acquiring
  the ring lock. A failed trylock skips all ring details and emits a WARN;
  atomic aggregate import counts remain available.
* Formatting uses `vsnprintf`, which POSIX does not list as
  async-signal-safe, so this part stays best effort.
* The main thread runs signal handlers on an alternate stack
  (`sigaltstack` + `SA_ONSTACK`). A host stack overflow therefore still
  reports `BLOCKER kind=signal sig=11`. This is tested.
* Guest threads created later do not inherit the alternate stack.
* Concurrent traps on two threads are handled by the atomic claim, but
  retained tests exercise a worker's fatal signal while the first reporter
  is dumping (ten repetitions). This is bounded overlap coverage, not an
  exhaustive scheduler or signal-safety proof.

## 4. Truthful results and provenance

Several agents edit this tree concurrently, so a measurement is only as
good as the inputs it was built from. `report.json` records the
following.

**Status per plan.** A protocol line alone never proves an outcome; the
probe's exit code must agree.

| status | condition |
|---|---|
| `setup-failed` | FAIL line |
| `runner-timeout` | the runner's backstop (`--timeout` + 30 s) killed the probe |
| `sanitizer-error` | any ASan/LSan/UBSan report in stderr, including after RESULT/END |
| `blocked` | first BLOCKER, and rc matches its kind (cpu-trap/memory-trap 3, timeout 4, signal 5) |
| `returned` | RESULT, rc 0, END, no LATE line |
| `late-fault` | RESULT followed by a LATE trap or signal |
| `guest-exit` | EXIT line, END, and a real exit code |
| `rc-mismatch` | BLOCKER or RESULT whose rc or END disagrees |
| `incomplete` | anything else, e.g. a probe usage error |

The overall `status` is `returned` only if every plan returned.
Otherwise it is the first non-returned plan's status, and
`first_blocker` keeps that plan's actual blocker line and kind. Each run
also records `rc`, `timed_out`, `ended`, `timeout_s`, its `LATE` lines and
its sandbox.

**Frozen inputs.** Every input is read once and written to
`<out>/inputs/`, and the digest is taken over exactly those bytes. This
covers:

* the image and the lifted library;
* `boot_probe.c`, the runtime units, and the lane sources and headers;
* `--extra-src` files;
* every header in the include directories and next to the sources;
* the stage metadata.

The probe is compiled, linked and run **only from that copy**. Each unit
is compiled with `-MMD -MF`. Every file the compiler read is marked
`compiled: true` in `provenance.files`. Any dependency outside the frozen
inputs (other than the generated `boot_lanes.c`) is listed in
`dependency_binding.unfrozen_dependencies` and makes the provenance
incomplete. System headers are excluded by `-MMD`; instead the report
records the compiler's identity under `compiler`: path, resolved driver
and its sha256, `--version` and `-dumpmachine`. Each unit's argv is
recorded too, and so is the link argv.

**Live stability.** After the runs, every manifest file's live path is
hashed again.

* If all are unchanged and provenance is complete, the report gives
  `tree_stable: true` and `measurements: "final …"`.
* Otherwise `provenance.changed` lists the changed files, and the
  measurements are **PENDING**. They still describe the frozen copy
  exactly, but not the live tree.

A file that changes and changes back during the run cannot change the
build, because the build never read the live file.

**Sanitizers (`--sanitize`).** The probe, runtime and lanes are compiled
with `-fsanitize=address,undefined -fno-sanitize-recover=all`. The lifted
library is not. Inherited `*SAN_OPTIONS` are dropped, and pinned values
are used instead:

* leak detection on, halt on error;
* `allow_user_segv_handler=1`, so the probe's first-blocker handlers stay
  in charge;
* exit code 23.

Any sanitizer report in stderr gives `sanitizer-error`.

**Confinement.**

* `under_build()` confines `--out` and `--root` to `build/`.
* At the start of a run, the runner's own outputs are removed: `obj/`,
  `inputs/`, `sandbox/`, `boot_lanes.c`, `boot_probe`, the
  `*.stdout.txt`, `*.stderr.txt` and `*.trace.txt` files, and
  `report.json`. Symlinks are unlinked, never followed. Other files are
  left alone and counted as `preexisting_untouched`.
* All runner file writes use non-following component traversal and held
  directory descriptors. File opens do not truncate until `fstat` confirms
  a regular file with one link and its directory entry matches the opened
  inode. Links, special files and link parents are refused. Compile, depfile
  and link outputs use validated inherited descriptors through `/dev/fd`;
  the recorded argv includes those descriptors and the artifact path mapping.
  The probe receives a validated trace descriptor. Standalone `--trace FILE`
  uses non-following parents and exclusive leaf creation (an existing file
  is refused). These are output-integrity guards, not a sandbox against a
  hostile same-user process moving already opened directories or mutating
  the input snapshot. Guest filesystem semantics remain Winshim's scope.
* `confinement.artifacts` lists only files this run created or changed.
* Every symlink under `--out` (and under an explicit `--root`) that
  resolves outside it is listed in `confinement.escapes` and sets
  `ok: false`.

**`--strict`** exits 1 unless all of these hold, and records the verdict
under `strict.reasons`:

* every plan `returned`;
* the live inputs are unchanged;
* every compiled dependency was frozen;
* no symlink escapes.

**Lane issues.** Lanes that are not `linked` are recorded in
`lane_issues` and printed: `absent`, `header-only`,
`no-register-function` or `unsupported-signature`. Extra registrars are
recorded in `registrar_gaps` (§2).

## 5. Stage annotation

The annotation uses `metadata/boot/boot_path.toml` (stage ids and order)
and `required_imports.txt` (import → the first stage that statically
reaches it, core or diag). It produces these facts:

* **blocker stage**: the first stage that reaches the blocking import.
* **progress (lower bound)**: the latest stage, by order, whose first-reached
  import the guest actually called. Lifted code is called directly and is
  not hooked, so stage entry itself is not observed. This number never
  overstates progress.
* **unbound required imports per stage**: imports from the declared static
  slice that the preflight did not bind. This is a static list, not a proof
  that they are reached at runtime.

## 6. Current result (2026-10-07, Opus wave 5 measured run)

Built from frozen private copies into `build/opus-wave5/boot_runner_fixes/`,
once as a normal build (`real_normal/`, with `--trace --strict`) and once
with ASan and UBSan (`real_asan/`). Inputs, both read-only:

* `build/game/libgame114b.a` (canonical; never overwritten), sha256
  `e03f5006…0b99`
* `priv/game/1.14b/PC/Game.exe`, sha256 `0680e266…2178`

The stage metadata was `boot_path.toml` `bbffc212…` and
`required_imports.txt` `26a85565…`.

Results:

* **Provenance.** 42 manifest inputs, 38 of them read by the compiler.
  The provenance was complete (no unfrozen dependency), and the live tree
  stayed stable for both runs, so the measurements are final for these
  inputs. The compiler was `cc (GCC) 16.1.1 20260430` (driver sha256
  `741ced81…`), with 0 build warnings.
* **Lanes.** All 9 expected lanes, plus the extras `audio_stub`,
  `kernel32_boot` and `socket_stub`, are `linked`. There are no lane
  issues. Registrar gaps, reported and not called:
  `d2r_register_user32_extras(void)` and
  `d2r_register_audio_stub_dsound_ordinals(uint32_t, uint32_t)`. 260 of
  334 IAT imports are bound under the contracts.
* **`cookie`** (0x68E662) **returned**: rc 0, END, 5 imports called.
* **`entry`** (0x6854F2) is **blocked**, rc 3, after 58 import calls. The
  first real blocker, retained, is at `f_0068c945+0x84` (0x68C9C9,
  `___crtInitCritSecAndSpinCount`). It makes an unresolved control
  transfer to 0x68C9FA (`f_0068c9e2+0x18`, not an entry). This is the SEH4
  shared-tail entry that the dispatcher cannot resolve, and the last
  import before it was `KERNEL32!InitializeCriticalSection`. This is a
  lifter/seeding issue owned by the boot-tail recovery lane; a shim cannot
  fix it, and the probe does not try.
* **Progress.** The lower bound is `crt_static_init` (#1). The first
  stage with unbound required core imports is `crt_entry`, with 2:
  `InterlockedDecrement` and `InterlockedIncrement`. Wave 4 had 7 here;
  `kernel32_boot` now binds the rest.
* **Not reached.** WinMain and the menu. No gameplay is claimed.
  `--strict` exits 1 (`status blocked`), as it should.
* **Sanitizer pass** (probe, runtime and lanes; not the lifted library):
  identical results, and both plans' stderr were empty. The `cookie` plan
  exits normally, so LeakSanitizer ran for it. The blocked `entry` plan
  exits through `_exit(3)`, so no leak check ran for that plan.
* **Not used.** A private recovered-tail library exists under
  `build/glm-wave1/boot_tail_recovery/game/`. Its maker had not finished,
  so it is not a stable input and was not used. Once it is final, measure
  it with `--lib <that library> --out build/<private>/…`.

History of the same measurement as lanes landed (wave 4):

* **Without lanes:** `cookie` traps on its first import,
  `KERNEL32.dll!GetSystemTimeAsFileTime has no registered shim`, called
  from f_0068e662+0x35. Nothing succeeds silently.
* **With 6 lanes:** `cookie` **returns** (5 KERNEL32 imports via the
  production adapters). `entry` gets through GetStartupInfoA, the
  process-heap OSVERSIONINFO and HeapCreate, then traps in `__mtinit`
  (0x68B59B) on `KERNEL32!GetModuleHandleA`, which no lane was registering
  at that point.
* **With `misc` linked (11 lanes):** `entry` makes 58 import calls and
  stops at the 0x68C9C9 → 0x68C9FA shared-tail blocker above.

## 7. Proposed Makefile target (not applied; root owns the Makefile)

```make
## Native startup probe: real CRT entry with the adapter lanes that exist
.PHONY: boot-probe test-boot-runner test-boot-probe
boot-probe: | build
	$(PYTHON) tools/recomp/run_boot.py
test-boot-runner: | build
	$(PYTHON) tests/claude_wave4/boot_runner_test.py
test-boot-probe: | build
	$(PYTHON) tests/glm_wave1/boot_probe_test.py
```

`boot-probe` needs `make game` first. It exits 0 when it records a
blocker. Add `--strict` once the CRT entry is expected to return; strict
also fails on unstable or incomplete provenance and on escaping symlinks.
`test-boot-probe` skips the sanitizer cases (reporting a skip, not a
pass) when the compiler has no ASan/UBSan runtime. It skips the late-signal
case where GNU ld `--wrap` is not available.

## 8. Astra round 4 scope

This repair is verified with authored synthetic fixtures only. It preserves
§6's original canonical 58-import evidence; no new real-game, recovered-tail,
WinMain/menu or Apple result is implied. Frozen source hashes, commands,
negative controls and live drift are recorded in
`build/astra-fleet-wave3-20261007/boot_runner_repairs_round4/`.
Root owns independent acceptance and integration.

Worker alternate stacks remain outside this runner's ownership. The Winshim
owner should install a per-thread alternate stack in `thread_trampoline`
before any guest entry hook, retain its backing allocation for the worker
lifetime, and restore/disable it before freeing it on normal completion,
cancel-before-start and `ExitThread`/`pthread_exit` cleanup paths. Allocation
or installation failure must be reported without entering guest code as if
stack coverage existed. Do not replace process-wide signal handlers from
each worker. Add a synthetic guest-worker native stack overflow and verify
one BLOCKER plus cleanup of both stack memory and existing thread resources.

## Wave11: installed-data, scripted input, and captured presents

`--install-data auto` assembles the local install under the ignored
`build/boot-lead/install-1.14b/` directory. It requires the locally supplied base
MPQs and LoD installer tome referenced by `run_boot.py`; it downloads nothing.
Cache reuse checks the complete expected filename set and every SHA-256, including
an independently pinned 1.14b patch hash. An explicit data directory also works;
the report records hashes of the sandbox copies. Each run uses copies rather than
writable links to the source assets. Source/library inputs are separately frozen
and checked for live-tree drift in `report.json`.

```sh
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 45 \
  --install-data auto --input metadata/boot/single-player.txt \
  --out build/boot-lead-wave11/local-repeat
```

The script waits for 300 additional presents, captures the main menu, clicks
Single Player at client coordinates `(400, 307)`, and captures two later frames.
The USER32 backend supplies mouse/key/character messages through the normal shim
queue; hwnd=0 is routed to its main window. Clicks separate move/down/up by two
presents. `key RETURN`, `keydown VK`, `keyup VK`, `text ASCII`, `wait presents N`,
`wait ms N`, `shot NAME`, and `log TEXT` are also available. Present-based scripts
have a deterministic event ordering, but this does **not** establish deterministic
execution or pixel-identical rendering. Scripts are capped at 4096 expanded steps
and reject overlong lines, malformed coordinates, and extra positional arguments.

GDI screenshots copy pixels and palette immediately after a completed StretchBlt;
shot files and the final frame are binary PPM under the run directory. All game
pixels remain ignored. The native D2Gfx fallback capture is still a best-effort
live framebuffer read. Watchdog exit remains `blocked`, including when a script
finishes in a menu; shot completion is not a successful process return.

`--state-dir build/...` replays registry values and copies non-install files between
runs. This is a basic overlay, not a complete Windows persistence model: file and
registry deletions are not reconciled, and registry logs are bounded by shim value
limits. Use a fresh state directory for controlled comparisons. Without install,
state, registry, current-directory or input options, the guest setup retains its
previous defaults. Per-import tracing remains opt-in; path diagnostics are capped
at one million lines, and import history uses the existing fixed-size ring.

## Wave12: character creation and language-loader diagnostics

`metadata/boot/single-player-create.txt` extends the fresh-sandbox Single Player
sequence: click Barbarian, enter FleetHero, capture the name form, then click OK.
It currently reproduces an initial save write followed by the LNG-manager error;
it is not a passing world-entry test. Use a fresh output sandbox so an existing
character does not change the menu sequence. See BOOT_PROGRESS.md for evidence.

The bounded path log now includes `LoadLibraryExA`, including its filename,
hFile, flags, return value and LastError. Its summary classifies a null handle
as failure and ignores stale LastError on a successful handle. This captures
LOAD_LIBRARY_AS_DATAFILE failures without enabling a huge per-import trace.
