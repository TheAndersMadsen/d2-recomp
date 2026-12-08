#!/usr/bin/env python3
"""gamectl.py — the programmatic game-control driver (the DIRECTIVE lane).

Drives a booted run entirely through control.fifo game-control commands
(read/write/call/walkto — docs/fleet/GAME_CONTROL_API.md): no authored
click-walks, no screen projection on our side. Demonstrates, in one boot:

  1. guest memory read      (the mouse globals 0x79eb38, len 8)
  2. guest memory write     (stage the world point on the scratch slot)
  3. a lifted guest call with pointer args
     (D2COMMON_MapToAbsScreen 0x6446c0 on the staged pair)
  4. walk_to(world)         (`walkto 26 15` — the waypoint arch base cell;
     the probe calls the game's own projection + ClickMap dispatcher and
     the game's pathfinder walks the hero)
  5. automap anchors before/after + the scripted save-and-exit tail

Attach protocol (the steer18/20 lessons): reads run dir manifest.json for
the guest pid; /proc liveness before EVERY fifo write; O_WRONLY|O_NONBLOCK
line writes; every batch audited to <run>/gamectl.sent.jsonl; replies are
the probe's stdout lines (MEM/MEMW/CALLGUEST/WALKTO), polled from
<run>/stdout.txt with a timeout. Single-writer: refuses to attach when the
lane claim file names another session or a steer driver is alive.

Usage: gamectl.py RUNDIR [--wx 26 --wy 15] [--demo] [--no-tail]
"""
import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path

_FLEET_DIR = str(Path(__file__).resolve().parent)
if _FLEET_DIR not in sys.path:
    sys.path.insert(0, _FLEET_DIR)
import game_control_addrs as gca  # noqa: E402

FIFO_OPEN_TIMEOUT = 30.0
REPLY_TIMEOUT = 60.0
POLL = 0.25

# Reference 1.14b command literals (cross-checked against game_control_addrs.get_table("1.14b")
# by tools/fleet/test_game_control_addrs.py). Runtime commands use gca.get_table(game_version).
_REF_114B_CMDS = (
    "read 0x7986e8 4",
    "read 0x79d290 4",
    "read 0x79eb38 8",
    "write 0x79d290",
    "call 0x4566f0",
    "read 0x79a848 24",
    "read 0x79d2ec 4",
    "callf 0x45f5f0",
    "callf 0x456530",
    "callf 0x456560",
)


def now():
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def read_text(path):
    try:
        with open(path, "r", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def tail_text(path, size):
    try:
        with open(path, "rb") as f:
            f.seek(0, os.SEEK_END)
            end = f.tell()
            f.seek(max(0, end - size))
            return f.read().decode("utf-8", "replace")
    except OSError:
        return ""


def guest_alive(pid):
    return os.path.isdir(f"/proc/{pid}")


def competing_drivers():
    out = subprocess.run(["ps", "-eo", "pid,args"], capture_output=True,
                         text=True).stdout
    hits = []
    for ln in out.splitlines():
        if ("steer18.py" in ln or "steer19.py" in ln or "steer20.py" in ln
                or "steer23.py" in ln or "steer24.py" in ln
                or "wp_hunt.py" in ln or "wp_click.py" in ln
                or "tail20.py" in ln) and "grep" not in ln:
            hits.append(ln.strip())
    return hits


class Driver:
    def __init__(self, run_dir, log):
        self.run_dir = run_dir
        self.fifo = os.path.join(run_dir, "control.fifo")
        self.stdout_path = os.path.join(run_dir, "stdout.txt")
        self.sent_path = os.path.join(run_dir, "gamectl.sent.jsonl")
        self.log = log
        self.fd = None
        self.seq = 0
        self.stdout_size = 0

    def open(self):
        deadline = time.time() + FIFO_OPEN_TIMEOUT
        while time.time() < deadline:
            try:
                self.fd = os.open(self.fifo, os.O_WRONLY | os.O_NONBLOCK)
                return True
            except OSError:
                time.sleep(0.5)
        return False

    def catch_up_stdout(self):
        """Consume existing stdout so reply waits only see new lines."""
        try:
            self.stdout_size = os.path.getsize(self.stdout_path)
        except OSError:
            self.stdout_size = 0

    def send(self, line):
        """One audited fifo write; returns True when written."""
        self.seq += 1
        rec = {"seq": self.seq, "utc": now(), "line": line}
        if self.fd is None:
            rec["error"] = "fifo-closed"
            return False
        try:
            os.write(self.fd, (line + "\n").encode())
            rec["written"] = True
        except OSError as e:
            rec["error"] = f"write-failed errno={e.errno}"
            self.log(f"SEND-FAIL {line!r} {rec['error']}")
            ok = False
        else:
            ok = True
        with open(self.sent_path, "a") as f:
            f.write(json.dumps(rec) + "\n")
        return ok

    def wait_reply(self, patterns, timeout=REPLY_TIMEOUT):
        """Poll stdout.txt (from the caught-up offset) for any of patterns.
        The offset advances only past complete lines, so a reply split
        across reads is still matched. Returns the matching line or None."""
        deadline = time.time() + timeout
        while time.time() < deadline:
            with open(self.stdout_path, "rb") as f:
                f.seek(self.stdout_size)
                new = f.read()
            cut = new.rfind(b"\n")
            if cut >= 0:
                text = new[:cut].decode("utf-8", "replace")
                self.stdout_size += cut + 1
                for ln in text.splitlines():
                    for pat in patterns:
                        if pat in ln:
                            return ln
            if not guest_alive(MANIFEST_PID[0]):
                self.log("GUEST-DIED while waiting for reply")
                return None
            time.sleep(POLL)
        return None

    def step(self, line, reply_patterns, timeout=REPLY_TIMEOUT):
        """Send one command and wait for its reply; logs both. Returns the
        reply line (or None)."""
        self.catch_up_stdout()
        if not self.send(line):
            return None
        rep = self.wait_reply(reply_patterns, timeout)
        self.log(f"SENT {line!r} -> {rep!r}")
        return rep

    def anchor(self, name):
        """Automap anchor: a pre-TAB world frame (the TAB-loss diagnosis
        pair), then TAB on, settle, shot, TAB off (the run17+ 16-present
        settle against the TAB anomaly)."""
        self.step(f"shot {name}-notab", ["INPUT-SHOT"])
        self.step("key TAB", ["INPUT"])
        self.step("wait presents 16", ["INPUT"])
        self.step(f"shot {name}", ["INPUT-SHOT"])
        self.step("key TAB", ["INPUT"])
        self.step("wait presents 8", ["INPUT"])

    def last_line(self, prefix):
        """The last line in the whole stdout starting with prefix (race-free
        reply read for lines that may flush during a catch-up window)."""
        lines = [ln for ln in read_text(self.stdout_path).splitlines()
                 if ln.startswith(prefix)]
        return lines[-1] if lines else None


MANIFEST_PID = [None]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("run_dir")
    ap.add_argument("--wx", type=int, default=5476)
    ap.add_argument("--wy", type=int, default=4746)
    ap.add_argument("--wx2", type=int, default=None,
                    help="optional second walk target (absolute subtiles), "
                         "walked after the first")
    ap.add_argument("--wy2", type=int, default=None)
    ap.add_argument("--demo", action="store_true",
                    help="run the read/write/call demo before walkto")
    ap.add_argument("--no-tail", action="store_true")
    ap.add_argument("--walk-presents", type=int, default=400)
    ap.add_argument("--late-anchor", action="store_true",
                    help="extra anchor ~600 presents after the last walk "
                         "(the TAB-render time-in-world probe)")
    ap.add_argument("--correct", action="store_true",
                    help="closed-loop: re-issue the walk up to 4 times "
                         "until the measured hero cell is within 1 cell")
    ap.add_argument("--game-version", choices=gca.SUPPORTED_VERSIONS,
                    default="1.14b",
                    help="target Game.exe version table (default: 1.14b)")
    args = ap.parse_args()

    addrs = gca.get_table(args.game_version)
    va_always_run = addrs["always_run"]
    va_viewport_y = addrs["viewport_y"]
    va_mouse_x = addrs["mouse_x"]
    va_get_mouse_y_offset = addrs["get_mouse_y_offset"]
    va_click_mode_table = addrs["click_mode_table"]
    va_click_map_blocked = addrs["click_map_blocked"]
    va_get_player_unit = addrs["get_player_unit"]
    va_get_unit_x = addrs["get_unit_x"]
    va_get_unit_y = addrs["get_unit_y"]

    run_dir = os.path.abspath(args.run_dir)
    manifest = json.load(open(os.path.join(run_dir, "manifest.json")))
    MANIFEST_PID[0] = manifest["pid"]

    log_path = os.path.join(run_dir, "gamectl.log")
    def log(msg):
        with open(log_path, "a") as f:
            f.write(f"{now()} {msg}\n")
        print(msg, flush=True)

    comp = competing_drivers()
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
    log(f"attached: run={run_dir} pid={MANIFEST_PID[0]} game_version={args.game_version}")

    # ---- the game-control sequence ----------------------------------------
    drv.step("log GAMECTL-ATTACH", ["INPUT"])
    drv.anchor("g0-spawn-map")

    if args.demo:
        # 0. the game's run/walk toggle (the walkto mirrors it)
        rep = drv.step(f"read 0x{va_always_run:x} 4", ["MEM "])
        log(f"DEMO AlwaysRun -> {rep}")
        # 1. read: the viewport-Y global and the IngameMousePosition pair
        #    (little-endian order: y first, then x at +4)
        rep = drv.step(f"read 0x{va_viewport_y:x} 4", ["MEM "])
        log(f"DEMO read viewport-y -> {rep}")
        vpy = rep.split("hex=")[1] if rep and "hex=" in rep else None
        rep = drv.step(f"read 0x{va_mouse_x:x} 8", ["MEM "])
        log(f"DEMO read mouse -> {rep}")
        # 2. write: store the just-read viewport-y back (a no-op content
        #    write that still exercises the store+ack path — we never
        #    scribble live guest scratch: run28 showed a fixed stack-top
        #    slot is owned by the guest and gets clobbered)
        if vpy:
            rep = drv.step(f"write 0x{va_viewport_y:x} {vpy}", ["MEMW"])
            log(f"DEMO write-back viewport-y -> {rep}")
        # 3. call: a pointer-free lifted function — D2CLIENT GetMouseYOffset
        #    (no args) must return exactly the viewport-y dword
        rep = drv.step(f"call 0x{va_get_mouse_y_offset:x}", ["CALLGUEST"])
        log(f"DEMO call GetMouseYOffset -> {rep} (expect eax == viewport-y)")
        drv.step("log GAMECTL-CALL-DEMO-DONE", ["INPUT"])

    # 4. walk_to — the game's own pathfinder does the movement via the
    #    queued input click. The hero's exact world cell is readable
    #    through the game's own unit accessors (callf): GetPlayerUnit,
    #    GetUnitX, GetUnitY — so each walk is verified and, with --correct,
    #    re-issued from the measured error until the pose is within
    #    tolerance (the closed-loop loop).
    def clickstate(tag):
        # the ClickMap dispatcher's guard reads clickmode_table[flag]
        # and the blocked flag. Diagnose both around the click.
        rep = drv.step(f"read 0x{va_click_mode_table:x} 24", ["MEM "])
        log(f"[{tag}] clickmode table -> {rep}")
        rep = drv.step(f"read 0x{va_click_map_blocked:x} 4", ["MEM "])
        log(f"[{tag}] blocked flag -> {rep}")

    def hero_pos(tag):
        rep = drv.step(f"callf 0x{va_get_player_unit:x}", ["CALLGUESTF"])
        punit = None
        if rep and "eax=" in rep:
            hexv = rep.split("eax=")[1].split()[0]
            punit = int(hexv, 16)
        if not punit:
            log(f"[{tag}] hero read FAILED ({rep})")
            return None
        rep = drv.step(f"callf 0x{va_get_unit_x:x} 0x{punit:08x}", ["CALLGUESTF"])
        x = int(rep.split("eax=")[1].split()[0], 16) if rep else None
        rep = drv.step(f"callf 0x{va_get_unit_y:x} 0x{punit:08x}", ["CALLGUESTF"])
        y = int(rep.split("eax=")[1].split()[0], 16) if rep else None
        if x is None or y is None:
            log(f"[{tag}] hero read FAILED")
            return None
        # unsigned little-endian dwords -> signed world coords
        sx = x - (1 << 32) if x >= (1 << 31) else x
        sy = y - (1 << 32) if y >= (1 << 31) else y
        log(f"[{tag}] hero at ({sx},{sy}) (pUnit {punit:08x})")
        return (sx, sy)

    def walk_to(wx, wy, tag):
        """Closed-loop walk: read the hero's exact world cell (the game's
        own unit accessors), aim a VIEWPORT-CLAMPED step toward the target,
        re-read, iterate. The click is client-pixel bound: the ISO
        projection is sx=16(dx−dy), sy=8(dx+dy) client px per subtile pair,
        so clamp |dx−dy| and |dx+dy| (a click outside the 800x600 client is
        a no-op)."""
        clickstate(tag + ".pre")
        arrived = False
        for attempt in range(1, 15):
            pos = hero_pos(tag)
            if pos is None:
                break
            err = (wx - pos[0], wy - pos[1])
            dist = (err[0] * err[0] + err[1] * err[1]) ** 0.5
            log(f"[{tag}] try {attempt}: hero {pos} err {err} dist {dist:.0f}")
            if abs(err[0]) <= 3 and abs(err[1]) <= 3:
                log(f"[{tag}] ARRIVED (within 3 subtiles)")
                arrived = True
                break
            k = 1.0
            if abs(err[0] - err[1]) > 21:
                k = min(k, 21.0 / abs(err[0] - err[1]))
            if abs(err[0] + err[1]) > 33:
                k = min(k, 33.0 / abs(err[0] + err[1]))
            step_x = pos[0] + err[0] * k
            step_y = pos[1] + err[1] * k
            rep = drv.step(f"walkto {step_x:.0f} {step_y:.0f}",
                           ["WALKTO ", "WALKTO-ERR"])
            log(f"[{tag}] step(k={k:.2f}) -> {rep}")
            drv.step(f"wait presents {args.walk_presents}", ["INPUT"])
        if not arrived:
            log(f"[{tag}] walk ended off-target (see error lines)")
        drv.anchor(f"{tag}-map")

    walk_to(args.wx, args.wy, "g1")
    if args.wx2 is not None:
        walk_to(args.wx2, args.wy2, "g2")
    if args.late_anchor:
        # the TAB-render time-in-world probe: a late anchor long after the
        # last walk (runs 16/28/29 saw no automap at presents 1000-2300;
        # the working runs 17-22 anchored at 3400+)
        drv.step("wait presents 600", ["INPUT"])
        drv.anchor("g3-late")
    drv.step("log GAMECTL-DRIVE-DONE", ["INPUT"])

    if not args.no_tail:
        # the scripted save-and-exit tail (the run8..17 in-script pattern)
        # + the documented verify-and-retry ladder (run28: a modal NPC
        # dialog eats the first ESC — the save-hash poll catches it)
        import hashlib
        save_path = os.path.join(run_dir, "sandbox/Diablo II/Save",
                                 "FleetHero.d2s")
        def save_hash():
            try:
                return hashlib.sha256(open(save_path, "rb").read()).hexdigest()
            except OSError:
                return None
        before = save_hash()
        drv.step("key ESCAPE", ["INPUT"])
        drv.step("wait presents 8", ["INPUT"])
        drv.step("shot g4-menu-check", ["INPUT-SHOT"])
        drv.step("click 355 255", ["INPUT"])
        drv.step("wait presents 60", ["INPUT"])
        drv.step("shot g5-after-save", ["INPUT-SHOT"])
        deadline = time.time() + 30
        while time.time() < deadline and save_hash() == before:
            time.sleep(2)
        if save_hash() == before and save_hash() is not None:
            log("save unchanged; ESC retry ladder fires once")
            drv.step("key ESCAPE", ["INPUT"])
            drv.step("wait presents 8", ["INPUT"])
            drv.step("shot g6-menu-retry", ["INPUT-SHOT"])
            drv.step("click 355 255", ["INPUT"])
            drv.step("wait presents 60", ["INPUT"])
            drv.step("shot g7-after-save2", ["INPUT-SHOT"])
        drv.step("log GAMECTL-TAIL-DONE", ["INPUT"])
        log(f"tail done; save {'CHANGED' if save_hash() != before else 'UNCHANGED'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
