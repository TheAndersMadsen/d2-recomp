#!/usr/bin/env python3
"""steer19.py — the gate-mouth crossing driver (RUN19; the run18 park
follow-up: closed-loop steering navigates the exterior but parked at
(50.75,18.0), 2.7 cells E of the gate mouth, W micro-holds refused, the
A* block-variant ladder exhausted).

WHAT RUN18'S FRAMES + STEER.JSONL TAUGHT (the derivation, re-read
2026-10-14 against the run18 artifacts with the fitwin-validated
overlay):

  1. THE CORNER "GAINS" WERE LOCATOR ALIASES, NOT MOTION. The corner
     phase oscillated between offsets (176,-15) and (200,-4/-5) — a
     delta of (24,11..12) px, the k=3 fence-lattice alias (= a pure
     (-3,0) cell hero shift). Every W-aim there "gained" exactly ~2.7-3
     cells W and every "refusal" lost it back: a dual-lock, not a bounce.
     The hero has likely NEVER stood W of the road line x~50.6.
  2. THE PARK REFUSAL IS STRUCTURAL: with the fit overlay validated
     (townN1 wall points land on the visible fence), the park pose
     (50.75,18.0) sits on townE1's S parapet row (row 18 is flag-5
     block-walk over the deck span); W of it lies more parapet, so the
     game's pathfinder refuses every row-17.3-18.7 W/NW target — the
     steer18 v2 aims were all unreachable-cell orders. Zero movement was
     the pathfinder's no-path answer, not a wedge.
  3. THE ONE OBSERVED CROSSING (run14b's transient E->W poke, the
     automap trail penetrating the compound SE corner) came from the
     MOUTH POSE (48,19)-ish — row 19, the open pocket S of the deck's
     S parapet — with NW/WNW holds whose aim lines crossed rows
     18-18.5: cursors (384,246) h40 then (368,254) h36. Every refused
     thread (run13 row ~17.0, run15 rows 16.3-17, run17 dead-level
     row 17) crossed the fence band ONE ROW TOO HIGH (the wall footing
     (46,16) is certified-blocked); the object-level notch sits ~1 row
     S of the floor decode's row-17 lip.

THEREFORE (the strategy, in one run, closed-loop pose-verified):
  STAGE exterior: the certified approach chain (66.9,6.6)(58,13)(52,16)
    — run18-proven, hands-free through the rat zone.
  STAGE march: S-hug (51,19.0) then W along the open row-19 pocket to
    the VERIFIED mouth (48.4,19.2)+-1.2 (the run14b mouth; per-leg
    anchors; refusal ladder: jitter-S, longer hold, click-hybrid).
  STAGE thread: run14b's E1/E2 cursors VERBATIM (absolute screen
    orders), E1 (384,246) h40 -> E2 (368,254) h36 -> E2 again h44,
    anchored between; success = measured x < 46.5 (W of the notch lip).
    A real thread round moves the offset by ~(+9,+19)/leg (the camera-
    follow ratio 1:2); the (24,12) alias is ratio 2:1 — the alias guard
    tells them apart and discards flips.
    Fallback ladder: longer E1 (h80) -> click-then-hold hybrid at the
    E1 cursor (a click PATHFINDS; the hold irons through) -> the
    run9-era entry vector re-derived (ldown 330 230 h80: from the mouth
    it targets interior (43.2,18.4) through the notch) -> re-march and
    retry.
  STAGE inside: the steer18 interior A* machinery (moorwalk composed
    mask + block-variant ladder) to the arch base (26,15); the F1-F3
    activation click spread; the proven save-and-exit tail with hash
    verification and the documented retry.

Alias guard: any fit whose offset delta is ~(+24,+12) px (the k=3
fence-lattice alias = a phantom (-3,0) hero shift) triggers a
tight-window re-anchor around the previous offset; if the tight fit
agrees with the previous pose the measurement is discarded as a
dual-lock (the corner-phase lesson) and the leg counts as refused.

Attach protocol, auditing, budgets and the tail are steer18's, proven
in run18: manifest pid + /proc alive check before every fifo write,
per-attach salted tags, presents-stall abort, sent.jsonl + steer.jsonl.

Usage: python3 build/w82-run3/steer19.py <run> [--dry-run]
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

# ---- the mouth march (row 19 = the open pocket S of the deck parapet) ----
EXTERIOR_X = 53.5               # decode-uncertified ground boundary
MARCH_C1 = (51.0, 19.0)         # S-hug checkpoint (run15 N1-class, 1 deeper)
MOUTH = (48.4, 19.2)            # the run14b mouth (verification gate)
MOUTH_TOL = 1.2
INSIDE_X = 46.5                 # measured x W of this = through the notch

# ---- the thread: run14b E1/E2 cursors VERBATIM (absolute screen orders;
# direction = ((cx-400)/16, (cy-278)/8): X1 (-2.5,-1.5), X2/X3 (-2.5,-0.5))
THREAD_LEGS = [
    ("X1-e1", 384, 246, 40),
    ("X2-e2", 368, 254, 36),
    ("X3-e2", 368, 254, 44),
]

# ---- fallback ladder for a flat thread round (one per round) ----
FALLBACKS = [
    "long-e1",      # X1 cursor, hold doubled (the run9 hold length class)
    "click-hold",   # click the E1 cursor (pathfind), then hold it (iron)
    "run9-vector",  # ldown 330 230 h80 re-derived at the current pose
    "re-march",     # walk back to a verified mouth, then retry the thread
]

VARIANTS = [    # interior A* block ladder (steer18's, only live INSIDE)
    ("v0-avoid-row17", {(50, 16), (49, 16), (48, 16)}),
    ("v1-open-diag", set()),
    ("v2-row18-mouth", {(50, 16), (49, 16), (48, 16),
                        (48, 17), (47, 17)}),
]
JITTERS = [0.0, 0.7, -0.7]      # perpendicular aim offsets (cells)
ANCHOR_SETTLE = 16              # presents TAB->shot (run17's race padding)

# ---- budgets (W82_GUEST_S=2400 watchdog; prefix ~3320 presents ~165 s) ----
DRIVE_END_S = 1950              # stop steering, start the tail
STALL_S = 90                    # presents frozen this long -> wedge abort
MAX_ITERS = 220
STEP_BUDGET = 3880              # 4096 probe-lifetime cap minus prefix (213)
BAD_FIT_CHAMFER = 12.0          # px/4 units (== 3 px trimmed mean)
ALIAS = (24, 12)                # the k=3 fence-lattice alias (offset px)


def log(msg):
    print(f"[{time.strftime('%H:%M:%S')}] {msg}", flush=True)


class Run:
    """live run handle: manifest, stdout watcher, FIFO sender, auditor."""

    def __init__(self, name):
        self.dir = os.path.join(HERE, name)
        self.man = json.load(open(os.path.join(self.dir, "manifest.json")))
        self.pid = self.man["pid"]
        # per-attach salt: tags/markers/shots must NEVER match a previous
        # attach's leftovers (the run18 attach-2 lesson)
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
        dead stream."""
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


# ---- mask / A* (built once; governs the INTERIOR only) ----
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

    def _fit_at(self, ppm, base, wide):
        dist, w, h, npx = fitwin.line_pixels(ppm)
        winx, winy = (280, 200) if wide else (88, 64)
        b = fitwin.fit_window(dist, w, h, self.walls, base[0], base[1],
                              win_ox=winx, win_oy=winy)
        hero = fitwin.hero_cell(b[1], b[2])
        return dict(ox=b[1], oy=b[2], chamfer=b[0], hero=hero,
                    bad=b[0] > BAD_FIT_CHAMFER, npx=npx)

    def locate(self, ppm, wide=False):
        if self.off is None and self.pred is None:
            ox0 = int(400 - 8 * (PREFIX_ENDPOINT[0] - PREFIX_ENDPOINT[1]))
            oy0 = int(278 - 4 * (PREFIX_ENDPOINT[0] + PREFIX_ENDPOINT[1]))
            return self._fit_at(ppm, (ox0, oy0), True)
        base = self.pred if self.pred is not None else self.off
        return self._fit_at(ppm, base, wide)

    def locate_tight(self, ppm):
        """re-fit in a +-16x12 px window around the last good offset —
        the alias guard's second opinion (excludes the (24,12) alias)."""
        base = self.off if self.off is not None else self.pred
        if base is None:
            return self.locate(ppm)
        dist, w, h, npx = fitwin.line_pixels(ppm)
        b = fitwin.fit_window(dist, w, h, self.walls, base[0], base[1],
                              win_ox=16, win_oy=12)
        hero = fitwin.hero_cell(b[1], b[2])
        return dict(ox=b[1], oy=b[2], chamfer=b[0], hero=hero,
                    bad=b[0] > BAD_FIT_CHAMFER, npx=npx)


# ---- main steering loop ----
def main():
    name = sys.argv[1] if len(sys.argv) > 1 else "run19"
    dry = "--dry-run" in sys.argv

    if dry:
        # offline selftest: mask + per-variant A* from the endpoint, no FIFO
        t0 = time.time()
        mask = Mask()
        log(f"composed mask {mask.W}x{mask.H} built in {time.time()-t0:.0f}s")
        for vn, blocks in VARIANTS:
            p, g = mask.route(PREFIX_ENDPOINT, blocks)
            log(f"  selftest A* {vn}: "
                f"{'None' if p is None else f'{len(p)} cells'}")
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
        # the thread-order sanity print
        for tn, cx, cy, h in THREAD_LEGS:
            s, d = (cx - FEET[0]) / 16.0, (cy - FEET[1]) / 8.0
            log(f"  thread {tn}: cursor ({cx},{cy}) dir ({(s+d)/2:.2f},"
                f"{(d-s)/2:.2f}) h{h}")
        return 0

    run = Run(name)
    log(f"attached {name}: pid {run.pid}, elapsed {run.elapsed():.0f}s, "
        f"shots {run.seq}")

    t0 = time.time()
    mask = Mask()
    log(f"composed mask {mask.W}x{mask.H} built in {time.time()-t0:.0f}s")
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

    loc = Locator()
    pose = PREFIX_ENDPOINT
    stage = "exterior"        # exterior -> march -> thread -> inside -> arch
    fi = 0                    # fixed-waypoint index (exterior)
    variant_i = 0
    jitter_i = 0
    flat = 0                  # inside-stage flat counter (steer18 semantics)
    best_goal = 1e9
    bad_fits = 0
    iters = 0
    anchor_k = 0
    jump_ignore = 0
    march_j = 0               # consecutive refused march legs
    thread_k = 0              # index into THREAD_LEGS within the round
    round_k = 0               # completed thread rounds
    fb_k = 0                  # fallback index (flat rounds consumed)
    round_x0 = None           # pose x at the round start (thread metric)
    mouth_streak = 0          # consecutive in-tolerance mouth fits
    inside_streak = 0         # consecutive x<INSIDE_X fits (flip guard)

    def record(**kw):
        kw.update(utc=time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                  presents=run.last_presents, elapsed=round(run.elapsed(), 1),
                  stage=stage,
                  pose=[round(pose[0], 2), round(pose[1], 2)],
                  goal_dist=round(((pose[0] - GOAL[0]) ** 2 +
                                   (pose[1] - GOAL[1]) ** 2) ** 0.5, 2))
        run.steerlog.write(json.dumps(kw) + "\n")
        run.steerlog.flush()
        log(" ".join(f"{k}={v}" for k, v in kw.items() if k != "utc"))

    def anchor():
        """TAB -> settle -> shot -> TAB -> marker; returns (ppm, tag)."""
        nonlocal anchor_k
        anchor_k += 1
        tag = f"steer{run.salt}-{anchor_k:02d}"
        t_send = time.time()
        if not run.send(f"anchor {tag}",
                        ["key TAB", f"wait presents {ANCHOR_SETTLE}",
                         f"shot {tag}", "key TAB", "wait presents 6",
                         f"log {tag}-DONE"]):
            return None, None
        if not run.wait_marker(f"{tag}-DONE presents="):
            log("ABORT: anchor batch never executed (stream lost?)")
            return None, None
        ppm = run.wait_shot(tag, t_send)
        if ppm is None:
            log("ABORT: anchor shot never landed")
            return None, None
        return ppm, tag

    # ---- drive ----
    while run.elapsed() < DRIVE_END_S and iters < MAX_ITERS \
            and run.steps < STEP_BUDGET:
        iters += 1
        prev_pose = pose
        prev_off = loc.off

        # 1) automap anchor + fit
        ppm, tag = anchor()
        if ppm is None:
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

        # 1b) alias guard: the k=3 fence-lattice alias (offset delta
        # ~(+24,+12) = a phantom (-3,0) hero shift) — for pose-relative
        # legs the prediction already encodes the real move, so an
        # alias-like measured delta FAR from the prediction is a flip:
        # re-fit tight around the previous offset and trust that.
        hero_d = ((new_pose[0] - pose[0]) ** 2 +
                  (new_pose[1] - pose[1]) ** 2) ** 0.5
        if prev_off is not None and hero_d > 1.0:
            d_off = (f["ox"] - prev_off[0], f["oy"] - prev_off[1])
            alias_like = abs(d_off[0] - ALIAS[0]) < 8 and \
                abs(d_off[1] - ALIAS[1]) < 8
            pred_far = loc.pred is None or \
                ((f["ox"] - loc.pred[0]) ** 2 +
                 (f["oy"] - loc.pred[1]) ** 2) ** 0.5 > 12.0
            if alias_like and pred_far:
                tf = loc.locate_tight(ppm)
                td = ((tf["hero"][0] - pose[0]) ** 2 +
                      (tf["hero"][1] - pose[1]) ** 2) ** 0.5
                if td < 1.0 and not tf["bad"]:
                    record(event="alias-discarded", anchor=tag, fit=f,
                           tight=[round(tf["hero"][0], 2),
                                  round(tf["hero"][1], 2)],
                           tight_cham=round(tf["chamfer"], 2))
                    f = tf
                    new_pose = tf["hero"]
                    hero_d = 0.0
                else:
                    record(event="alias-suspect-kept", anchor=tag, fit=f,
                           tight=[round(tf["hero"][0], 2),
                                  round(tf["hero"][1], 2)])

        # 1c) teleport guard (steer18's)
        if hero_d > 25:
            jump_ignore += 1
            if jump_ignore < 3:
                record(event="pose-jump-ignored", fit=f, anchor=tag,
                       jump_ignore=jump_ignore)
                continue
            record(event="pose-jump-accepted", fit=f, anchor=tag)
        jump_ignore = 0
        loc.off = (f["ox"], f["oy"])
        pose = new_pose
        gd = ((pose[0] - GOAL[0]) ** 2 + (pose[1] - GOAL[1]) ** 2) ** 0.5

        # 2) stage transitions on the measured pose (streak-guarded: a
        # single alias flip must not flip a stage -- 2 consecutive fits)
        if stage == "exterior" and pose[0] <= EXTERIOR_X:
            stage = "march"
            march_j = 0
            record(event="stage-march")
        if stage == "march":
            if ((pose[0] - MOUTH[0]) ** 2 +
                    (pose[1] - MOUTH[1]) ** 2) ** 0.5 <= MOUTH_TOL:
                mouth_streak += 1
                if mouth_streak == 1:
                    record(event="mouth-candidate", anchor=tag, fit=f)
                elif mouth_streak >= 2:
                    stage = "thread"
                    thread_k = 0
                    round_k = 0
                    fb_k = 0
                    round_x0 = pose[0]
                    record(event="mouth-verified", anchor=tag, fit=f)
            else:
                mouth_streak = 0
        if stage in ("thread", "march") and pose[0] < INSIDE_X:
            inside_streak += 1
            if inside_streak >= 2 and stage != "inside":
                stage = "inside"
                variant_i = 0
                flat = 0
                best_goal = gd
                record(event="inside", anchor=tag, fit=f,
                       note="measured x W of the notch lip -- fence crossed")
        else:
            inside_streak = 0

        # 3) arrival?
        if gd <= 2.2:
            record(event="arch-reached", anchor=tag, fit=f)
            break

        # 4) stage drivers --------------------------------------------
        target = None
        leg_name = None
        abs_cursor = None       # absolute-cursor legs (the thread)
        hold_override = None

        if stage == "exterior":
            while fi < len(FIXED_WPS) and \
                    ((pose[0] - FIXED_WPS[fi][0]) ** 2 +
                     (pose[1] - FIXED_WPS[fi][1]) ** 2) ** 0.5 <= 1.2:
                fi += 1
                record(event="wp-reached", wp=FIXED_WPS[fi - 1])
            target = FIXED_WPS[min(fi, len(FIXED_WPS) - 1)]
            leg_name = "chain"

        elif stage == "march":
            # checkpoints C1 then MOUTH; on refusal jitter the checkpoint S
            # (rows 19.8/20.6/21.4 — the pocket deepens S), every 2nd
            # refusal add a click-hybrid reposition first (a click
            # PATHFINDS to the point, the hold then walks on)
            cp = MARCH_C1 if pose[0] > 49.6 else MOUTH
            approach = ((prev_pose[0] - cp[0]) ** 2 +
                        (prev_pose[1] - cp[1]) ** 2) ** 0.5 - \
                       ((pose[0] - cp[0]) ** 2 +
                        (pose[1] - cp[1]) ** 2) ** 0.5
            march_j = march_j + 1 if approach < 0.5 else 0
            cp = (cp[0], min(24.0, cp[1] + 0.8 * min(march_j, 3)))
            if march_j >= 2 and march_j % 2 == 0:
                cx, cy = project(pose, cp)
                run.send("march click-hybrid",
                         [f"click {cx} {cy}", "wait presents 30"])
                record(event="march-click", anchor=tag, aim=[cp[0], cp[1]],
                       cursor=[cx, cy], march_j=march_j)
            target = cp
            leg_name = "march"

        elif stage == "thread":
            tn, cx, cy, h = THREAD_LEGS[thread_k]
            fb = FALLBACKS[(fb_k - 1) % len(FALLBACKS)] if fb_k > 0 else None
            if fb == "long-e1" and tn == "X1-e1":
                h = 80
            elif fb == "click-hold":
                run.send("thread click-first",
                         [f"click {cx} {cy}", "wait presents 30"])
                record(event="thread-click", anchor=tag, leg=tn,
                       cursor=[cx, cy])
            elif fb == "run9-vector":
                tn, cx, cy, h = "run9-330-230", 330, 230, 80
            elif fb == "re-march":
                stage = "march"
                march_j = 0
                fb_k = 0
                thread_k = 0
                round_k = 0
                round_x0 = None
                record(event="re-march", anchor=tag)
                continue
            abs_cursor = (cx, cy)
            hold_override = h
            leg_name = tn

        elif stage == "inside":
            vname, blocks = VARIANTS[variant_i]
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
                elif flat >= len(VARIANTS) * 5 and \
                        (flat - len(VARIANTS) * 5) % 3 == 0:
                    jitter_i = (jitter_i + 1) % len(JITTERS)
            path, g = mask.route(pose, blocks)
            if path:
                idx = min(range(len(path)), key=lambda i:
                          (path[i][0] - pose[0]) ** 2 +
                          (path[i][1] - pose[1]) ** 2)
                stride = 2 if pose[0] > 44 else 5
                j = min(idx + stride, len(path) - 1)
                target = (float(path[j][0]), float(path[j][1]))
            else:
                target = (44.0, 17.0) if pose[0] > 45 else GOAL
            leg_name = vname

        # 5) jitter (interior only) + clamp + hold
        if target is not None and stage == "inside" and JITTERS[jitter_i]:
            dx, dy = target[0] - pose[0], target[1] - pose[1]
            dd = (dx * dx + dy * dy) ** 0.5 or 1.0
            target = (target[0] + (-dy / dd) * JITTERS[jitter_i],
                      target[1] + (dx / dd) * JITTERS[jitter_i])
        if abs_cursor is not None:
            cx, cy = abs_cursor
            hold = hold_override
            ddx, ddy = (cx - FEET[0]) / 16.0, (cy - FEET[1]) / 8.0
            cells = max(1.0, (ddx * ddx + ddy * ddy) ** 0.5)
            batch = [f"ldown {cx} {cy}", f"wait presents {hold}", "lu",
                     "wait presents 20"]
        else:
            target = scale_leg(pose, clamp_cell(target), 5.5)
            cells, hold = hold_for(pose, target)
            cx, cy = project(pose, target)
            cx = max(8, min(791, cx))
            cy = max(8, min(591, cy))
            batch = [f"ldown {cx} {cy}", f"wait presents {hold}", "lu",
                     "wait presents 20"]
        record(event="leg", anchor=tag, fit=f, stage=stage, leg=leg_name,
               aim=([round(target[0], 2), round(target[1], 2)]
                    if target is not None else None),
               cursor=[cx, cy], hold=hold, cells=round(cells, 2),
               jitter=JITTERS[jitter_i] if stage == "inside" else 0.0,
               flat=flat, march_j=march_j, round=round_k,
               thread_k=thread_k,
               fb=FALLBACKS[(fb_k - 1) % len(FALLBACKS)]
               if (stage == "thread" and fb_k > 0) else None)
        if not run.send(f"{stage} {leg_name} -> cursor ({cx},{cy}) h{hold}",
                        batch):
            return 3
        if abs_cursor is not None:
            # absolute orders: the real camera-follow move is unknown (the
            # hero may gain part of the hold) -- no prediction; the alias
            # guard still runs off prev_off + the (24,12) signature, and a
            # real thread move has the 1:2 ratio (+9,+19)/leg instead.
            loc.pred = None
        else:
            ddx, ddy = target[0] - pose[0], target[1] - pose[1]
            loc.pred = (loc.off[0] + fitwin.offset_delta(ddx, ddy)[0],
                        loc.off[1] + fitwin.offset_delta(ddx, ddy)[1])

        # 6) per-stage bookkeeping on the leg just issued
        if stage == "thread":
            thread_k += 1
            if thread_k >= len(THREAD_LEGS):
                # round complete: W-ward pose gain since the round start
                thread_k = 0
                round_k += 1
                gain = (round_x0 - pose[0]) if round_x0 is not None else 0.0
                if pose[0] < INSIDE_X:
                    round_x0 = pose[0]      # the stage flip handles the rest
                elif gain >= 1.5:
                    record(event="thread-progress", round=round_k,
                           gain=round(gain, 2))
                    round_x0 = pose[0]
                else:
                    record(event="thread-flat", round=round_k,
                           gain=round(gain, 2), fb=fb_k)
                    round_x0 = pose[0]
                    fb_k += 1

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
        tag2 = f"steer{run.salt}-arch"
        run.send(f"arch anchor {tag2}",
                 ["key TAB", f"wait presents {ANCHOR_SETTLE}", f"shot {tag2}",
                  "key TAB", "wait presents 6", "log RUN19-ARCH-DONE"])
        run.wait_marker("RUN19-ARCH-DONE presents=", timeout=90)
        record(event="arch-done", pose=[round(pose[0], 2), round(pose[1], 2)])

    # ---- save-and-exit tail (proven pattern + one verified retry) ----
    log(f"tail at elapsed {run.elapsed():.0f}s (reached={reached})")
    pre = hashlib.sha256(open(run.save, "rb").read()).hexdigest() \
        if os.path.exists(run.save) else None
    run.send("tail settle+release", ["lu", "wait presents 40"])
    time.sleep(3)
    run.send("tail save-and-exit",
             ["key ESCAPE", "wait presents 8", "shot run19-menu-check",
              "wait presents 24", "click 355 255", "wait presents 60",
              "shot run19-after-save", "log RUN19-TAIL-DONE"])
    run.wait_marker("RUN19-TAIL-DONE presents=", timeout=120)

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
                      "wait presents 60", "shot run19-after-save2",
                      "log RUN19-TAIL2-DONE"])
            run.wait_marker("RUN19-TAIL2-DONE presents=", timeout=90)
        log(f"retry done: save {'CHANGED' if saved() != pre else 'STILL unchanged'}")
    else:
        log("probe exited; save " +
            ("changed" if saved() != pre else "UNCHANGED (verify manually)"))
    record(event="tail-done", reached=reached,
           save_changed=saved() != pre, iters=iters, steps=run.steps)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
