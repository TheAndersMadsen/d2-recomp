# impl-reload status — the save/reload-parity probe (wave-44)

Date: 2026-10-10. Owner: impl-reload. Scope: milestone ⑤ (INTEGRATION_STATE
v1.4 task chain) — from the LoD title, drive SINGLE PLAYER → character
select → load FleetHero (the impl-ingame2 980-byte save) into the Rogue Camp,
and measure the reloaded state against the saved one. Data-only change: one
new input script. **No runtime, probe, runner or build code was touched; no
Blizzard bytes; no git commands.**

## Result in one line

**LOAD POSITIVE ×2 — the guest enumerates the save, reads it read-only,
renders the saved identity on the character-select screen, enters the Rogue
Camp with the hero alive to scripted input, and leaves the save bundle
byte-identical; position/quest restoration is a NAMED GAP (the file encodes
no hero position and no quest-UI probe was driven).**

## FILES

- `metadata/boot/single-player-load.txt` — NEW, data-only, committable.
  21 script lines → 36 expanded parser steps; 8 shots. Iterated to the proven
  form via `build/impl-reload/run-exploratory` (click → shot → adjust), then
  executed byte-identically ×2 (`--input` frozen copy; sha256 of the frozen
  file recorded in each run's report.json provenance).
- `build/impl-reload/run/`, `build/impl-reload/run2/` — the two final runs
  (fresh sandboxes; identical step streams).
- `build/impl-reload/run-exploratory/` — the coordinate-discovery run.
- `build/impl-reload/state-exploratory/`, `state-run1/`, `state-run2/` —
  per-run `--state-dir` seeds: the **recorded copy** of the milestone save
  (copied from `build/impl-ingame2/run/sandbox/entry/Diablo II/Save/`;
  sha256 below; each run's sandbox is seeded by run_boot's --state-dir
  `files/` mechanism — the supported pre-seed path, no sandbox hand-editing).

## The pre-seed (recorded copy)

All four save files copied byte-identical (sha256 verified before and after
the copy) from `build/impl-ingame2/run/sandbox/entry/Diablo II/Save/`:

| file | bytes | sha256 |
|---|---|---|
| FleetHero.d2s | 980 | `7a50a464297fdbc2c93b6dea8e6a3609913833c63b65d120f30168d36c0f9870` |
| FleetHero.key | 1142 | `72d69744f69c0328f3350448bdb536020b97701d879327b4a5fa1f9cdfc60159` |
| FleetHero.ma0 | 4914 | `1f74b0b737f72978f9b21839acd45e685c5d310e2c3d88e5dc3fb36937cb4573` |
| FleetHero.map | 24 | `65d412f400bb5b9508fcc1b758ad4ca94cb20ef608c7d671adfdccab3c23d6fa` |

## Verified results (both final runs unless noted)

Flow: title (present 300) → `click 400 307` SINGLE PLAYER → char-select
(present 506) → `click 170 130` (the FleetHero list entry, box
x=36..300 y=88..172) → `click 690 555` OK (same button box as the CREATE
flow) → world already rendered at present 608 → settle 808/908 → walk-hold
(ldown/lup, the impl-ingame shape) → walk shot at present 953.

1. **Character select renders the saved identity** (`01-hero-list.png` ×2,
   pixel-identical run-vs-run2 at 0.00% differing bytes): header "FLEETHERO",
   row "FLEETHERO / LEVEL 1 BARBARIAN / EXPANSION CHARACTER" — exactly the
   root-side parse of the 980-byte d2s (name @0x14, class @0x28 = 4 =
   Barbarian, level @0x2B = 1, status @0x24 = 0x20 expansion).
2. **The save is READ, never written**: per-run `entry.paths.txt` —
   `FindFirstFileA "\Diablo II\Save\*.d2s"` → handle 0x41 out="FleetHero.d2s"
   (the list enumeration), `CreateFileA 0x80000000` (GENERIC_READ) on the d2s
   ×2 (list header + world load) and on the .key, then `0xC0000000` opens on
   .map/.ma0; **0 write-mode opens of FleetHero.d2s** (vs the impl-ingame2
   save run's 0x40000000 write opens).
3. **World entry**: the Rogue Camp renders with the hero, HUD, belt and orbs
   (`03-after-ok` at present 608, settled `04`/`05`); preflight 334/334 ×2;
   both runs end at the 65 s watchdog (the frame loop alive, as designed).
4. **The reloaded guest is alive**: the post-reload walk-hold moves the hero
   down-right (`06-reloaded-walk.png`; unique-landmark template match puts the
   camera shift at ≈(−72,0) px, three tied minima; visually confirmed).
5. **Byte-preserving reload**: post-run, all four sandbox save files are
   byte-identical to the seed (sha256 table above) ×2 — the load path does
   not resave anything.
6. **Root-side save validation** (the bytes the guest read): version 96,
   size field 980 == actual, checksum stored 0x966f1434 == computed under
   the runtime's rotl32 (`d2r_d2s_checksum`); non-zero content spans: fixed
   header 0x000–0x0af, act-I QUEST bytes 0x14f–0x15a, act-I WAYPOINT bytes
   0x279–0x2cc, stats/skills/items body 0x2fd–0x3d3. The 335→980 delta is
   exactly those quest/waypoint/stat/skill/item blocks.

## API/path-surface delta vs the save run (impl-ingame2 run2)

`entry.paths.txt` per-API (load 586 lines / 131 failed vs save 673 / 152):
DeleteFileA 0 vs 4 (no ma0–ma3 stage-delete), CreateFileA 27 vs 35 (no write
opens), FindFirstFileA/FindNextFileA +1/+1 (the load-only *.d2s enumeration),
Reg* and GetFileAttributesA all lower (the save run's option/gameover writes
absent). imports_called 127,343,026 / 126,691,297 (load ×2; not directly
comparable across different step streams).

## Parity verdict

**RESTORED (provably ×2)**: the save is enumerated + checksum-consistent +
read read-only; the hero identity (name/class/level/expansion) from the file
is rendered by the guest UI; the world is entered and alive to input; the
bundle is byte-preserved.

**NAMED GAP (beyond current evidence)**: hero world-position and quest-flag
restoration. The d2s encodes NO hero position — every header byte outside
name/class/level/status and the quest/waypoint blocks (0x0b0–0x14e included)
is zero — so no position restore can be verified from this file; and the
save happened with the hero back near the entry spot (save-time framing
≈(16,40) px off the entry framing; the reloaded framing is pixel-aligned
with the FRESH-entry framing, shift (0,0)), so reload-at-default vs
restore-at-saved is undecidable here. The act-I quest/waypoint bytes exist
in the file but no quest-log/waypoint UI probe was driven; the in-game ESC
menu was not re-opened post-reload. These are the natural next probes.

## Gates

- `nice -n 10 make poc test runtime` → **exit 0** (59 PASS, 0 FAIL).
- `nice -n 10 python3 tools/repo_guard.py tree` → **clean** (0 violations, run twice).
- `git status --porcelain` → only `metadata/boot/single-player-load.txt` (data-only).

## READY TO COMMIT

- `metadata/boot/single-player-load.txt` (data-only input script)

Verify: `nice -n 10 make poc test runtime && nice -n 10 python3 tools/repo_guard.py tree`
Evidence (ignored build/ outputs, cited above): `build/impl-reload/run{,2}/`.
