#!/usr/bin/env python3
"""steer18.py — CLOSED-LOOP steering driver (RUN18, the named next after
run17's third refused mouth pose).

Attaches to a live w82-run3 guest (run3.py manifest pid + control.fifo +
shot dir), waits for the scripted prefix to finish (MOOR-BASELINE-DONE),
then steers the hero to the waypoint arch on moorwalk.py's composed mask:

    loop:
      1. held-walk leg aimed at the next waypoint (ldown / wait / lu),
      2. automap anchor shot through the FIFO (TAB, shot, TAB),
      3. locate the hero: windowed chamfer refit of the townN1 stamp
         offset (fitwin.py — the fit_lines model, windowed around the
         predicted offset) + the (400,278) feet-anchor inverse
         projection (the walkfix convention),
      4. re-aim: exterior (x>53.5, decode-uncertified ground) follows the
         run-certified chain waypoints (66.9,6.6) (58,13) (52,16);
         interior re-runs A* on the composed mask from the measured pose
         to the arch base (26,15) and aims 2-4 path cells ahead,
      5. refused/notch ladder: on flat progress, cycle A* block variants
         (v0 avoid = run17's certified row-17 diagonal; v1 open = the
         M1 diagonal; v2 row-18 = the run15 road mouth cells closed off)
         and perpendicular aim jitter, until the notch crosses or the
         budget ends,
      6. at the arch: the F1-F3 click spread + anchor shot,
      7. at the deadline (or after the arch): the proven save-and-exit
         tail (settle, ESC, click 355 255), save-hash verified with one
         documented retry.

Every FIFO send is audited to RUN/sent.jsonl (send3.py record format);
every steering iteration to RUN/steer.jsonl. Stdlib only.

Usage: python3 build/w82-run3/steer18.py <run> [--dry-run]
"""
import calendar
import glob
import hashlib
import json
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__))))
sys.path.insert(0, HERE)                      # send3/fitwin lane siblings
sys.path.insert(0, os.path.join(HERE, "run18-anchor"))
sys.path.insert(0, os.path.join(ROOT, "build", "impl-walkfix"))
sys.path.insert(0, os.path.join(ROOT, "build", "impl-walkfix", "route-run12"))
sys.path.insert(0, os.path.join(ROOT, "tools"))

import fitwin  # noqa: E402  (the windowed locator, validated on run17)

GOAL = (26, 15)                 # arch base (moorwalk A* goal snap)
FEET = fitwin.FEET              # (400, 278)
PREFIX_ENDPOINT = (72.1, 7.4)   # the validated prefix landing (run11 check)
FIXED_WPS = [(66.9, 6.6), (58, 13), (52, 16)]   # certified approach chain
M1_DIAG = [(50, 16), (49, 16), (48, 16)]
VARIANTS = [    # refused/notch ladder (A* block sets on top of moorwalk's)
    ("v0-avoid-row17", set(M1_DIAG)),
    ("v1-open-diag", set()),
    ("v2-row18-mouth", set(M1_DIAG) | {(48, 17), (47, 17)}),
]
JITTERS = [0.0, 0.7, -0.7]      # perpendicular aim offsets (cells)
ANCHOR_SETTLE = 16              # presents TAB->shot (run17's race padding)

# ---- budgets (W82_GUEST_S=2400 watchdog; prefix ~3320 presents ~165 s) ----
DRIVE_END_S = 1950              # stop steering, start the tail
STALL_S = 90                    # presents frozen this long -> wedge abort
MAX_ITERS = 220
STEP_BUDGET = 3880              # 4096 probe-lifetime cap minus prefix (213)
BAD_FIT_CHAMFER = 12.0          # px/4 units (== 3 px trimmed mean)


def log(msg):
    print(f"[{time.strftime('%H:%M:%S')}] {msg}", flush=True)


class Run:
    """live run18 handle: manifest, stdout watcher, FIFO sender, auditor."""

    def __init__(self, name):
        self.dir = os.path.join(HERE, name)
        self.man = json.load(open(os.path.join(self.dir, "manifest.json")))
        self.pid = self.man["pid"]
        # per-attach salt: tags/markers/shots must NEVER match a previous
        # attach's leftovers (the run18 attach-2 lesson: stale steer-NN-DONE
        # markers + stale shots confirmed instantly -> a blind rapid march)
        self.salt = os.getpid() % 10000
        self.stdout = os.path.join(self.dir, "stdout.txt")
        self.shots = os.path.join(self.dir, "shots")
        self.save = os.path.join(self.dir, "sandbox/Diablo II/Save/FleetHero.d2s")
        self.off = 0                       # stdout read offset
        self.buf = ""
        self.steps = 0
        self.last_advance = time.time()
        self.last_presents = 0
        self.audit = open(os.path.join(self.dir, "sent.jsonl"), "a")
        self.steerlog = open(os.path.join(self.dir, "steer.jsonl"), "a")
        self.started = calendar.timegm(time.strptime(
            self.man["started_utc"], "%Y-%m-%dT%H:%M:%SZ")) \
            if "started_utc" in self.man else time.time()
        self.seq = len(glob.glob(os.path.join(self.shots, "*.ppm")))

    def alive(self):
        try:
            st = open(f"/proc/{self.pid}/stat").read()
        except FileNotFoundError:
            return False
        return st.rsplit(")", 1)[1].split()[0] not in ("Z", "X")

    def elapsed(self):
        return time.time() - self.started

    # ---- stdout incremental ----
    def pump(self):
        try:
            with open(self.stdout, "r") as f:
                f.seek(self.off)
                data = f.read()
                self.off += len(data)
        except OSError:
            return
        if data:
            self.buf = (self.buf + data)[-200000:]
        m = re.findall(r"presents=(\d+)", self.buf)
        if m and int(m[-1]) != self.last_presents:
            self.last_presents = int(m[-1])
            self.last_advance = time.time()

    def seen(self, marker):
        self.pump()
        return marker in self.buf

    def stall(self):
        return time.time() - self.last_advance > STALL_S

    # ---- FIFO ----
    def send(self, reason, cmds):
        """audit + write one batch of FIFO commands; returns False on a
        dead stream. `cmds` is a list of raw command-line strings."""
        self.pump()
        if "returncode" in self.man or not self.alive():
            log(f"REFUSED: probe not alive ({self.pid})")
            return False
        if self.stall():
            log(f"ABORT: presents frozen {STALL_S}s (the run10 wedge class)")
            return False
        payload = "".join(c + "\n" for c in cmds)
        self.steps += sum(STEP_W.get(c.split()[0], 1) for c in cmds)
        try:
            fd = os.open(os.path.join(self.dir, "control.fifo"),
                         os.O_WRONLY | os.O_NONBLOCK)
            n = os.write(fd, payload.encode())
            os.close(fd)
        except OSError as e:
            log(f"ABORT: fifo write failed: {e}")
            return False
        rec = {"utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
               "pid": self.pid, "alive_checked": True,
               "last_presents_seen": self.last_presents,
               "payload": payload, "bytes_written": n, "reason": reason}
        self.audit.write(json.dumps(rec) + "\n")
        self.audit.flush()
        return True

    def wait_marker(self, marker, timeout=150):
        t0 = time.time()
        while time.time() - t0 < timeout:
            if self.seen(marker):
                return True
            if not self.alive() or self.stall():
                return False
            time.sleep(0.5)
        return False

    def wait_shot(self, tag, not_before, timeout=60):
        pat = os.path.join(self.shots, f"*-{tag}.ppm")
        t0 = time.time()
        while time.time() - t0 < timeout:
            got = [f for f in sorted(glob.glob(pat))
                   if os.path.getmtime(f) >= not_before - 1]
            if got:
                f = got[-1]
                s1 = os.path.getsize(f)
                time.sleep(0.3)
                if os.path.getsize(f) == s1 and s1 > 1000:
                    return f
            time.sleep(0.2)
        return None


STEP_W = {"click": 6, "rclick": 6, "key": 3, "keydown": 1, "keyup": 1}


# ---- geometry ----
def project(pose, target):
    """world cell delta -> screen cursor (the validated click projection)."""
    dx, dy = target[0] - pose[0], target[1] - pose[1]
    return (int(round(FEET[0] + 16 * (dx - dy))),
            int(round(FEET[1] + 8 * (dx + dy))))


def hold_for(pose, target):
    d = ((target[0] - pose[0]) ** 2 + (target[1] - pose[1]) ** 2) ** 0.5
    cells = max(1, max(abs(target[0] - pose[0]), abs(target[1] - pose[1]),
                       int(round(d))))
    return cells, int(round(11 * cells)) + 5


def clamp_cell(c):
    return (max(0.0, min(91.0, c[0])), max(0.0, min(40.0, c[1])))


def scale_leg(pose, target, max_cells):
    dx, dy = target[0] - pose[0], target[1] - pose[1]
    d = (dx * dx + dy * dy) ** 0.5
    if d <= max_cells or d == 0:
        return target
    k = max_cells / d
    return (pose[0] + dx * k, pose[1] + dy * k)


# ---- mask / A* (built once) ----
class Mask:
    def __init__(self):
        import moorwalk as MW
        from astar_route import astar
        self._astar = astar
        ts = MW.Tiles()
        for p in MW.DT1S:
            ts.add(p)
        self.walk, self.cls, self.W, self.H = MW.build_walk(
            ts, MW.DS1_E1, 26, 0)

    def snap(self, p):
        x, y = int(p[0]), int(p[1])
        if 0 <= x < self.W and 0 <= y < self.H and self.walk[y * self.W + x]:
            return (x, y)
        best, bd = None, 99
        for dyy in range(-4, 5):
            for dxx in range(-4, 5):
                q = (x + dxx, y + dyy)
                if 0 <= q[0] < self.W and 0 <= q[1] < self.H and \
                        self.walk[q[1] * self.W + q[0]]:
                    d2 = dxx * dxx + dyy * dyy
                    if d2 < bd:
                        best, bd = q, d2
        return best

    def route(self, pose, blocks):
        w2 = bytearray(self.walk)
        for (x, y) in blocks:
            if 0 <= x < self.W and 0 <= y < self.H:
                w2[y * self.W + x] = 0
        s = self.snap(pose)
        g = self.snap(GOAL)
        if s is None or g is None:
            return None, None
        path = self._astar(w2, self.W, self.H, s, g)
        return path, g


# ---- fitting ----
class Locator:
    def __init__(self):
        self.walls = fitwin.stamp_wall_points()
        self.off = None            # last good (ox, oy)
        self.pred = None           # predicted offset for the next frame

    def predict_from_leg(self, pose, target):
        dx, dy = target[0] - pose[0], target[1] - pose[1]
        return fitwin.offset_delta(dx, dy)

    def locate(self, ppm, wide=False):
        dist, w, h, npx = fitwin.line_pixels(ppm)
        if self.off is None and self.pred is None:
            ox0 = int(400 - 8 * (PREFIX_ENDPOINT[0] - PREFIX_ENDPOINT[1]))
            oy0 = int(278 - 4 * (PREFIX_ENDPOINT[0] + PREFIX_ENDPOINT[1]))
            b = fitwin.fit_window(dist, w, h, self.walls, ox0, oy0,
                                  win_ox=280, win_oy=200)
        else:
            base = self.pred if self.pred is not None else self.off
            winx, winy = (280, 200) if wide else (88, 64)
            b = fitwin.fit_window(dist, w, h, self.walls, base[0], base[1],
                                  win_ox=winx, win_oy=winy)
        hero = fitwin.hero_cell(b[1], b[2])
        return dict(ox=b[1], oy=b[2], chamfer=b[0], hero=hero,
                    bad=b[0] > BAD_FIT_CHAMFER, npx=npx)


# ---- main steering loop ----
def main():
    name = sys.argv[1] if len(sys.argv) > 1 else "run18"
    dry = "--dry-run" in sys.argv

    if dry:
        # offline selftest: mask + per-variant A* from the endpoint, no FIFO
        t0 = time.time()
        mask = Mask()
        log(f"composed mask {mask.W}x{mask.H} built in {time.time()-t0:.0f}s")
        for vn, blocks in VARIANTS:
            p, g = mask.route(PREFIX_ENDPOINT, blocks)
            tail = None if not p else p[-6:]
            log(f"  selftest A* {vn}: "
                f"{'None' if p is None else f'{len(p)} cells tail={tail}'}")
        path, g = mask.route(PREFIX_ENDPOINT, VARIANTS[0][1])
        if path is None:
            log("FATAL: no A* route from the endpoint on the default variant")
            return 2
        # locator selftest on run17's certified frames
        loc = Locator()
        shots17 = os.path.join(ROOT, "build/w82-run3/run17/shots")
        for frame, want in [("34-ext-9-q2-notch-map", (50.7, 20.3)),
                            ("38-ext-13-q6-base-map", (50.7, 20.3))]:
            loc.off, loc.pred = None, None
            r = loc.locate(os.path.join(shots17, frame + ".ppm"))
            log(f"  locator {frame}: ({r['hero'][0]:.1f},{r['hero'][1]:.1f}) "
                f"chamfer {r['chamfer']:.2f} (want {want})")
        return 0

    run = Run(name)
    log(f"attached {name}: pid {run.pid}, elapsed {run.elapsed():.0f}s, "
        f"shots {run.seq}")

    mask = None
    if not dry:
        t0 = time.time()
        mask = Mask()
        log(f"composed mask {mask.W}x{mask.H} built in {time.time()-t0:.0f}s")
        # selftest: route from the endpoint with each variant
        for vn, blocks in VARIANTS:
            p, g = mask.route(PREFIX_ENDPOINT, blocks)
            log(f"  selftest A* {vn}: "
                f"{'None' if p is None else f'{len(p)} cells'}")
        path, g = mask.route(PREFIX_ENDPOINT, VARIANTS[0][1])
        if path is None:
            log("FATAL: no A* route from the endpoint on the default variant")
            return 2

    # ---- wait for the prefix ----
    log("waiting for MOOR-BASELINE-DONE (the scripted prefix)...")
    while not run.seen("MOOR-BASELINE-DONE presents="):
        if not run.alive():
            log("FATAL: probe died before the prefix finished")
            return 2
        if run.stall():
            log("FATAL: presents stalled during the prefix")
            return 2
        time.sleep(2)
    log(f"prefix done at presents {run.last_presents}, "
        f"elapsed {run.elapsed():.0f}s")
    if dry:
        return 0

    loc = Locator()
    pose = PREFIX_ENDPOINT
    fi = 0                    # fixed-waypoint index (exterior)
    variant_i = 0
    jitter_i = 0
    flat = 0
    best_goal = 1e9
    bad_fits = 0
    iters = 0
    anchor_k = 0
    jump_ignore = 0
    last_cmd_leg = None

    def record(**kw):
        kw.update(utc=time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                  presents=run.last_presents, elapsed=round(run.elapsed(), 1),
                  pose=[round(pose[0], 2), round(pose[1], 2)],
                  goal_dist=round(((pose[0] - GOAL[0]) ** 2 +
                                   (pose[1] - GOAL[1]) ** 2) ** 0.5, 2))
        run.steerlog.write(json.dumps(kw) + "\n")
        run.steerlog.flush()
        log(" ".join(f"{k}={v}" for k, v in kw.items()
                     if k not in ("utc",)))

    # ---- drive ----
    while run.elapsed() < DRIVE_END_S and iters < MAX_ITERS \
            and run.steps < STEP_BUDGET:
        iters += 1

        # 1) automap anchor + fit
        anchor_k += 1
        tag = f"steer{run.salt}-{anchor_k:02d}"
        t_send = time.time()
        if not run.send(f"anchor {tag}",
                        ["key TAB", f"wait presents {ANCHOR_SETTLE}",
                         f"shot {tag}", "key TAB", "wait presents 6",
                         f"log {tag}-DONE"]):
            return 3
        if not run.wait_marker(f"{tag}-DONE presents="):
            log("ABORT: anchor batch never executed (stream lost?)")
            return 3
        ppm = run.wait_shot(tag, t_send)
        if ppm is None:
            log("ABORT: anchor shot never landed")
            return 3
        f = loc.locate(ppm, wide=(loc.off is None or bad_fits >= 1))
        if f["bad"]:
            bad_fits += 1
            record(event="fit-bad", fit=f, anchor=tag)
            if bad_fits >= 3:
                log("3 consecutive bad fits -- stop steering, bank the tail")
                break
            continue
        bad_fits = 0
        new_pose = f["hero"]
        if last_cmd_leg is not None and ((new_pose[0] - pose[0]) ** 2 +
                                         (new_pose[1] - pose[1]) ** 2) ** 0.5 \
                > 25:
            jump_ignore += 1
            if jump_ignore < 3:
                # one-frame teleport = a bad lock; distrust, re-anchor
                record(event="pose-jump-ignored", fit=f, anchor=tag,
                       jump_ignore=jump_ignore)
                continue
            record(event="pose-jump-accepted", fit=f, anchor=tag)
        jump_ignore = 0
        loc.off = (f["ox"], f["oy"])
        pose = new_pose
        gd = ((pose[0] - GOAL[0]) ** 2 + (pose[1] - GOAL[1]) ** 2) ** 0.5

        # 2) arrival?
        if gd <= 2.2:
            record(event="arch-reached", anchor=tag, fit=f)
            break

        # 3) progress / ladder
        if gd < best_goal - 0.8:
            best_goal = gd
            flat = 0
        else:
            flat += 1
            if flat % 5 == 0 and variant_i < len(VARIANTS) - 1:
                variant_i += 1
                jitter_i = 0
                record(event="ladder-escalate",
                       variant=VARIANTS[variant_i][0], flat=flat)
            elif flat >= len(VARIANTS) * 5 and (flat - len(VARIANTS) * 5) % 3 \
                    == 0:
                jitter_i = (jitter_i + 1) % len(JITTERS)

        # 4) choose the aim target
        vname, blocks = VARIANTS[variant_i]
        target = None
        if pose[0] > 53.5:
            # exterior: decode-uncertified ground -- stick to the certified
            # chain; if it is exhausted keep magneting to its last cell
            while fi < len(FIXED_WPS) and \
                    ((pose[0] - FIXED_WPS[fi][0]) ** 2 +
                     (pose[1] - FIXED_WPS[fi][1]) ** 2) ** 0.5 <= 1.2:
                fi += 1
                record(event="wp-reached", wp=FIXED_WPS[fi - 1])
            target = FIXED_WPS[min(fi, len(FIXED_WPS) - 1)]
        if pose[0] <= 53.5:
            # interior: composed-mask A* from the measured pose
            path, g = mask.route(pose, blocks)
            if path:
                idx = min(range(len(path)), key=lambda i:
                          (path[i][0] - pose[0]) ** 2 +
                          (path[i][1] - pose[1]) ** 2)
                stride = 2 if pose[0] > 44 else 5
                j = min(idx + stride, len(path) - 1)
                target = (float(path[j][0]), float(path[j][1]))
            else:
                target = (46.5, 17.5) if pose[0] > 47 else GOAL

        # 5) jitter + clamp + hold
        if JITTERS[jitter_i]:
            dx, dy = target[0] - pose[0], target[1] - pose[1]
            d = (dx * dx + dy * dy) ** 0.5 or 1.0
            target = (target[0] + (-dy / d) * JITTERS[jitter_i],
                      target[1] + (dx / d) * JITTERS[jitter_i])
        target = scale_leg(pose, clamp_cell(target), 5.5)
        cells, hold = hold_for(pose, target)
        cx, cy = project(pose, target)
        cx = max(8, min(791, cx))
        cy = max(8, min(591, cy))
        record(event="leg", anchor=tag, fit=f, aim=[round(target[0], 2),
                                                    round(target[1], 2)],
               cursor=[cx, cy], hold=hold, cells=cells, variant=vname,
               jitter=JITTERS[jitter_i], flat=flat)
        if not run.send(f"leg -> ({target[0]:.1f},{target[1]:.1f}) {vname}",
                        [f"ldown {cx} {cy}", f"wait presents {hold}", "lu",
                         "wait presents 20"]):
            return 3
        last_cmd_leg = (target[0] - pose[0], target[1] - pose[1])
        loc.pred = (loc.off[0] + fitwin.offset_delta(*last_cmd_leg)[0],
                    loc.off[1] + fitwin.offset_delta(*last_cmd_leg)[1])

    # ---- arch spread (if reached) ----
    reached = ((pose[0] - GOAL[0]) ** 2 + (pose[1] - GOAL[1]) ** 2) ** 0.5 \
        <= 3.0
    if reached:
        log("arch within reach: the F1-F3 activation click spread")
        for i, tgt in enumerate([(25, 15), (26, 16), (25.2, 14.6)]):
            cx, cy = project(pose, tgt)
            if not run.send(f"arch-spread F{i+1}",
                            [f"click {cx} {cy}",
                             f"wait presents {30 + 6 * i}"]):
                break
        anchor_k += 1
        tag = f"steer{run.salt}-{anchor_k:02d}"
        run.send(f"arch anchor {tag}",
                 ["key TAB", f"wait presents {ANCHOR_SETTLE}", f"shot {tag}",
                  "key TAB", "wait presents 6", "log RUN18-ARCH-DONE"])
        run.wait_marker("RUN18-ARCH-DONE presents=", timeout=90)
        record(event="arch-done", pose=[round(pose[0], 2), round(pose[1], 2)])

    # ---- save-and-exit tail (proven pattern + one verified retry) ----
    log(f"tail at elapsed {run.elapsed():.0f}s (reached={reached})")
    pre = hashlib.sha256(open(run.save, "rb").read()).hexdigest() \
        if os.path.exists(run.save) else None
    run.send("tail settle+release", ["lu", "wait presents 40"])
    time.sleep(3)
    run.send("tail save-and-exit",
             ["key ESCAPE", "wait presents 8", "shot run18-menu-check",
              "wait presents 24", "click 355 255", "wait presents 60",
              "shot run18-after-save", "log RUN18-TAIL-DONE"])
    run.wait_marker("RUN18-TAIL-DONE presents=", timeout=120)

    def saved():
        try:
            return hashlib.sha256(open(run.save, "rb").read()).hexdigest()
        except OSError:
            return None

    t0 = time.time()
    while time.time() - t0 < 40 and saved() == pre and run.alive():
        time.sleep(2)
    if saved() != pre:
        log("tail verified: the save hash changed")
    elif run.alive():
        log("save unchanged: the documented retry (click first, then ESC)")
        run.send("tail retry click", ["click 355 255", "wait presents 60"])
        time.sleep(6)
        if saved() == pre:
            run.send("tail retry esc+click",
                     ["key ESCAPE", "wait presents 8", "click 355 255",
                      "wait presents 60", "shot run18-after-save2",
                      "log RUN18-TAIL2-DONE"])
            run.wait_marker("RUN18-TAIL2-DONE presents=", timeout=90)
        log(f"retry done: save {'CHANGED' if saved() != pre else 'STILL unchanged'}")
    else:
        log("probe exited; save " +
            ("changed" if saved() != pre else "UNCHANGED (verify manually)"))
    record(event="tail-done", reached=reached,
           save_changed=saved() != pre, iters=iters, steps=run.steps)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
