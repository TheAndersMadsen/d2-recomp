#!/usr/bin/env python3
"""run_storm.py: build and run platform/host/storm_harness.c.

The harness runs the game's OWN Storm (MPQ) code and D2Common data-table
loaders natively (lifted 1.14b Game.exe, production loader, dispatcher and
adapter lanes) on the user's archives. Each file read through Storm is
compared byte for byte with runtime/src/mpq.c, in the same process. Each
table loader's records are checked against the compiled .bin and the
.txt in the archives. docs/reversing/STORM_HARNESS.md describes the method,
the minimal init and the addresses.

    python3 tools/recomp/run_storm.py                       # defaults
    python3 tools/recomp/run_storm.py --init fog --init storm --out build/storm-harness/r1
    python3 tools/recomp/run_storm.py --file 'data\\global\\excel\\armor.txt'

Outputs (all under --out, which must be under build/ and absent or empty):
obj/, storm_harness, boot_lanes.c, sandbox/ (guest C:\\ with reflinked
archives), dump/ (table + native file bytes; game-derived, stays in build/),
stdout.txt, stderr.txt, report.json.

Exit codes: 0 every comparison and check passed; 1 a mismatch, failed check
or blocker; 2 missing inputs or a bad --out; 3 build/link failure.
Python stdlib only.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import run_boot as rb  # noqa: E402  (lane discovery + lane table generator)

HARNESS_SRC = ROOT / "platform/host/storm_harness.c"
DEF_IMAGE = ROOT / "priv/game/1.14b/PC/Game.exe"
DEF_LIB = ROOT / "build/game/libgame114b.a"
DEF_DATA = ROOT / "build/boot-lead/data114b"
INSTALL = "Diablo II"

# D2Win's archive set and priorities (0x4f8160); flags 2 = no CD check.
DEF_ARCHIVES = (("d2data.mpq", 1000, 2), ("d2exp.mpq", 3000, 2),
                ("patch_d2.mpq", 5000, 2))
DEF_FILES = (
    "data\\global\\palette\\act1\\pal.dat",
    "data\\global\\palette\\act1\\Pal.PL2",
    "data\\global\\ui\\cursor\\ohand.dc6",
    "data\\global\\excel\\levels.bin",
    "data\\global\\excel\\Levels.txt",
    "data\\global\\excel\\compcode.bin",
    "data\\global\\excel\\CompCode.txt",
    "data\\local\\lng\\eng\\string.tbl",
    "data\\local\\lng\\eng\\expansionstring.tbl",
    "data\\local\\lng\\eng\\patchstring.tbl",
    "data\\global\\no_such_file.txt",
)
DEF_INITS = ("fog", "storm")

# name: (loader VA, pool register, table-pointer VA, count VA, record size)
TABLES = {
    "compcode": (0x6119E0, "edi", 0x963CEC, 0x963CF4, 4),
    "levels": (0x61C210, "ecx", 0x9648C8, 0x9648CC, 0x220),
}
TABLE_FILES = {
    "compcode": ("data\\global\\excel\\compcode.bin",
                 "data\\global\\excel\\CompCode.txt"),
    "levels": ("data\\global\\excel\\levels.bin",
               "data\\global\\excel\\Levels.txt"),
}
# Record bytes the loader legitimately rewrites after reading the .bin
# (levels: 0x61c210 recomputes the monster-list lengths at +0x33..+0x35 and
# clears/refills the +0x16e/+0x1be lists and their +0x1bc/+0x20c counts).
POSTPROCESSED = {
    "levels": ((0x33, 3), (0x16E, 0x50), (0x1BC, 2), (0x1BE, 0x50),
               (0x20C, 2)),
}
# Field checks against the .txt: column -> (offset, kind). Kinds: "str" is a
# NUL-padded string of `n` bytes, "u8"/"u16"/"u32" little-endian integers.
TXT_FIELDS = {
    "levels": {"Id": (0x0, "u8"), "Act": (0x3, "u8"),
               "MonLvl1": (0x10, "u16"), "MonLvl2": (0x12, "u16"),
               "MonLvl3": (0x14, "u16"),
               "LevelName": (0xF5, "str40"), "LevelWarp": (0x11D, "str40"),
               "EntryFile": (0x145, "str40")},
    "compcode": {},
}

CFLAGS = ["-std=c11", "-O1", "-g", "-fno-strict-aliasing", "-Wall", "-Wextra", "-Werror"]
RUNTIME_EXTRA = ("mpq.c",)


class InputError(Exception):
    pass


# --------------------------------------------------------------- build ----

def build(cc: str, out: Path, lib: Path, runtime_dir: Path, inc_dir: Path,
          src: Path = HARNESS_SRC, jobs: int = 1) -> dict:
    lanes = rb.discover_lanes(runtime_dir, inc_dir)
    objdir = out / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    (out / "boot_lanes.c").write_text(rb.gen_lanes_c(lanes))
    units = [(src, []), (out / "boot_lanes.c", [])]
    units += [(runtime_dir / n, []) for n in (*rb.RUNTIME, *RUNTIME_EXTRA)]
    units += [(Path(r["source"]), list(rb.RENAME)) for r in lanes
              if r["status"] == "linked"]
    rec = {"cc": cc, "flags": CFLAGS, "ok": False, "warnings": [],
           "errors": "", "lanes": [{k: r[k] for k in ("lane", "status", "function")}
                                   for r in lanes]}

    def compile_one(i_unit):
        i, (s, extra) = i_unit
        obj = objdir / f"{i:02d}_{s.stem}.o"
        argv = [cc, *CFLAGS, f"-I{inc_dir}", *extra, "-c", str(s), "-o", str(obj)]
        p = subprocess.run(["nice", "-n", "10", *argv], capture_output=True,
                           text=True)
        return s, obj, p

    objs = []
    with ThreadPoolExecutor(max_workers=max(1, jobs)) as ex:
        for s, obj, p in ex.map(compile_one, enumerate(units)):
            rec["warnings"] += [ln for ln in p.stderr.splitlines()
                                if "warning:" in ln]
            if p.returncode and not rec["errors"]:
                rec["errors"] = f"compile {s}: {p.stderr[-2000:]}"
            objs.append(str(obj))
    if rec["errors"]:
        return rec
    exe = out / "storm_harness"
    argv = [cc, *objs, str(lib), "-Wl,--wrap=f_00402040", "-lz", "-lbz2",
            "-lm", "-pthread", "-o", str(exe)]
    p = subprocess.run(["nice", "-n", "10", *argv], capture_output=True, text=True)
    rec["link_argv"] = argv
    if p.returncode:
        undef = sorted(set(re.findall(r"undefined reference to `([^']+)'", p.stderr)))
        rec["errors"] = "link: " + (f"undefined {undef}" if undef else p.stderr[-2000:])
        return rec
    rec.update(ok=True, exe=str(exe))
    return rec


# ------------------------------------------------------------- sandbox ----

def make_sandbox(root: Path, data: Path, archives) -> list[dict]:
    """Guest C:\\ with the user-profile folders and reflinked (copy-on-write)
    archives in C:\\Diablo II. Never links: guest writes cannot reach the
    source tree."""
    for d in rb.PROFILE_DIRS:
        (root / d).mkdir(parents=True, exist_ok=True)
    dest = root / INSTALL
    dest.mkdir(parents=True, exist_ok=True)
    rows = []
    extra = [f for f in ("D2.LNG",) if (data / f).is_file()]
    for name in [a[0] for a in archives] + extra:
        src = data / name
        if not src.is_file() or src.is_symlink():
            raise InputError(f"missing archive {src}")
        subprocess.run(["cp", "--reflink=auto", "--", str(src), str(dest / name)],
                       check=True)
        rows.append({"name": name, "size": src.stat().st_size, "source": str(src)})
    return rows


# --------------------------------------------------------------- parse ----

_KV = re.compile(r"(\w+)=(\S*)")


def parse_output(text: str) -> dict:
    res = {"lanes": [], "inits": [], "archives": [], "files": [], "filex": [],
           "tables": [], "imports": {}, "summary": None, "blocker": None,
           "last": [], "hook": None, "end": False, "warn": []}
    for line in text.splitlines():
        tag, _, rest = line.partition(" ")
        kv = dict(_KV.findall(rest))
        if tag == "LANE":
            res["lanes"].append(rest)
        elif tag == "HOOK":
            res["hook"] = kv
        elif tag == "INIT":
            res["inits"].append({"step": rest.split()[0], **kv})
        elif tag == "ARCHIVE":
            res["archives"].append({"path": rest.split(" api=")[0], **kv})
        elif tag in ("FILE", "FILEX"):
            name = rest.split(" ")[0]
            res["files" if tag == "FILE" else "filex"].append({"name": name, **kv})
        elif tag == "TABLE":
            res["tables"].append({"name": rest.split()[0], **kv})
        elif tag == "IMPORTS":
            parts = rest.split()
            if len(parts) == 3:
                res["imports"].setdefault(parts[0], {})[parts[1]] = int(parts[2])
        elif tag == "SUMMARY":
            res["summary"] = kv
        elif tag == "BLOCKER":
            res["blocker"] = {"line": rest, **kv}
        elif tag == "LAST":
            res["last"].append(rest)
        elif tag == "WARN":
            res["warn"].append(rest)
        elif tag == "END":
            res["end"] = True
    return res


# -------------------------------------------------------- table checks ----

def parse_txt(raw: bytes) -> tuple[list[str], list[list[str]]]:
    """D2 excel .txt: tab-separated, header row first. Returns (header, rows)
    without the 'Expansion' separator rows the compiler skips."""
    lines = raw.decode("latin-1").replace("\r\n", "\n").split("\n")
    header = lines[0].split("\t")
    rows = [ln.split("\t") for ln in lines[1:] if ln.strip("\t ")]
    rows = [r for r in rows if r[0] != "Expansion"]
    return header, rows


def _field(rec: bytes, off: int, kind: str):
    if kind.startswith("str"):
        n = int(kind[3:])
        return rec[off:off + n].split(b"\0")[0].decode("latin-1")
    size = {"u8": 1, "u16": 2, "u32": 4}[kind]
    return int.from_bytes(rec[off:off + size], "little")


def _in_ranges(off: int, ranges) -> bool:
    return any(a <= off < a + n for a, n in ranges)


def check_table(name: str, table: bytes, recsize: int, count: int,
                binraw: bytes | None, txtraw: bytes | None) -> dict:
    """Checks for one loaded table. `table` is the game's record array,
    `binraw`/`txtraw` the native mpq.c bytes of the .bin/.txt."""
    out = {"name": name, "count": count, "checks": [], "ok": True}

    def add(check, ok, **detail):
        out["checks"].append({"check": check, "ok": bool(ok), **detail})
        out["ok"] &= bool(ok)

    add("table-bytes", len(table) == count * recsize, bytes=len(table),
        expected=count * recsize)
    if binraw is not None:
        bcount = struct.unpack_from("<I", binraw)[0] if len(binraw) >= 4 else -1
        add("bin-count", bcount == count, bin_count=bcount)
        add("bin-size", len(binraw) == 4 + bcount * recsize, bin_bytes=len(binraw))
        body = binraw[4:4 + count * recsize]
        post = POSTPROCESSED.get(name, ())
        diff_off, diff_recs = set(), 0
        for i in range(min(count, len(body) // recsize)):
            a = table[i * recsize:(i + 1) * recsize]
            b = body[i * recsize:(i + 1) * recsize]
            if a == b:
                continue
            offs = [k for k in range(recsize) if a[k] != b[k]]
            unexpected = [k for k in offs if not _in_ranges(k, post)]
            if unexpected:
                diff_recs += 1
                diff_off.update(unexpected)
        add("bin-records", diff_recs == 0, records_with_unexpected_diffs=diff_recs,
            offsets=[hex(k) for k in sorted(diff_off)[:32]],
            ignored_postprocessed=[[hex(a), n] for a, n in post])
    if txtraw is not None and TXT_FIELDS.get(name):
        header, rows = parse_txt(txtraw)
        add("txt-rows", len(rows) == count, txt_rows=len(rows))
        col = {h: i for i, h in enumerate(header)}
        bad, checked = [], 0
        for field, (off, kind) in TXT_FIELDS[name].items():
            if field not in col:
                bad.append({"field": field, "error": "no such column"})
                continue
            for i, row in enumerate(rows[:count]):
                cell = row[col[field]] if col[field] < len(row) else ""
                want = cell if kind.startswith("str") else int(cell or 0)
                got = _field(table[i * recsize:(i + 1) * recsize], off, kind)
                checked += 1
                if got != want and len(bad) < 20:
                    bad.append({"field": field, "row": i, "txt": want, "game": got})
        add("txt-fields", not bad, fields=sorted(TXT_FIELDS[name]),
            values_checked=checked, mismatches=bad)
    return out


# ----------------------------------------------------------------- run ----

def confined_out(path: Path) -> Path:
    path = path.resolve() if path.is_absolute() else (ROOT / path).resolve()
    build_root = (ROOT / "build").resolve()
    if not rb.within(path, build_root) or path == build_root:
        raise InputError(f"--out must be inside build/: {path}")
    if path.exists() and any(path.iterdir()):
        raise InputError(f"--out exists and is not empty: {path}")
    path.mkdir(parents=True, exist_ok=True)
    return path


def harness_argv(exe: Path, image: Path, root: Path, dump: Path, archives,
                 files, inits, tables, timeout: int, api: str,
                 per_archive: bool) -> list[str]:
    cmd = [str(exe), "--image", str(image), "--root", str(root),
           "--module-path", f"C:\\{INSTALL}\\Game.exe", "--timeout", str(timeout),
           "--dump-dir", str(dump), "--archive-api", api]
    for step in inits:
        cmd += ["--init", step]
    for name, prio, flags in archives:
        cmd += ["--archive",
                f"{prio},{flags},C:\\{INSTALL}\\{name},{root / INSTALL / name}"]
    for f in files:
        cmd += ["--file", f]
    for t in tables:
        va, reg, ptr, cnt, rs = TABLES[t]
        cmd += ["--table", f"{t},{va:#x},{reg},{ptr:#x},{cnt:#x},{rs:#x}"]
    if not per_archive:
        cmd.append("--no-per-archive")
    return cmd


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--image", type=Path, default=DEF_IMAGE)
    ap.add_argument("--lib", type=Path, default=DEF_LIB)
    ap.add_argument("--data", type=Path, default=DEF_DATA,
                    help="directory with the 1.14b *.mpq files (+ D2.LNG)")
    ap.add_argument("--out", type=Path,
                    default=Path(f"build/storm-harness/run-{time.strftime('%Y%m%dT%H%M%S')}"))
    ap.add_argument("--cc", default=None)
    ap.add_argument("--jobs", type=int, default=1)
    ap.add_argument("--timeout", type=int, default=120)
    ap.add_argument("--init", action="append", default=None,
                    help="init step (none paths fog storm async), repeatable")
    ap.add_argument("--file", action="append", default=None)
    ap.add_argument("--table", action="append", default=None,
                    choices=sorted(TABLES))
    ap.add_argument("--no-tables", action="store_true")
    ap.add_argument("--archive", action="append", default=None,
                    help="NAME:PRIO[:FLAGS] (default: d2data/d2exp/patch_d2)")
    ap.add_argument("--archive-api", choices=("storm", "d2win"), default="storm")
    ap.add_argument("--no-per-archive", action="store_true")
    ap.add_argument("--runtime-dir", type=Path, default=ROOT / "runtime/src")
    ap.add_argument("--inc-dir", type=Path, default=ROOT / "runtime/include")
    ap.add_argument("--src", type=Path, default=HARNESS_SRC)
    a = ap.parse_args(argv)

    try:
        out = confined_out(a.out)
        for p, what in ((a.image, "image"), (a.lib, "library"), (a.src, "harness source")):
            if not p.is_file():
                raise InputError(f"missing {what}: {p}")
        archives = DEF_ARCHIVES
        if a.archive:
            archives = []
            for spec in a.archive:
                parts = spec.split(":")
                if len(parts) not in (2, 3) or not parts[1].isdigit():
                    raise InputError(f"bad --archive {spec}")
                archives.append((parts[0], int(parts[1]),
                                 int(parts[2]) if len(parts) == 3 else 2))
        files = tuple(a.file) if a.file else DEF_FILES
        inits = tuple(a.init) if a.init else DEF_INITS
        tables = () if a.no_tables else tuple(a.table or TABLES)
        files = tuple(dict.fromkeys(
            [*files, *[f for t in tables for f in TABLE_FILES[t]]]))
        root = out / "sandbox"
        install = make_sandbox(root, a.data, archives)
    except InputError as exc:
        print(f"run_storm: {exc}", file=sys.stderr)
        return 2

    cc = rb.find_cc(a.cc)
    rec = build(cc, out, a.lib, a.runtime_dir, a.inc_dir, a.src, a.jobs)
    report = {"status": None, "build": rec, "install": install,
              "archives": archives, "files": files, "inits": inits,
              "tables": tables}
    if not rec["ok"]:
        report["status"] = "build-failed"
        (out / "report.json").write_text(json.dumps(report, indent=1))
        print(f"run_storm: build failed: {rec['errors'][:400]}", file=sys.stderr)
        return 3

    dump = out / "dump"
    dump.mkdir()
    cmd = harness_argv(Path(rec["exe"]), a.image, root, dump, archives, files,
                       inits, tables, a.timeout, a.archive_api,
                       not a.no_per_archive)
    t0 = time.time()
    try:
        p = subprocess.run(cmd, capture_output=True, text=True,
                           timeout=a.timeout + 60)
        stdout, stderr, rc = p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired as exc:
        stdout = exc.stdout.decode(errors="replace") if isinstance(exc.stdout, bytes) else (exc.stdout or "")
        stderr = exc.stderr.decode(errors="replace") if isinstance(exc.stderr, bytes) else (exc.stderr or "")
        rc = None
    (out / "stdout.txt").write_text(stdout)
    (out / "stderr.txt").write_text(stderr)
    res = parse_output(stdout)
    report.update(cmd=cmd, rc=rc, seconds=round(time.time() - t0, 1), parsed=res)

    # Table checks against the native bytes of the .bin/.txt.
    native = {f["name"]: f.get("dump") for f in res["files"]}
    checks = []
    for t in res["tables"]:
        name = t["name"]
        dpath = t.get("dump", "-")
        if dpath in ("-", "write-failed") or not Path(dpath).is_file():
            checks.append({"name": name, "ok": False, "error": "no table dump"})
            continue
        binf, txtf = TABLE_FILES.get(name, (None, None))

        def load(f):
            d = native.get(f)
            return Path(d).read_bytes() if d and d != "-" and Path(d).is_file() else None
        checks.append(check_table(name, Path(dpath).read_bytes(),
                                  int(t["recsize"]), int(t["count"]),
                                  load(binf), load(txtf)))
    report["table_checks"] = checks

    files_ok = bool(res["files"]) and all(f.get("match") == "1"
                                          for f in res["files"] + res["filex"])
    ok = (rc == 0 and res["end"] and not res["blocker"] and files_ok
          and all(c["ok"] for c in checks) and len(checks) == len(tables))
    report["status"] = "pass" if ok else ("blocked" if res["blocker"] else "fail")
    (out / "report.json").write_text(json.dumps(report, indent=1))

    # Human summary.
    if res["hook"]:
        print(f"winmain hook reached after {res['hook'].get('crt_imports')} CRT imports")
    for i in res["inits"]:
        print(f"init {i['step']:<6} {i.get('va')} eax={i.get('eax')}")
    for ar in res["archives"]:
        print(f"archive {ar['path']} prio={ar.get('prio')} ok={ar.get('ok')} handle={ar.get('handle')}")
    for f in res["files"]:
        print(f"file {'MATCH' if f.get('match') == '1' else 'DIFF '} storm={f.get('storm'):<9} "
              f"size={f.get('size'):>8} crc={f.get('crc')} native={f.get('native')} {f['name']}")
    nx = len(res["filex"])
    mx = sum(f.get("match") == "1" for f in res["filex"])
    if nx:
        print(f"per-archive SFileOpenFileEx reads: {mx}/{nx} match")
    for c in checks:
        print(f"table {c['name']}: count={c.get('count')} "
              + " ".join(f"{k['check']}={'ok' if k['ok'] else 'FAIL'}" for k in c.get("checks", []))
              + (f" error={c['error']}" if "error" in c else ""))
    if res["blocker"]:
        print(f"BLOCKER {res['blocker']['line']}")
        for ln in res["last"][-8:]:
            print(f"  last {ln}")
    for ph in ("init", "archive", "file", "table"):
        imps = res["imports"].get(ph, {})
        if imps:
            print(f"imports[{ph}]: " + ", ".join(f"{k}={v}" for k, v in sorted(imps.items())))
    print(f"status: {report['status']} (rc={rc}) report: {out / 'report.json'}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
