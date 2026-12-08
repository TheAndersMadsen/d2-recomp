#!/usr/bin/env python3
r"""verify_cdkey_lifted.py — the recompiled 1.14d game reads the keys cdkey.py installs.

The oracle here is the lifted game itself: libgame114d.a (build/w94-100pct/
lift100/game/libgame114d.a, read-only) linked into the boot probe that
tools/recomp/run_boot.py builds. The game is booted offline to its main menu
in a sandbox install (C:\Diablo II\ staged from priv/game/1.14d) and driven
through the probe's live command stream (--input-fd: call / callf / read /
write). Nothing in the game's code is replaced or patched.

Modes:
  archive  (default, retail) cdkey.install() writes the three key files into
           copies of d2sfx.mpq and d2char.mpq inside the sandbox, with NO
           loose key files and NO D2.ini. Storm open mode stays 0; lifted
           0x5234d0 must load classic, expansion and owner from the archives,
           and cdkey.uninstall_archives() must restore both archives byte for
           byte.
  direct   legacy loose-file fallback (D2.ini [FILEIO] DIRECT=1), plus an
           optional control boot without D2.ini.

No network: --winsock offline is passed to the probe. Synthetic keys only.

  python3 tools/bnet/verify_cdkey_lifted.py [--work build/bnet/w95-keympq/lifted]
                                            [--lib LIB] [--exe PROBE] [--skip-build]
                                            [--mode archive|direct] [--keep-sandbox]
                                            [--json OUT]
"""

from __future__ import annotations

import argparse
import json
import os
import random
import re
import select
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "recomp"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import cdkey  # noqa: E402

try:
    import run_boot as rb  # tools/recomp/run_boot.py
except ImportError as exc:  # pragma: no cover
    rb = None
    _import_error = exc

DEF_LIB = os.path.join(ROOT, "build", "w94-100pct", "lift100", "game", "libgame114d.a")
DEF_WORK = os.path.join(ROOT, "build", "bnet", "w95-keympq", "lifted")
PLAN = "entry114d"
# scratch inside the main guest stack, far below ESP (the menu runs near
# 0x2FF000): the codec functions use a few hundred bytes of stack
TABLE_ADDR = 0x00280000
BUF_ADDR = 0x00281000
ENC_ADDR = 0x00282000
OWNER_TEXT = "SYNTHETIC-OWNER-NOT-A-KEY"


def build(work: str, lib: str) -> dict:
    """run_boot --no-run: compile the probe with the lifted library."""
    out = os.path.join(work, "boot")
    env = dict(os.environ)
    env.pop("D2R_WINSOCK_MODE", None)
    cmd = [sys.executable, os.path.join(ROOT, "tools", "recomp", "run_boot.py"),
           "--game-version", "1.14d", "--lib", lib, "--plan", PLAN,
           "--install-data", "auto", "--out", out, "--no-run",
           "--require-bound", "all", "--winsock", "offline"]
    with open(os.path.join(work, "build.log"), "w") as fh:
        p = subprocess.run(cmd, stdout=fh, stderr=subprocess.STDOUT, env=env)
    rep_path = os.path.join(out, "report.json")
    rep = json.load(open(rep_path)) if os.path.isfile(rep_path) else {}
    build_rec = rep.get("build") or {}
    if p.returncode != 0 or not build_rec.get("ok"):
        tail = open(os.path.join(work, "build.log")).read()[-1500:]
        raise RuntimeError(f"probe build failed (rc {p.returncode}):\n{tail}")
    return {"exe": build_rec["exe"], "report": rep_path}


class Checker:
    def __init__(self) -> None:
        self.rows: list[tuple[str, str, str]] = []
        self.failed = 0

    def check(self, name: str, ok: bool, detail: str = "") -> bool:
        self.rows.append((name, "PASS" if ok else "FAIL", detail))
        if not ok:
            self.failed += 1
        return ok

    def dump(self) -> None:
        w = max(len(r[0]) for r in self.rows) if self.rows else 10
        for name, verdict, detail in self.rows:
            print(f"{verdict} {name.ljust(w)} {detail}")


class Probe:
    """The built boot_probe with a live command pipe."""

    def __init__(self, exe: str, root: str, out: str, image: str, timeout: int = 240):
        if rb is None:
            raise RuntimeError(f"run_boot.py not importable: {_import_error}")
        os.makedirs(out, exist_ok=True)
        self.out = out
        self.lines: list[str] = []
        self.buf = b""
        paths_fd = os.open(os.path.join(out, f"{PLAN}.paths.txt"),
                           os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        frame_fd = os.open(os.path.join(out, f"{PLAN}.frame.ppm"),
                           os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        reglog_fd = os.open(os.path.join(out, f"{PLAN}.registry.txt"),
                            os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        self.err_path = os.path.join(out, f"{PLAN}.stderr.txt")
        self.err_fh = open(self.err_path, "w")
        shots = os.path.join(out, f"{PLAN}.shots")
        os.makedirs(shots, exist_ok=True)
        shot_fd = os.open(shots, os.O_RDONLY | os.O_DIRECTORY)
        self.shots = shots
        self.r, self.w = os.pipe()          # a FIFO-type fd: --input-fd needs one
        allow = [x for lane in (*rb.CENSUS_SPECULATIVE_LANES,) for x in ("--allow-unused", f"lane={lane}")]
        allow += [x for spec in rb.UNUSED_114B_ONLY for x in ("--allow-unused", spec)]
        cmd = [exe, "--image", image, "--entry", "0x682985", "--cmdline", "Game.exe -w -ns",
               "--root", root, "--timeout", str(timeout)]
        for reg in rb.INSTALL_REGISTRY:
            cmd += ["--reg", reg]
        cmd += ["--cwd", rb.INSTALL_GUEST, "--module-path", f"{rb.INSTALL_GUEST}\\Game.exe",
                *allow, "--require-bound", "all", "--winsock", "offline",
                "--frame-fd", str(frame_fd), "--paths-fd", str(paths_fd),
                "--reg-log-fd", str(reglog_fd), "--input-fd", str(self.r),
                "--shot-dir-fd", str(shot_fd)]
        self.cmd = cmd
        env = dict(os.environ)
        env.pop("D2R_WINSOCK_MODE", None)
        self.p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=self.err_fh,
                                  pass_fds=(frame_fd, paths_fd, reglog_fd, shot_fd, self.r),
                                  env=env)
        os.close(shot_fd)
        os.close(self.r)
        os.set_blocking(self.p.stdout.fileno(), False)
        self.t0 = time.time()

    def poll(self, seconds: float) -> list[str]:
        """Read stdout for up to `seconds`, returning complete lines."""
        got = []
        end = time.time() + seconds
        while True:
            wait = max(0.0, end - time.time())
            r, _, _ = select.select([self.p.stdout], [], [], min(wait, 0.25))
            if r:
                chunk = self.p.stdout.read()
                if chunk:
                    self.buf += chunk
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                s = line.decode("utf-8", "replace")
                got.append(s)
                self.lines.append(s)
            if self.p.poll() is not None and not r:
                break
            if time.time() >= end and not r:
                break
        return got

    def expect(self, prefixes: tuple[str, ...], seconds: float = 60.0) -> list[str]:
        out = []
        end = time.time() + seconds
        while time.time() < end:
            for ln in self.poll(0.5):
                if ln.startswith(prefixes):
                    out.append(ln)
            if out and self.idle():
                return out
            if self.p.poll() is not None:
                return out
        return out

    def idle(self) -> bool:
        return not select.select([self.p.stdout], [], [], 0.05)[0]

    def send(self, line: str) -> None:
        os.write(self.w, (line + "\n").encode())

    def read_mem(self, addr: int, n: int) -> bytes:
        out = bytearray()
        for off in range(0, n, 96):
            self.send(f"read {addr + off:#x} {min(96, n - off)}")
            for ln in self.expect(("MEM ", "MEM-ERR")):
                m = re.match(r"MEM addr=([0-9a-f]+) len=(\d+) hex=([0-9a-f]+)", ln)
                if m:
                    out += bytes.fromhex(m.group(3))
                elif ln.startswith("MEM-ERR"):
                    raise RuntimeError(ln)
        if len(out) < n:
            raise RuntimeError(f"read {addr:#x}+{n}: got {len(out)} bytes")
        return bytes(out[:n])

    def callf_first(self, addr: int, *args: int) -> int:
        """The first command after the menu wait: allow for the whole boot."""
        self.send("callf " + hex(addr) + "".join(f" {a:#x}" for a in args))
        end = time.time() + 180
        while time.time() < end:
            for ln in self.expect(("CALLGUESTF",), seconds=5.0):
                m = re.search(r"eax=([0-9a-f]+)", ln)
                if m:
                    return int(m.group(1), 16)
            if self.p.poll() is not None:
                break
        raise RuntimeError("no CALLGUESTF answer (menu wait)")

    def callf(self, addr: int, *args: int) -> int:
        self.send("callf " + hex(addr) + "".join(f" {a:#x}" for a in args))
        for ln in self.expect(("CALLGUESTF",)):
            m = re.search(r"eax=([0-9a-f]+)", ln)
            if m:
                return int(m.group(1), 16)
        raise RuntimeError("no CALLGUESTF answer")

    def call(self, addr: int, *args: int) -> int:
        self.send("call " + hex(addr) + "".join(f" {a:#x}" for a in args))
        for ln in self.expect(("CALLGUEST",)):
            m = re.search(r"eax=([0-9a-f]+)", ln)
            if m:
                return int(m.group(1), 16)
        raise RuntimeError("no CALLGUEST answer")

    def write_mem(self, addr: int, data: bytes) -> None:
        for off in range(0, len(data), 96):
            chunk = data[off:off + 96]
            self.send(f"write {addr + off:#x} {chunk.hex()}")
            got = self.expect(("MEMW ", "MEM-ERR", "FAIL"))
            if not any(ln.startswith("MEMW ") for ln in got):
                raise RuntimeError(f"write {addr + off:#x}: {got}")

    def finish(self) -> int:
        try:
            self.send("stop")
        except OSError:
            pass
        try:
            self.p.wait(timeout=60)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()
        os.close(self.w)
        self.err_fh.close()
        with open(os.path.join(self.out, f"{PLAN}.stdout.txt"), "w") as fh:
            fh.write("\n".join(self.lines) + "\n")
        return self.p.returncode


INI_NAME = "D2.ini"
INI_DIRECT = "[FILEIO]\nDIRECT=1\n"


def write_direct_ini(game_dir: str) -> str:
    """The game's own switch that lets its file layer see loose files while
    archives are open: [FILEIO] DIRECT in D2.ini next to Game.exe (table
    entry 47 at 0x705091, 0x405450 -> 0x405c30 -> 0x406870 -> 0x415f70)."""
    path = os.path.join(game_dir, INI_NAME)
    with open(path, "w") as fh:
        fh.write(INI_DIRECT)
    return path


def stage_loose(work: str, tag: str, classic: str, expansion: str, with_owner: bool,
                with_ini: bool) -> tuple[str, list[str]]:
    """A fresh sandbox install plus loose key files, carried in through a
    run_boot state directory (legacy non-retail mode)."""
    base = os.path.join(work, "run", tag)
    if os.path.isdir(base):
        shutil.rmtree(base)
    root = os.path.join(base, "sandbox", PLAN)
    state = os.path.join(base, "state")
    os.makedirs(root)
    guest_dir = os.path.join(state, "files", rb.INSTALL_SUBDIR)
    cdkey.install_loose(guest_dir, classic, expansion, OWNER_TEXT if with_owner else None)
    if with_ini:
        write_direct_ini(guest_dir)
    install_dir = rb.INSTALL_BASE_SRC
    rb.install_data(Path(root), Path(install_dir), Path(install_dir, "Game.exe"), Path(state))
    planted = sorted(os.path.relpath(os.path.join(dp, f), root)
                     for dp, _, fs in os.walk(os.path.join(root, rb.INSTALL_SUBDIR))
                     for f in fs if f in (cdkey.CLASSIC_FILE[-1], cdkey.OWNER_FILE[-1],
                                          cdkey.EXPANSION_FILE[-1], INI_NAME))
    return root, planted


def stage_archive(work: str, tag: str, classic: str, expansion: str,
                  with_owner: bool) -> tuple[str, str, dict]:
    """A fresh sandbox install with NO loose key files and NO D2.ini:
    cdkey.install() writes the keys into copies of d2sfx.mpq and d2char.mpq
    inside the sandbox."""
    base = os.path.join(work, "run", tag)
    if os.path.isdir(base):
        shutil.rmtree(base)
    root = os.path.join(base, "sandbox", PLAN)
    state = os.path.join(base, "state")
    os.makedirs(root)
    os.makedirs(state)
    install_dir = rb.INSTALL_BASE_SRC
    rb.install_data(Path(root), Path(install_dir), Path(install_dir, "Game.exe"), Path(state))
    game_dir = os.path.join(root, rb.INSTALL_SUBDIR)
    receipt = cdkey.install(game_dir, classic, expansion, OWNER_TEXT if with_owner else None)
    return root, game_dir, receipt


def boot_once(work: str, exe: str, tag: str, classic: str, expansion: str,
              with_owner: bool, mode: str, ck: Checker, codec: bool,
              keep_sandbox: bool = False) -> dict:
    """One offline boot of the recompiled game to its menu, then the checks.
    mode is 'archive', 'direct', or 'control'."""
    game_dir = None
    if mode == "archive":
        root, game_dir, receipt = stage_archive(work, tag, classic, expansion, with_owner)
        loose = sorted(
            os.path.relpath(os.path.join(dp, f), root)
            for dp, _, fs in os.walk(game_dir)
            for f in fs if f in (cdkey.CLASSIC_FILE[-1], cdkey.OWNER_FILE[-1],
                                 cdkey.EXPANSION_FILE[-1], INI_NAME)
        )
        ck.check(f"[{tag}] no loose key files and no D2.ini in sandbox",
                 not loose, "none" if not loose else ", ".join(loose))
        ck.check(f"[{tag}] d2sfx.mpq and d2char.mpq are real files (not symlinks)",
                 not os.path.islink(os.path.join(game_dir, cdkey.SFX_ARCHIVE)) and
                 not os.path.islink(os.path.join(game_dir, cdkey.CHAR_ARCHIVE)),
                 f"receipt archives={sorted(receipt['archives'])}")
    else:
        root, planted = stage_loose(work, tag, classic, expansion, with_owner,
                                    with_ini=(mode == "direct"))
        ck.check(f"[{tag}] files in the sandbox game folder", bool(planted), ", ".join(planted))

    p = Probe(exe, root, os.path.join(work, "run", tag, "out"),
              os.path.join(rb.INSTALL_BASE_SRC, "Game.exe"))
    info: dict = {"mode": mode}
    try:
        # the proven way to the menu; later commands queue behind this wait
        p.send("wait presents 300")
        ready = p.expect(("INPUT-STREAM ready",), seconds=90)
        time.sleep(15)
        before = p.callf_first(0x523AB0, 0)
        ck.check(f"[{tag}] recompiled game booted to its main menu offline",
                 p.p.poll() is None and bool(ready), f"{time.time() - p.t0:.0f} s")
        ck.check(f"[{tag}] no key loaded before 0x5234d0 runs", before == 0,
                 f"eax={before:#x}")
        info["storm_mode"] = int.from_bytes(p.read_mem(0x779058, 4), "little")
        info["archive_list"] = int.from_bytes(p.read_mem(0x70835C, 4), "little")

        # the game's own loader, on the sandbox game folder
        p.call(0x5234D0)
        p0 = p.callf(0x523AB0, 0)
        p1 = p.callf(0x523AB0, 1)
        p2 = p.callf(0x523AA0, 0)
        got = {}
        for name, ptr in (("classic", p0), ("expansion", p1), ("owner", p2)):
            got[name] = p.read_mem(ptr, 40).split(b"\0", 1)[0] if ptr else None
        info["pointers"] = [p0, p1, p2]
        info["loaded"] = {k: (v.decode("ascii", "replace") if v is not None else None)
                          for k, v in got.items()}
        if mode == "archive":
            ck.check(f"[{tag}] Storm open mode is 0 (no D2.ini, retail archive mode)",
                     info["storm_mode"] == 0 and info["archive_list"] != 0,
                     f"0x779058={info['storm_mode']} list={info['archive_list']:#x}")
            ck.check(f"[{tag}] lifted 0x5234d0 loaded classic key from d2sfx.mpq "
                     f"({cdkey.CLASSIC_FALLBACK})",
                     got["classic"] == classic.encode(), f"ptr={p0:#x}")
            ck.check(f"[{tag}] lifted 0x5234d0 loaded expansion key from d2char.mpq "
                     f"({cdkey.EXPANSION_ARCHIVE_PATH})",
                     got["expansion"] == expansion.encode(), f"ptr={p1:#x}")
            if with_owner:
                ck.check(f"[{tag}] lifted 0x5234d0 loaded owner string from d2sfx.mpq "
                         f"({cdkey.OWNER_FALLBACK})",
                         got["owner"] == OWNER_TEXT.encode(), f"ptr={p2:#x}")
        elif mode == "direct":
            ck.check(f"[{tag}] Storm open mode is 1 (D2.ini [FILEIO] DIRECT=1)",
                     info["storm_mode"] == 1, f"0x779058={info['storm_mode']}")
            ck.check(f"[{tag}] lifted 0x5234d0 loaded the classic key from font\\font.gid",
                     got["classic"] == classic.encode(), f"ptr={p0:#x}")
            ck.check(f"[{tag}] lifted 0x5234d0 loaded the expansion key from "
                     "data\\global\\chars\\am\\cof\\amblxbow.cof",
                     got["expansion"] == expansion.encode(), f"ptr={p1:#x}")
            if with_owner:
                ck.check(f"[{tag}] lifted 0x5234d0 loaded the slot-1 string from font\\font.clh",
                         got["owner"] == OWNER_TEXT.encode(), f"ptr={p2:#x}")
        else:
            # the control: loose files, no D2.ini -> the loader sees nothing
            ck.check(f"[{tag}] control: Storm open mode is 0 and lifted 0x5234d0 finds "
                     "no key file although they are in the game folder",
                     info["storm_mode"] == 0 and info["archive_list"] != 0 and
                     not any(got.values()), f"0x779058={info['storm_mode']} "
                     f"list={info['archive_list']:#x} ptrs={[hex(x) for x in (p0, p1, p2)]}")
        p.call(0x5239C0)                    # the game's own unload
        ck.check(f"[{tag}] lifted 0x5239c0 frees the classic slots", p.callf(0x523AB0, 0) == 0)

        if codec:
            # in memory: the lifted codec on bytes written into the guest
            table = cdkey.build_table()
            p.callf(0x522BC0, TABLE_ADDR, cdkey.TABLE_LEN)
            xtable = p.read_mem(TABLE_ADDR, cdkey.TABLE_LEN)
            ck.check(f"[{tag}] lifted 0x522bc0 table equals cdkey.build_table()", xtable == table)
            for key in (classic, expansion, "M" * 65):
                payload = cdkey.payload_for(key)
                mine = cdkey.encode(payload, table)
                p.write_mem(BUF_ADDR, mine)
                n = p.callf(0x522E10, BUF_ADDR, len(mine), TABLE_ADDR)
                back = p.read_mem(BUF_ADDR, len(payload))
                ck.check(f"[{tag}] lifted 0x522e10 decodes cdkey.encode({len(key)} chars) to the key",
                         n == len(payload) and back == payload, f"len={n}")
                size = cdkey.size_for(len(payload))
                p.write_mem(ENC_ADDR, payload.ljust(size - cdkey.TRAILER, b"\0")
                            + b"\0" * cdkey.TRAILER)
                p.callf(0x523060, ENC_ADDR, len(payload), size, TABLE_ADDR)
                xenc = p.read_mem(ENC_ADDR, size)
                ck.check(f"[{tag}] lifted 0x523060 output equals cdkey.encode({len(key)} chars)",
                         xenc == mine)
    finally:
        rc = p.finish()
        if mode == "archive" and game_dir is not None:
            try:
                cdkey.uninstall_archives(game_dir)
                ck.check(f"[{tag}] cdkey.uninstall_archives restores exact original SHA-256",
                         not os.path.exists(cdkey.receipt_path(game_dir)))
            except Exception as exc:
                ck.check(f"[{tag}] cdkey.uninstall_archives restores exact original SHA-256",
                         False, str(exc))
        if not keep_sandbox:
            sandbox_dir = os.path.join(work, "run", tag, "sandbox")
            if os.path.isdir(sandbox_dir):
                shutil.rmtree(sandbox_dir)
    info["probe_rc"] = rc
    info["stdout"] = os.path.join(p.out, f"{PLAN}.stdout.txt")
    info["paths"] = os.path.join(p.out, f"{PLAN}.paths.txt")
    return info


def run(work: str, lib: str, skip_build: bool, with_owner: bool = True,
        control: bool = True, mode: str = "archive", exe_override: str | None = None,
        keep_sandbox: bool = False) -> dict:
    t0 = time.time()
    ck = Checker()
    if exe_override:
        exe = exe_override
    elif skip_build:
        exe = os.path.join(work, "boot", "boot_probe")
    else:
        exe = build(work, lib)["exe"]
    if not os.path.isfile(exe):
        raise RuntimeError(f"no probe at {exe}; run without --skip-build")
    ck.check("build/probe linked with the lifted libgame114d.a", os.path.isfile(exe), exe)

    rng = random.Random(0x95CD)
    classic = cdkey.synthetic_key(cdkey.CLASSIC_LEN, rng)
    expansion = cdkey.synthetic_key(cdkey.EXPANSION_LEN, rng)
    info: dict = {"keys": {"classic": classic, "expansion": expansion}}
    if mode == "archive":
        info["archive"] = boot_once(work, exe, "archive", classic, expansion, with_owner,
                                    "archive", ck, codec=True, keep_sandbox=keep_sandbox)
    else:
        if control:
            info["control"] = boot_once(work, exe, "control", classic, expansion, with_owner,
                                        "control", ck, codec=False, keep_sandbox=keep_sandbox)
        info["direct"] = boot_once(work, exe, "direct", classic, expansion, with_owner,
                                   "direct", ck, codec=True, keep_sandbox=keep_sandbox)
    ck.dump()
    return {"rows": ck.rows, "failed": ck.failed, "runs": info,
            "seconds": round(time.time() - t0, 1)}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--work", default=DEF_WORK)
    ap.add_argument("--lib", default=DEF_LIB)
    ap.add_argument("--exe", help="use an already-built boot_probe binary")
    ap.add_argument("--skip-build", action="store_true")
    ap.add_argument("--mode", choices=("archive", "direct"), default="archive")
    ap.add_argument("--no-owner", action="store_true")
    ap.add_argument("--no-control", action="store_true",
                    help="with --mode direct, skip the boot without D2.ini")
    ap.add_argument("--keep-sandbox", action="store_true",
                    help="keep the ~1.9 GB staged sandbox after the run")
    ap.add_argument("--json", help="write the full report here")
    args = ap.parse_args(argv)
    if rb is None:
        print(f"verify_cdkey_lifted: run_boot.py not importable: {_import_error}", file=sys.stderr)
        return 2
    if not args.exe and not args.skip_build and not os.path.isfile(args.lib):
        print(f"verify_cdkey_lifted: no lifted library at {args.lib}", file=sys.stderr)
        return 2
    os.makedirs(args.work, exist_ok=True)
    rep = run(args.work, args.lib, args.skip_build, not args.no_owner, not args.no_control,
              mode=args.mode, exe_override=args.exe, keep_sandbox=args.keep_sandbox)
    print(f"{rep['failed']} failed  {rep['seconds']} s  logs " +
          ", ".join(v["stdout"] for v in rep["runs"].values() if isinstance(v, dict) and "stdout" in v))
    if args.json:
        with open(args.json, "w") as fh:
            json.dump(rep, fh, indent=1)
    return 1 if rep["failed"] else 0


if __name__ == "__main__":
    sys.exit(main())
