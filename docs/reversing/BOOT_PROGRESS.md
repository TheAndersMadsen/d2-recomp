# BOOT_PROGRESS.md: boot-probe run log

Owner: boot-lead. One row per measured run of the native startup probe
(`platform/host/boot_probe.c` via `tools/recomp/run_boot.py`). Each row gives the run
directory, the import calls, how far the run got, what stopped it and the fix that
followed. Outputs live under `build/` (ignored). Frames are game pixels, so they stay
under `build/` too.

Rules:

* Calls are the probe's `STATS import_calls`, the number of Win32 imports the
  guest called.
* Stage is the run_boot.py lower bound, from the first-reached import, or what a
  frame shows.
* A run that hits the `--timeout` while it idles in the game's own message loop is
  recorded as `timeout (idle loop)`. That is progress, not a crash.

## Runs

| # | run (build/…) | sandbox | calls | reached | stopped by | fix / next |
|---|---|---|---:|---|---|---|
| 0 | orchestrator, commit 379471b | empty | 23,679 | stage `registry_install` (#9) | 2× `CreateFileA` miss → `MessageBoxA("Diablo II Error","Halt")` → CRT invalid-parameter → `TerminateProcess(0xC000000D)` | give the guest a real install |
| 1 | `boot-lead/r01-plain` (previous boot-lead) | empty | 12,224 | CRT exit path | `ExitProcess(0)` after the missing-data error path | same |
| 2 | `boot-lead/r02-data` (previous boot-lead) | `--install-data build/boot-lead/data114b` (11 MPQs + D2.LNG, 1.14b `patch_d2.mpq`) | 244,627,707 | **main menu**, 2,609 GDI presents, frame 800×600 | timeout 120 s (idle loop: PeekMessageA / GetTickCount / Sleep(0)) | frame read at report time was half redrawn → capture each present at StretchBlt |
| 3 | `boot-lead/probe-1` | same as #2 | 604,143,029 | **main menu, fully drawn** (Single Player / Battle.net / Gateway / Other Multiplayer / Credits / Cinematics / Exit, "v 1.14b"), 2,603 presents, 800×600 | timeout 120 s (idle loop) | scripted input → click Single Player |

Run 3 command (2 min 5 s wall time, build included):

```sh
python3 tools/recomp/run_boot.py --plan entry --timeout 120 \
    --install-data build/boot-lead/data114b --out build/boot-lead/probe-1
# [entry] entry 0x006854f2: blocked (rc=4)
#   frame: written width=800 height=600 presents=2603 source=gdi-present
#   preflight: 310/334 IAT imports bound to shims
#   first blocker: kind=timeout seconds=120
#   imports called: 604143029
```

The run used the game's own lifted GDI video driver (mode 1, `-w`). Why the intro
cinematics did not play is not established yet.

## Wave11 bounded Single Player interaction (2026-10-07)

The inherited `probe-3` was not reflected in the predecessor status; its ignored
shots already showed Select Hero Class. Wave11 independently repeated the click:

- `build/boot-lead-wave11/reproduce-1`: explicit installed-data directory,
  192,506,025 imports, 876 presents, all 12 script steps executed; source provenance
  complete and stable. Hero-class scene visible, although sampled frames omitted
  some overlay labels. No pixel determinism claim.
- `build/boot-lead-wave11/verified-1`: interrupted; incomplete report, excluded.
- `build/boot-lead-wave11/verified-2`: hash-validated automatic install, hardened
  parser, 193,416,457 imports, 881 presents, 312/334 imports bound, 12/12 script steps.
  Menu shot at present 300 and hero-class shots at 366/566. The later shot visibly
  reads **Select Hero Class / Barbarian**. Both complete runs stop at watchdog
  timeout 45 seconds (`blocked`, rc=4), not guest success. No new trap or missing
  import was observed along this path.

Exact hardened-run command:

```sh
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 45 \
  --install-data auto --input metadata/boot/single-player.txt \
  --out build/boot-lead-wave11/verified-2
```

`verified-2/report.json` binds the compiler dependencies and includes installed
asset-copy hashes. Its provenance is complete but detects concurrent drift of
`runtime/src/winshim.c`; its measurement therefore describes the frozen inputs,
not acceptance of the current live tree. `milestone-hashes.json` beside that report
pins source, library, image and before/after PPM hashes. Game pixels remain ignored.
The canonical game library was not rebuilt or modified by this continuation.

Next concrete step: click a hero class, enter a name with scripted key/text input,
and capture the creation form before attempting save/load or world entry. There
is no newly identified execution blocker; class selection/name/save behavior is
still unmeasured. This is character-creation UI entry, not gameplay, Apple device
execution, TCP/IP verification, or proof of deterministic execution.

After that run, the path-summary helper was corrected to classify registry
LSTATUS, shell HRESULT, Boolean and handle return values by contract, ignoring
stale LastError. This is a reporting-only follow-up; `paths-reclassified.json`
contains the recomputed diagnostic count and `final-source-hashes.json` pins the
final source. The run's original report and frozen source hashes remain intact.
Request failures (including ordinary end-of-enumeration) are not blocker counts.

## Wave12: class selection, name entry and initial save (2026-10-07)

Continued from the wave11 handoff using private frozen source/header/library/image
inputs under `build/w12-boot/`. Canonical library was unchanged, SHA256
`aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d`.
No 46-target supplement was needed: no unresolved dispatch occurred on this path.

- `frozen/build/class-form`: main menu at present300, hero selection506,
  Barbarian selected/name form592, visible name **FleetHero**622. All29 script
  steps completed; 191871964 imports, 876 presents, unresolved0. Watchdog45 rc4.
- `frozen/build/create-world`: clicked OK after the named form. The game wrote
  `Diablo II/Save/FleetHero.d2s` inside its fresh sandbox, then displayed
  **Unable to start LNG manager.** and called ExitProcess(0). 134504839 imports,
  627 presents, 34/39 input steps. Post-creation shots were not reached; retained
  final framebuffer is black with the cursor. This is `guest-exit`, not success.
- `candidate/build/create-world`: repeat after adding the missing LoadLibraryExA
  path diagnostic. Same transition and error; 134155502 imports, 627 presents,
  34/39 steps, unresolved0, guest-exit rc0, zero build warnings. The exact request
  is `LoadLibraryExA("D2.LNG", NULL, 2) -> 0`, LastError126. The file is present
  in the installed-data sandbox. Function0x44c940 calls at0x44c9c0 and reaches
  its error branch0x44c9cb. Frozen misc_adapters only resolves known modules;
  it does not implement LOAD_LIBRARY_AS_DATAFILE mapping/resource access.
  This is distinct from the predecessor's repaired patchstring.tbl CRC issue.

The first creation artifact has version96, declared/actual size335, name
FleetHero, class4, level1, status0x21, and matching calculated/stored checksum
0xe952c478. This establishes initial save creation only: no full-save parser
acceptance, reload, world frame, gameplay, network, Apple device or determinism
claim. `build/w12-boot/save-evidence.json` retains its hash and header facts.

Reproduction script: `metadata/boot/single-player-create.txt`. Use a fresh sandbox:

```sh
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65 \
  --install-data build/boot-lead/install-1.14b \
  --input metadata/boot/single-player-create.txt \
  --out build/w12-boot/root-repeat
```

The actual measured commands used the corresponding frozen/candidate runner and
private script; exact commands and hashes are in `docs/fleet/status/w12-boot.md`.
Each report binds all compiled dependencies and records installed-copy hashes.
Live peers changed after the outer source freeze; complete drift is retained in
`build/w12-boot/evidence.json`. Results apply to these frozen dependencies only,
not root acceptance of the current live tree. Private before/after PNGs and PPMs
stay under build. Next blocker belongs to the adapter owner: native D2.LNG
resource-data loading and the resource lookup/cleanup operations it requires.

## Wave17: D2.LNG datafile load passes; next executed dispatch gap

The frozen `build/w17-world/candidate/build/create-world/report.json` run uses
real sandboxed PE32 datafile mapping for `LoadLibraryExA("D2.LNG", NULL, 2)`.
The call returns `0x50000001`; stale LastError2 is not a failure on a nonzero
handle. The `Unable to start LNG manager.` exit is absent. Bare datafile names
search beside the configured executable before the guest working directory.
Mapping preserves raw file bytes, is read-only/non-executable, performs no DLL
initialization, and is reclaimed by FreeLibrary/reset/arena teardown.

The next concrete blocker is an unresolved control transfer at `0x00464d65`
to `0x00464d6c`, inside `f_00464d00`. Boot exits blocked rc3, with
134630289 imports, unresolved1, and 35/39 input steps. This is the
`input_state_0` group already identified by the w15-indirect known46 handoff;
no supplement or canonical relift was performed. Canonical library SHA256
remains `aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d`.

`build/w17-world/menu.png` and `creation-form.png` are exact PNG conversions of
pre-blocker captures; the latter visibly shows Barbarian / FleetHero. The final
framebuffer is empty and post-create shots did not complete. The initial save
is still335 bytes, version96, checksum `0x8952c571` verified. These observations
do not establish gameplay, a rendered world, save reload, or determinism.

Exact READY files, compiler/test commands, provenance hashes, and the measured
live `kernel32_files_adapters.c` drift are in `docs/fleet/status/w17-world.md`.
Next: boot owner/root evaluates the reviewed input-state target recovery against
this executed gap, freezes accepted dependencies, then repeats creation.
