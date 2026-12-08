#!/usr/bin/env python3
"""wp_hunt.py — find-and-click the waypoint portal marks, self-correcting.

Each round: FIFO shot -> scan for the waypoint's two tiny blue portal
marks (a small blue-dominant cluster, NOT the ~60 px automap player
marker, NOT UI regions) -> click its centre -> FIFO shot. The camera
follows the hero, so every round re-locates before clicking.
"""
import glob
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
sys.path.insert(0, os.path.join(HERE, "..", "impl-walkfix"))
sys.path.insert(0, os.path.join(HERE, "..", "impl-walkfix", "route-run12"))
from matcher import read_ppm  # noqa: E402

run_dir = os.path.join(HERE, "run22")
man = json.load(open(os.path.join(run_dir, "manifest.json")))
pid = man["pid"]


def alive():
    st = open(f"/proc/{pid}/stat").read()
    return st.rsplit(")", 1)[1].split()[0] not in ("Z", "X")


def send(cmds):
    assert alive(), "probe dead"
    payload = "".join(c + "\n" for c in cmds)
    fd = os.open(os.path.join(run_dir, "control.fifo"),
                 os.O_WRONLY | os.O_NONBLOCK)
    os.write(fd, payload.encode())
    os.close(fd)


def newest_shot(not_before, tag_contains=None):
    t0 = time.time()
    while time.time() - t0 < 25:
        cands = [f for f in glob.glob(os.path.join(run_dir, "shots", "*.ppm"))
                 if os.path.getmtime(f) >= not_before - 1 and
                 (tag_contains is None or tag_contains in f)]
        if cands:
            f = max(cands, key=os.path.getmtime)
            time.sleep(0.8)
            return f
        time.sleep(0.4)
    return None


def find_marks(path):
    """clusters of saturated blue px, 3..40 px, excluding the big player
    marker (>40 px) and the UI corners."""
    w, h, px = read_ppm(path)
    pts = []
    for y in range(40, 470):
        for x in range(20, 700):
            i = (y * w + x) * 3
            r, g, b = px[i], px[i + 1], px[i + 2]
            if b > 140 and b - r > 60 and g < 160:
                pts.append((x, y))
    cl = []
    for p in pts:
        for c in cl:
            if abs(p[0] - c[0][0]) < 14 and abs(p[1] - c[0][1]) < 14:
                c.append(p)
                break
        else:
            cl.append([p])
    out = []
    for c in cl:
        if 3 <= len(c) <= 40:
            xs = [p[0] for p in c]
            ys = [p[1] for p in c]
            out.append((sum(xs) // len(xs), sum(ys) // len(ys), len(c)))
    return sorted(out, key=lambda t: -t[2])


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 6
    for k in range(rounds):
        t0 = time.time()
        send(["shot wp-hunt", "wait presents 6"])
        ppm = newest_shot(t0, "wp-hunt")
        if ppm is None:
            print("no shot; abort")
            return 2
        cands = find_marks(ppm)
        print(f"round {k}: {ppm.split('/')[-1]} mark candidates: {cands}",
              flush=True)
        if not cands:
            # no marks visible: nudge the hero W a step and retry
            send(["ldown 330 260", "wait presents 25", "lu",
                  "wait presents 20"])
            time.sleep(2.5)
            continue
        mx, my, _ = cands[0]
        t1 = time.time()
        send([f"click {mx} {my}", "wait presents 20", "shot wp-click",
              "wait presents 6"])
        shot = newest_shot(t1, "wp-click")
        print(f"  clicked ({mx},{my}) -> {shot.split('/')[-1] if shot else 'NOSHOOT'}",
              flush=True)
        time.sleep(2.0)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
