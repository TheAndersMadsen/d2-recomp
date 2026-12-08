# impl-ingame2 status — the two in-world follow-up probes (wave-44)

Date: 2026-10-10. Owner: impl-ingame2. Scope: the two highest-value probes
named by impl-ingame — **menu-isolated INVENTORY toggle** and **SAVE AND EXIT
GAME** — executed on the running game and measured ×2. Data-only change: one
new input script. **No runtime, probe, runner or build code was touched; no
Blizzard bytes; no git commands.**

## Mission

impl-ingame's 89-step extension ended with the in-game ESC menu OPEN and both
inventory `I` presses swallowed by that modal menu. This task replayed all 89
steps verbatim and then ran, on the still-running guest:

- **PROBE 2** — close the menu (`key ESCAPE`), prove the close with a shot,
  then `key I` with the menu off the stack; shots before/during/after.
- **PROBE 1** — reopen the menu (`key ESCAPE`), confirm the row in a shot,
  then `click 400 260` (the w24-observed SAVE AND EXIT GAME row); measure the
  in-world save path (sandbox Save/ rewrites, API surface, post-save screen).

## FILES

- `metadata/boot/single-player-ingame2.txt` — NEW, data-only, committable.
  sha256 `c4a587374dde8d43465cf531292de32cb8eef703a772777f2d5124167128d4c1`
  (frozen and executed exactly as hashed in both final runs; 126 lines; 121
  expanded parser steps). Lines 12–88 of the file are
  `metadata/boot/single-player-ingame.txt` lines 1–77 BYTE-VERBATIM (cmp
  verified; the 89-step impl-ingame baseline); every later line is new.
- `build/impl-ingame2/run/` and `build/impl-ingame2/run2/` — the two final
  runs (runner exit 0 both; `tree_stable=true`, `changed: []`, 77 frozen
  inputs both; the frozen input copies hash to the committed file exactly).
- `build/impl-ingame2/snapshots/{run,run2}/` — the per-run BEFORE snapshots
  of the sandbox Save/ taken mid-run (see below) plus post-run AFTER stat.
- `build/impl-ingame2/png/` — PPM→PNG of both runs' probe shots (derived;
  the PPMs under `run*/entry.shots/` are the evidence).
- `build/impl-ingame2/run-exploratory/` (+ `snapshots/run-exploratory/`,
  `png-exploratory/`) — the FIRST execution of the same probe sequence with
  longer waits (121 steps, of which 119 executed: the 65 s watchdog cut the
  final wait+shot). PRESERVED as supporting evidence: it first proved the
  save fires and first captured the post-save screen at click+62. Its frozen
  input (`run-exploratory/inputs/input/`) is the pre-trim script; the final
  script trims extension waits (6/16/6, 8/60/6 vs 12/35/15, 12/60/60) so
  every step lands before the kill — no step semantics changed.

Invocation (impl-ingame's exact shape, new input + fresh out dirs):

    nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65 \
      --install-data auto --input metadata/boot/single-player-ingame2.txt \
      --out build/impl-ingame2/run        # run 2: --out build/impl-ingame2/run2

## The extension steps (expanded parser indices; the cited script ends at 89)

| steps | action | measured result (logs + shots) |
|---|---|---|
| 89–97 | `log PROBE2-INVENTORY-ISOLATED`; `key ESCAPE`, shot | menu CLOSED: clean world view, full HUD (shot 14) |
| 98–104 | `key I`, wait, shot | **INVENTORY PANEL RENDERS**: full paperdoll — equipment slots with starting gear (hand axe, cap, buckler, gloves, belt, boots), 10×5 grid with two throwing knives, gold 0 (shot 15, both runs) |
| 105–111 | `key I`, wait, shot | panel closed again; toggle works both ways (shot 16) |
| 112–118 | `log PROBE1-SAVE-AND-EXIT`; `key ESCAPE`, shot | menu reopened; (400,260) sits on the rendered SAVE AND EXIT GAME row (shot 17) |
| 119–124 | `click 400 260`, wait 60, shot, wait 6, shot | **THE SAVE FIRED and the flow exited to the main title screen**: shot 18 (click+60) and shot 19 (click+66) show the Diablo II LoD main menu (SINGLE PLAYER / BATTLE.NET / … / v1.14b) in BOTH runs |

`INPUT-STATS steps=121 executed=121` in BOTH runs; `INPUT done
presents=1256` (run) / identical stream with kill at presents=1290 (run) and
1299 (run2). Watchdog boundary: `BLOCKER kind=timeout seconds=65` (rc=4 by
design), stage `frame_loop` (#30), last import `Sleep`, sanitizer findings
`{}` — the guest is ALIVE on the main menu at the watchdog.

## PROBE 1 measurement — the in-world save path

BEFORE snapshots were taken mid-run by an external read-only watcher (first
appearance of the world-entry save, ~37 s into the run, ~20 s before the
save-exit click; run 2's watcher waited for all four files). AFTER = post-run
sandbox. Both runs:

| file | BEFORE (world entry) | AFTER (save-exit) | verdict |
|---|---|---|---|
| `FleetHero.d2s` | 335 B — run `b376bc35…`, run2 `d0a84613…` | **980 B** — run `7a50a464…`, run2 `4cfa17e3…` | **REWRITTEN by the save-exit path** (mtime at click+save: 16:28:35 / 16:30:52) |
| `FleetHero.ma0` | 0 B (`e3b0c442…`) | **4812–4914 B** (`10c75a94…`/`1f74b0b7…`) | REWRITTEN (automap/waypoint mask; content reflects in-world state) |
| `FleetHero.key` | 1142 B (`72d69744…`) | identical | untouched (byte-identical across ALL runs incl. baseline) |
| `FleetHero.map` | 24 B | identical within-run | untouched by save-exit (its content is per-run, written at world entry) |

**The rewritten 980-byte d2s is internally VALID**: checksum verified with
the runtime's own `d2r_d2s_checksum` (runtime/src/d2s.c: `sum =
rotl32(sum,1) + byte`, checksum dword zeroed — the same algorithm the w12-boot
lane used for the initial save): stored==computed for BOTH runs' BEFORE
(335 B) and AFTER (980 B); header size field == actual size; ver=96; name
`FleetHero`. The save-exit writer produces a self-consistent file — the
groundwork artifact for save/reload parity.

**API surface of the save block** (paths events beyond the baseline's 619;
run1 670, run2 673 — the same shape in both runs):

- Registry save-path resolution: `RegQueryValueExA` "NewSavePath" ×2, the
  `CreateDirectoryA` ladder (`\Diablo II`, `\Diablo II\Save`, err=183
  already-exists), then **`CreateFileA "\Diablo II\Save\FleetHero.d2s" with
  GENERIC_WRITE (40000000), share=3 — TWO opens** (two write passes).
- **Options flushed to the registry on exit** (retail save-exit behavior):
  `RegCreateKeyExA` + `RegSetValueExA` "Always Run" and "Mini Panel".
- `.map` + `.ma0` reopened GENERIC_READ|GENERIC_WRITE (the automap rewrite).
- Then main-menu init: Contrast/Gamma reads, **`InstallPath` resolved from
  HKLM to `C:\Diablo II\`** and the MPQ stack re-attributes (d2char.mpq …)
  for the title attract loop.

Per-import COUNT deltas vs the 89-step baseline (impl-ingame/run;
run/run2): `KERNEL32!WriteFile` **6 → 20/21** (+14/15: the d2s+ma0 writes —
the first guest-driven file WRITES beyond world entry), `CreateFileA` 29 →
33/35, `ReadFile`/`SetFilePointer` 4839/4838 → 5633/5633+ (title-screen
asset reads), `USER32!TranslateAcceleratorA` 20 → **35** (the main-menu
loop's accelerator phase — the surface now hit in TWO distinct loops),
`wsprintfA` 91,634 → 101,969/138,130 (title text), message pump 38 → 53.

## PROBE 2 measurement — menu-isolated inventory toggle

POSITIVE. The single ESCAPE closed the modal menu (shot 14: world view, no
menu), and `key I` then rendered the **full inventory panel** (shot 15) —
paperdoll slots populated with the character's starting equipment, the 10×5
grid with two throwing knives, the gold display — and a second `key I`
closed it (shot 16). This resolves impl-ingame's named open question: the
toggle was always reaching the game; the open ESC menu had been swallowing
it. Both runs show the identical panel structure (animated scene pixels
differ, per the established standard).

## ×2 step identity (the fleet's determinism standard)

The INPUT step streams (step index, command, presents — normalized for the
+27 header line offset) of `run` and `run2` are IDENTICAL end-to-end
(diff-clean), and steps 1–89 replay the impl-ingame baseline presents
exactly (…888/896/941/962/983/1079/1092/1128/1144). Honesty: shot PPM bytes
are NOT byte-equal across runs (rain, torch flames, pentragram/menu
animation — time-animated, same as every cited run); the step-stream, the
save-block event shape and the post-save screens are the reproducible layers,
and they hold. The two runs' d2s AFTER checksums differ from each other —
the file carries in-world state and a timestamp field; the honest per-run
comparison is the within-run BEFORE→AFTER table above.

## Gates (final bytes)

- `make poc test runtime` → exit 0; 59 PASS / 0 FAIL.
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `git status --porcelain` → exactly one entry: the new data file.
- Boot ×2 as above; `tree_stable=true`, `changed: []`, input sha256 matches
  the committed file in both provenance manifests.

## Findings / limits (honest)

1. **SAVE AND EXIT GAME is proven: save + exit + title screen, ×2.** What is
   NOT yet proven is RELOAD: loading the 980-byte save back (character
   selection → the saved hero in the Rogue Camp). That is the next milestone
   (save/reload parity) and now has its groundwork artifact: a valid,
   checksum-verified, guest-written 980-byte v96 d2s per run.
2. The d2s digest via the runtime's full parser (`d2s_test FILE.d2s ISC.txt`)
   was NOT run here — it needs the ISC wiring; the header-level validation
   (checksum/size/version/name) is what this task claims.
3. The save click resolves on the FIRST menu open — no "menu reopen if
   needed" was necessary; the PROBE-2-then-PROBE-1 ordering left the world
   state clean (panel closed) before the save.
4. The `SINGLE PLAYER` click at the title screen and the character-select
   round-trip are untested by this task (the watchdog lands ~45 presents
   after the save; the title menu was left idle).

## NEXT

- **Save/reload parity**: drive the title screen (`click 269 340` region —
  SINGLE PLAYER) → character selection (FleetHero's select box) → into the
  game; measure that the reloaded world matches the saved state (waypoints,
  position, inventory) and that the loader accepts the 980-byte save
  (wire the ISC into `d2s_test` for the file-level digest).
- OPTIONS menu from the in-game ESC menu (the unclicked first row) — the
  options surface whose registry persistence ("Always Run", "Mini Panel")
  the save-exit path already exercises.
- Attack swing still needs a hostile target (unchanged from impl-ingame's
  analysis; out-of-camp walk then click).
