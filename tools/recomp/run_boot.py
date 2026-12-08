#!/usr/bin/env python3
"""run_boot.py — build and run the native startup probe (platform/host/boot_probe.c).

    python3 tools/recomp/run_boot.py                  # cookie + entry plans
    python3 tools/recomp/run_boot.py --plan entry --timeout 60 --trace
    python3 tools/recomp/run_boot.py --no-run         # build + preflight only

What it does (docs/reversing/BOOT_RUNNER.md):

  1. checks the inputs (Game.exe, build/game/libgame114b.a, contracts,
     BOOT metadata) and reports missing ones instead of guessing;
  2. freezes every input into <out>/inputs/ (one read per file: the bytes
     hashed are the bytes copied) and builds and runs ONLY from that copy;
  3. discovers the import adapter lanes in the frozen copy —
     <lane>_adapters.c exporting `int|void d2r_register_<lane>(void |
     d2r_memory *)` — and records each as linked, absent or unsupported
     (never replaced by a silent stub);
  4. compiles boot_probe.c + generated boot_lanes.c + the production
     runtime (dispatch, cpu, address_space, pe_image, winshim, user32shim)
     + the linked lanes (with d2r_register_shim interposed for call
     tracing) against the frozen lifted library, with compiler depfiles;
     every dependency the compiler read must be a frozen input;
  5. runs each plan (a guest entry point under the bring-up command line
     `Game.exe -w -ns`, a fresh per-plan sandbox) and annotates the
     probe's output with BOOT.md stages from metadata/boot/boot_path.toml
     + required_imports.txt: the first blocker, the stage of the blocking
     import, a lower bound on stage progress, and per-stage counts of
     unbound required imports.

Provenance: several agents edit this tree concurrently. The measured
binary is built from the frozen copy, so its inputs are exactly the
hashed bytes. After the runs every live input is hashed again; any
difference marks the live tree unstable and the measurements PENDING for
the live tree. The first BLOCKER line of a plan is the authoritative
blocker; later ones never replace it.

All outputs go under build/ (default build/claude-wave4/boot_runner/).
Runner-owned outputs are removed at the start of every run.
Exit: 0 runner worked (a recorded blocker is a result, not a runner
failure), 1 --strict and not every strict condition held (see
report.json "strict"), 2 missing inputs or bad paths, 3 build failure.

Stdlib only.
"""
from __future__ import annotations

import argparse
import contextlib
from contextlib import contextmanager
import stat
import hashlib
import json
import os
import re
import shutil
import shlex
import subprocess
import sys
import tomllib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

LANES = ("kernel32_memory", "kernel32_process", "kernel32_files",
         "kernel32_sync", "kernel32_text", "advapi", "user32", "gdi32",
         "misc")
RUNTIME = ("dispatch.c", "cpu.c", "address_space.c", "pe_image.c",
           "winshim.c", "user32shim.c", "d2gfx_driver.c", "palette.c",
           "raster.c", "font_raster.c", "font_tbl.c", "dc6.c", "tbl.c")
PLANS = {
    # BOOT.md §1: the entry's first call — 5 KERNEL32 imports, /GS cookie.
    "cookie": {"entry": 0x68E662, "why": "__security_init_cookie (CRT entry's first call)"},
    # BOOT.md §1/§2: process entry → __tmainCRTStartup → WinMain → menu.
    "entry": {"entry": 0x6854F2, "why": "process entry 0x6854F2 (CRT → WinMain)"},
}
PLANS_114D = {
    # 1.14d Game.exe (631066c1...): entry 0x682985, __security_init_cookie 0x68c8a5.
    "cookie": {"entry": 0x68C8A5, "why": "__security_init_cookie (1.14d CRT entry's first call)"},
    "entry": {"entry": 0x682985, "why": "process entry 0x682985 (1.14d CRT → WinMain)"},
}
NAMED_PLANS_114D = {
    "cookie114d": PLANS_114D["cookie"],
    "entry114d": PLANS_114D["entry"],
}
PLANS_BY_VERSION = {"1.14b": PLANS, "1.14d": PLANS_114D}
DEF_CMDLINE = "Game.exe -w -ns"
DEF_IMAGE = ROOT / "priv/game/1.14b/PC/Game.exe"
DEF_IMAGE_114D = ROOT / "priv/game/1.14d/Game.exe"
DEF_LIB = ROOT / "build/game/libgame114b.a"
DEF_OUT = ROOT / "build/claude-wave4/boot_runner"
DEF_TOML = ROOT / "metadata/boot/boot_path.toml"
DEF_TOML_114D = ROOT / "metadata/boot/boot_path_114d.toml"
DEF_REQUIRED = ROOT / "metadata/boot/required_imports.txt"
DEF_REQUIRED_114D = ROOT / "metadata/boot/required_imports_114d.txt"
PROBE_SRC = ROOT / "platform/host/boot_probe.c"
# Host modules the probe always links, next to PROBE_SRC: the game-state
# reader and selected-unit override behind its `snap` and `target` commands.
PROBE_UNITS = ("game_control.c",)
# Opt-in pre-entry composition only. No SDL output is opened by this mode.
MEDIA_SOURCES = (
    "platform/host/game_media_session.c", "platform/host/game_runtime.c",
    "platform/host/game_runtime_session.c", "platform/host/game_audio_binding.c",
    "platform/host/game_session.c", "platform/host/user32_host_input.c",
    "platform/host/sdl_input.c", "platform/host/sdl_audio.c",
    "platform/apple/apple_session.c", "platform/apple/apple_audio.c",
    "platform/apple/apple_lifecycle.c", "platform/apple/apple_user32_input.c",
    "platform/apple/apple_controls.c", "runtime/src/dsound_adapters.c",
    "runtime/src/mixer.c",
)
CFLAGS = ["-std=c11", "-O1", "-g", "-fno-strict-aliasing", "-Wall", "-Wextra"]
SAN_FLAGS = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-fno-omit-frame-pointer"]
# Pinned for sanitized probe runs; inherited *SAN_OPTIONS (which could
# carry suppressions) are dropped. allow_user_segv_handler keeps the
# probe's own first-blocker handlers authoritative.
SAN_ENV = {
    "ASAN_OPTIONS": "detect_leaks=1:halt_on_error=1:abort_on_error=0:"
                    "allow_user_segv_handler=1:exitcode=23",
    "LSAN_OPTIONS": "exitcode=23",
    "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1",
}
SAN_MARKERS = {
    "asan": re.compile(r"ERROR: AddressSanitizer"),
    "lsan": re.compile(r"ERROR: LeakSanitizer|LeakSanitizer has encountered a fatal error"),
    "ubsan": re.compile(r"runtime error:|ERROR: UndefinedBehaviorSanitizer"),
    "other": re.compile(r"ERROR: (?:Thread|Memory)Sanitizer"),
}
RENAME = ["-Dd2r_register_shim=d2r_boot_traced_register_shim",
          "-Dd2r_register_shim_ordinal=d2r_boot_traced_register_shim_ordinal",
          "-Dd2r_register_shim_ex=d2r_boot_traced_register_shim_ex",
          "-Dd2r_register_shim_ordinal_ex=d2r_boot_traced_register_shim_ordinal_ex"]
# Census lanes that register beyond the loaded 1.14b IAT by design
# (docs/fleet/IMPORT_CENSUS.md: kernel32_w and kernel32_rsrc cover rows the
# census classifies MISSING, user32_text states neither image imports its
# text APIs, win32_114d provides 1.14d-only IAT shims, and the winsock lane's
# full table is what real mode's rc==want ordering check verifies) —
# boot_probe's load-time unused-registration enforcement (HLE_AUDIT rule 2)
# waives these lanes by default; --allow-unused adds more.
CENSUS_SPECULATIVE_LANES = ("kernel32_rsrc", "kernel32_w", "user32_text",
                            "win32_114d", "winsock")
DEFAULT_ALLOW_UNUSED = tuple(f"lane={lane}"
                             for lane in CENSUS_SPECULATIVE_LANES)
# 1.14b-only IAT imports registered by default adapter lanes that 1.14d Game.exe
# does not import; waived only under --game-version 1.14d (still printed as
# 'UNUSED ... allowed').
UNUSED_114B_ONLY = ("KERNEL32!GetProfileStringA",
                    "USER32!RegisterWindowMessageA")
# The probe's exit code for each BLOCKER kind (boot_probe.c header).
BLOCKER_RC = {"cpu-trap": 3, "memory-trap": 3, "timeout": 4, "signal": 5}
# Top-level runner outputs, removed at the start of every run.
OWNED_OUT = ("obj", "inputs", "sandbox", "boot_lanes.c", "boot_probe",
             "preflight.stdout.txt", "report.json")
OWNED_OUT_GLOBS = ("*.stdout.txt", "*.stderr.txt", "*.trace.txt",
                   "*.frame.ppm", "*.paths.txt", "*.registry.txt", "*.shots",
                   "*.winsock.jsonl")


class InputError(Exception):
    pass


def within(path: Path, root: Path) -> bool:
    return path == root or root in path.parents


def under_build(path: Path) -> Path:
    p = Path(os.path.abspath(path))
    build = (ROOT / "build").resolve()
    if not within(p, build):
        raise InputError(f"output {path} is not under {build} (FLEET rule 3)")
    with confined_dir(p, create=True):
        pass
    return p


# ------------------------------------------------------------ provenance ----

def file_digest(path: Path):
    """{"size", "sha256"} of one file, or "missing" if it cannot be read."""
    h = hashlib.sha256()
    size = 0
    try:
        with open(path, "rb") as f:
            while True:
                chunk = f.read(1 << 20)
                if not chunk:
                    break
                h.update(chunk)
                size += len(chunk)
    except OSError:
        return "missing"
    return {"size": size, "sha256": h.hexdigest()}


def snapshot(paths) -> dict:
    """{path: digest} for a list of files."""
    return {str(p): file_digest(Path(p)) for p in paths}


def snapshot_changes(before: dict, after: dict) -> list:
    """Paths whose digest differs between two snapshots (both directions)."""
    return sorted(k for k in set(before) | set(after)
                  if before.get(k) != after.get(k))


class Frozen:
    """Private immutable copies of the build/run inputs under <out>/inputs.

    Each file is read once; the digest recorded is of exactly the bytes
    written to the copy, and the build and runs use only the copies. A
    live directory maps to one frozen directory, so quoted includes and
    -I lookups resolve inside the copy the same way they would live."""

    def __init__(self, root: Path):
        self.root = root
        self.dirs: dict[str, Path] = {}
        self.by_frozen: dict[str, dict] = {}

    def dir_for(self, live_dir: Path) -> Path:
        key = str(live_dir.resolve())
        if key not in self.dirs:
            self.dirs[key] = self.root / f"d{len(self.dirs):02d}_{live_dir.name}"
        return self.dirs[key]

    def add(self, live: Path, role: str, dest: Path | None = None) -> Path:
        live = Path(live)
        dst = dest or self.dir_for(live.parent) / live.name
        if str(dst) in self.by_frozen:
            return dst
        try:
            data = live.read_bytes()
        except OSError as exc:
            raise InputError(f"input {live} unreadable while freezing: {exc}")
        write_confined(self.root.parent, dst, data, mode=0o444)
        self.by_frozen[str(dst)] = {
            "live": str(live), "frozen": str(dst.relative_to(self.root.parent)),
            "role": role, "size": len(data),
            "sha256": hashlib.sha256(data).hexdigest(), "compiled": False}
        return dst

    def add_tree(self, live_dir: Path, pattern: str, role: str) -> Path:
        """Freeze every `pattern` file under live_dir (recursively)."""
        base = self.dir_for(live_dir)
        if live_dir.is_dir():
            for p in sorted(live_dir.rglob(pattern)):
                if p.is_file():
                    self.add(p, role, base / p.relative_to(live_dir))
        with confined_dir(base, create=True):
            pass
        return base

    def record(self, path: Path) -> dict | None:
        return self.by_frozen.get(str(Path(path)))


def parse_depfile(text: str) -> list[str]:
    """Prerequisites of the first rule of a make-style depfile (-MMD)."""
    text = text.replace("\\\n", " ")
    rule = text.split("\n\n", 1)[0]
    m = re.search(r":(?:\s|$)", rule)
    if not m:
        return []
    body = rule[m.end():]
    deps, cur, i = [], "", 0
    while i < len(body):
        ch = body[i]
        if ch == "\\" and i + 1 < len(body) and body[i + 1] in " #":
            cur += body[i + 1]
            i += 2
            continue
        if ch.isspace():
            if cur:
                deps.append(cur)
            cur = ""
        else:
            cur += ch
        i += 1
    if cur:
        deps.append(cur)
    return deps


def compiler_identity(cc: str) -> dict:
    real = Path(cc).resolve()
    ident = {"path": cc, "resolved": str(real), "driver": file_digest(real)}
    for key, flag in (("version", "--version"), ("machine", "-dumpmachine")):
        try:
            p = subprocess.run([cc, flag], capture_output=True, text=True,
                               timeout=30)
            ident[key] = (p.stdout.strip().splitlines() or ["?"])[0]
        except (OSError, subprocess.TimeoutExpired):
            ident[key] = "unavailable"
    return ident


# ------------------------------------------------------------ outputs ------

def clear_owned_outputs(out: Path) -> list:
    """Remove the runner's own outputs from a previous run (symlinks are
    unlinked, never followed). Other files under --out are left alone."""
    removed = []
    names = set(OWNED_OUT)
    for g in OWNED_OUT_GLOBS:
        names |= {p.name for p in out.glob(g)}
    with confined_dir(out) as parent:
        for name in sorted(names):
            try:
                st = os.stat(name, dir_fd=parent, follow_symlinks=False)
            except FileNotFoundError:
                continue
            if stat.S_ISDIR(st.st_mode):
                shutil.rmtree(name, dir_fd=parent)
            else:
                os.unlink(name, dir_fd=parent)
            removed.append(name)
    return removed


def tree_state(out: Path) -> dict:
    """{relative path: (inode, mtime_ns, size)} of every entry under out,
    symlinks included and never followed."""
    st = {}
    for dirpath, dirnames, filenames in os.walk(out, followlinks=False):
        for name in dirnames + filenames:
            p = Path(dirpath) / name
            try:
                s = p.lstat()
            except OSError:
                continue
            st[str(p.relative_to(out))] = (s.st_ino, s.st_mtime_ns, s.st_size)
    return st


def find_escapes(top: Path) -> list:
    """Every symlink under top (never followed) resolving outside it."""
    esc = []
    for dirpath, dirnames, filenames in os.walk(top, followlinks=False):
        for name in dirnames + filenames:
            p = Path(dirpath) / name
            if p.is_symlink() and not within(p.resolve(), top):
                esc.append({"path": str(p), "target": os.readlink(p)})
    return esc


def scan_confinement(out: Path, before: dict, extra_roots=()) -> dict:
    """Artifacts this run created or changed under out, plus every symlink
    under out (or an explicit sandbox) that resolves outside it — a
    confinement failure."""
    arts, preexisting = [], 0
    escapes = find_escapes(out)
    for r in extra_roots:
        escapes += find_escapes(r)
    frozen_files, frozen_bytes = 0, 0
    after = tree_state(out)
    for rel, key in sorted(after.items()):
        p = out / rel
        if p.is_symlink() or not p.is_file():
            continue
        if before.get(rel) == key:
            preexisting += 1
            continue
        if rel.split(os.sep, 1)[0] == "inputs":
            frozen_files += 1
            frozen_bytes += key[2]
            continue
        if rel != "report.json":
            arts.append({"path": rel, "size": key[2]})
    return {"out": str(out), "under_build": True, "ok": not escapes,
            "artifacts": arts, "frozen_inputs": {"files": frozen_files,
                                                 "bytes": frozen_bytes},
            "preexisting_untouched": preexisting, "escapes": escapes}


@contextmanager
def confined_dir(path: Path, create=False):
    """Walk absolute components with openat/O_NOFOLLOW, holding the directory.

    Never resolve away links before opening. An opened descriptor, rather
    than a previously checked pathname, anchors each subsequent operation.
    """
    path = Path(os.path.abspath(path))
    fd = os.open("/", os.O_RDONLY | os.O_DIRECTORY)
    try:
        for part in path.parts[1:]:
            if create:
                try:
                    os.mkdir(part, 0o700, dir_fd=fd)
                except FileExistsError:
                    pass
            nxt = os.open(part, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW,
                          dir_fd=fd)
            os.close(fd)
            fd = nxt
            if not stat.S_ISDIR(os.fstat(fd).st_mode):
                raise InputError(f"not a directory: {path}")
        yield fd
    except OSError as exc:
        raise InputError(f"unsafe artifact directory {path}: {exc}") from exc
    finally:
        os.close(fd)


@contextmanager
def artifact_fd(out: Path, path: Path, exclusive=False):
    """Open without truncation, then verify the actual object before writing.

    Reject hard links, FIFOs/devices and symlinks. Compiler subprocesses use
    inherited descriptor paths, so they cannot reopen an unvalidated leaf.
    """
    out, path = Path(os.path.abspath(out)), Path(os.path.abspath(path))
    if not within(path, out) or path == out:
        raise InputError(f"refusing to write {path}: outside {out}")
    with confined_dir(path.parent, create=True) as parent:
        fd = None
        try:
            flags = os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW | os.O_NONBLOCK
            if exclusive:
                flags |= os.O_EXCL
            fd = os.open(path.name, flags, 0o600, dir_fd=parent)
            st = os.fstat(fd)
            leaf = os.stat(path.name, dir_fd=parent, follow_symlinks=False)
            if (not stat.S_ISREG(st.st_mode) or st.st_nlink != 1 or
                    (st.st_dev, st.st_ino) != (leaf.st_dev, leaf.st_ino)):
                raise InputError(f"unsafe artifact object: {path}")
            os.ftruncate(fd, 0)
            yield fd
            final = os.stat(path.name, dir_fd=parent, follow_symlinks=False)
            current = os.fstat(fd)
            if (current.st_nlink != 1 or
                    (current.st_dev, current.st_ino) != (final.st_dev, final.st_ino)):
                raise InputError(f"artifact replaced during write: {path}")
        except OSError as exc:
            raise InputError(f"unsafe artifact {path}: {exc}") from exc
        finally:
            if fd is not None:
                os.close(fd)


def write_confined(out: Path, path: Path, text: str | bytes, mode=0o600) -> None:
    data = text.encode() if isinstance(text, str) else text
    with artifact_fd(out, path) as fd:
        with os.fdopen(os.dup(fd), "wb") as f:
            f.write(data)
        os.fchmod(fd, mode)


def fd_path(fd: int) -> str:
    # Both Linux and macOS expose inherited descriptors here.
    return f"/dev/fd/{fd}"


# ---------------------------------------------------------------- lanes ----

_DECL = re.compile(r"^\s*(int|void)\s+(d2r_register_\w+)\s*\(\s*([^)]*?)\s*\)\s*[;{]",
                   re.M)


def register_decls(text: str) -> dict:
    """{function: (ret, raw params)} for every d2r_register_* declared or
    defined at line start (d2r_register_shim* excluded)."""
    out = {}
    for ret, fn, params in _DECL.findall(text):
        if not fn.startswith("d2r_register_shim"):
            out.setdefault(fn, (ret, " ".join(params.split())))
    return out


def classify_params(params: str):
    """'void' | 'mem' | None (unsupported: never guessed)."""
    if params == "void":
        return "void"
    if re.fullmatch(r"d2r_memory\s*\*\s*\w*", params):
        return "mem"
    return None


def discover_lanes(src_dir: Path, inc_dir: Path, lanes=LANES) -> list[dict]:
    """Expected lanes first (absent ones reported), then any other
    <src_dir>/<lane>_adapters.c found. The lane's register function is
    d2r_register_<lane> (or d2r_register_<lane>s) declared in
    <inc>/d2r/<lane>_adapters.h, else in the source. Every other
    d2r_register_* it declares is listed with its signature."""
    found = sorted(p.name[:-len("_adapters.c")]
                   for p in src_dir.glob("*_adapters.c")) if src_dir.is_dir() else []
    out = []
    for lane in [*lanes, *[f for f in found if f not in lanes]]:
        row = {"lane": lane, "expected": lane in lanes, "source": None,
               "header": None, "function": None, "status": "absent",
               "ret": None, "param": None, "other_register_functions": [],
               "other_register_signatures": {}}
        src = src_dir / f"{lane}_adapters.c"
        hdr = inc_dir / "d2r" / f"{lane}_adapters.h"
        if hdr.is_file():
            row["header"] = str(hdr)
        if not src.is_file():
            if row["header"]:
                row["status"] = "header-only"
            out.append(row)
            continue
        row["source"] = str(src)
        decls = register_decls(hdr.read_text(errors="replace")) if row["header"] else {}
        if not decls:
            decls = register_decls(src.read_text(errors="replace"))
        fn = next((f for f in (f"d2r_register_{lane}", f"d2r_register_{lane}s")
                   if f in decls), None)
        row["other_register_functions"] = sorted(f for f in decls if f != fn)
        row["other_register_signatures"] = {
            f: f"{decls[f][0]} {f}({decls[f][1]})"
            for f in row["other_register_functions"]}
        row["_decls"] = decls
        if not fn:
            row["status"] = "no-register-function"
        else:
            ret, params = decls[fn]
            kind = classify_params(params)
            row["function"] = fn
            if kind is None:
                row.update(status="unsupported-signature", param=params)
            else:
                row.update(status="linked", ret=ret, param=kind)
        out.append(row)
    return out


def registrar_calls(lanes: list[dict], requested) -> tuple[list, list]:
    """(extra registrar calls, gaps). A lane's other d2r_register_*
    functions are called only on explicit request (--call-registrar) and
    only with a void or d2r_memory * signature; everything else is a
    reported gap, never guessed."""
    calls, gaps, seen = [], [], set()
    for r in lanes:
        decls = r.get("_decls", {})
        for fn in r["other_register_functions"]:
            ret, params = decls[fn]
            kind = classify_params(params)
            sig = r["other_register_signatures"][fn]
            if fn in requested and kind and r["status"] == "linked":
                calls.append({"lane": r["lane"], "function": fn, "ret": ret,
                              "param": kind, "signature": sig})
                seen.add(fn)
            elif fn in requested:
                why = (f"lane status {r['status']}" if kind else
                       "it needs caller-supplied arguments; never guessed")
                raise InputError(f"--call-registrar {fn}: {sig} in lane "
                                 f"{r['lane']} is not callable: {why}")
            else:
                why = ("not requested (--call-registrar); the probe calls only "
                       "each lane's primary registrar" if kind else
                       "needs caller-supplied arguments; never guessed")
                gaps.append({"lane": r["lane"], "function": fn,
                             "signature": sig, "reason": why})
    unknown = sorted(set(requested) - seen)
    if unknown:
        raise InputError(f"--call-registrar: not declared by any lane: {unknown}")
    return calls, gaps


def gen_lanes_c(lanes: list[dict], extra_calls=()) -> str:
    L = ["/* Generated by tools/recomp/run_boot.py — do not edit. */",
         '#include "d2r/address_space.h"', "",
         "typedef struct d2r_boot_lane {",
         "    const char *name;", "    const char *status;",
         "    int (*reg)(d2r_memory *mem);", "} d2r_boot_lane;", ""]
    rows = []

    def wrapper(name, fn, ret, param):
        proto = "d2r_memory *mem" if param == "mem" else "void"
        L.append(f"{ret} {fn}({proto});")
        call = f"{fn}({'mem' if param == 'mem' else ''})"
        L.append(f"static int lane_{name}(d2r_memory *mem) {{")
        if param != "mem":
            L.append("    (void)mem;")
        if ret == "void":
            L.extend([f"    {call};", "    return 0;", "}"])
        else:
            L.extend([f"    return {call};", "}"])
        return f"lane_{name}"

    for r in lanes:
        fn = "0"
        if r["status"] == "linked":
            fn = wrapper(r["lane"], r["function"], r["ret"], r["param"])
        rows.append(f'    {{"{r["lane"]}", "{r["status"]}", {fn}}},')
    for i, c in enumerate(extra_calls):
        fn = wrapper(f"x{i}", c["function"], c["ret"], c["param"])
        rows.append(f'    {{"{c["lane"]}:{c["function"]}", "requested", {fn}}},')
    n = len(lanes) + len(extra_calls)
    L += ["", "const d2r_boot_lane g_d2r_boot_lanes[] = {", *rows, "};",
          f"const uint32_t g_d2r_boot_lane_count = {n}u;", ""]
    return "\n".join(L)


# ---------------------------------------------------------------- build ----

def find_cc(cc: str | None) -> str:
    for c in ([cc] if cc else ["cc", "clang", "gcc"]):
        if c and shutil.which(c):
            return shutil.which(c)
    raise InputError(f"no C compiler ({cc or 'cc/clang/gcc'})")


def build_probe(cc: str, out: Path, lib: Path, lanes: list[dict],
                runtime_dir: Path, inc_dirs: list[Path], extra_src=(),
                extra_libs=(), sanitize: bool = False, probe_src=PROBE_SRC,
                extra_calls=(), extra_cflags=()) -> dict:
    """Compile and link <out>/boot_probe. Every unit writes a depfile;
    the record lists, per unit, the exact argv and the files the compiler
    read (system headers excluded by -MMD)."""
    objdir = out / "obj"
    with confined_dir(objdir, create=True):
        pass
    write_confined(out, out / "boot_lanes.c", gen_lanes_c(lanes, extra_calls))
    inc = [f"-I{d}" for d in inc_dirs]
    san = SAN_FLAGS if sanitize else []
    rec = {"cc": cc, "flags": CFLAGS + san + list(extra_cflags), "warnings": [], "errors": "",
           "ok": False, "units": [],
           "lanes_linked": [r["lane"] for r in lanes if r["status"] == "linked"],
           "registrars_requested": [c["function"] for c in extra_calls]}
    units = [(Path(probe_src), []), (out / "boot_lanes.c", [])]
    units += [(Path(probe_src).parent / n, []) for n in PROBE_UNITS]
    units += [(runtime_dir / n, []) for n in RUNTIME]
    units += [(Path(r["source"]), RENAME) for r in lanes if r["status"] == "linked"]
    units += [(Path(s), RENAME) for s in extra_src]
    objs = []
    seen = set()
    for i, (src, extra) in enumerate(units):
        # Existing invocations may still supply default runtime units or
        # discovered adapters through --extra-src. Keep the first unit's
        # flags (in particular, runtime vs. adapter registration tracing).
        key = src.resolve()
        if key in seen:
            continue
        seen.add(key)
        obj = objdir / f"{i:02d}_{src.stem}.o"
        dep = objdir / f"{i:02d}_{src.stem}.d"
        argv = [cc, *CFLAGS, *san, *extra_cflags, *inc, *extra, "-MMD", "-MF", str(dep),
                "-c", str(src), "-o", str(obj)]
        with artifact_fd(out, obj, exclusive=True) as ofd, \
                artifact_fd(out, dep, exclusive=True) as dfd:
            actual = [fd_path(dfd) if x == str(dep) else
                      fd_path(ofd) if x == str(obj) else x for x in argv]
            p = subprocess.run(actual, capture_output=True, text=True,
                               pass_fds=(ofd, dfd))
        rec["warnings"] += [ln for ln in p.stderr.splitlines() if "warning:" in ln]
        if p.returncode:
            rec["errors"] = f"compile {src}: {p.stderr[-2000:]}"
            return rec
        deps = parse_depfile(dep.read_text()) if dep.is_file() else None
        rec["units"].append({"src": str(src), "argv": actual, "artifact_argv": argv,
                             "deps": [str(Path(d).resolve()) for d in deps]
                             if deps is not None else None})
        objs.append(str(obj))
    libs = ["-lm", "-pthread", *extra_libs]
    if any(Path(s).name == "mpq.c" for s in extra_src):
        libs += ["-lz", "-lbz2"]
    exe = out / "boot_probe"
    argv = [cc, *san, *objs, str(lib), *libs, "-o", str(exe)]
    rec["link_argv"] = argv
    with artifact_fd(out, exe, exclusive=True) as efd:
        actual = [fd_path(efd) if x == str(exe) else x for x in argv]
        rec["link_argv"] = actual
        rec["link_artifact_argv"] = argv
        p = subprocess.run(actual, capture_output=True, text=True, pass_fds=(efd,))
        os.fchmod(efd, 0o700)
    if p.returncode:
        undef = sorted(set(re.findall(r"undefined reference to `([^']+)'", p.stderr)))
        rec["errors"] = "link: " + (f"undefined {undef}" if undef else p.stderr[-2000:])
        return rec
    rec.update(ok=True, exe=str(exe))
    return rec


def bind_dependencies(build: dict, frozen: Frozen, out: Path) -> dict:
    """Mark every frozen file the compiler read as compiled; anything read
    from outside the frozen inputs (other than the generated boot_lanes.c)
    makes the provenance incomplete."""
    unfrozen, missing_depfile = {}, []
    gen = str((out / "boot_lanes.c").resolve())
    for u in build.get("units", []):
        if u["deps"] is None:
            missing_depfile.append(u["src"])
            continue
        for d in u["deps"]:
            r = frozen.record(Path(d))
            if r:
                r["compiled"] = True
            elif d != gen:
                unfrozen.setdefault(d, file_digest(Path(d)))
    return {"unfrozen_dependencies": unfrozen,
            "units_without_depfile": missing_depfile}


# ------------------------------------------------------- stage metadata ----

def load_stages(toml_path: Path, required_path: Path):
    """(stage order {id: n}, stage names {id: name}, import → (stage, class))."""
    order, names, imports = {}, {}, {}
    if toml_path and toml_path.is_file():
        doc = tomllib.loads(toml_path.read_text())
        for st in doc.get("stage", []):
            order[st["id"]] = st.get("order", len(order))
            names[st["id"]] = st.get("name", "")
    if required_path and required_path.is_file():
        for ln in required_path.read_text().splitlines():
            if not ln.strip() or ln.startswith("#"):
                continue
            parts = ln.split("\t")
            if len(parts) >= 3:
                imports[norm_import(parts[0])] = (parts[1], parts[2])
    return order, names, imports


def norm_import(label: str) -> str:
    """'KERNEL32.dll!X' / 'kernel32!X' / 'WS2_32!#3' / 'WS2_32!Ordinal_3' → one key."""
    dll, _, name = label.partition("!")
    dll = dll.upper()
    if dll.endswith(".DLL"):
        dll = dll[:-4]
    m = re.fullmatch(r"(?:#|Ordinal_)(\d+)", name)
    if m:
        name = f"#{int(m.group(1))}"
    return f"{dll}!{name}"


# ---------------------------------------------------------------- parse ----

def parse_output(text: str) -> dict:
    res = {"lanes": [], "regs": 0, "registrations": [], "imports": {},
           "preflight": None, "blocker": None, "result": None, "exit": None,
           "late": [], "last": [], "counts": {}, "stats": None, "fail": None,
           "end": False, "overrides": [], "unbound_policy": [],
           "level_mismatches": [], "warn": [], "winsock": None,
           "winsock_setup": None}
    reg_re = re.compile(
        r"^(\S+) (\S+) nargs=(\d+) conv=(\S+)(?: level=(\S+))?"
        r"(?: reason=\"(.*)\")?$")
    for ln in text.splitlines():
        tag, _, rest = ln.partition(" ")
        if tag in ("WINSOCK", "WINSOCK-SETUP"):
            # The probe's Winsock selection lines (boot_probe.c header):
            # key=value words; the raw line is kept beside them.
            res["winsock" if tag == "WINSOCK" else "winsock_setup"] = {
                "line": rest,
                **dict(kv.split("=", 1) for kv in rest.split() if "=" in kv)}
        elif tag == "LANE":
            p = rest.split()
            res["lanes"].append({"lane": p[0], "status": p[1],
                                 "rc": p[2].split("=", 1)[1],
                                 "registered": int(p[3].split("=", 1)[1])})
        elif tag == "REG":
            res["regs"] += 1
            m = reg_re.match(rest)
            if m:
                res["registrations"].append(
                    {"lane": m.group(1), "import": norm_import(m.group(2)),
                     "nargs": int(m.group(3)), "conv": m.group(4),
                     "level": m.group(5) or "full", "reason": m.group(6) or ""})
            else:
                res["registrations"].append({"raw": rest})
        elif tag == "OVERRIDE":
            res["overrides"].append(rest)
        elif tag == "UNBOUND":
            res["unbound_policy"].append(rest)
        elif tag == "LEVEL-MISMATCH":
            res["level_mismatches"].append(rest)
        elif tag == "IMPORT":
            p = rest.split()
            res["imports"][norm_import(p[0])] = {"state": p[1],
                                                 "lane": p[2].split("=", 1)[1]}
        elif tag == "PREFLIGHT":
            res["preflight"] = dict(kv.split("=") for kv in rest.split())
        elif tag == "BLOCKER":
            if res["blocker"] is not None:
                continue        # the FIRST blocker is authoritative
            b = {"line": rest}
            m = re.match(r"kind=(\S+)", rest)
            b["kind"] = m.group(1) if m else "?"
            m = re.search(r"\bpc=([0-9a-f]{8})", rest)
            b["pc"] = m.group(1) if m else None
            m = re.search(r"import (\S+!\S+) \(thunk", rest)
            b["import"] = norm_import(m.group(1)) if m else None
            res["blocker"] = b
        elif tag == "LATE":
            res["late"].append(rest)
        elif tag == "RESULT":
            res["result"] = rest
        elif tag == "EXIT":
            m = re.match(r"process-exit(?: in=(\S+) args=(\S*))?", rest)
            res["exit"] = {"line": rest,
                           "in": m.group(1) if m and m.group(1) else None,
                           "args": m.group(2) if m and m.group(1) else None}
        elif tag == "LAST":
            p = rest.split()
            res["last"].append({"seq": int(p[0]), "import": norm_import(p[1]),
                                "line": rest})
        elif tag == "COUNT":
            name, n = rest.rsplit(" ", 1)
            res["counts"][norm_import(name)] = int(n)
        elif tag in ("D2GFX", "D2GFX-STATS"):
            res.setdefault("d2gfx", []).append(f"{tag} {rest}")
        elif tag == "FRAME":
            res["frame"] = rest
        elif tag in ("WORKAROUND", "WORKAROUND-STATS"):
            res.setdefault("workarounds", []).append(f"{tag} {rest}")
        elif tag in ("INPUT", "INPUT-STATS"):
            res.setdefault("input", []).append(f"{tag} {rest}")
        elif tag == "INPUT-SHOT":
            res.setdefault("shots", []).append(rest)
        elif tag in ("PATHS", "CWD", "REGSEED"):
            res.setdefault("setup", []).append(f"{tag} {rest}")
        elif tag == "STATS":
            res["stats"] = dict(kv.split("=") for kv in rest.split())
        elif tag == "FAIL":
            res["fail"] = rest
        elif tag == "WARN":
            res["warn"].append(rest)
        elif tag == "END":
            res["end"] = True
    return res


def sanitizer_findings(stderr: str) -> dict:
    """{asan|lsan|ubsan|other: matching stderr lines}; empty when clean."""
    hits = {}
    for ln in stderr.splitlines():
        for k, rx in SAN_MARKERS.items():
            if rx.search(ln):
                hits[k] = hits.get(k, 0) + 1
    return hits


def annotate(res: dict, order: dict, names: dict, req: dict) -> dict:
    """Attach BOOT stage facts. Progress is a LOWER BOUND: the latest stage
    (by boot_path.toml order) whose first-reached import the guest called;
    an import is listed under the first stage that reaches it statically."""
    ann = {}
    called = [i for i, n in res["counts"].items() if n] + \
             [x["import"] for x in res["last"]]
    best = None
    for imp in called:
        st = req.get(imp, (None,))[0]
        if st in order and (best is None or order[st] > order[best]):
            best = st
    ann["progress_lower_bound"] = (
        {"stage": best, "order": order[best], "name": names.get(best, "")}
        if best else None)
    b = res["blocker"]
    if b and b.get("import"):
        st, cls = req.get(b["import"], ("not-in-boot-slice", "-"))
        ann["blocker_stage"] = {"stage": st, "class": cls,
                                "order": order.get(st)}
    # Required (declared static slice) imports that would still trap.
    missing = {}
    for imp, (st, cls) in req.items():
        info = res["imports"].get(imp)
        if info is None or info["state"] != "shim":
            missing.setdefault(st, []).append(
                {"import": imp, "class": cls,
                 "state": info["state"] if info else "not-imported"})
    ann["unbound_required_by_stage"] = {
        st: v for st, v in sorted(missing.items(),
                                  key=lambda kv: order.get(kv[0], 1 << 20))}
    first = next(iter(ann["unbound_required_by_stage"]), None)
    ann["first_stage_with_unbound_core"] = next(
        (st for st, v in ann["unbound_required_by_stage"].items()
         if any(x["class"] == "core" for x in v)), first)
    return ann


def classify(res: dict, rc: int | None, timed_out: bool,
             sanitizer: dict | None = None) -> str:
    """One truthful status per plan, from the probe's protocol AND its exit
    code (a line alone never proves an outcome):

      setup-failed     FAIL line
      runner-timeout   the runner's backstop killed the probe
      sanitizer-error  any ASan/LSan/UBSan report in stderr, even after RESULT
      blocked          first BLOCKER, rc matching its kind (3/3/4/5)
      returned         RESULT, rc 0, END, and no LATE trap/signal
      late-fault       RESULT, then a LATE trap or signal
      guest-exit       EXIT line (an adapter called exit()), END, real rc
      rc-mismatch      a BLOCKER or RESULT whose rc/END disagrees
      incomplete       anything else
    """
    if res["fail"]:
        return "setup-failed"
    if timed_out:
        return "runner-timeout"
    if sanitizer:
        return "sanitizer-error"
    b = res["blocker"]
    if b:
        want = BLOCKER_RC.get(b["kind"])
        if rc == want:
            return "blocked"
        return f"rc-mismatch (blocker {b['kind']} expects rc={want}, rc={rc})"
    if res["result"]:
        if res["late"]:
            return f"late-fault (rc={rc})"
        if rc == 0 and res["end"]:
            return "returned"
        return f"rc-mismatch (RESULT with rc={rc}, end={res['end']})"
    if res["exit"]:
        if res["end"] and rc is not None:
            return "guest-exit"
        return f"incomplete (rc={rc})"
    return f"incomplete (rc={rc})"


# ------------------------------------------------------------------ run ----

def probe_env(sanitize: bool) -> dict:
    env = dict(os.environ)
    if sanitize:
        for k in [k for k in env if k.endswith("SAN_OPTIONS")]:
            del env[k]
        env.update(SAN_ENV)
    return env


INSTALL_SUBDIR = "Diablo II"          # guest C:\Diablo II\
INSTALL_GUEST = f"C:\\{INSTALL_SUBDIR}"
INSTALL_SUFFIXES = (".mpq", ".lng")
# The user-profile folders a Windows install always has (misc lane's
# SHGetFolderPathA answers under C:\Users\Player), and the temp folder the
# import-gap lane's GetTempPathA names (C:\Temp\). Windows always has a temp
# directory; the game writes into it (Battle.net extracts its version module
# there, w95-bncs live-01), so the sandbox has it too.
PROFILE_DIRS = ("Users/Player/My Documents", "Users/Player/Application Data",
                "Users/Player/Local Settings/Application Data")
TEMP_DIR = "Temp"
# What the LoD installer writes (HKLM); the game itself adds the HKCU
# values it needs on first start (BOOT_PROGRESS.md).
INSTALL_REGISTRY = (
    f"HKLM\\SOFTWARE\\Blizzard Entertainment\\Diablo II\\InstallPath="
    f"sz:{INSTALL_GUEST}\\",
)

# --install-data auto: a 1.14b install assembled once under build/.
# (w95-bncs) The Winsock passthrough (--winsock, --winsock-allow, --winsock-log)
# only forwards the probe's own documented flags; the default stays offline.
# The 1.14d pack's data MPQs are the 1.14b installers' files (the 1.14d
# patch only rebuilds patch_d2.mpq); patch_d2.mpq itself comes from the
# 1.14b LoD installer tome (Common\patch_d2.mpq).
INSTALL_AUTO_DIR = ROOT / "build/boot-lead/install-1.14b"
INSTALL_BASE_SRC = ROOT / "priv/game/1.14d"
INSTALL_BASE_FILES = ("d2data.mpq", "d2exp.mpq", "d2char.mpq", "d2sfx.mpq",
                      "d2music.mpq", "d2speech.mpq", "d2video.mpq",
                      "d2xmusic.mpq", "d2xtalk.mpq", "d2xvideo.mpq", "D2.LNG")
D2_PACK_DIR = Path(os.environ.get(
    "D2R_PACK_DIR", "/data/d2-recomp-priv/pack"))
LOD_114B_TOME = "Diablo.II.Lord.Of.Destruction.v1.14b/Installer Tome.mpq"
PATCH_D2_114B = {"member": "Common\\patch_d2.mpq", "size": 3915305,
                 "sha256": "81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc"}


def prepare_install(dest: Path) -> Path:
    """Assemble (once) the 1.14b guest install data in dest: reflink copies
    of the base MPQs + D2.LNG and the 1.14b patch_d2.mpq extracted from the
    LoD tome. MANIFEST.json records every file; a later call only checks
    names and SHA-256 hashes against it."""
    dest = under_build(dest)
    man = dest / "MANIFEST.json"
    if man.is_file():
        try:
            m = json.loads(man.read_text())
            expected = set(INSTALL_BASE_FILES) | {"patch_d2.mpq"}
            if (len(m["files"]) == len(expected)
                    and {f["name"] for f in m["files"]} == expected
                    and all(not (dest / f["name"]).is_symlink()
                            and file_digest(dest / f["name"]) ==
                            {"size": f["size"], "sha256": f["sha256"]}
                            for f in m["files"])
                    and file_digest(dest / "patch_d2.mpq")["sha256"] ==
                    PATCH_D2_114B["sha256"]):
                return dest
        except (OSError, ValueError, KeyError, TypeError):
            pass
    missing = [n for n in INSTALL_BASE_FILES if not (INSTALL_BASE_SRC / n).is_file()]
    tome = D2_PACK_DIR / LOD_114B_TOME
    if missing or not tome.is_file():
        raise InputError(f"--install-data auto: missing sources "
                         f"{[str(INSTALL_BASE_SRC / n) for n in missing]}"
                         f"{'' if tome.is_file() else [str(tome)]}")
    files = []
    for n in INSTALL_BASE_FILES:
        with contextlib.suppress(FileNotFoundError):
            (dest / n).unlink()
        subprocess.run(["cp", "--reflink=auto", "--", str(INSTALL_BASE_SRC / n),
                        str(dest / n)], check=True)
        files.append({"name": n, "source": str(INSTALL_BASE_SRC / n),
                      **file_digest(dest / n)})
    pd2 = dest / "patch_d2.mpq"
    with contextlib.suppress(FileNotFoundError):
        pd2.unlink()
    subprocess.run([sys.executable, "-I", str(ROOT / "tools/mpq.py"), "extract",
                    str(tome), PATCH_D2_114B["member"], str(pd2)], check=True,
                   capture_output=True)
    dig = file_digest(pd2)
    if dig == "missing" or dig["sha256"] != PATCH_D2_114B["sha256"]:
        raise InputError(f"1.14b patch_d2.mpq from {tome} has digest {dig}, "
                         f"expected {PATCH_D2_114B['sha256']}")
    files.append({"name": "patch_d2.mpq",
                  "source": f"{tome}:{PATCH_D2_114B['member']}", **dig})
    man.write_text(json.dumps({"what": "1.14b guest install data (boot-lead)",
                               "files": files}, indent=1))
    return dest


def install_data(root: Path, src: Path | None, image: Path | None = None,
                 state: Path | None = None,
                 patch_d2: Path | None = None) -> dict:
    """With `src`, populate a fresh plan sandbox like an installed game: the
    user-profile folders, src's top-level *.mpq / *.lng files and Game.exe
    in the guest install folder (C:/Diablo II). Optional `patch_d2` supplies
    or overrides C:/Diablo II/patch_d2.mpq without mutating `src`. Files are
    reflink (copy-on-write) copies - instant on XFS/btrfs, a plain copy
    elsewhere - never links, so guest writes cannot reach priv/ - and they
    keep the install's file times: the game reports Game.exe's date to
    Battle.net at logon. Then the persistent state's files
    (--state-dir DIR/files) go on top. Without `src` the sandbox stays
    empty apart from the state files."""
    rec = {"profile_dirs": [], "files": [], "state_files": [],
           "state_files_before": {}}
    if src is not None:
        for d in (*PROFILE_DIRS, TEMP_DIR):
            (root / d).mkdir(parents=True, exist_ok=True)
        dest = root / INSTALL_SUBDIR
        dest.mkdir(exist_ok=True)
        copies = [(f, f.name) for f in sorted(src.iterdir())
                  if f.is_file()
                  and f.suffix.lower() in INSTALL_SUFFIXES
                  and not (patch_d2 is not None and f.name.lower() == "patch_d2.mpq")]
        if patch_d2 is not None:
            copies.append((patch_d2, "patch_d2.mpq"))
        if image is not None:
            copies.append((image, "Game.exe"))
        for f, name in copies:
            subprocess.run(["cp", "-L", "--preserve=timestamps", "--reflink=auto",
                            "--", str(f), str(dest / name)],
                           check=True)
            rec["files"].append({"name": name, "size": f.stat().st_size,
                                  "source": str(f),
                                  "mtime_ns": (dest / name).stat().st_mtime_ns,
                                 "sha256": file_digest(dest / name)["sha256"]})
        rec.update(profile_dirs=[*PROFILE_DIRS, TEMP_DIR], dir=str(dest),
                   guest_dir=INSTALL_GUEST)
    if state is not None and (state / "files").is_dir():
        base = state / "files"
        for f in sorted(base.rglob("*")):
            if f.is_symlink() or not f.is_file():
                continue
            rel = f.relative_to(base)
            (root / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, root / rel, follow_symlinks=False)
            rec["state_files"].append(str(rel))
            # Bind the bytes actually seeded into the sandbox before execution.
            # save_state() later overwrites STATE/files with guest output, so
            # hashing that directory after the run cannot recover its input.
            rec["state_files_before"][str(rel)] = file_digest(root / rel)
    return rec


def save_state(root: Path, state: Path, installed: dict, reglog: Path) -> dict:
    """Carry the guest's persistent state to the next run: the registry
    writes of this run merged into STATE/registry.txt (last write per value
    wins), and every sandbox file except the installed ones copied to
    STATE/files/."""
    out = {"registry_values": 0, "files": []}
    regf = state / "registry.txt"
    vals = {}
    for f in (regf, reglog):
        if f.is_file():
            for ln in f.read_text(errors="replace").splitlines():
                if ln.partition("=")[2].startswith("export-error:"):
                    raise ValueError(f"registry export failed in {f}: {ln}")
                path, sep, val = ln.partition("=")
                if sep and path and not ln.startswith("#"):
                    vals[path] = val
    regf.write_text("".join(f"{k}={v}\n" for k, v in sorted(vals.items())))
    out["registry_values"] = len(vals)
    skip = {f"{INSTALL_SUBDIR}/{f['name']}" for f in installed.get("files", [])}
    files = state / "files"
    for f in sorted(root.rglob("*")):
        rel = f.relative_to(root)
        if f.is_symlink() or not f.is_file() or str(rel) in skip:
            continue
        (files / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(f, files / rel, follow_symlinks=False)
        out["files"].append(str(rel))
    return out


def summarize_paths(path: Path) -> dict:
    """Count failures by API return contract; LastError can be stale.

    These are request failures, not execution blockers (e.g. file enumeration
    normally ends with a false return). APIs without an unambiguous failure
    sentinel are counted but not classified as failures.
    """
    per, failed, lines = {}, [], 0
    if not path.is_file():
        return {"lines": 0}
    for ln in path.read_text(errors="replace").splitlines():
        p = ln.split(" ", 2)
        if len(p) < 3:
            continue
        lines += 1
        per[p[1]] = per.get(p[1], 0) + 1
        m = re.search(r" -> eax=([0-9a-f]{8}) err=(\d+)", ln)
        if not m:
            continue
        api, result = p[1], int(m.group(1), 16)
        zero_failure = {
            "FindNextFileA", "SetFileAttributesA", "CreateDirectoryA",
            "RemoveDirectoryA", "DeleteFileA", "MoveFileA", "CopyFileA",
            "SetCurrentDirectoryA", "GetCurrentDirectoryA", "GetFullPathNameA",
            "GetModuleFileNameA", "GetModuleHandleA", "LoadLibraryA", "LoadLibraryExA",
            "GetDiskFreeSpaceA", "GetVolumeInformationA",
            "WritePrivateProfileStringA",
        }
        is_failed = (result != 0 if api.startswith("Reg") else
                     bool(result & 0x80000000) if api == "SHGetFolderPathA" else
                     result == 0xFFFFFFFF if api in
                     {"CreateFileA", "FindFirstFileA", "GetFileAttributesA"} else
                     result == 0 if api in zero_failure else False)
        if is_failed:
            failed.append(ln[:300])
    return {"lines": lines, "per_api": per, "failed_count": len(failed),
            "failed_first": failed[:200]}


def run_plan(exe: Path, image: Path, plan: str, entry: int, args: list[int],
             cmdline: str, root: Path, timeout: int, out: Path, trace: bool,
             module: str | None, sanitize: bool = False,
             workarounds: tuple = (), install: Path | None = None,
             d2gfx: str = "game", regs: tuple = (), state: Path | None = None,
             input_script: Path | None = None, cwd: str | None = None,
             allow_unused: tuple = (), require_bound: str | None = None,
             required_imports: Path | None = None,
             require_levels: bool = False, fail_on_override: bool = False,
             patch_d2: Path | None = None, winsock_mode: str | None = None,
             winsock_allow: str | None = None,
             winsock_log: bool = False) -> dict:
    with confined_dir(root.parent, create=True) as parent:
        os.mkdir(root.name, 0o700, dir_fd=parent)  # fresh per plan
    with confined_dir(root):
        pass
    installed = install_data(root, install, image, state, patch_d2=patch_d2)
    if install is not None and not module:
        module = f"{INSTALL_GUEST}\\Game.exe"
    if install is not None and cwd is None:
        cwd = INSTALL_GUEST              # a shortcut's "Start in" folder
    seed = list(INSTALL_REGISTRY) if install is not None else []
    seed += list(regs)
    if state is not None and (state / "registry.txt").is_file():
        seed += [ln for ln in (state / "registry.txt").read_text(
            errors="replace").splitlines() if ln and not ln.startswith("#")]
    cmd = [str(exe), "--image", str(image), "--entry", hex(entry),
           "--cmdline", cmdline, "--root", str(root), "--timeout", str(timeout)]
    for r in seed:
        cmd += ["--reg", r]
    if cwd:
        cmd += ["--cwd", cwd]
    if input_script is not None:
        cmd += ["--input", str(input_script)]
    for a in args:
        cmd += ["--arg", hex(a)]
    if module:
        cmd += ["--module-path", module]
    for w in workarounds:
        cmd += ["--workaround", w]
    for spec in allow_unused:
        cmd += ["--allow-unused", spec]
    if require_bound:
        cmd += ["--require-bound", require_bound]
    if required_imports and (require_bound == "core" or require_levels):
        cmd += ["--required-imports", str(required_imports)]
    if require_levels:
        cmd += ["--require-levels"]
    if fail_on_override:
        cmd += ["--fail-on-override"]
    if d2gfx != "game":
        cmd += ["--d2gfx", d2gfx]
    trace_file = out / f"{plan}.trace.txt"
    frame_file = out / f"{plan}.frame.ppm"
    paths_file = out / f"{plan}.paths.txt"
    reglog_file = out / f"{plan}.registry.txt"
    shots_dir = out / f"{plan}.shots"

    timed_out = False
    try:
        with contextlib.ExitStack() as stack:
            fds = []
            if trace:
                tfd = stack.enter_context(artifact_fd(out, trace_file,
                                                      exclusive=True))
                cmd += ["--trace-fd", str(tfd)]
                fds.append(tfd)
            ffd = stack.enter_context(artifact_fd(out, frame_file,
                                                  exclusive=True))
            cmd += ["--frame-fd", str(ffd)]
            fds.append(ffd)
            pfd = stack.enter_context(artifact_fd(out, paths_file,
                                                  exclusive=True))
            rfd = stack.enter_context(artifact_fd(out, reglog_file,
                                                  exclusive=True))
            cmd += ["--paths-fd", str(pfd), "--reg-log-fd", str(rfd)]
            fds += [pfd, rfd]
            # Winsock passthrough (probe flags, boot_probe.c header): the
            # backend and allowlist before any lane registers; the traffic
            # log goes to a runner-owned file under --out.
            winsock_file = out / f"{plan}.winsock.jsonl"
            if winsock_mode:
                cmd += ["--winsock", winsock_mode]
            if winsock_allow:
                cmd += ["--winsock-allow", winsock_allow]
            if winsock_log:
                wfd = stack.enter_context(artifact_fd(out, winsock_file,
                                                      exclusive=True))
                cmd += ["--winsock-log-fd", str(wfd)]
                fds.append(wfd)
            if input_script is not None:
                with confined_dir(out) as od:
                    os.mkdir(shots_dir.name, 0o700, dir_fd=od)
                sfd = stack.enter_context(confined_dir(shots_dir))
                cmd += ["--shot-dir-fd", str(sfd)]
                fds.append(sfd)
            p = subprocess.run(cmd, capture_output=True, text=True,
                               timeout=timeout + 30, env=probe_env(sanitize),
                               pass_fds=tuple(fds))
        stdout, stderr, rc = p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired as exc:
        timed_out = True
        stdout = exc.stdout.decode(errors="replace") if isinstance(exc.stdout, bytes) else (exc.stdout or "")
        stderr = exc.stderr.decode(errors="replace") if isinstance(exc.stderr, bytes) else (exc.stderr or "")
        rc = None
    stdout_path = out / f"{plan}.stdout.txt"
    stderr_path = out / f"{plan}.stderr.txt"
    write_confined(out, stdout_path, stdout)
    write_confined(out, stderr_path, stderr)
    res = parse_output(stdout)
    san = sanitizer_findings(stderr)
    un_impl = sorted({ln[8:] for ln in stderr.splitlines()
                      if ln.startswith("UN_IMPL ")})
    saved = (save_state(root, state, installed, reglog_file)
             if state is not None else None)
    return {"plan": plan, "entry": f"0x{entry:08x}", "cmd": cmd, "rc": rc,
            "paths": summarize_paths(paths_file), "paths_log": str(paths_file),
            "registry_log": str(reglog_file), "state_saved": saved,
            "shots": str(shots_dir) if input_script is not None else None,
            "status": classify(res, rc, timed_out, san), "parsed": res,
            "un_impl": un_impl,
            "sanitizer": {"enabled": sanitize, "findings": san,
                          "env": {k: SAN_ENV[k] for k in SAN_ENV} if sanitize else None},
            "timed_out": timed_out, "timeout_s": timeout,
            "install": installed, "workarounds": list(workarounds),
            "ended": res["end"],
            "exit_code_note": "rc is the host exit status: low 8 bits of a "
                              "guest exit() code" if res["exit"] else None,
            "sandbox": str(root),
            "winsock": {"mode": winsock_mode, "allow": winsock_allow,
                        "log": str(winsock_file) if winsock_log else None},
            "stdout_path": str(stdout_path), "stderr_path": str(stderr_path),
            "stderr_tail": stderr[-1500:],
            "trace": str(trace_file) if trace else None,
            "frame": str(frame_file) if res.get("frame", "").startswith(
                "written") else None}


def summarize(run: dict, ann: dict) -> list[str]:
    r = run["parsed"]
    L = [f"[{run['plan']}] entry {run['entry']}: {run['status']} (rc={run['rc']})"]
    st = run["status"]
    if st == "guest-exit":
        L.append(f"  guest ended by calling exit() inside an adapter "
                 f"(in {r['exit']['in']} args={r['exit']['args']}; not a trap, "
                 f"not a return)")
    if st == "runner-timeout":
        L.append(f"  runner backstop killed the probe after "
                 f"{run['timeout_s'] + 30}s")
    if st == "sanitizer-error":
        L.append(f"  sanitizer reports in stderr: {run['sanitizer']['findings']} "
                 "— never success, whatever the guest did")
    if st.startswith(("incomplete", "rc-mismatch", "late-fault")):
        L.append("  probe output and exit code disagree or are incomplete — "
                 "treated as unknown, never as success")
    for ln in r["late"]:
        L.append(f"  late (after the first report): {ln[:200]}")
    for w in r.get("workarounds", []):
        L.append(f"  {w}")
    if run.get("un_impl"):
        L.append("  unimplemented takeovers that fired (UN_IMPL): "
                 + ", ".join(run["un_impl"]))
    for g in r.get("d2gfx", []):
        L.append(f"  {g}")
    if r.get("frame"):
        L.append(f"  frame: {r['frame']}")
    inp = r.get("input", [])
    if inp:
        L.append(f"  input: {inp[-1]}")
    for sh in r.get("shots", []):
        L.append(f"  shot: {sh}")
    pa = run.get("paths") or {}
    if pa.get("lines"):
        L.append(f"  guest path/registry requests: {pa['lines']} "
                 f"({pa['failed_count']} failed) -> {run['paths_log']}")
    if run.get("state_saved"):
        ss = run["state_saved"]
        L.append(f"  state saved: {ss['registry_values']} registry values, "
                 f"{len(ss['files'])} files")
    if r["preflight"]:
        pf = r["preflight"]
        L.append(f"  preflight: {pf['bound']}/{pf['imports']} IAT imports bound to shims")
    if r["blocker"]:
        L.append(f"  first blocker: {r['blocker']['line'][:300]}")
        if "blocker_stage" in ann:
            bs = ann["blocker_stage"]
            L.append(f"  blocker import first reached in stage: {bs['stage']} ({bs['class']})")
    if r["result"]:
        L.append(f"  result: {r['result']}")
    if r["stats"]:
        L.append(f"  imports called: {r['stats'].get('import_calls')}")
    if r.get("winsock"):
        L.append("  " + r["winsock"]["line"])
    fs = ann.get("first_stage_with_unbound_core")
    if fs:
        rows = ann["unbound_required_by_stage"][fs]
        core = [x["import"] for x in rows if x["class"] == "core"]
        L.append(f"  first stage with unbound required imports: {fs} "
                 f"({len(core)} core: {', '.join(core[:8])}{' ...' if len(core) > 8 else ''})")
    pl = ann.get("progress_lower_bound")
    L.append("  progress (lower bound): " +
             (f"stage {pl['stage']} (#{pl['order']})" if pl else "no traced import call"))
    if r["last"]:
        L.append(f"  last import: {r['last'][-1]['line'][:200]}")
    if run.get("stderr_tail", "").strip():
        L.append("  stderr: " + run["stderr_tail"].strip().splitlines()[-1][:200])
    return L


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--game-version", choices=("1.14b", "1.14d"), default=None,
                    help="guest Game.exe version preset for default image, plans, "
                         "and boot metadata (default: 1.14b, or 1.14d with "
                         "cookie114d/entry114d plans)")
    ap.add_argument("--image", type=Path, default=None)
    ap.add_argument("--lib", type=Path, default=DEF_LIB)
    ap.add_argument("--out", type=Path, default=DEF_OUT)
    ap.add_argument("--plan", action="append",
                    choices=[*PLANS, *NAMED_PLANS_114D, "custom"],
                    help="default: cookie then entry")
    ap.add_argument("--entry", "--entry-va", dest="entry",
                    type=lambda s: int(s, 0),
                    help="guest entry for --plan custom")
    ap.add_argument("--arg", type=lambda s: int(s, 0), action="append",
                    default=[], help="dword argument for --plan custom")
    ap.add_argument("--cmdline", default=DEF_CMDLINE)
    ap.add_argument("--module-path", default=None)
    ap.add_argument("--root", type=Path, default=None,
                    help="guest file sandbox parent under build/ (must be absent "
                         "or empty; default <out>/sandbox, recreated each run); "
                         "each plan gets a fresh <root>/<plan>/")
    ap.add_argument("--timeout", type=int, default=30)
    ap.add_argument("--install-data", "--install-dir", dest="install_data",
                    default=None,
                    help="directory whose top-level *.mpq/*.lng files are "
                         "reflink-copied into each plan sandbox as "
                         "C:\\Diablo II\\ together with Game.exe (module "
                         "path C:\\Diablo II\\Game.exe, current directory "
                         "C:\\Diablo II), plus the user-profile folders and "
                         "the installer's registry values; 'auto' assembles "
                         "the 1.14b install once in build/boot-lead/install-1.14b "
                         "(or uses priv/game/1.14d under --game-version 1.14d)")
    ap.add_argument("--patch-d2", type=Path, default=None,
                    help="optional patch_d2.mpq file copied into C:\\Diablo II\\patch_d2.mpq "
                         "(requires --install-data / --install-dir)")
    ap.add_argument("--reg", action="append", default=[], metavar="SPEC",
                    help="registry value before the guest starts: "
                         "ROOT\\key\\name=sz:TEXT|expand:TEXT|dword:N|bin:HEX|hex(TYPE):HEX "
                         "(ROOT: HKCU HKLM HKCR HKU HKCC)")
    ap.add_argument("--state-dir", type=Path, default=None,
                    help="persistent guest state under build/: registry.txt "
                         "(replayed with --reg, then merged with this run's "
                         "writes) and files/ (copied into the sandbox before "
                         "the run, the non-install sandbox files copied back "
                         "after it): saves and settings survive runs")
    ap.add_argument("--input", type=Path, default=None,
                    help="scripted input (boot_probe.c: wait/move/click/key/"
                         "text/shot); shots go to <out>/<plan>.shots/")
    ap.add_argument("--cwd", default=None,
                    help="guest current directory (default with "
                         "--install-data: C:\\Diablo II)")
    ap.add_argument("--d2gfx", choices=("game", "native"), default="game",
                    help="video driver: the game's own lifted mode-1 GDI "
                         "driver (default), or the native d2gfx_driver.c "
                         "table with a recording mock backend")
    ap.add_argument("--workaround", action="append", default=[],
                    choices=["virtualalloc-null-commit",
                             "createdirectory-already-exists"],
                    help="TEMPORARY probe-local patch of a known adapter "
                         "defect (boot_probe.c); recorded in report.json")
    ap.add_argument("--allow-unused", action="append", default=[],
                    metavar="DLL![NAME|#ORD]|DLL|lane=NAME",
                    help="waive the load-time unused-registration abort for "
                         "one deliberate speculative registration (exact "
                         "name, bare DLL, or whole lane); waived slots print "
                         "as 'UNUSED ... allowed' and never fail the run. "
                         "The census speculative lanes are waived by "
                         "default (CENSUS_SPECULATIVE_LANES)")
    ap.add_argument("--trace", action="store_true",
                    help="write every import call to <out>/<plan>.trace.txt")
    ap.add_argument("--require-bound", choices=("core", "all"), default=None,
                    help="unbound becomes a policy, not a statistic "
                         "(HLE_AUDIT P1#2): the probe FAILs pre-guest unless "
                         "every 'core' import of --required (or, with 'all', "
                         "every IAT import) resolved to a shim")
    ap.add_argument("--require-levels", action="store_true",
                    help="the stub/diag/full body grade declared per "
                         "registration (HLE_AUDIT P3#6) must agree with "
                         "--required's core/diag classes: a stub on a core "
                         "import or a full body on a diag import fails the "
                         "run (mismatches are printed either way)")
    ap.add_argument("--fail-on-override", action="store_true",
                    help="a lane replacing another's registration (OVERRIDE) "
                         "is a pre-guest setup failure instead of last-wins")
    ap.add_argument("--cc", default=None)
    ap.add_argument("--adapter-src-dir", type=Path, default=ROOT / "runtime/src")
    ap.add_argument("--adapter-inc-dir", type=Path, default=ROOT / "runtime/include")
    ap.add_argument("--runtime-dir", type=Path, default=ROOT / "runtime/src")
    ap.add_argument("--runtime-inc-dir", type=Path, default=ROOT / "runtime/include")
    ap.add_argument("--extra-src", type=Path, action="append", default=[])
    ap.add_argument("--call-registrar", action="append", default=[],
                    metavar="FN", help="also call a lane's additional "
                    "d2r_register_* function (void or d2r_memory * only)")
    ap.add_argument("--boot-toml", type=Path, default=None)
    ap.add_argument("--required", "--required-imports", dest="required",
                    type=Path, default=None)
    ap.add_argument("--sanitize", action="store_true",
                    help="ASan+UBSan (no recovery) for the probe, runtime and "
                         "lanes (not the lifted lib); any report fails the plan")
    ap.add_argument("--media-preflight", action="store_true",
                    help="exclusive MIX registration/checked retirement prerequisite; "
                         "requires --no-run, no guest execution, output=none")
    ap.add_argument("--no-run", action="store_true",
                    help="build and preflight only")
    ap.add_argument("--winsock", choices=("real", "offline"), default=None,
                    help="pass the probe's --winsock: Winsock backend selected "
                         "before any lane registers (default: the probe's own "
                         "D2R_WINSOCK_MODE, unset = offline)")
    ap.add_argument("--winsock-allow", default=None, metavar="LIST",
                    help="egress allowlist passed to the probe's "
                         "--winsock-allow (overrides D2R_WINSOCK_ALLOW; the "
                         "adapter default 127.0.0.0/8 stays without it)")
    ap.add_argument("--winsock-log", action="store_true",
                    help="the adapter's JSON-lines traffic log to "
                         "<out>/<plan>.winsock.jsonl")
    ap.add_argument("--strict", action="store_true",
                    help="exit 1 unless every plan returned, the live inputs "
                         "stayed unchanged, every compiled dependency was "
                         "frozen and the outputs stayed confined")
    a = ap.parse_args(argv)
    if a.game_version is None:
        a.game_version = ("1.14d" if any(p in NAMED_PLANS_114D for p in (a.plan or ()))
                          else "1.14b")
    if a.image is None:
        a.image = DEF_IMAGE_114D if a.game_version == "1.14d" else DEF_IMAGE
    if a.boot_toml is None:
        a.boot_toml = DEF_TOML_114D if a.game_version == "1.14d" else DEF_TOML
    if a.required is None:
        a.required = DEF_REQUIRED_114D if a.game_version == "1.14d" else DEF_REQUIRED

    report = {"status": "error", "scope": "native startup probe; not gameplay, "
              "not a menu claim", "game_version": a.game_version,
              "cmdline": a.cmdline}
    try:
        media_flags, media_libs = [], []
        if a.media_preflight:
            if (not a.no_run or a.entry is not None or a.arg or a.input or a.reg or
                    a.state_dir or a.install_data or a.patch_d2 or a.trace or
                    a.workaround or a.plan or a.game_version != "1.14b" or
                    a.extra_src or a.call_registrar or
                    a.runtime_dir.resolve() != ROOT / "runtime/src" or
                    a.adapter_src_dir.resolve() != ROOT / "runtime/src" or
                    a.runtime_inc_dir.resolve() != ROOT / "runtime/include" or
                    a.adapter_inc_dir.resolve() != ROOT / "runtime/include"):
                raise InputError("--media-preflight requires --no-run and default source closure; "
                                 "guest plans, extra lanes, input/state/install/trace are unsupported")
            try:
                media_flags = ["-DD2R_BOOT_MEDIA_PREFLIGHT", *shlex.split(
                    subprocess.check_output(["pkg-config", "--cflags", "sdl3"], text=True))]
                media_libs = shlex.split(subprocess.check_output(
                    ["pkg-config", "--libs", "sdl3"], text=True))
            except (OSError, subprocess.CalledProcessError) as exc:
                raise InputError("--media-preflight requires installed SDL3 development files") from exc
            a.extra_src = [ROOT / p for p in MEDIA_SOURCES]
        out = under_build(a.out)
        out.mkdir(parents=True, exist_ok=True)
        report_path = out / "report.json"
        plans = a.plan or ["cookie", "entry"]
        if len(set(plans)) != len(plans):
            raise InputError(f"duplicate --plan {plans}: outputs would collide")
        report["cleared_previous_outputs"] = clear_owned_outputs(out)
        write_confined(out, report_path, json.dumps(report, indent=1))
        if a.root:
            root_parent = under_build(a.root)
            if within(out, root_parent):
                raise InputError(f"--root {a.root} contains the output dir")
            if root_parent.exists() and (root_parent.is_symlink() or
                                         not root_parent.is_dir() or
                                         any(root_parent.iterdir())):
                raise InputError(f"--root {a.root} must be absent or an empty "
                                 "directory (a fresh sandbox per run)")
        else:
            root_parent = out / "sandbox"
        out_before = tree_state(out)

        install = None
        if a.install_data == "auto":
            if a.game_version == "1.14d":
                install = INSTALL_BASE_SRC
                need = list(INSTALL_BASE_FILES)
                if a.patch_d2 is None:
                    need.append("patch_d2.mpq")
                miss = [str(install / n) for n in need
                        if not (install / n).is_file()]
                if miss:
                    raise InputError(f"--install-data auto (1.14d): missing sources {miss}")
            else:
                install = prepare_install(INSTALL_AUTO_DIR)
        elif a.install_data is not None:
            install = Path(a.install_data)
            if not install.is_dir():
                raise InputError(f"--install-data {install} is not a directory")
        patch_d2 = None
        if a.patch_d2 is not None:
            if install is None:
                raise InputError("--patch-d2 requires --install-data / --install-dir")
            patch_d2 = a.patch_d2
            if not patch_d2.is_file():
                raise InputError(f"--patch-d2 {patch_d2} is not a regular file")
        state = None
        if a.state_dir is not None:
            state = under_build(a.state_dir)
            if within(state, out) or within(out, state):
                raise InputError("--state-dir must not overlap --out")
        missing = [str(p) for p in (a.image, a.lib, PROBE_SRC,
                                    *[PROBE_SRC.parent / n for n in PROBE_UNITS])
                   if not p.is_file()]
        if a.input is not None and not a.input.is_file():
            missing.append(str(a.input))
        missing += [str(a.runtime_dir / n) for n in RUNTIME
                    if not (a.runtime_dir / n).is_file()]
        missing += [str(s) for s in a.extra_src if not s.is_file()]
        if missing:
            report.update(status="missing-inputs", missing=missing)
            write_confined(out, report_path, json.dumps(report, indent=1))
            print("run_boot: MISSING INPUTS (nothing run):")
            for m in missing:
                print(f"  {m}")
            return 2
        meta_missing = [str(p) for p in (a.boot_toml, a.required) if not p.is_file()]
        if meta_missing:
            report["missing_stage_metadata"] = meta_missing
            print(f"run_boot: stage metadata absent ({', '.join(meta_missing)}); "
                  "no stage annotation")

        # ---- freeze: the build and the runs read only these copies ----
        fz = Frozen(out / "inputs")
        image = fz.add(a.image, "image", fz.root / "image" / a.image.name)
        lib = fz.add(a.lib, "lib", fz.root / "lib" / a.lib.name)
        boot_toml = (fz.add(a.boot_toml, "metadata", fz.root / "meta" / a.boot_toml.name)
                     if a.boot_toml.is_file() else a.boot_toml)
        required = (fz.add(a.required, "metadata", fz.root / "meta" / a.required.name)
                    if a.required.is_file() else a.required)
        inc_dirs = []
        for d in dict.fromkeys([a.adapter_inc_dir.resolve(), a.runtime_inc_dir.resolve()]):
            inc_dirs.append(fz.add_tree(d, "*.h", "header"))
        if a.media_preflight:
            for directory in (ROOT / "platform/host", ROOT / "platform/apple"):
                inc_dirs.append(fz.add_tree(directory, "*.h", "header"))
        adapter_inc = fz.dir_for(a.adapter_inc_dir)
        src_dirs = {a.runtime_dir, a.adapter_src_dir, PROBE_SRC.parent,
                    *[s.parent for s in a.extra_src]}
        for d in src_dirs:                     # quoted includes next to sources
            if d.is_dir():
                for h in sorted(d.glob("*.h")):
                    fz.add(h, "header")
        probe_src = fz.add(PROBE_SRC, "unit")
        for n in PROBE_UNITS:
            fz.add(PROBE_SRC.parent / n, "unit")
        runtime_dir = fz.dir_for(a.runtime_dir)
        for n in RUNTIME:
            fz.add(a.runtime_dir / n, "unit")
        adapter_src = fz.dir_for(a.adapter_src_dir)
        with confined_dir(adapter_src, create=True):
            pass
        if a.adapter_src_dir.is_dir():
            for s in sorted(a.adapter_src_dir.glob("*_adapters.c")):
                fz.add(s, "unit")
        extra_src = [fz.add(s, "unit") for s in a.extra_src]
        input_script = (fz.add(a.input, "input", fz.root / "input" / a.input.name)
                        if a.input is not None else None)

        order, names, req = load_stages(boot_toml, required)
        lanes = discover_lanes(adapter_src, adapter_inc)
        for r in lanes:
            for k in ("source", "header"):
                rec = fz.record(Path(r[k])) if r[k] else None
                r[f"live_{k}"] = rec["live"] if rec else None
                if rec and k == "header":
                    rec["role"] = "lane-header"
        extra_calls, gaps = registrar_calls(lanes, a.call_registrar)
        for r in lanes:
            r.pop("_decls", None)
        report["lanes"] = lanes
        for r in lanes:
            extra = f" ({r['param']})" if r["status"] == "unsupported-signature" else ""
            if r["function"]:
                extra += f" via {r['function']}()"
            if not r["expected"]:
                extra += " [extra lane]"
            print(f"lane {r['lane']:17s} {r['status']}{extra}")
        report["lane_issues"] = {r["lane"]: r["status"] for r in lanes
                                 if r["status"] != "linked"}
        if report["lane_issues"]:
            print("lane issues (reported, never stubbed): " + ", ".join(
                f"{k}={v}" for k, v in report["lane_issues"].items()))
        report["registrars_called_on_request"] = extra_calls
        report["registrar_gaps"] = gaps
        for g in gaps:
            print(f"registrar gap: {g['signature']} [{g['lane']}] — {g['reason']}")

        cc = find_cc(a.cc)
        report["compiler"] = compiler_identity(cc)

        policy_pairs: list = []

        def policy_reasons(pairs):
            """--strict folds for the HLE_AUDIT policies (P1#2, P2#3, P3#6).
            The probe already fails pre-guest when asked to enforce them;
            this re-checks the same evidence so --strict stays honest even
            when only the runner knows the policy was requested."""
            out = []
            if a.require_bound:
                bad = []
                for r, ann_ in pairs:
                    pf = r["preflight"] or {}
                    if a.require_bound == "all":
                        n = int(pf.get("unbound") or 0)
                        if n:
                            bad.append(f"{n} unbound IAT imports")
                    else:
                        n = sum(x.get("class") == "core"
                                for v in (ann_ or {}).get(
                                    "unbound_required_by_stage", {}).values()
                                for x in v)
                        if n:
                            bad.append(f"{n} unbound core imports")
                if bad:
                    out.append(f"require-bound {a.require_bound}: "
                               + "; ".join(bad))
            if a.require_levels:
                n = sum(len(r.get("level_mismatches", [])) for r, _ in pairs)
                if n:
                    out.append(f"require-levels: {n} level mismatch(es)")
            if a.fail_on_override:
                n = sum(len(r.get("overrides", [])) for r, _ in pairs)
                if n:
                    out.append(f"{n} override(s) with --fail-on-override")
            return out

        def finish_report(status=None, preflight_rc=None):
            """Hash the live inputs again, bind the compiled dependencies,
            record stability, confinement and the strict verdict, and
            write report.json. Returns the list of strict failures."""
            files = sorted(fz.by_frozen.values(), key=lambda r: r["frozen"])
            manifest = [r for r in files if r["role"] != "header" or r["compiled"]]
            gen = out / "boot_lanes.c"
            live_after = {r["live"]: file_digest(Path(r["live"])) for r in manifest}
            changed = sorted(r["live"] for r in manifest
                             if live_after[r["live"]] != {"size": r["size"],
                                                          "sha256": r["sha256"]})
            dep = report.get("dependency_binding", {})
            complete = bool(report.get("build", {}).get("ok")) and \
                not dep.get("unfrozen_dependencies") and \
                not dep.get("units_without_depfile")
            report["provenance"] = {
                "method": "frozen copy under <out>/inputs; built and run only "
                          "from it; compiler depfiles bind every header read",
                "inputs": len(manifest),
                "frozen_headers_unused": len(files) - len(manifest),
                "files": manifest,
                "before": {r["live"]: {"size": r["size"], "sha256": r["sha256"]}
                           for r in manifest},
                "after": live_after,
                "generated": {str(gen): file_digest(gen)},
                "changed": changed, "stable": not changed,
                "complete": complete}
            report["tree_stable"] = not changed
            report["measurements"] = (
                "final (built from the frozen inputs; live inputs unchanged "
                "during the run)" if not changed and complete else
                "PENDING: live inputs changed during the run; the numbers "
                "describe the frozen copy only — rerun on a stable tree"
                if changed else
                "PENDING: provenance incomplete (a compiled dependency was "
                "not frozen)")
            if changed:
                print("run_boot: WARNING live inputs changed during this run — "
                      "measurements are pending for the live tree:")
                for c in changed:
                    print(f"  {c}")
            report["confinement"] = scan_confinement(
                out, out_before,
                [] if within(root_parent, out) else [root_parent])
            if status:
                report["status"] = status
            reasons = []
            st = report["status"]
            if st not in ("returned", "preflight"):
                reasons.append(f"status {st}")
            if preflight_rc not in (None, 0):
                reasons.append(f"preflight rc={preflight_rc}")
            if changed:
                reasons.append(f"{len(changed)} live input(s) changed during the run")
            if not complete:
                reasons.append("provenance incomplete: " + json.dumps(
                    {k: list(v) if isinstance(v, dict) else v
                     for k, v in dep.items() if v}))
            if not report["confinement"]["ok"]:
                reasons.append(f"{len(report['confinement']['escapes'])} "
                               "symlink(s) under --out escape it")
            reasons += policy_reasons(policy_pairs)
            report["strict"] = {"requested": a.strict, "pass": not reasons,
                                "reasons": reasons}
            write_confined(out, report_path, json.dumps(report, indent=1))
            return reasons

        b = build_probe(cc, out, lib, lanes, runtime_dir, inc_dirs, extra_src,
                        sanitize=a.sanitize, probe_src=probe_src,
                        extra_calls=extra_calls, extra_cflags=media_flags,
                        extra_libs=media_libs)
        report["build"] = b
        report["dependency_binding"] = bind_dependencies(b, fz, out)
        own = [w for w in b["warnings"] if "boot_probe.c" in w or "boot_lanes.c" in w]
        print(f"build: {'ok' if b['ok'] else 'FAILED'}; {len(b['warnings'])} warnings "
              f"({len(own)} in probe/lanes)")
        unf = report["dependency_binding"]["unfrozen_dependencies"]
        if unf:
            print(f"run_boot: compiled dependencies outside the frozen inputs: {sorted(unf)}")
        if not b["ok"]:
            print("  " + b["errors"][:1500])
            finish_report("build-failed")
            return 3
        exe = Path(b["exe"])
        default_allow_unused = (
            (*DEFAULT_ALLOW_UNUSED, *UNUSED_114B_ONLY)
            if a.game_version == "1.14d" else DEFAULT_ALLOW_UNUSED
        )
        if a.no_run:
            media_args = []
            if a.media_preflight:
                # Identity describes the frozen library plus every compiled unit
                # and header (including generated lane C), with compiler/link flags.
                # No placeholders and no re-reading mutable source inputs.
                if (report["dependency_binding"]["unfrozen_dependencies"] or
                        report["dependency_binding"]["units_without_depfile"]):
                    raise InputError("media preflight refuses incomplete build provenance")
                closure = {"lib": file_digest(lib),
                           "build": b,
                           "compiled": sorted((r["frozen"], r["sha256"])
                               for r in fz.by_frozen.values() if r["compiled"]),
                           "lanes": file_digest(out / "boot_lanes.c")}
                closure_hash = hashlib.sha256(json.dumps(
                    closure, sort_keys=True).encode()).hexdigest()
                with confined_dir(root_parent, create=True):
                    pass
                media_args = ["--media-preflight", "--media-pe-sha256",
                              file_digest(image)["sha256"], "--media-closure-sha256", closure_hash,
                              "--module-path", a.module_path or "C:\\Game.exe",
                              "--cwd", a.cwd or "C:\\", "--root", str(root_parent.resolve()),
                              "--d2gfx", a.d2gfx, "--timeout", str(a.timeout)]
                report["media_preflight"] = {"pe_sha256": file_digest(image)["sha256"],
                    "closure_sha256": closure_hash, "identity_inputs": closure,
                    "output": "none", "guest_start": False}
            unused_args = [x for spec in (*default_allow_unused,
                                          *a.allow_unused)
                           for x in ("--allow-unused", spec)]
            policy_args = []
            if a.require_bound:
                policy_args += ["--require-bound", a.require_bound]
            if a.required and (a.require_bound == "core" or a.require_levels):
                policy_args += ["--required-imports", str(a.required)]
            if a.require_levels:
                policy_args += ["--require-levels"]
            if a.fail_on_override:
                policy_args += ["--fail-on-override"]
            p = subprocess.run([str(exe), "--image", str(image),
                                "--preflight-only", "--cmdline", a.cmdline,
                                *unused_args, *policy_args, *media_args],
                               capture_output=True, text=True, timeout=120,
                               env=probe_env(a.sanitize))
            write_confined(out, out / "preflight.stdout.txt", p.stdout)
            res = parse_output(p.stdout)
            ann = annotate(res, order, names, req)
            policy_pairs.append((res, ann))
            report.update(preflight=res["preflight"], annotation=ann,
                          preflight_rc=p.returncode,
                          registrations=res["registrations"],
                          level_mismatches=res["level_mismatches"],
                          overrides=res["overrides"],
                          un_impl=sorted({ln[8:] for ln in p.stderr.splitlines()
                                          if ln.startswith("UN_IMPL ")}),
                          preflight_sanitizer=sanitizer_findings(p.stderr))
            pf = res["preflight"] or {}
            if a.media_preflight:
                print(f"media preflight: rc={p.returncode}; output=none; guest-start disabled")
            else:
                print(f"preflight: {pf.get('bound', '?')}/{pf.get('imports', '?')} "
                      f"IAT imports bound; first stage with unbound core imports: "
                      f"{ann['first_stage_with_unbound_core']}")
            ok = p.returncode == 0 and res["end"] and not report["preflight_sanitizer"]
            reasons = finish_report("preflight" if ok else "preflight-failed",
                                    p.returncode)
            if not ok:
                return 1
            return 1 if a.strict and reasons else 0
        runs = []
        with confined_dir(root_parent, create=True):
            pass
        active_plans = PLANS_BY_VERSION[a.game_version]
        for plan in plans:
            if plan == "custom":
                if a.entry is None:
                    raise InputError("--plan custom needs --entry")
                entry, args = a.entry, a.arg
            elif plan in NAMED_PLANS_114D:
                entry, args = NAMED_PLANS_114D[plan]["entry"], []
            else:
                entry, args = active_plans[plan]["entry"], []
            run = run_plan(exe, image, plan, entry, args, a.cmdline,
                           root_parent / plan, a.timeout, out, a.trace,
                           a.module_path, a.sanitize, tuple(a.workaround),
                           install, a.d2gfx, tuple(a.reg), state,
                           input_script, a.cwd,
                           tuple((*default_allow_unused, *a.allow_unused)),
                           require_bound=a.require_bound,
                           required_imports=a.required,
                           require_levels=a.require_levels,
                           fail_on_override=a.fail_on_override,
                           patch_d2=patch_d2, winsock_mode=a.winsock,
                           winsock_allow=a.winsock_allow,
                           winsock_log=a.winsock_log)
            run["annotation"] = annotate(run["parsed"], order, names, req)
            runs.append(run)
            for line in summarize(run, run["annotation"]):
                print(line)
        report["runs"] = runs
        policy_pairs.extend((r["parsed"], r["annotation"]) for r in runs)
        statuses = [r["status"] for r in runs]
        overall = ("returned" if all(s == "returned" for s in statuses)
                   else next(s for s in statuses if s != "returned"))
        first = next((r for r in runs if r["status"] != "returned"), None)
        if first:
            report["first_blocker"] = {"plan": first["plan"], "status": first["status"],
                                       "blocker": first["parsed"]["blocker"]}
        reasons = finish_report(overall)
        print(f"report: {report_path}")
        if reasons:
            print("strict conditions not met: " + "; ".join(reasons))
        return 1 if a.strict and reasons else 0
    except InputError as exc:
        print(f"run_boot: {exc}")
        return 2


if __name__ == "__main__":
    sys.exit(main())
