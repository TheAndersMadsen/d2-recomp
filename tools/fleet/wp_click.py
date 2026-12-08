#!/usr/bin/env python3
"""wp_click.py — manual waypoint-claim injector for run22.

The hero is frozen at Gheed's wagon with a static camera (offset frozen
at (314,80) across 10+ anchors). The waypoint sprite (gray slab, two
blue portal marks) sits at screen (527,220) in the current frames.
Clicks are SCREEN coordinates: with the camera static they land exactly.
Sends one click, takes a verification shot, and reports.
"""
import glob
import json
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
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
    n = os.write(fd, payload.encode())
    os.close(fd)
    print(f"sent {n}B: {cmds}", flush=True)


x, y = int(sys.argv[1]), int(sys.argv[2])
tag = sys.argv[3] if len(sys.argv) > 3 else f"wpclick-{x}-{y}"
before = len(glob.glob(os.path.join(run_dir, "shots", "*.ppm")))
send([f"click {x} {y}", "wait presents 24", f"shot {tag}",
      "wait presents 6"])
t0 = time.time()
while time.time() - t0 < 20:
    n = len(glob.glob(os.path.join(run_dir, "shots", "*.ppm")))
    if n > before:
        time.sleep(1.0)
        print("shot landed:", sorted(glob.glob(
            os.path.join(run_dir, "shots", "*.ppm")))[-1])
        break
    time.sleep(0.5)
else:
    print("NO shot landed")
