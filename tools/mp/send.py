#!/usr/bin/env python3
"""Audited live-input send to one role of a run_tcpip.py session.

    send.py RUN ROLE --reason "why" 'click 400 307' 'wait presents 30' 'shot x'

Lines use boot_probe's ordinary input grammar (docs/fleet/LIVE_INPUT_RESUME.md).
Every attempt, delivered or not, is appended to RUN/ROLE/sent.jsonl. The FIFO
is opened O_WRONLY|O_NONBLOCK: once the runner has closed its reader the open
fails (ENXIO) and the payload is recorded as undelivered, never queued.
"""
import argparse
import json
import os
import re
import sys
import time
from pathlib import Path

LANE = Path(__file__).resolve().parents[2] / "build/w80-tcpip"


def alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("run")
    ap.add_argument("role", choices=("host", "join"))
    ap.add_argument("--reason", required=True)
    ap.add_argument("--wait", type=float, default=0.0, metavar="SECONDS",
                    help="after delivery, wait for the payload's last shot and print its PNG")
    ap.add_argument("lines", nargs="+")
    args = ap.parse_args(argv)
    run = Path(args.run)
    if not run.is_absolute() and not run.exists():
        run = LANE / args.run
    out = run / args.role
    for line in args.lines:
        if "\n" in line or "\0" in line or len(line.encode()) > 255:
            ap.error(f"invalid line {line!r}")
    payload = "".join(line + "\n" for line in args.lines)
    manifest = json.loads((out / "manifest.json").read_text())
    pid = manifest.get("pid", 0)
    rec = {"utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
           "mono": round(time.monotonic(), 3), "role": args.role,
           "payload": payload, "reason": args.reason, "pid": pid,
           "pid_alive": bool(pid) and alive(pid), "delivered": False}
    try:
        fd = os.open(out / "control.fifo", os.O_WRONLY | os.O_NONBLOCK)
        try:
            n = os.write(fd, payload.encode())
        finally:
            os.close(fd)
        rec["bytes"] = n
        rec["delivered"] = n == len(payload.encode()) and rec["pid_alive"]
    except OSError as e:
        rec["error"] = f"{type(e).__name__}: {e}"
    with open(out / "sent.jsonl", "a") as f:
        f.write(json.dumps(rec) + "\n")
    print(json.dumps({k: rec[k] for k in ("utc", "role", "delivered", "pid_alive")}
                     | ({"error": rec["error"]} if "error" in rec else {})))
    shots = [ln.split()[1] for ln in args.lines if ln.split()[:1] == ["shot"]]
    if rec["delivered"] and args.wait and shots:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from ppm2png import convert
        pat = re.compile(r"^INPUT-SHOT (\d+-" + re.escape(shots[-1]) + r"\.ppm) (\w+)")
        deadline = time.monotonic() + args.wait
        while time.monotonic() < deadline:
            for ln in (out / "stdout.txt").read_text(errors="replace").splitlines():
                m = pat.match(ln)
                if m:
                    shot = out / "shots" / m.group(1)
                    print(convert(shot, shot.with_suffix(".png")) if m.group(2) == "written"
                          else ln)
                    return 0
            if not alive(pid):
                print("probe exited before the shot")
                return 1
            time.sleep(0.5)
        print(f"shot {shots[-1]} not written within {args.wait}s")
        return 1
    return 0 if rec["delivered"] else 1


if __name__ == "__main__":
    sys.exit(main())
