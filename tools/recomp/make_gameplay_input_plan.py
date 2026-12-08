#!/usr/bin/env python3
"""Deterministic bounded gameplay input plans for the bootrunner --input schema.

Emits reviewable input scripts for the existing boot probe parser
(`platform/host/boot_probe.c`, `input_load()`), covering five bounded
scenarios: inventory open/close, character stats, town movement, NPC
dialogue and save/exit. The generator never runs the game, never touches
boot tooling, and writes only to private output directories (`build/` or
`priv/`), so the next boot owner can review and run the plans inside a
frozen snapshot without any canonical-ownership overlap.

Honesty contract (enforced here and checked by
tests/astra_wave29/test_gameplay_input_plan.py):

  * Deterministic: no timestamps, no randomness; identical invocations
    produce byte-identical outputs.
  * Bounded: every plan stays far below the parser's 4096-step cap and
    255-character line limit; all pointer coordinates are client pixels
    inside the explicit 800x600 window.
  * Timings are NOT success proof: `wait` lines only let frames settle;
    no pass/fail derives from wait counts, presents, timeouts or step
    completion. Screenshots and state expectations are metadata for human
    review, never runtime assertions — the parser has none.
  * Provenance is explicit: steps marked `observed` reproduce accepted
    w24/w26 world-play evidence (`build/w24-world-play/run-3fneosm3/`,
    `build/w26-registry-reload/run-kwkc5589/`); steps marked `review`
    are UNVERIFIED and exist for the boot owner to confirm against the
    required screenshots before trusting them. This is deliberately not
    combat-style blind clicking.

Plan scripts are consumed exactly like the accepted w24 attempts:
`run_boot.py --plan entry --input <plan>.txt ...` (see
docs/fleet/GAMEPLAY_INPUT_PLANS.md for the full recipe and limits).

Stdlib only.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import textwrap
from dataclasses import dataclass, field
from pathlib import Path

GENERATOR = "tools/recomp/make_gameplay_input_plan.py"
GENERATOR_VERSION = "1"
META_SCHEMA = "gameplay-input-plan-meta/1"

# Explicit window: every accepted w24/w26 frame is exactly this size
# (FRAME written width=800 height=600; P6 PPM headers "800 600").
WINDOW_W, WINDOW_H = 800, 600

# Parser facts mirrored from platform/host/boot_probe.c input_load():
# scripts are capped at 4096 expanded steps; fgets(256) rejects lines
# longer than 255 chars; pointer coordinates must parse as u32 < 0x8000.
PARSER_STEP_CAP = 4096
PARSER_LINE_LIMIT = 254          # content chars excl. newline (policy margin below)
PLAN_STEP_LIMIT = 512            # generator policy: far below the parser cap
SHOT_CHARS = set("abcdefghijklmnopqrstuvwxyz"
                 "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")

REPO = Path(__file__).resolve().parents[2]


# ---- provenance --------------------------------------------------------------

OBSERVED = "observed"    # reproduces accepted w24/w26 world-play evidence
REVIEW = "review"        # UNVERIFIED: boot owner must confirm via screenshots


@dataclass(frozen=True)
class Coord:
    """A pointer coordinate with explicit provenance."""

    x: int
    y: int
    why: str
    provenance: str

    def check(self) -> None:
        if not (0 <= self.x < WINDOW_W and 0 <= self.y < WINDOW_H):
            raise ValueError(
                f"coordinate ({self.x},{self.y}) outside the explicit "
                f"{WINDOW_W}x{WINDOW_H} window: {self.why}")


# Coordinates used by the plans. `observed` ones reproduce accepted runs:
#   click 400 307 / 690 555   reload flow (w24 attempt6, w26 fullstate1)
#   click 500 340             town movement (w24 attempt2/3)
#   click 300 260             Warriv greeting + Talk/Cancel menu (w24 attempt2)
#   click 400 260             pause menu "Save and Exit" (w24 attempts3/4/6)
#   click 400 300             pause menu "Return to Game" (w24 attempt3)
#   click 400 550             main menu "Exit Diablo II" -> ExitProcess(0)
#                             (w24 attempt6/w26; its trailing shot never ran)
C_MAIN_MENU = Coord(400, 307, "main menu hero-select entry", OBSERVED)
C_CHAR_OK = Coord(690, 555, "character list OK / create button", OBSERVED)
C_MOVE_A = Coord(500, 340, "town movement target (moved one tile east)", OBSERVED)
C_MOVE_B = Coord(300, 340, "second town movement target", REVIEW)
C_NPC = Coord(300, 260, "Warriv: produced greeting and Talk/Cancel menu", OBSERVED)
C_SAVE_EXIT = Coord(400, 260, "pause menu Save and Exit", OBSERVED)
C_RETURN = Coord(400, 300, "pause menu Return to Game", OBSERVED)
C_EXIT_GAME = Coord(400, 550, "main menu Exit Diablo II", OBSERVED)

# Keyboard toggles. Standard Diablo II defaults; NO accepted run has proven
# them, so they are REVIEW and bracketed by screenshots for confirmation.
KEY_INVENTORY = ("I", 0x49)
KEY_STATS = ("C", 0x43)


# ---- authored steps ----------------------------------------------------------

@dataclass(frozen=True)
class Step:
    """One authored script line plus its review metadata.

    `expand` counts the parser-side steps the line becomes (a `click`
    expands to move/wait/down/wait/up/wait = 6 inside input_load())."""

    text: str
    comment: str
    expand: int
    provenance: str = ""
    shot: str = ""              # non-empty for `shot` lines


def wait_presents(n: int, comment: str) -> Step:
    return Step(f"wait presents {n}", comment, 1)


def shot(name: str, comment: str) -> Step:
    if not (0 < len(name) < 48) or not set(name) <= SHOT_CHARS:
        raise ValueError(f"invalid shot name {name!r}")
    return Step(f"shot {name}", comment, 1, shot=name)


def log(text: str) -> Step:
    return Step(f"log {text}", "", 1)


def key(name: str, vk: int, comment: str, provenance: str) -> Step:
    if len(name) != 1 or not ("A" <= name <= "Z" or "0" <= name <= "9"):
        raise ValueError(f"key name {name!r} outside parser single-char rule")
    return Step(f"key {name}", f"{comment} (VK 0x{vk:02X}) [{provenance}]",
                3, provenance=provenance)


def key_escape(comment: str) -> Step:
    return Step("key ESCAPE", comment, 3, provenance=OBSERVED)


def click(c: Coord, comment: str) -> Step:
    c.check()
    prov = f" [{c.provenance}]"
    return Step(f"click {c.x} {c.y}", f"{comment}: {c.why}{prov}",
                6, provenance=c.provenance)


@dataclass(frozen=True)
class Phase:
    name: str
    purpose: str
    expectation: str            # what the reviewer should see afterwards
    steps: tuple[Step, ...]

    @property
    def shots(self) -> list[str]:
        return [s.shot for s in self.steps if s.shot]


@dataclass(frozen=True)
class Plan:
    name: str
    precondition: str
    phases: tuple[Phase, ...]

    @property
    def steps(self) -> tuple[Step, ...]:
        return tuple(s for p in self.phases for s in p.steps)


# ---- accepted reload prefix (observed, w24 attempt6 / w26 fullstate1) -------

def reload_prefix() -> tuple[Step, ...]:
    """Accepted saved-file reload flow: from the main menu, with the state
    dir holding the saved character, into the loaded world."""
    return (
        wait_presents(300, "let the main menu settle"),
        shot("reload-main-menu", "required: main menu visible"),
        click(C_MAIN_MENU, "open the character list"),
        wait_presents(200, "let the character list present"),
        shot("saved-character-list",
             "required: saved character visibly listed"),
        click(C_CHAR_OK, "load the listed character"),
        wait_presents(250, "let the world present"),
        shot("reloaded-world", "required: world view loaded"),
    )


# ---- the five bounded plans --------------------------------------------------

def _settle(shot_name: str, shot_comment: str) -> Phase:
    return Phase("settle", "let the loaded world present before touching it",
                 "world view visible, hero idle, no menu open",
                 (wait_presents(300, "settle presents"),
                  shot(shot_name, f"required: {shot_comment}")))


def _plan_inventory() -> Plan:
    return Plan("inventory-open-close",
                "world loaded (creation flow or accepted reload prefix); "
                "hero idle in town; no menu or panel open",
                (_settle("inv-00-world-idle", "world before any input"),
                 Phase("inventory-open", "toggle the inventory panel",
                       "inventory panel visible over the world view "
                       "(confirm the I toggle actually opened it; hotkey is "
                       f"{REVIEW}-status, not proven by any accepted run)",
                       (key(*KEY_INVENTORY,
                            "toggle inventory panel", REVIEW),
                        wait_presents(120, "let the panel present"),
                        shot("inv-01-open",
                             "required: inventory panel state after toggle"))),
                 Phase("inventory-close", "toggle the inventory panel again",
                       "panel gone; world view matches inv-00-world-idle",
                       (key(*KEY_INVENTORY,
                            "toggle inventory panel closed", REVIEW),
                        wait_presents(120, "let the panel dismiss"),
                        shot("inv-02-closed",
                             "required: world view after second toggle")))))


def _plan_stats() -> Plan:
    return Plan("character-stats",
                "world loaded (creation flow or accepted reload prefix); "
                "hero idle in town; no menu or panel open",
                (_settle("stats-00-world-idle", "world before any input"),
                 Phase("stats-open", "toggle the character stats panel",
                       "stats panel visible (confirm the C toggle actually "
                       f"opened it; hotkey is {REVIEW}-status, not proven by "
                       "any accepted run)",
                       (key(*KEY_STATS,
                            "toggle character stats panel", REVIEW),
                        wait_presents(120, "let the panel present"),
                        shot("stats-01-open",
                             "required: stats panel state after toggle"))),
                 Phase("stats-close", "toggle the character stats panel again",
                       "panel gone; world view matches stats-00-world-idle",
                       (key(*KEY_STATS,
                            "toggle character stats panel closed", REVIEW),
                        wait_presents(120, "let the panel dismiss"),
                        shot("stats-02-closed",
                             "required: world view after second toggle")))))


def _plan_movement() -> Plan:
    return Plan("town-movement",
                "world loaded (creation flow or accepted reload prefix); "
                "hero idle in town at the spawn area",
                (_settle("move-00-before", "hero position before movement"),
                 Phase("move-a", "click a walk target",
                       "hero walks toward the clicked point; w24 observed "
                       "tile (5813,4443) -> (5820,4443) for this exact click "
                       "(verify via before/after screenshots or the host "
                       "observer row, never rain pixels)",
                       (click(C_MOVE_A, "walk target"),
                        wait_presents(90, "walking presents"),
                        shot("move-01-after-a",
                             "required: hero position after first target"))),
                 Phase("move-b", "click a second, distinct walk target",
                       "hero walks toward the second point; target itself is "
                       f"{REVIEW}-status (only the first click is observed "
                       "evidence)",
                       (click(C_MOVE_B, "second walk target"),
                        wait_presents(90, "walking presents"),
                        shot("move-02-after-b",
                             "required: hero position after second target")))))


def _plan_npc() -> Plan:
    return Plan("npc-dialogue",
                "world loaded (creation flow or accepted reload prefix); "
                "hero idle near the town NPC (Warriv in the accepted runs)",
                (_settle("npc-00-before", "scene before the NPC attempt"),
                 Phase("greet", "click the NPC",
                       "greeting appears; w24 attempt2 observed an actual "
                       "Warriv greeting and a subsequent Talk/Cancel menu "
                       "for this exact click",
                       (click(C_NPC, "NPC interaction"),
                        wait_presents(90, "dialogue presents"),
                        shot("npc-01-greeting",
                             "required: greeting/dialogue state"))),
                 Phase("talk", "click the NPC again",
                       "expected dialogue/menu progression; the response to a "
                       f"second click is {REVIEW}-status",
                       (click(C_NPC, "dialogue advance attempt"),
                        wait_presents(90, "menu presents"),
                        shot("npc-02-menu",
                             "required: dialogue/menu after second click"))),
                 Phase("dismiss", "leave dialogue with ESCAPE",
                       "dialogue closed; w24 attempt3 ESC stacking after NPC "
                       "contact was visually ambiguous, so every ESCAPE is "
                       "bracketed by a screenshot for the reviewer",
                       (key_escape("dismiss dialogue/menu"),
                        wait_presents(20, "dismiss presents"),
                        shot("npc-03-after-esc1",
                             "required: state after first ESCAPE"),
                        key_escape("second ESCAPE (pause-menu candidate)"),
                        wait_presents(20, "dismiss presents"),
                        shot("npc-04-after-esc2",
                             "required: state after second ESCAPE")))))


def _plan_save_exit() -> Plan:
    return Plan("save-exit",
                "world loaded (creation flow or accepted reload prefix); "
                "hero idle in town; no menu open; state dir writable for the "
                "save file",
                (_settle("exit-00-before", "world before opening the menu"),
                 Phase("pause", "open the in-game menu",
                       "pause menu visible; w24 observed Save and Exit at "
                       "y260 and Return to Game at y300 in this menu",
                       (key_escape("open the pause menu"),
                        wait_presents(20, "menu presents"),
                        shot("exit-01-pause",
                             "required: pause menu with Save and Exit"))),
                 Phase("save-exit", "click Save and Exit",
                       "back at the main menu, player pointer cleared, save "
                       "file written (w24: 980-byte save, checksum verified "
                       "independently; w26 repeated this exact click)",
                       (click(C_SAVE_EXIT, "Save and Exit"),
                        wait_presents(140, "save and transition presents"),
                        shot("exit-02-after-save-exit",
                             "required: transition state after the click"),
                        wait_presents(200, "let the main menu settle"),
                        shot("exit-03-main-menu",
                             "required: main menu after save"))),
                 Phase("exit-game", "click Exit Diablo II",
                       "guest exits via ExitProcess(0); EXPECTED runner "
                       "outcome is status guest-exit with strict remaining "
                       "false (a guest exit is not a returned entry), and "
                       "trailing steps may never execute: accepted w24/w26 "
                       "runs executed 44/47 steps with the final "
                       "release/wait/shot unexecuted after guest exit",
                       (click(C_EXIT_GAME, "Exit Diablo II"),
                        wait_presents(60, "exit presents"),
                        shot("exit-04-result",
                             "required: final state (may be absent if the "
                             "guest exits during the click, as observed)")))))


PLANS: dict[str, Plan] = {p.name: p for p in (
    _plan_inventory(), _plan_stats(), _plan_movement(),
    _plan_npc(), _plan_save_exit())}

PREFIXES = ("none", "reload")


# ---- rendering ---------------------------------------------------------------

def comment_lines(text: str) -> list[str]:
    """Word-wrap a comment so every physical line stays within the parser's
    255-char fgets limit (the limit applies BEFORE '#' stripping)."""
    wrapped = textwrap.wrap(text, width=PARSER_LINE_LIMIT - 2) or [""]
    return [f"# {w}".rstrip() for w in wrapped]


def _line(step: Step) -> str:
    line = step.text
    if step.comment:
        pad = " " * max(1, 22 - len(line))
        line = f"{line}{pad}# {step.comment}"
    if len(line) > PARSER_LINE_LIMIT:
        raise ValueError(f"line exceeds {PARSER_LINE_LIMIT} chars: {line!r}")
    return line


def plan_header(plan: Plan, prefix: str) -> list[str]:
    routes = (
        "precondition routes (owner choice, both accepted evidence): "
        "a) creation flow: w24 attempts2-4 script prefix; "
        "b) reload prefix: --prefix reload reproduces the accepted "
        "saved-file reload (w24 attempt6 / w26 fullstate1); "
        "state-dir content is the boot owner's responsibility")
    lines: list[str] = []
    for entry in (
            f"gameplay input plan: {plan.name} (prefix={prefix})",
            f"generator: {GENERATOR} v{GENERATOR_VERSION}",
            "deterministic, no timestamps; regenerate and diff instead of "
            "editing",
            "schema: platform/host/boot_probe.c input_load() -- bootrunner "
            "--input",
            f"window: {WINDOW_W}x{WINDOW_H} client pixels; every pointer "
            f"coordinate is inside 0..{WINDOW_W - 1} x 0..{WINDOW_H - 1}",
            f"provenance tags: [{OBSERVED}] reproduces accepted w24/w26 "
            f"evidence; [{REVIEW}] UNVERIFIED, confirm via the required "
            "screenshots",
            "timings are NOT success proof: waits only let frames settle; "
            "no pass/fail derives from wait counts, presents, timeouts or "
            "step completion",
            "screenshots are metadata for human review; the parser asserts "
            "nothing",
            f"precondition: {plan.precondition}",
            routes,
    ):
        lines.extend(comment_lines(entry))
    return lines


def render_plan(plan: Plan, prefix: str) -> str:
    lines = plan_header(plan, prefix)
    if prefix == "reload":
        lines.append("#")
        lines.extend(comment_lines(
            f"prefix: accepted saved-file reload flow [{OBSERVED}]"))
        for step in reload_prefix():
            lines.append(_line(step))
    for phase in plan.phases:
        lines.append("#")
        lines.extend(comment_lines(
            f"phase: {phase.name} -- {phase.purpose}"))
        lines.extend(comment_lines(f"expect: {phase.expectation}"))
        for step in phase.steps:
            lines.append(_line(step))
    lines.append("")
    return "\n".join(lines)


def build_meta(plan: Plan, prefix: str, text: str) -> dict:
    steps = plan.steps if prefix == "none" else reload_prefix() + plan.steps
    expanded = sum(s.expand for s in steps)
    shots = [s.shot for s in steps if s.shot]
    if len(shots) != len(set(shots)):
        raise ValueError(f"{plan.name}: duplicate shot names")
    phases = []
    for phase in plan.phases:
        phases.append({
            "name": phase.name,
            "purpose": phase.purpose,
            "expectation": phase.expectation,
            "required_screenshots": phase.shots,
            "provenance": sorted({s.provenance for s in phase.steps
                                  if s.provenance}),
        })
    return {
        "schema": META_SCHEMA,
        "generator": GENERATOR,
        "generator_version": GENERATOR_VERSION,
        "plan": plan.name,
        "prefix": prefix,
        "parser_ref": "platform/host/boot_probe.c input_load() (--input)",
        "runner_ref": ("tools/recomp/run_boot.py --plan entry --input "
                       "<this file> (frozen snapshot; see "
                       "docs/fleet/GAMEPLAY_INPUT_PLANS.md)"),
        "window": {"width": WINDOW_W, "height": WINDOW_H,
                   "note": ("explicit client-pixel window; accepted w24/w26 "
                            "frames are exactly 800x600")},
        "precondition": plan.precondition,
        "phases": phases,
        "required_screenshots": shots,
        "steps_authored": len(steps),
        "steps_expanded": expanded,
        "step_cap_parser": PARSER_STEP_CAP,
        "step_cap_policy": PLAN_STEP_LIMIT,
        "timings_are_not_success_proof": (
            "Timings are NOT success proof: waits only let frames settle; "
            "no pass/fail derives from wait counts, presents, timeouts or "
            "step completion"),
        "screenshots_are_metadata": (
            "shot lines request captures for human review; the parser and "
            "runner do not assert on pixels or menu semantics"),
        "guest_exit_note": (
            "plans ending in Exit Diablo II expect status guest-exit with "
            "strict remaining false; trailing steps may not execute"),
        "sha256": hashlib.sha256(text.encode()).hexdigest(),
    }


# ---- output confinement ------------------------------------------------------

def private_out(path: Path) -> Path:
    """Refuse outputs outside the repo's private (gitignored) directories."""
    out = path.resolve()
    for base in ("build", "priv"):
        if out == REPO / base or out.is_relative_to(REPO / base):
            return out
    raise SystemExit(
        f"make_gameplay_input_plan: --out must stay under {REPO}/build/ or "
        f"{REPO}/priv/ (private output only): {out}")


def write_plan(name: str, prefix: str, out_dir: Path, force: bool) -> Path:
    plan = PLANS[name]
    text = render_plan(plan, prefix)
    meta = build_meta(plan, prefix, text)
    if meta["steps_expanded"] > PLAN_STEP_LIMIT:
        raise ValueError(f"{name}: {meta['steps_expanded']} expanded steps "
                         f"exceed the policy limit {PLAN_STEP_LIMIT}")
    out_dir.mkdir(parents=True, exist_ok=True)
    script_path = out_dir / f"{name}.txt"
    meta_path = out_dir / f"{name}.meta.json"
    for path in (script_path, meta_path):
        if path.exists() and not force:
            raise SystemExit(
                f"make_gameplay_input_plan: refusing to overwrite {path} "
                "(accepted outputs are never regenerated; use --force only "
                "on your own private run dirs)")
    script_path.write_text(text, encoding="utf-8")
    meta_path.write_text(json.dumps(meta, indent=2, sort_keys=True) + "\n",
                         encoding="utf-8")
    print(f"wrote {script_path} "
          f"({meta['steps_authored']} authored, "
          f"{meta['steps_expanded']} expanded steps, "
          f"sha256 {meta['sha256'][:16]}...)")
    return script_path


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="Emit deterministic bounded bootrunner input plans "
                    "(private output only; never runs the game)")
    ap.add_argument("--plan", action="append", choices=sorted(PLANS),
                    help="plan to emit (default: all plans)")
    ap.add_argument("--prefix", choices=PREFIXES, default="none",
                    help="none: start at the world-loaded precondition; "
                         "reload: prepend the accepted saved-file reload "
                         "prefix (observed evidence)")
    ap.add_argument("--out", type=Path, default=None,
                    help="output directory (must be under build/ or priv/)")
    ap.add_argument("--force", action="store_true",
                    help="overwrite existing outputs in your own run dir")
    ap.add_argument("--list", action="store_true",
                    help="list plan names and exit")
    a = ap.parse_args(argv)
    if a.list:
        for name in sorted(PLANS):
            print(name)
        return 0
    if a.out is None:
        ap.error("--out is required (private output only)")
    out_dir = private_out(a.out)
    names = a.plan or sorted(PLANS)
    for name in names:
        write_plan(name, a.prefix, out_dir, a.force)
    return 0


if __name__ == "__main__":
    sys.exit(main())
