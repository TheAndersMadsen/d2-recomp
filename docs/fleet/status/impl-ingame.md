# impl-ingame status — in-world input extension (wave-44)

Date: 2026-10-10. Owner: impl-ingame. Scope: scripted in-world input steps
40+ on the running game, executed and measured ×2. Data-only change: one new
input script. **No runtime, probe, runner or build code was touched; no
Blizzard bytes; no git commands.**

## Mission

The boot input script `metadata/boot/single-player-create.txt` ENDS at step
39 — world entry is the script's end, not the game's. This task authored and
ran the in-world extension: steps 40+ acting on the running game (walk,
attack attempt, NPC interaction attempt, inventory toggle), measured against
the 39-step baseline `build/impl-contracts/boot-create`.

## FILES

- `metadata/boot/single-player-ingame.txt` — NEW, data-only, committable.
  sha256 `725f4611457e72d6bea0da3a87dfa34942598764b31a09285973052294e8bdd3`
  (frozen and executed exactly as hashed; 3068 bytes; 89 expanded parser
  steps). Lines 1–36 of the file replay `single-player-create.txt` lines
  3–18 VERBATIM (the 39-step boot baseline); every later line is new.
- `build/impl-ingame/run/` and `build/impl-ingame/run2/` — the two fresh
  workdir runs (runner exit 0 both; `tree_stable=true` both; 77 frozen
  inputs, `changed: []`).
- `build/impl-ingame/png/` — PPM→PNG conversions of run 1's shots for human
  review (derived; the PPMs under `run*/entry.shots/` are the evidence).

Invocation (impl-contracts' exact shape, new input + fresh out dirs):

    nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65 \
      --install-data auto --input metadata/boot/single-player-ingame.txt \
      --out build/impl-ingame/run        # run 2: --out build/impl-ingame/run2

## The new steps (expanded parser indices; the cited script ends at 38)

| steps | line | action | measured result (from logs + shots) |
|---|---|---|---|
| 39–40 | 39–40 | settle 8 presents; `shot ingame-00-idle` | in-world idle: Barbarian adjacent to WARRIV (label visible), full HUD; presents=896 |
| 41–46 | 43–48 | `log WALK-HOLD-BEGIN`; `ldown 500 340`, hold 20 presents, `lup`, settle 25, shot | **Warriv's greeting text box rendered**: "Greetings, stranger. I'm not surprised to see your kind here. Many" — first NPC dialog UI driven by scripted input; presents=941 |
| 47–55 | 51–55 | `log ATTACK-CLICK`; `click 560 320`, settle 15, shot | click resolved as a WALK on empty town ground (the grammar is target-agnostic; no monster under the cursor): camera scrolled south-east, hero moved, greeting box closed; presents=962 |
| 56–64 | 58–59 | `log WALK-CLICK`; `click 500 340` (w24-observed one-tile-east target), settle 15, shot | hero further south-east mid-camp; second NPC (Kashya) entered the frame bottom-right; presents=983 |
| 65–73 | 62–65 | `log NPC-CLICK`; `click 300 260` (w24-observed Warriv click), wait 90, shot | the game PATHED the hero back to Warriv (shot: hero adjacent, facing WARRIV); presents=1079 |
| 74–78 | 68–70 | `key ESCAPE`, wait 12, shot | ESC opened the **in-game menu**: OPTIONS / SAVE AND EXIT GAME / RETURN TO GAME with animating pentagrams (the w24 "ESC stacking ambiguous" note, now pixel-evidenced); presents=1092 |
| 79–83 | 72–74 | `key I`, wait 35, shot | NO inventory panel: the ESC-menu was modal and swallowed the toggle; shot shows the menu; presents=1128 |
| 84–88 | 75–77 | `key I`, wait 15, shot | still the menu — left pentagram rotated between the two shots (live UI ticking); presents=1144 |

`INPUT done steps=89 presents=1144` in BOTH runs; `INPUT-STATS steps=89
executed=89` — every step executed. The script then idles in-world until the
watchdog.

## Measurement

- **Steps beyond the baseline: 50** (expanded indices 39–88; the cited
  script's 39 steps replay identically first — same presents at every
  replay step: 300/506/592/622/688/888, byte-matching the baseline INPUT
  log before divergence).
- **New API surfaces hit** (per-import COUNT vs baseline run 1; identical
  in my run 2): `USER32!TranslateAcceleratorA` **0 → 20** — a surface the
  baseline never reached (the in-game loop's accelerator path); message
  pump +20 (`GetMessageA`/`DispatchMessageA`/`TranslateMessage` 18 → 38);
  `USER32!wsprintfA` 24,084 → 91,634 (world/dialog/HUD text); `PtInRect`
  7 → 12 and `SetRect` 1,400 → 1,950 (UI hit-testing); `KERNEL32!ReadFile`
  +110 and `SetFilePointer` +110 (deeper MPQ member reads: dialog/panel
  assets); `VirtualAlloc` +308; `IsBadCodePtr` +2,090.
- **Clean negative**: the guest's file/registry REQUEST surface is
  IDENTICAL to the baseline (619 requests, 143 failed; per-(api, first
  string arg) event sets differ in zero rows) — in-world input is consumed
  in the frame loop without new file or registry traffic.
- **Screenshots**: 14 per run (8 new in-world shots), all
  `written width=800 height=600`. The walk, the Warriv greeting, the
  pathing-back, the in-game menu and its pentagram animation are visible
  pixel evidence.
- **Watchdog boundary**: both runs end `BLOCKER kind=timeout seconds=65`
  (rc=4 **by design**), progress lower bound stage `frame_loop` (#30),
  last imports `LeaveCriticalSection`/`EnterCriticalSection` — **the guest
  is ALIVE IN-WORLD at the watchdog**: not a trap, not a guest exit, not a
  sanitizer report (findings `{}`), unresolved=0. FRAME at presents
  1609 (run 1) / 1636 (run 2) vs the baseline's 1334/1303 — the in-world
  phase ran ~250 presents of actions and the loop kept presenting.
- **Preflight unchanged**: 334/334 bound, unbound=0, in all four runs
  (baseline ×2 + mine ×2).

## ×2 step identity (the fleet's determinism standard)

The INPUT step streams (step index, source line, command, presents) of
`run` and `run2` are IDENTICAL — the only diff in either stdout is the
workdir path inside the `INPUT script=` line. This matches the cited
baseline's own ×2 behaviour exactly. Honesty note: shot PPM bytes are NOT
identical across runs — but the same is true of the cited baseline's own
two runs (only `01-hero-before` is byte-equal there; every animated scene
differs). Rain, torch flames and the menu pentagram are time-animated, so
byte-equal screenshots were never achievable in this fleet; the step-stream
is the reproducible layer, and it holds.

## Gates (final bytes)

- `make poc test runtime` → exit 0; 59 PASS / 0 FAIL.
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- Boot ×2 as above; `tree_stable=true` both; input sha256 recorded in both
  report.json provenance manifests.

## Findings / limits (honest)

1. **No driver gap needs naming — the grammar was sufficient.** Walk
   (click-hold via `ldown`/`lup` AND plain `click`), NPC interaction
   (`click`), menu dismissal and hotkeys (`key`), screenshots (`shot`) and
   phase markers (`log`) all express what the mission named. The one
   conceptual gap: there is **no attack-specific verb** — the left click is
   the attack verb only given a monster under the cursor, and the grammar
   is deliberately target-agnostic (raw WM_* delivery). In the Rogue Camp
   (town, no monsters) the ATTACK-ATTEMPT click necessarily resolves as a
   walk. An attack swing therefore remains UNPROVEN, and cannot be proven
   from town; it needs either a hostile target (outside town) or a
   skill-on-hotkey binding (not expressible: `key` sends one VK, the game
   needs a skill left-select first).
2. **The inventory `I` toggle is still unproven** (it was review-status in
   GAMEPLAY_INPUT_PLANS.md and remains so): my ESCAPE opened the modal
   in-game menu, which swallowed both `I` presses. A rerun with the ESC
   pressed twice (menu closed) or without the ESC would isolate the toggle.
   The menu itself, however, is NEW executed surface (OPTIONS / SAVE AND
   EXIT GAME / RETURN TO GAME).
3. Warriv's greeting fired during the walk phase (approach-range auto
   greeting), before the scripted NPC click; the NPC click then visibly
   re-pathed the hero to Warriv. Greeting TEXT is rendered; the Talk/Cancel
   menu w24 observed did not appear in these shots.
4. Loop-volume counts (Sleep, GetTickCount, PeekMessageA, critical
   sections, QPC, GetAsyncKeyState, timeGetTime) are LOWER than baseline —
   proportional to the different kill-point presents (1609/1636 vs
   1334/1303) and loop-timing, not reduced execution; the message-pump and
   per-frame UI counts above are the consumption signal.

## NEXT

- Isolate the inventory toggle: same script with `key ESCAPE` twice (close
  the menu) before `key I`, or no ESC at all.
- In-world save evidence: the menu's SAVE AND EXIT GAME at (400,260) is the
  w24-observed click; driving it would measure the in-world save path
  (d2s rewrite) on this runtime.
- Attack swing needs a hostile target: walk OUT of the camp (click-hold
  toward the meadow, ~60+ presents) then click a monster — the frames from
  this extension show the camera scroll machinery works for that walk.
