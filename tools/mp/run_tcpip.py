#!/usr/bin/env python3
"""Run HOST and JOIN boot_probe processes for a loopback TCP/IP session.

Each role gets its own run directory, reflinked sandbox with the documented
seed11 save bundle, live-input FIFO (control.fifo, held O_RDWR by this runner
so controller writes never block), shot directory and Winsock traffic log.
Drive a role with tools/mp/send.py and view shots with tools/mp/look.py.

Containment: by default the runner re-executes itself inside a fresh
unprivileged user+network namespace whose only interface is loopback, so no
socket can leave the machine even if the adapter allowlist were bypassed.
The adapter allowlist (D2R_WINSOCK_ALLOW, default 127.0.0.0/8) is the primary
control and logs every blocked connect/sendto/resolver/accept attempt.

Never overwrites originals: the probe, Game.exe and sandbox are per-role
copies; hashes of executable, image, input and every save file are recorded
before and after in manifest.json.
"""
import argparse
import errno
import hashlib
import json
import os
import shutil
import signal
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BASELINE = ROOT / "build/impl-walkfix/run1"
SEED_SAVES = ROOT / "build/impl-actexit/seed11/files/Diablo II/Save"
LANE = ROOT / "build/w80-tcpip"
DEFAULT_SCRIPT = "wait presents 300\nshot ready\nlog READY\n"
# Host-only address that exists solely on the isolated namespace's loopback
# interface. 1.14b's TCP/IP Options screen disables HOST GAME when the local
# address is exactly "127.0.0.1" (no network), so the host needs a
# non-loopback local address; this one has no route outside the namespace.
NETNS_ALIAS = "10.80.0.1"
NETNS_ALLOW = "127.0.0.0/8," + NETNS_ALIAS + "/32"
ROLES = ("host", "join")


def sha(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def tree_hashes(path: Path) -> dict:
    return {p.name: {"size": p.stat().st_size, "sha256": sha(p)}
            for p in sorted(path.iterdir()) if p.is_file()}


def utc() -> str:
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def write_json(path: Path, value) -> None:
    tmp = path.with_suffix(path.suffix + ".tmp")
    tmp.write_text(json.dumps(value, indent=2) + "\n")
    os.replace(tmp, path)


def netns_check() -> dict:
    """Prove this namespace has loopback only: an external UDP connect fails."""
    ifaces = sorted(name for _, name in socket.if_nameindex())
    addrs = subprocess.run(["ip", "-4", "-o", "addr", "show"], capture_output=True,
                           text=True).stdout.split("\n")
    probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        probe.connect(("192.0.2.1", 9))  # TEST-NET-1; never routed anyway
        external = "connected"
    except OSError as e:
        external = errno.errorcode.get(e.errno, str(e.errno))
    finally:
        probe.close()
    return {"interfaces": ifaces, "addresses": [a.split()[3] for a in addrs if a.strip()],
            "external_udp_connect": external}


def enter_netns(argv) -> None:
    """Re-exec inside unshare -rn; bring loopback up there."""
    if os.environ.get("D2R_MP_NETNS") == "1":
        subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
        subprocess.run(["ip", "addr", "add", NETNS_ALIAS + "/32", "dev", "lo"], check=True)
        return
    env = dict(os.environ, D2R_MP_NETNS="1")
    os.execvpe("unshare", ["unshare", "-rn", "--", sys.executable, "-I",
                           str(Path(__file__).resolve())] + argv, env)


def prepare_role(run: Path, role: str, args, script_text: str) -> dict:
    out = run / role
    (out / "shots").mkdir(parents=True)
    subprocess.run(["cp", "--reflink=always", "-a", str(BASELINE / "sandbox/entry"),
                    str(out / "sandbox")], check=True)
    subprocess.run(["cp", "--reflink=always", str(args.probe), str(out / "boot_probe")],
                   check=True)
    subprocess.run(["cp", "--reflink=always", str(BASELINE / "inputs/image/Game.exe"),
                    str(out / "Game.exe")], check=True)
    save = out / "sandbox/Diablo II/Save"
    for p in save.iterdir():
        p.unlink()
    for p in SEED_SAVES.iterdir():
        (save / p.name).write_bytes(p.read_bytes())
    (out / "input.txt").write_text(script_text)
    os.mkfifo(out / "control.fifo", 0o600)
    return {"dir": str(out)}


def launch_role(run: Path, role: str, args, env_base: dict):
    out = run / role
    argv = json.load(open(BASELINE / "report.json"))["runs"][0]["cmd"]
    argv[0] = str(out / "boot_probe")
    for opt, val in [("--image", out / "Game.exe"), ("--root", out / "sandbox"),
                     ("--input", out / "input.txt"), ("--timeout", args.timeout)]:
        argv[argv.index(opt) + 1] = str(val)
    control = os.open(out / "control.fifo", os.O_RDWR | os.O_NONBLOCK)
    fds = [control]
    argv += ["--input-fd", str(control)]
    for opt, dest in [("--frame-fd", "frame.ppm"), ("--paths-fd", "paths.txt"),
                      ("--reg-log-fd", "registry.txt"), ("--shot-dir-fd", "shots")]:
        if dest == "shots":
            fd = os.open(out / dest, os.O_RDONLY | os.O_DIRECTORY)
        else:
            fd = os.open(out / dest, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        fds.append(fd)
        argv[argv.index(opt) + 1] = str(fd)
    env = {k: v for k, v in env_base.items() if not k.startswith("D2R_WINSOCK")}
    if not args.legacy_probe:
        log = os.open(out / "winsock.jsonl",
                      os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_APPEND, 0o600)
        fds.append(log)
        argv += ["--winsock", args.winsock, "--winsock-log-fd", str(log)]
        env["D2R_WINSOCK_ALLOW"] = args.allow
    env["D2R_WINSOCK_MODE"] = args.winsock if not args.legacy_probe else "offline"
    manifest = {
        "role": role, "argv": argv,
        "env": {k: env[k] for k in sorted(env) if k.startswith("D2R_")},
        "source_report": str(BASELINE / "report.json"),
        "seed_saves": str(SEED_SAVES),
        "load": os.getloadavg(),
        "free_bytes": os.statvfs(out).f_bavail * os.statvfs(out).f_frsize,
        "sha256": {n: sha(out / n) for n in ("boot_probe", "Game.exe", "input.txt")},
        "source_sha256": {"boot_probe": sha(args.probe), "Game.exe":
                          sha(BASELINE / "inputs/image/Game.exe")},
        "save_before": tree_hashes(out / "sandbox/Diablo II/Save"),
    }
    stdout = open(out / "stdout.txt", "w")
    stderr = open(out / "stderr.txt", "w")
    proc = subprocess.Popen(argv, stdout=stdout, stderr=stderr, pass_fds=fds, env=env,
                            cwd=str(out))
    manifest.update(pid=proc.pid, started_utc=utc())
    write_json(out / "manifest.json", manifest)
    for fd in fds[1:]:
        os.close(fd)
    return proc, control, manifest, (stdout, stderr)


def main(argv=None) -> int:
    raw = sys.argv[1:] if argv is None else argv
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("name", help="new run directory under build/w80-tcpip/")
    ap.add_argument("--roles", default="host,join")
    ap.add_argument("--winsock", choices=("real", "offline"), default="real")
    ap.add_argument("--allow", default=None,
                    help=f"egress allowlist (default {NETNS_ALLOW} in the namespace, "
                         "else 127.0.0.0/8)")
    ap.add_argument("--timeout", type=int, default=900, help="guest watchdog seconds")
    ap.add_argument("--probe", type=Path, default=LANE / "boot_probe")
    ap.add_argument("--legacy-probe", action="store_true",
                    help="probe without --winsock flags (offline exploration only)")
    ap.add_argument("--script", action="append", default=[], metavar="ROLE=FILE")
    ap.add_argument("--stagger", type=float, default=0.0,
                    help="seconds between role launches")
    ap.add_argument("--no-netns", action="store_true",
                    help="skip the loopback-only namespace (adapter allowlist only)")
    args = ap.parse_args(raw)
    roles = [r for r in args.roles.split(",") if r]
    if not roles or any(r not in ROLES for r in roles) or len(set(roles)) != len(roles):
        ap.error("--roles must be host, join or host,join")
    if args.legacy_probe and args.winsock == "real":
        ap.error("--legacy-probe has no allowlist; real Winsock is refused")
    run = LANE / args.name
    if args.allow is None:
        args.allow = "127.0.0.0/8" if args.no_netns else NETNS_ALLOW
    if not args.no_netns:
        enter_netns(raw)
    run.mkdir(parents=True, exist_ok=False)
    scripts = {}
    for spec in args.script:
        role, _, path = spec.partition("=")
        if role not in roles or not path:
            ap.error(f"bad --script {spec}")
        scripts[role] = Path(path).read_text()
    top = {"name": args.name, "roles": roles, "winsock": args.winsock,
           "allow": args.allow, "timeout": args.timeout, "probe": str(args.probe),
           "legacy_probe": args.legacy_probe, "netns": not args.no_netns,
           "runner_sha256": sha(Path(__file__).resolve()),
           "created_utc": utc(), "runner_pid": os.getpid()}
    if not args.no_netns:
        top["netns_check"] = netns_check()
        if top["netns_check"]["external_udp_connect"] == "connected":
            print("FAIL network namespace has an external route", file=sys.stderr)
            return 1
    for role in roles:
        prepare_role(run, role, args, scripts.get(role, DEFAULT_SCRIPT))
    write_json(run / "run.json", top)
    procs = {}
    for i, role in enumerate(roles):
        if i and args.stagger:
            time.sleep(args.stagger)
        procs[role] = launch_role(run, role, args, dict(os.environ))
    top["pids"] = {r: p[0].pid for r, p in procs.items()}
    write_json(run / "run.json", top)
    print(json.dumps({"run": str(run), "pids": top["pids"]}), flush=True)
    stop = {"flag": False}
    signal.signal(signal.SIGTERM, lambda *_: stop.__setitem__("flag", True))
    start = time.monotonic()
    ceiling = args.timeout + 60
    while any(p[0].poll() is None for p in procs.values()):
        if stop["flag"] or time.monotonic() - start > ceiling:
            for p in procs.values():
                if p[0].poll() is None:
                    p[0].kill()
            break
        time.sleep(0.5)
    for role, (proc, control, manifest, files) in procs.items():
        proc.wait()
        os.close(control)
        for f in files:
            f.close()
        out = run / role
        manifest.update(returncode=proc.returncode, ended_utc=utc(),
                        elapsed=round(time.monotonic() - start, 3),
                        sha256_after={n: sha(out / n) for n in
                                      ("boot_probe", "Game.exe", "input.txt")},
                        save_after=tree_hashes(out / "sandbox/Diablo II/Save"),
                        shots=tree_hashes(out / "shots"))
        write_json(out / "manifest.json", manifest)
    top["ended_utc"] = utc()
    top["returncodes"] = {r: p[0].returncode for r, p in procs.items()}
    write_json(run / "run.json", top)
    if not args.legacy_probe:
        analyze = Path(__file__).resolve().parent / "wslog.py"
        res = subprocess.run([sys.executable, "-I", str(analyze), str(run)],
                             capture_output=True, text=True)
        (run / "analysis.log").write_text(res.stdout + res.stderr)
        top["analysis_rc"] = res.returncode
        write_json(run / "run.json", top)
    print(json.dumps({"run": str(run), "returncodes": top["returncodes"]}), flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
