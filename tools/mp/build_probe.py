#!/usr/bin/env python3
"""Bounded private boot_probe build for TCP/IP sessions.

Same method as build/live-input-resume/build.json: recompile only the units
this lane changes (platform/host/boot_probe.c, runtime/src/winsock_adapters.c)
and the ones the probe gained since the retained build (the guest hook table
in runtime/src/cpu.c, platform/host/game_control.c) against a frozen copy of
the retained walkfix headers plus the changed ones, then relink every other
retained walkfix object and the retained archive unchanged. Never writes build/game/libgame114b.a or any
retained object. Records full argv and every source/object hash in
OUT/build.json.

    nice -n 10 python3 tools/mp/build_probe.py build/w80-tcpip/probe-NAME
"""
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / "build/impl-walkfix/run1"
SHARED_ARCHIVE = ROOT / "build/game/libgame114b.a"
SHARED_SHA = "c4b272536294c60767f48ce2f0037a169622c1a5c3ea991b450b776b64ccbea1"
FLAGS = ["-std=c11", "-O1", "-g", "-fno-strict-aliasing", "-Wall", "-Wextra", "-Werror"]
LANE_DEFS = ["-Dd2r_register_shim=d2r_boot_traced_register_shim",
             "-Dd2r_register_shim_ordinal=d2r_boot_traced_register_shim_ordinal"]
REPLACED = {"00_boot_probe.o", "35_winsock_adapters.o"}
REPLACED_STEMS = ("cpu",)          # retained NN_<stem>.o rebuilt from the worktree


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    out = Path(argv[0]).resolve()
    out.mkdir(parents=True, exist_ok=False)
    archive = BASE / "inputs/lib/libgame114b.a"
    if sha(archive) != SHARED_SHA or sha(SHARED_ARCHIVE) != SHARED_SHA:
        print("FAIL retained/shared archive hash changed", file=sys.stderr)
        return 1
    inc = out / "include"
    shutil.copytree(BASE / "inputs/d00_include", inc)
    src = out / "src"
    src.mkdir()
    changed = {
        "include/d2r/winsock_adapters.h": ROOT / "runtime/include/d2r/winsock_adapters.h",
        "include/d2r/cpu.h": ROOT / "runtime/include/d2r/cpu.h",
        "src/boot_probe.c": ROOT / "platform/host/boot_probe.c",
        "src/game_control.h": ROOT / "platform/host/game_control.h",
        "src/game_control.c": ROOT / "platform/host/game_control.c",
        "src/cpu.c": ROOT / "runtime/src/cpu.c",
        "src/winsock_adapters.c": ROOT / "runtime/src/winsock_adapters.c",
    }
    for rel, origin in changed.items():
        (out / rel).unlink(missing_ok=True)  # frozen copies are read-only
        shutil.copyfile(origin, out / rel)
    cc = shutil.which("cc") or "cc"
    units = [
        (src / "boot_probe.c", out / "boot_probe.o", []),
        (src / "game_control.c", out / "game_control.o", []),
        (src / "cpu.c", out / "cpu.o", []),
        (src / "winsock_adapters.c", out / "winsock_adapters.o", LANE_DEFS),
    ]
    compile_argv = []
    for source, obj, extra in units:
        cmd = [cc] + FLAGS + [f"-I{inc}"] + extra + [
            "-MMD", "-MF", str(obj.with_suffix(".d")), "-c", str(source), "-o", str(obj)]
        compile_argv.append(cmd)
        subprocess.run(cmd, check=True)
    retained = sorted(p for p in (BASE / "obj").glob("*.o")
                      if p.name not in REPLACED
                      and p.stem.split("_", 1)[-1] not in REPLACED_STEMS)
    exe = out / "boot_probe"
    link = [cc] + [str(obj) for _, obj, _ in units] + [
        str(p) for p in retained] + [str(archive), "-lm", "-pthread", "-o", str(exe)]
    subprocess.run(link, check=True)
    frozen_inc = {str(p.relative_to(inc)): sha(p) for p in sorted(inc.rglob("*")) if p.is_file()}
    record = {
        "method": "bounded private relink (tools/mp/build_probe.py)",
        "compiler": subprocess.run([cc, "--version"], capture_output=True,
                                   text=True).stdout.splitlines()[0],
        "compile": compile_argv,
        "link": link,
        "changed_sources_sha256": {rel: sha(out / rel) for rel in changed},
        "worktree_sources_sha256": {str(o.relative_to(ROOT)): sha(o) for o in changed.values()},
        "frozen_include_sha256": frozen_inc,
        "retained_objects_sha256": {p.name: sha(p) for p in retained},
        "archive": {"path": str(archive), "sha256": sha(archive)},
        "shared_archive_sha256_after": sha(SHARED_ARCHIVE),
        "probe_sha256": sha(exe),
    }
    (out / "build.json").write_text(json.dumps(record, indent=1) + "\n")
    print(json.dumps({"probe": str(exe), "sha256": record["probe_sha256"]}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
