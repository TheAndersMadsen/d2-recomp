#!/usr/bin/env python3
"""wp_claim.py — the waypoint claim run driver (the game-control API).

v6 (run48) — the claim, on the run41-47 ladder's teachings + this
session's Ghidra derivation (the corpus binary /Game.exe-11e940 =
priv/game/1.14b/PC/Game.exe, sha 0680e266):

- run41: the *(0x9654b0) table is the object CLASS DESCRIPTOR table
  (stride 0x1c0, the Objects.txt name token at +0) — not live units.
- run42/43: the hover identity is the (type, id) pair at
  DAT_0079eb14/DAT_0079eb00 with the ACTIVE flag at DAT_0079eb1c; exact
  pixels come from the pinned viewport globals (ViewportY at 0x79d290,
  ViewportX at 0x79d294 — the Y word comes FIRST in memory) + the
  MapToAbsScreen formula.
- run44/45/46: the CLIENT UNIT HASH (base DAT_0079def8; bucket =
  (id & 0x7f) + type*0x80 dwords; record +0x00 type, +0x04 classid,
  +0x0c unit id, +0x2c path, +0xe4 next) enumerates live units. The
  waypoint = class 119 ("Waypoint" descriptor token): uid 10 at
  (5499,4689), +0xc4 bit1 operable=1, +0xc8 bit7 selectable=1. The
  run12 stamp-frame bridge pointed 11.5 cells S of the true footing —
  the 24 click-era walks never had a chance.
- run47: a hover-verified click DID queue the game's deferred interact
  {queued=1, kind=0x13, type=2, uid} at pUnit+0x14 -> +0x150, but (a)
  the driver's 16-byte queue write (32 hex chars) overflows the probe's
  %31s token cap and the n==3 guard rejects the VALID line — the fifo's
  parse-failure path closes the stream PERMANENTLY — and (b) the hero
  was across the camp, so the drainer's walk-first retry spun on an
  unreachable target. No panel. wp IDENTICAL.

THE INTERACT (this session's derivation, decompiled in the corpus
binary; the census rows cross-check):
  0x45bf40  the queue ARMER  __fastcall(kind->ECX, pPlayerUnit->EDX,
            type, uid): guards *pPlayer==0 (type 0 = player), writes
            {1, kind, type, uid} to pPlayer[5]+0x150..0x15c. The click
            path calls it with kind=0x13, type=2.
  0x47d470  the queue DRAINER __fastcall(pPlayerUnit->ECX): reads the
            queue, resolves the unit via FUN_0045f190
            (GetUnitByTypeAndId), dispatches type==2 to FUN_0047d410 —
            which gates on the unit's +0xc4 bit1 (OPERABLE — the
            waypoint reads set) and either executes the interaction
            (FUN_0047d110: the waypoint panel) or returns keep-armed so
            the frame loop (the mode ticker 0x45eb90, which RE-ARMS
            +0x150 while the walk is in progress) walks the hero to the
            object and retries. This is byte-for-byte what a real
            waypoint click triggers.
=> interact(waypoint) = callf 0x45bf40 0x13 0x<pPlayer> 2 0x<wpUid>,
   then let the frame loop drain (the explicit callf 0x47d470
   0x<pPlayer> is the same function the loop calls, on the same thread,
   used here only as the bounded escalation). NO memory writes.

v6 sequence:
  1. attach (single-writer audited) + the early hash walk: find the
     class-119 waypoint unit; abort early if absent.
  2. the parking ladder: closed-loop walk_to legs toward the waypoint,
     each step hover-guarded (run47's walker clicks landed on the
     waypoint sprite — the label was up — and became interact-clicks,
     never walks), each arrival verified through the accessors.
  3. interact: hover-verified click at the sprite pixel (most native),
     then the armer callf, polling the queue; the explicit drainer
     callf as the bounded escalation; shot evidence throughout.
  4. the proven save-and-exit tail (ESC, click, save-hash poll, one
     ESC+click retry — covers panel-open and panel-absent alike), then
     wp_check decides the milestone.

Usage: wp_claim.py RUNDIR [--deadline 660] [--no-tail]
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gamectl import Driver, guest_alive, MANIFEST_PID, now

# pinned 1.14b (docs/fleet/GAME_CONTROL_API.md table)
GET_PLAYER_UNIT = 0x45F5F0
GET_UNIT_X = 0x456530
GET_UNIT_Y = 0x456560
QUEUE_ARM = 0x45BF40          # __fastcall(kind ECX, pPlayer EDX, type, uid)
QUEUE_DRAIN = 0x47D470        # __fastcall(pPlayer ECX); the frame-loop drain
VIEWPORT_Y = 0x79D290         # +0 = ViewportY, +4 = ViewportX
HOVER_STATE = 0x79EB00        # +0x00 id, +0x14 type, +0x1c active flag
HASH_BASE = 0x79DEF8          # client unit hash: bucket (id&0x7f)+type*0x80
OFF_CLIENT = 0x14             # pUnit+0x14 -> the player's client struct
OFF_QUEUE = 0x150             # client+0x150..0x15c: {queued,kind,type,uid}
INTERACT_KIND = 0x13          # the click path's kind (run47 live read)
WP_CLASSID = 119              # descriptor token "Waypoint" (runs 45-47)
WP_FOOTING_HINT = (5499, 4689)  # runs 46/47 live reads; orders the ladder
PARK_LADDER = [               # the parking ladder, closing in on the footing
    (5489, 4700),             # the plaza edge, ~18 subtiles WSW
    (5497, 4693),             # ~10 SW
    (5504, 4689),             # 5 E — the gate/road side
    (5512, 4689),             # 13 E — 2.5 tiles screen-SE of the footing
    (5499, 4684),             # 5 N — the camp side
    (5494, 4689),             # 5 W — the camp side
]
INTERACT_RANGE = 15           # subtiles; the drainer walk-first covers more
ARRIVE_TOL = 3                # the walker's arrival tolerance (subtiles)


class FifoDead(Exception):
    """A None reply: the stream is closed (a parse failure closes it
    permanently) or the guest is gone. Nothing further can be sent."""


def u32(b, off=0):
    return int.from_bytes(b[off:off + 4], "little")


def s32(v):
    return v - (1 << 32) if v >= (1 << 31) else v


def competing_wp_drivers(mypid):
    """Supplemental single-writer audit: any other driver alive
    (gamectl.competing_drivers predates wp_claim). Own process group
    excluded — the invoking shell wrapper shares it and would
    self-match."""
    mygrp = os.getpgrp()
    out = subprocess.run(["ps", "-eo", "pid,pgid,args"], capture_output=True,
                         text=True).stdout
    hits = []
    for ln in out.splitlines():
        if "grep" in ln:
            continue
        for tag in ("wp_claim.py", "wp_hunt.py", "wp_click.py",
                    "steer18.py", "steer19.py", "steer20.py",
                    "tail20.py"):
            if tag in ln:
                fields = ln.strip().split()
                pid, pgid = fields[0], fields[1]
                if pid != str(mypid) and pgid != str(mygrp):
                    hits.append(ln.strip())
                break
    return hits


def ppm_mean(path, box):
    """Mean brightness (0-255) of a P6 PPM inside box=(x0,y0,x1,y1).
    Log-only panel evidence: this camp scene is too dark for a
    reliable in-run panel verdict, so decisions never depend on it."""
    try:
        with open(path, "rb") as f:
            data = f.read()
        if not data.startswith(b"P6"):
            return None
        i = data.index(b"255\n") + 4
        w, h = 800, 600
        x0, y0, x1, y1 = box
        x0, y0 = max(0, x0), max(0, y0)
        x1, y1 = min(w, x1), min(h, y1)
        if x1 <= x0 or y1 <= y0:
            return None
        row = w * 3
        acc = n = 0
        for y in range(y0, y1):
            base = i + y * row + x0 * 3
            seg = data[base:base + (x1 - x0) * 3]
            if len(seg) < (x1 - x0) * 3:
                return None
            acc += sum(seg)
            n += len(seg)
        return acc / n if n else None
    except (OSError, ValueError):
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir")
    ap.add_argument("--deadline", type=float, default=660.0,
                    help="seconds after attach when the ladder yields to "
                         "the interact+tail phase")
    ap.add_argument("--no-tail", action="store_true")
    args = ap.parse_args()

    run_dir = os.path.abspath(args.run_dir)
    manifest = json.load(open(os.path.join(run_dir, "manifest.json")))
    MANIFEST_PID[0] = manifest["pid"]
    shots_dir = os.path.join(run_dir, "shots")
    log_path = os.path.join(run_dir, "gamectl.log")

    def log(msg):
        with open(log_path, "a") as f:
            f.write(f"{now()} {msg}\n")
        print(msg, flush=True)

    def latest_shot(tag):
        """The probe prefixes shot names with '%02u-'; find the newest
        match for this tag."""
        best = None
        try:
            names = sorted(os.listdir(shots_dir))
        except OSError:
            return None
        for name in names:
            if name.endswith(f"-{tag}.ppm"):
                best = os.path.join(shots_dir, name)   # sorted == seq order
        return best

    comp = competing_wp_drivers(os.getpid())
    if comp:
        log("REFUSE: competing drivers alive: " + "; ".join(comp))
        return 3
    if not guest_alive(MANIFEST_PID[0]):
        log(f"REFUSE: guest pid {MANIFEST_PID[0]} not alive")
        return 3

    drv = Driver(run_dir, log)
    if not drv.open():
        log("REFUSE: control fifo has no reader (guest dead?)")
        return 3
    log(f"attached: run={run_dir} pid={MANIFEST_PID[0]} "
        f"(single-writer audited)")
    t0 = time.time()

    def step(line, pats, timeout=60.0):
        rep = drv.step(line, pats, timeout)
        if rep is None:
            log(f"FATAL: fifo reply None — the stream is closed or the "
                f"guest is gone; aborting (line: {line!r})")
            raise FifoDead(line)
        return rep

    def wait_presents(n):
        step(f"wait presents {n}", ["INPUT"])

    def read_mem(addr, ln):
        rep = step(f"read 0x{addr:08x} {ln}", ["MEM ", "MEM-ERR"])
        if "hex=" in rep:
            try:
                return bytes.fromhex(rep.split("hex=")[1].split()[0])
            except (ValueError, IndexError):
                return None
        return None

    def callf(addr, *a):
        argv = " ".join(f"0x{v:08x}" for v in a)
        rep = step(f"callf 0x{addr:x}" + (f" {argv}" if a else ""),
                   ["CALLGUESTF", "BLOCKER"])
        if "BLOCKER" in rep:
            raise FifoDead(f"guest callee trapped: {rep}")
        if "eax=" not in rep:
            return None
        return int(rep.split("eax=")[1].split()[0], 16)

    def hero_pos(tag):
        punit = callf(GET_PLAYER_UNIT)
        if not punit:
            log(f"[{tag}] hero read FAILED (pUnit 0)")
            return None, None
        x = callf(GET_UNIT_X, punit)
        y = callf(GET_UNIT_Y, punit)
        if x is None or y is None:
            return punit, None
        return punit, (s32(x), s32(y))

    def viewport():
        raw = read_mem(VIEWPORT_Y, 8)
        if not raw or len(raw) < 8:
            return (0, 0)
        return (s32(u32(raw, 4)), s32(u32(raw)))   # (vx, vy)

    def project(wx, wy):
        vx, vy = viewport()
        return ((wx - wy) * 16 - vx, (wx + wy) * 8 - vy)

    def hover_at(px, py):
        """The game's hover identity after resting the cursor at a
        pixel: (flag, type, id)."""
        if not (0 <= px < 800 and 0 <= py < 600):
            return (0, 0, 0)
        step(f"move {px} {py}", ["INPUT"])
        wait_presents(6)
        raw = read_mem(HOVER_STATE, 0x24)
        if not raw or len(raw) < 0x20:
            return (0, 0, 0)
        return (u32(raw, 0x1C), u32(raw, 0x14), u32(raw))

    def anchor(name):
        step(f"shot {name}-notab", ["INPUT-SHOT"])
        step("key TAB", ["INPUT"])
        wait_presents(16)
        step(f"shot {name}", ["INPUT-SHOT"])
        step("key TAB", ["INPUT"])
        wait_presents(8)

    def walk_to(wx, wy, tag, max_tries=4):
        """The closed-loop walker (the run40 route) with the run47
        hover guard: a step whose click pixel would rest on a UNIT is
        re-aimed sideways so the click stays a WALK."""
        for attempt in range(1, max_tries + 1):
            _, pos = hero_pos(tag)
            if pos is None:
                return False
            err = (wx - pos[0], wy - pos[1])
            dist = (err[0] ** 2 + err[1] ** 2) ** 0.5
            if abs(err[0]) <= ARRIVE_TOL and abs(err[1]) <= ARRIVE_TOL:
                log(f"[{tag}] ARRIVED at {pos} (within {ARRIVE_TOL} "
                    f"subtiles) on try {attempt}")
                return True
            k = 1.0
            if abs(err[0] - err[1]) > 21:
                k = min(k, 21.0 / abs(err[0] - err[1]))
            if abs(err[0] + err[1]) > 33:
                k = min(k, 33.0 / abs(err[0] + err[1]))
            sx_t = round(pos[0] + err[0] * k)
            sy_t = round(pos[1] + err[1] * k)
            guard = ""
            px, py = project(sx_t, sy_t)
            flag, htype, hid = hover_at(px, py)
            if flag:
                # pixel jitter: pick a nearby cursor spot with no unit
                # under it and convert the pixel delta back to world
                # (dsx=(dx/16+dy/8)/2, dsy=(dy/8-dx/16)/2)
                for dx, dy in ((0, 24), (0, -24), (24, 0), (-24, 0)):
                    f2, _, _ = hover_at(px + dx, py + dy)
                    if not f2:
                        sx_t += round((dx / 16.0 + dy / 8.0) / 2)
                        sy_t += round((dy / 8.0 - dx / 16.0) / 2)
                        guard = f"(jitter {dx},{dy})"
                        break
                else:
                    guard = "(unit-hovered; walking anyway)"
            rep = step(f"walkto {sx_t} {sy_t}",
                       ["WALKTO ", "WALKTO-ERR"])
            log(f"[{tag}] try {attempt}: hero {pos} err {err} "
                f"dist {dist:.0f} -> walkto {sx_t},{sy_t} {guard}")
            wait_presents(240)
        _, pos = hero_pos(tag)
        log(f"[{tag}] walk ended off-target at {pos}")
        return False

    try:
        step("log WP48-ATTACH", ["INPUT"])
        anchor("g0-spawn")
        pplayer, spawn = hero_pos("spawn")
        if not pplayer or spawn is None:
            log("WP48-NO-PLAYER; aborting")
            return 2
        log(f"[spawn] pPlayer {pplayer:08x} at {spawn}")

        # ---- 1. the early unit-hash walk: the waypoint unit ------------
        # base DAT_0079def8; bucket = (id & 0x7f) + type*0x80 dwords;
        # record +0x00 type, +0x04 classid, +0x0c id, +0x2c path,
        # +0xe4 next. Type 2 = objects; 44-byte reads stay 4-aligned
        # (44 % 4 == 0) and under the 48-byte reply cap.
        log("[wp] walking the client unit hash (type-2 chains) "
            "@0x79def8")
        heads = HASH_BASE + 2 * 0x80 * 4
        objects = []                    # (rec, classid, uid)
        for off in range(0, 128 * 4, 44):
            raw = read_mem(heads + off, 44)
            if not raw:
                continue
            for k in range(0, len(raw) - 3, 4):
                rec = u32(raw, k)
                hops = 0
                while rec and hops < 64:
                    hops += 1
                    r = read_mem(rec, 16)
                    if not r:
                        break
                    t, cl = u32(r), u32(r, 4)
                    uid = u32(r, 0xC)
                    if t != 2:
                        break
                    objects.append((rec, cl, uid))
                    nx = read_mem(rec + 0xE4, 4)
                    rec = u32(nx) if nx else 0
            if len(objects) > 400:
                break
        classes = sorted(set(o[1] for o in objects))
        log(f"[wp] {len(objects)} live object unit(s); classes {classes}")
        waypoint = None
        for rec, cl, uid in objects:
            if cl != WP_CLASSID:
                continue
            ox = s32(callf(GET_UNIT_X, rec))
            oy = s32(callf(GET_UNIT_Y, rec))
            log(f"[wp] WAYPOINT class 119 rec 0x{rec:08x} uid {uid} at "
                f"({ox},{oy})")
            waypoint = (rec, uid, ox, oy)
            break
        if waypoint is None:
            log("WP48-NO-WAYPOINT-UNIT; banking the tail")
            step("log WP48-NO-WPUNIT", ["INPUT"])
            waypoint = None
        wp_uid = waypoint[1] if waypoint else None
        wp_cell = (waypoint[2], waypoint[3]) if waypoint else \
            WP_FOOTING_HINT

        # ---- 2. the parking ladder -------------------------------------
        arrivals = 0
        for i, (lx, ly) in enumerate(PARK_LADDER):
            if time.time() - t0 > args.deadline:
                log(f"[park] deadline before ladder leg {i + 1}; "
                    "yielding to the interact phase")
                break
            tag = f"park{i + 1}"
            if walk_to(lx, ly, tag):
                arrivals += 1
            anchor(f"{tag}-map")
        pplayer, pose = hero_pos("pose")
        if not pplayer or pose is None:
            log("WP48-NO-POSE; aborting")
            return 2
        dist = ((pose[0] - wp_cell[0]) ** 2 +
                (pose[1] - wp_cell[1]) ** 2) ** 0.5
        log(f"[park] final pose {pose}, waypoint {wp_cell}, "
            f"dist {dist:.1f} subtiles, arrivals {arrivals}/"
            f"{len(PARK_LADDER)}")
        if dist > INTERACT_RANGE:
            log(f"[park] NOTE: outside the {INTERACT_RANGE}-subtile "
                "acceptance — the drainer's walk-first retry is the "
                "designed fallback (it walks and re-fires)")

        # ---- 3. the interact -------------------------------------------
        panel_log = []
        if wp_uid is not None:
            rec, uid, ox, oy = waypoint
            draw = read_mem(rec + 0xC0, 16)
            if draw:
                log(f"[wp] gates: +0xc4 bit1 operable="
                    f"{bool(u32(draw, 4) & 2)} +0xc8 bit7 selectable="
                    f"{bool(u32(draw, 8) & 0x80)}")
            # hover-verify the sprite pixel grid (the run47-proven scan)
            hit = None
            ax, ay = project(ox, oy)
            for dy in (0, -16, -32, -48, -64, 16, -80):
                for dx in (0, -16, 16, -32, 32, 48):
                    px, py = ax + dx, ay + dy
                    flag, htype, hid = hover_at(px, py)
                    if flag and htype == 2 and hid == uid:
                        hit = (px, py)
                        break
                    if flag and htype == 2:
                        log(f"[hover] ({px},{py}) other object "
                            f"type 2 id {hid}")
                if hit:
                    break
            step("shot wp48-pre-click", ["INPUT-SHOT"])
            clicked = False
            if hit:
                px, py = hit
                log(f"[wp] hover-verified waypoint pixel ({px},{py}); "
                    "clicking")
                step(f"click {px} {py}", ["INPUT"])
                clicked = True
            else:
                log("[wp] hover never reached the sprite; arming the "
                    "queue directly")
            wait_presents(40)

            def queue_state(note):
                rep = step(f"read 0x{pplayer + OFF_CLIENT:08x} 4",
                           ["MEM "])
                client = u32(bytes.fromhex(rep.split("hex=")[1])) \
                    if "hex=" in rep else 0
                qraw = read_mem(client + OFF_QUEUE, 16)
                q = [u32(qraw, i) for i in range(0, 16, 4)] if qraw \
                    else []
                log(f"[wp] queue[{note}]: {q}")
                return q

            def shot_panel(tag):
                step(f"shot {tag}", ["INPUT-SHOT"])
                p = latest_shot(tag)
                m = ppm_mean(p, (250, 120, 560, 430)) if p else None
                panel_log.append((tag, m))
                log(f"[wp] shot {tag} (panel-region brightness {m})")

            q = queue_state("after-click")
            shot_panel("wp48-panel-1")
            armed = bool(q) and q[0] == 1
            # the click path does not arm the queue in this recomp
            # (runs 48/50/51 all read zeros after the click) — the
            # game's own armer is the interact whenever the queue is
            # empty, clicked or not
            if not armed:
                log("[wp] arming via FUN_0045bf40(0x13,pPlayer,2,uid)")
                callf(QUEUE_ARM, INTERACT_KIND, pplayer, 2, wp_uid)
                q = queue_state("armed")
                armed = bool(q) and q[0] == 1
                if not armed:
                    log("[wp] the armer left the queue empty (its "
                        "type-0 guard refused?)")
            attempted = True
            if armed:
                # the frame loop's walk-first retry: give it time
                for poll in range(1, 4):
                    wait_presents(180)
                    q = queue_state(f"poll{poll}")
                    armed = bool(q) and q[0] == 1
                    if not armed:
                        break
            if armed:
                # bounded escalation: the explicit drain (the same
                # function the frame loop calls, same thread)
                log("[wp] still armed; explicit drain FUN_0047d470")
                callf(QUEUE_DRAIN, pplayer)
                wait_presents(120)
                q = queue_state("after-drain")
                shot_panel("wp48-panel-2")
                armed = bool(q) and q[0] == 1
            if armed:
                log("[wp] re-arming + draining (second full attempt)")
                callf(QUEUE_ARM, INTERACT_KIND, pplayer, 2, wp_uid)
                q = queue_state("re-armed")
                callf(QUEUE_DRAIN, pplayer)
                wait_presents(120)
                q = queue_state("after-rearm-drain")
                shot_panel("wp48-panel-3")
                armed = bool(q) and q[0] == 1
            if armed:
                log("[wp] queue STILL armed after the full ladder — "
                    "the interact did not complete")
            elif q and q[0] == 0:
                log("[wp] queue CONSUMED — the interact pipeline "
                    "accepted it")
            # the runs 48/50 finding: the panel OPENS with "Rogue
            # Encampment" lit ("No Other Waypoints Activated") yet the
            # saved waypoint section stays identical — the activation
            # may be wired to the panel's list ENTRY click in this
            # recomp. One click on the entry (fixed UI pixels), then
            # re-read the wp bitfield later via the save.
            step("click 220 140", ["INPUT"])
            wait_presents(40)
            shot_panel("wp48-panel-4")
            step("log WP48-INTERACT-DONE", ["INPUT"])
        else:
            log("[wp] no waypoint unit; skipping the interact")

        # ---- 4. the proven save-and-exit tail ---------------------------
        if not args.no_tail:
            save_path = os.path.join(run_dir, "sandbox/Diablo II/Save",
                                     "FleetHero.d2s")

            def save_hash():
                try:
                    return hashlib.sha256(
                        open(save_path, "rb").read()).hexdigest()
                except OSError:
                    return None

            before = save_hash()
            # ESC closes a panel if one is open, else opens the menu;
            # the click saves only from the menu — the hash poll +
            # retry covers both cases
            step("key ESCAPE", ["INPUT"])
            wait_presents(8)
            step("shot g4-menu-check", ["INPUT-SHOT"])
            step("click 355 255", ["INPUT"])
            wait_presents(60)
            step("shot g5-after-save", ["INPUT-SHOT"])
            deadline = time.time() + 30
            while time.time() < deadline and save_hash() == before:
                time.sleep(2)
            if save_hash() == before:
                log("[tail] save unchanged; the ESC+click retry ladder "
                    "fires once")
                step("key ESCAPE", ["INPUT"])
                wait_presents(8)
                step("click 355 255", ["INPUT"])
                wait_presents(60)
                step("shot g7-after-save2", ["INPUT-SHOT"])
            step("log WP48-TAIL-DONE", ["INPUT"])
            log(f"[tail] done; save "
                f"{'CHANGED' if save_hash() != before else 'UNCHANGED'}")
        log(f"[done] panel evidence: {panel_log}")
        return 0
    except FifoDead as e:
        log(f"WP48-ABORT: {e}")
        return 2


if __name__ == "__main__":
    sys.exit(main())
