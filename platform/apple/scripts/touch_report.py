#!/usr/bin/env python3
"""How fingers met the touch controls, from a log the app wrote with --trace.

usage: touch_report.py LOG [--near PT] [--by finger|script|all]

On a phone the log is Documents/Logs/last-run.log (docs/platform/apple.md,
"Looking at it without a phone"). The trace has a line for every finger that
comes down and one when it goes (`d2r-touch:`), and lists the controls with
their places whenever those change (`d2r-play: hud`). From the two this says,
control by control, how often it was pressed, for how long and where on it
the finger came down; which touches came down just beside a control; and how
the stick and the picture were used.

A round control takes a touch up to 5 pt outside its rim and a square one up
to 2 pt (hit_item in apple_play.c); "beside" is measured from there. In play
a touch up to 16 pt off the rim of a round key that reaches none does nothing
(`on=gap`); further off it is a touch on the picture.

A finger that comes down within 24 pt of the top or bottom edge of the screen
is held back for a moment (`on=edge` in its first line): a swipe from there is
the system's. If it stays, its last line says what it turned out to be, and it
is counted as that; if that line still says `edge`, it was a swipe and did
nothing.
"""
import argparse
import math
import re
import statistics
import sys

ROUND_SLOP, KEY_SLOP = 5, 2          # as hit_item has them
SHAPE_ROUND, SHAPE_RING = 1, 3       # D2R_APPLE_SHAPE_*
TAP_MS, TAP_REACH = 400, 12          # a touch this short and this still was a tap

HUD_HEAD = re.compile(r"d2r-play: hud (\S+) layout=(\d+) mode=(\w+) window=(\d+)x(\d+) ")
HUD_ITEM = re.compile(r"d2r-play: hud (\S+) item=(\w+) at=(-?\d+),(-?\d+),(\d+)x(\d+) shape=(\d+)")
DOWN = re.compile(r"d2r-touch: \[(\d+)\] down f=(\w+) src=(\w+) at=(-?\d+),(-?\d+) on=(\w+) "
                  r"game=(\S+) mode=(\w+)")
GONE = re.compile(r"d2r-touch: \[(\d+)\] (up|cancel) f=(\w+) src=(\w+) at=(-?\d+),(-?\d+) on=(\w+) "
                  r"held=(\d+) reach=(\d+)")


def parse(lines):
    """Every finger that came down, with the controls as they stood then."""
    touches, down_now = [], {}
    listing, controls, window = None, {}, (0, 0)
    for line in lines:
        m = HUD_HEAD.search(line)
        if m:
            listing, controls = m.group(1), {}
            window = (int(m.group(4)), int(m.group(5)))
            continue
        m = HUD_ITEM.search(line)
        if m and m.group(1) == listing:
            # A new dict for every listing, so earlier touches keep theirs.
            controls[m.group(2)] = tuple(int(m.group(i)) for i in (3, 4, 5, 6, 7))
            continue
        m = DOWN.search(line)
        if m:
            touch = {"t": int(m.group(1)), "f": m.group(2), "src": m.group(3), "x": int(m.group(4)),
                     "y": int(m.group(5)), "on": m.group(6), "game": m.group(7), "mode": m.group(8),
                     "held": None, "reach": None, "ended": None, "edge": m.group(6) == "edge",
                     "controls": controls, "window": window}
            touches.append(touch)
            down_now[m.group(2)] = touch
            continue
        m = GONE.search(line)
        if m and m.group(3) in down_now:
            touch = down_now.pop(m.group(3))
            touch["ended"], touch["held"], touch["reach"] = m.group(2), int(m.group(8)), int(m.group(9))
            if touch["edge"]:
                touch["on"] = m.group(7)  # held back at the screen's edge: what it turned out to be
    return touches


def gap(control, x, y):
    """How far outside the place where a touch still counts for it; 0 inside."""
    cx, cy, w, h, shape = control
    if shape == SHAPE_ROUND:
        return max(0.0, math.hypot(x - (cx + w / 2), y - (cy + h / 2)) - (min(w, h) / 2 + ROUND_SLOP))
    dx = max(cx - KEY_SLOP - x, 0, x - (cx + w + KEY_SLOP))
    dy = max(cy - KEY_SLOP - y, 0, y - (cy + h + KEY_SLOP))
    return math.hypot(dx, dy)


def is_tap(touch):
    return (touch["held"] is not None and touch["held"] < TAP_MS and touch["reach"] <= TAP_REACH)


def median(values):
    values = [v for v in values if v is not None]
    return statistics.median(values) if values else None


def show(value, unit=""):
    return "-" if value is None else f"{value:.0f}{unit}"


def per_control(touches):
    """name -> presses, median hold, mean offset, how far off-centre, past the drawn rim."""
    rows = {}
    for t in touches:
        place = t["controls"].get(t["on"])
        if not place or place[4] == SHAPE_RING:
            continue
        x, y, w, h, shape = place
        dx, dy = t["x"] - (x + w / 2), t["y"] - (y + h / 2)
        if shape == SHAPE_ROUND:
            off = math.hypot(dx, dy) / (min(w, h) / 2)
        else:
            off = max(abs(dx) / (w / 2), abs(dy) / (h / 2))
        rows.setdefault(t["on"], []).append((dx, dy, off, t["held"]))
    table = {}
    for name, hits in rows.items():
        table[name] = {
            "presses": len(hits),
            "held": median(h[3] for h in hits),
            "dx": sum(h[0] for h in hits) / len(hits),
            "dy": sum(h[1] for h in hits) / len(hits),
            "off": sum(h[2] for h in hits) / len(hits),
            "past_rim": sum(1 for h in hits if h[2] > 1.0),
        }
    return table


def beside(touches, near):
    """Touches that came down on no control, within `near` pt of one."""
    found = []
    for t in touches:
        if t["on"] in t["controls"] and t["controls"][t["on"]][4] != SHAPE_RING:
            continue
        if t["on"] == "stick" and not is_tap(t):
            continue  # the stick in use; its part of the screen reaches up to the keys
        if t["on"] == "edge":
            continue  # a swipe for the system, not a key that was missed
        best = None
        for name, place in t["controls"].items():
            if place[4] == SHAPE_RING:
                continue
            g = gap(place, t["x"], t["y"])
            if g <= near and (best is None or g < best[1]):
                best = (name, g)
        if best:
            found.append((t, best[0], best[1]))
    return found


def report(touches, near=12, by="all"):
    if by != "all":
        touches = [t for t in touches if t["src"] == by]
    out = []
    if not touches:
        return "touch report: no finger came down in this log (was it written with --trace?)\n"
    hand = sum(1 for t in touches if t["src"] == "finger")
    out.append(f"touch report: {len(touches)} fingers down ({hand} by hand, {len(touches) - hand} by script) "
               f"between {touches[0]['t'] / 1000:.1f} s and {touches[-1]['t'] / 1000:.1f} s")
    sizes = sorted({t["window"] for t in touches})
    out.append("window " + ", ".join(f"{w}x{h}" for w, h in sizes))
    out.append("")
    table = per_control(touches)
    if table:
        out.append(f"{'control':<10}{'presses':>8}{'held ms':>9}{'mean offset pt':>17}{'off-centre':>12}{'past the rim':>14}")
        for name in sorted(table, key=lambda n: (-table[n]["presses"], n)):
            row = table[name]
            offset = f"{row['dx']:+.1f}, {row['dy']:+.1f}"
            out.append(f"{name:<10}{row['presses']:>8}{show(row['held']):>9}{offset:>17}"
                       f"{row['off'] * 100:>10.0f} %{row['past_rim']:>14}")
        out.append("")
        out.append("held: the median. mean offset: where the fingers came down from the middle, right and "
                   "down positive.")
        out.append("off-centre: that distance against the control's half size. past the rim: counted, but "
                   "outside what is drawn.")
        out.append("")
    close = beside(touches, near)
    out.append(f"beside a control (no more than {near} pt from where it would have counted): {len(close)}")
    for t, name, g in close:
        out.append(f"  [{t['t']:>7}] at {t['x']},{t['y']} came down on {t['on']}, {g:.0f} pt from {name}"
                   + (f" (game pixel {t['game']})" if t["game"] != "-" else ""))
    out.append("")
    stick = [t for t in touches if t["on"] == "stick"]
    if stick:
        taps = sum(1 for t in stick if is_tap(t))
        out.append(f"stick: {len(stick)} uses, held {show(median(t['held'] for t in stick), ' ms')} and "
                   f"pushed {show(median(t['reach'] for t in stick), ' pt')} (medians); taps among them: {taps}")
    picture = [t for t in touches if t["on"] == "picture"]
    if picture:
        taps = sum(1 for t in picture if is_tap(t))
        drags = sum(1 for t in picture if t["reach"] is not None and t["reach"] > TAP_REACH)
        out.append(f"picture: {len(picture)} touches ({taps} taps, {drags} drags, "
                   f"{len(picture) - taps - drags} held still for {TAP_MS} ms or more or not ended)")
    other = {}
    for t in touches:
        if t["on"] in ("belt", "second", "gap", "edge", "none"):
            other[t["on"]] = other.get(t["on"], 0) + 1
    if other:
        names = {"belt": "on the game's belt or a globe (a potion key)", "second": "a second finger on the picture",
                 "gap": "between the keys or just off the rim of one (it does nothing)",
                 "edge": "swiped from the top or bottom edge of the screen (the system's: it does nothing)",
                 "none": "on nothing"}
        out.append("other: " + "; ".join(f"{count} {names[kind]}" for kind, count in sorted(other.items())))
    held_back = [t for t in touches if t["edge"] and t["on"] != "edge"]
    if held_back:
        kinds = {}
        for t in held_back:
            kinds[t["on"]] = kinds.get(t["on"], 0) + 1
        out.append(f"at the screen's edge and not swipes: {len(held_back)} ("
                   + ", ".join(f"{name} {count}" for name, count in sorted(kinds.items())) + ")")
    modes = {}
    for t in touches:
        modes[t["mode"]] = modes.get(t["mode"], 0) + 1
    out.append("by screen: " + ", ".join(f"{mode} {count}" for mode, count in sorted(modes.items())))
    return "\n".join(out) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("log")
    parser.add_argument("--near", type=int, default=12, help="how close counts as beside a control, in points")
    parser.add_argument("--by", choices=("finger", "script", "all"), default="all",
                        help="count only a person's fingers, only a script's, or both")
    args = parser.parse_args(argv)
    with open(args.log, errors="replace") as log:
        touches = parse(log)
    sys.stdout.write(report(touches, args.near, args.by))
    return 0


if __name__ == "__main__":
    sys.exit(main())
