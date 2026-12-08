# Gameplay input plans (bounded, deterministic, reviewable)

Owner: `privatebuild` (wave 29). Status: plans prepared for the next boot
owner's review — **no gameplay or boot acceptance is claimed by this
document.**

## What this is

`tools/recomp/make_gameplay_input_plan.py` deterministically emits
bootrunner input scripts — the exact `--input` schema of the existing
probe parser (`platform/host/boot_probe.c`, `input_load()`) — for five
bounded scenarios, plus one JSON metadata sidecar per plan. The generator
never runs the game, never modifies boot tooling, and refuses to write
outside `build/` or `priv/` (private output only). There is no canonical
ownership overlap: the boot/canonical lineage (w26-registry-reload and
successors) keeps sole ownership of `boot_probe.c` / `run_boot.py` /
canonical builds; this tool only reads the parser source as a schema
reference and only emits new files into private run dirs.

Scenarios: `inventory-open-close`, `character-stats`, `town-movement`,
`npc-dialogue`, `save-exit` (five plans; `--plan` selects, default all).

## Frozen outputs (unique per-run, private)

`build/privatebuild/gameplay-input-plans/run-f6q8aqir/`:

- `plans-none/<plan>.txt` + `<plan>.meta.json` — start at the world-loaded
  precondition (owner prepares the sandbox via the creation flow or the
  reload flow).
- `plans-reload/<plan>.txt` + `<plan>.meta.json` — prepend the accepted
  saved-file reload prefix (w24 attempt6 / w26 fullstate1 observed steps).

Script sha256 (identical in each plan's `.meta.json` `sha256` field):

| plan | prefix=none | prefix=reload |
|---|---|---|
| character-stats | `a6834511c1b0e9f65bcba8f33b7ae96381e453fdd7e50c41b1514e356bbbad9a` | `66527adf7b73e564d90fc65c8c9365e5ad379a5c572ae824c964e0a653864e5a` |
| inventory-open-close | `a854defb2c6e871d634dd46d873b130b2fc400fbb185a6b8ed9d150b8e61b944` | `f4cfef6572446a3e3bbb2df20bbd531104de79b3155df39705fda1535bce3d99` |
| npc-dialogue | `fd76c2e99905d98e675e3862420414546172fd3c31253e4aa5bf86cb11f4ff8d` | `8c2f487433ef20665acacf5fafb96ef8d2de42166f8201e5096a431b07adc9c8` |
| save-exit | `762afc1b1f425427bf6bfa1e1d410997424e42c2524cfb9deb06ce6015fb53ed` | `87d0f91f39e2a8a5bf74a8ce5b0445669e37653f279cacb1514a8f98a33587d4` |
| town-movement | `b889fc8b31b2f55dc4818917f78e6f4ea5ed17dc84b35f68f556739aec95068b` | `29cb70a5ce980121bcb048e2b0a6addc0ba62ed2e576143052032667d2c7b6ce` |

Regeneration is byte-identical (verified by the test), so these hashes
can be re-derived at any time.

Exact regeneration commands (deterministic; diff instead of editing):

```sh
python3 -B tools/recomp/make_gameplay_input_plan.py \
  --out build/privatebuild/gameplay-input-plans/<your-run>/plans-none
python3 -B tools/recomp/make_gameplay_input_plan.py --prefix reload \
  --out build/privatebuild/gameplay-input-plans/<your-run>/plans-reload
```

## Schema facts (exact, mirrored from boot_probe.c)

One command per line, `#` comments (the 255-char fgets limit applies to
the physical line BEFORE comment stripping — the generator wraps every
comment to stay inside it), coordinates are client pixels:

- `wait presents N` / `wait ms N`
- `move X Y`, `ldown/lup/rdown/rup X Y`
- `click X Y` / `rclick X Y` (expands to move, wait, down, wait, up,
  wait = 6 parser steps)
- `key|keydown|keyup VK` (names RETURN/ENTER, ESCAPE/ESC, TAB, SPACE,
  BACK, LEFT/UP/RIGHT/DOWN, SHIFT, CONTROL, ALT, single A–Z/0–9, or
  numeric ≤ 0xFF; `key` = 3 parser steps)
- `text STRING` (one WM_CHAR per character), `shot NAME` (name charset
  `[A-Za-z0-9_-]`, < 48 chars), `log TEXT`
- caps: 4096 expanded steps, pointer coords < 0x8000, reject on any
  unparseable line (`FAIL input <path>:<line>`)

Generator policy on top of the schema: explicit **800x600 window** —
every emitted pointer coordinate is inside 0..799 x 0..599 (accepted
w24/w26 frames are exactly 800x600: `FRAME written width=800 height=600`,
P6 headers `800 600`); each plan stays ≤ 512 expanded steps (observed
maximum here: 46); shot names unique per plan; every line ≤ 254 chars.

## Explicit window, preconditions, and honesty metadata

Each plan's `.meta.json` (`schema: gameplay-input-plan-meta/1`) records:

- `window: {800, 600}` and the parser/runner references;
- `precondition` per plan plus both accepted precondition routes in the
  script header (creation flow from w24 attempts2–4; reload prefix from
  w24 attempt6 / w26 fullstate1);
- per-phase `purpose`, `expectation` (what the reviewer should see),
  `required_screenshots` (the `shot` lines), and `provenance` tags:
  `observed` = the step reproduces accepted w24/w26 evidence;
  `review` = UNVERIFIED — the boot owner must confirm it against the
  required screenshots before trusting it;
- `timings_are_not_success_proof` — waits only let frames settle; no
  pass/fail derives from wait counts, presents, timeouts or step
  completion. The runner's status/classification semantics are unchanged;
  a guest exit (`status guest-exit`) still leaves `strict` false;
- `screenshots_are_metadata` — the parser and runner assert nothing about
  pixels; screenshots exist for human review.

Provenance ledger for the `observed` steps (all from accepted sealed
runs, never regenerated into):

| step | source |
|---|---|
| reload prefix clicks (400,307), (690,555) | w24 attempt6 / w26 fullstate1 |
| movement click (500,340) → one tile east | w24 attempt2/3 |
| NPC click (300,260) → Warriv greeting, Talk/Cancel | w24 attempt2 |
| pause Save and Exit (400,260); Return to Game (400,300) | w24 attempts3/4/6 |
| main menu Exit Diablo II (400,550) → ExitProcess(0) | w24 attempt6 / w26 (44/47 steps; tail never runs) |

Known-unverified (`review`) items, called out in the plans themselves:
the `I` / `C` panel toggles (standard defaults; no accepted run proves
them — each toggle is screenshot-bracketed), the second movement target,
the response to a second NPC click, and the ESC-stacking behaviour after
NPC contact (w24 attempt3 was visually ambiguous; every ESCAPE is
bracketed by a screenshot). This is deliberate: the plans are reviewable
hypotheses with evidence tags, not combat-style blind clicking.

## Plan catalog (authored / expanded steps, prefix=none / reload)

| plan | phases | steps | screenshots |
|---|---|---|---|
| inventory-open-close | settle, inventory-open, inventory-close | 8/12 · 16/30 | inv-00..inv-02 |
| character-stats | settle, stats-open, stats-close | 8/12 · 16/30 | stats-00..stats-02 |
| town-movement | settle, move-a, move-b | 8/18 · 16/36 | move-00..move-02 |
| npc-dialogue | settle, greet, talk, dismiss | 14/28 · 22/46 | npc-00..npc-04 |
| save-exit | settle, pause, save-exit, exit-game | 13/25 · 21/43 | exit-00..exit-04 |

## How the next boot owner runs a plan

Exactly the accepted w24 attempt pattern, inside a frozen snapshot
(never against the live tree, never into accepted output dirs):

```sh
nice -n 10 python3 -B <frozen>/tools/recomp/run_boot.py \
  --plan entry --timeout 95 \
  --install-data <frozen>/build/boot-lead/install-1.14b \
  --input <run>/plans-reload/save-exit.txt \
  --lib <frozen>/build/game/libgame114b.a \
  --out <run>/frozen/build/plan-save-exit \
  --state-dir <run>/frozen/build/state
```

Review checklist per run: the `INPUT <n> line=<k> ... presents=<p>`
stdout lines against the plan's step comments; every required screenshot
against its phase `expectation`; the save-file checksum recomputed
independently for save-exit; expected end state for plans ending in Exit
Diablo II is `status guest-exit`, `strict` false, final shot possibly
unexecuted (observed 44/47).

## Verification (this wave, exact)

`nice -n 10 python3 -B tests/astra_wave29/test_gameplay_input_plan.py`
→ `Ran 19 tests in 0.265s` `OK` — synthetic only: parser-mirror
acceptance of every plan (both prefixes), determinism (byte-identical
regeneration), metadata contract, window-bound policy, negative parser
controls, CLI output confinement and overwrite protection, and the
schema cross-check pinning the mirror's facts to the real
`boot_probe.c` source text.

## Limits (explicit non-claims)

- No game was run; no boot tooling, runtime, canonical or Apple/CMake or
  cine/metadata file was touched; nothing here is boot-accepted.
- No gameplay, menu-layout, save-content, determinism-of-the-game,
  combat, or full-save acceptance is claimed or implied. Coordinates and
  toggles tagged `review` are unverified hypotheses pending the
  screenshots.
- Timings are not success proof; screenshots/state expectations are
  metadata for the boot owner's review, not assertions.
- The Python parser mirror is a faithful re-derivation of the documented
  C grammar pinned by source-text cross-checks; it is not the C parser
  itself. Only a frozen boot run by the boot owner produces runtime
  evidence.
