#!/usr/bin/env python3
"""w80-tcpip test driver: containment, traffic log and registration paths.

    nice -n 10 python3 tests/w80_tcpip/run_tests.py --cc gcc [--sanitize]
    nice -n 10 python3 tests/w80_tcpip/run_tests.py --cc clang [--sanitize]

1. winsock_contain_test.c: the real runtime/src/winsock_adapters.c allowlist,
   resolver containment, accept containment, JSON-lines traffic log and
   registration (invalid D2R_WINSOCK_ALLOW fails registration).
2. The real platform/host/boot_probe.c linked with tests/w80_tcpip/
   probe_lanes.c lane tables and run --preflight-only on an authored PE that
   imports WS2_32 ordinals: production order passes with mode/allow lines and
   WS2_32 imports bound to the winsock lane; reversed order, a failing
   registrar, an invalid allowlist and a missing lane all fail BEFORE any
   guest entry; a build linking no winsock source still links (weak refs).
3. tests/w80_tcpip/test_mp_tools.py (stdlib unittest for tools/mp/).

Every invocation compiles serially into its own build/w80-tcpip/tests/ dir.
No game file, network peer or private input is required.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
FLAGS = ["-std=c11", "-O1", "-g", "-fno-strict-aliasing", "-Wall", "-Wextra", "-Werror"]
SAN = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
CORE = ["winshim", "dispatch", "cpu", "pe_image", "address_space"]
PROBE_CORE = CORE + ["user32shim", "d2gfx_driver", "palette", "raster", "font_raster",
                     "font_tbl", "dc6", "tbl"]
LANE_DEFS = ["-Dd2r_register_shim=d2r_boot_traced_register_shim",
             "-Dd2r_register_shim_ordinal=d2r_boot_traced_register_shim_ordinal"]
ORDINALS = [1, 2, 3, 4, 5, 6, 9, 10, 11, 12, 13, 15, 16, 18, 19, 21, 23, 52, 57,
            111, 112, 115, 116, 151]  # the 24 WS2_32 ordinals 1.14b imports


def synthetic_pe() -> bytes:
    """Two-section PE32 importing WS2_32 by ordinal (layout as winsock_test)."""
    pe = bytearray(0xa00)
    def p16(o, v): struct.pack_into("<H", pe, o, v)
    def p32(o, v): struct.pack_into("<I", pe, o, v)
    pe[0:2] = b"MZ"; p32(0x3c, 0x40); pe[0x40:0x44] = b"PE\0\0"
    coff, opt = 0x44, 0x44 + 20
    sec = opt + 224
    p16(coff, 0x14c); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x102)
    p16(opt, 0x10b); p32(opt + 16, 0x1000); p32(opt + 28, 0x400000)
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p32(opt + 56, 0x3000)
    p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16)
    p32(opt + 104, 0x2000); p32(opt + 108, 40)
    pe[sec:sec + 5] = b".text"; p32(sec + 8, 0x1000); p32(sec + 12, 0x1000)
    p32(sec + 16, 0x200); p32(sec + 20, 0x400); p32(sec + 36, 0x60000020)
    sec += 40
    pe[sec:sec + 6] = b".rdata"; p32(sec + 8, 0x1000); p32(sec + 12, 0x2000)
    p32(sec + 16, 0x400); p32(sec + 20, 0x600); p32(sec + 36, 0x40000040)
    pe[0x400] = 0xc3
    p32(0x600, 0x2100); p32(0x60c, 0x2300); p32(0x610, 0x2200)
    pe[0x900:0x90b] = b"WS2_32.dll\0"
    for i, o in enumerate(ORDINALS):
        p32(0x700 + 4 * i, 0x80000000 | o); p32(0x800 + 4 * i, 0x80000000 | o)
    return bytes(pe)


class Runner:
    def __init__(self, cc: str, sanitize: bool):
        self.cc, self.sanitize = cc, sanitize
        base = ROOT / "build/w80-tcpip/tests"
        base.mkdir(parents=True, exist_ok=True)
        self.dir = Path(tempfile.mkdtemp(prefix=f"{cc}-{'san' if sanitize else 'plain'}-",
                                         dir=base))
        self.flags = FLAGS + (SAN if sanitize else [])
        self.env = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:halt_on_error=1",
                        UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1",
                        W80_TEST_DIR=str(self.dir))
        for k in ("D2R_WINSOCK_MODE", "D2R_WINSOCK_ALLOW"):
            self.env.pop(k, None)
        self.failures = []
        self.passed = 0

    def compile(self, out: str, sources, extra=(), link=False):
        target = self.dir / out
        cmd = [self.cc] + self.flags + [f"-I{ROOT / 'runtime/include'}"] + list(extra)
        cmd += [str(s) for s in sources]
        cmd += (["-pthread", "-lm", "-o", str(target)] if link else ["-c", "-o", str(target)])
        subprocess.run(cmd, check=True)
        return target

    def check(self, name: str, ok: bool, detail: str = ""):
        if ok:
            self.passed += 1
            print(f"PASS {name}")
        else:
            self.failures.append(name)
            print(f"FAIL {name}\n{detail}")

    def contain_test(self):
        exe = self.compile("winsock_contain_test", [HERE / "winsock_contain_test.c",
                           ROOT / "runtime/src/winsock_adapters.c",
                           ROOT / "runtime/src/socket_stub_adapters.c"] +
                          [ROOT / f"runtime/src/{m}.c" for m in CORE], link=True)
        res = subprocess.run([str(exe)], capture_output=True, text=True, env=self.env,
                             timeout=60)
        self.check("winsock_contain_test", res.returncode == 0 and
                   "winsock_contain_test: all checks passed" in res.stdout,
                   res.stdout + res.stderr)

    def build_probes(self):
        """Real boot_probe.c + adapters (lane -D renames, as run_boot.py builds
        them) + production core; one executable per probe_lanes.c variant."""
        core = [self.compile(f"core-{m}.o", [ROOT / f"runtime/src/{m}.c"]) for m in PROBE_CORE]
        probe = self.compile("boot_probe.o", [ROOT / "platform/host/boot_probe.c"])
        stub = self.compile("socket_stub.o", [ROOT / "runtime/src/socket_stub_adapters.c"],
                            LANE_DEFS)
        ws = self.compile("winsock.o", [ROOT / "runtime/src/winsock_adapters.c"], LANE_DEFS)
        exes = []
        for variant in range(4):
            lanes = self.compile(f"lanes{variant}.o", [HERE / "probe_lanes.c"],
                                 [f"-DW80_LANES={variant}"])
            adapters = [stub] + ([] if variant == 3 else [ws])
            exes.append(self.compile(f"boot_probe_v{variant}", [probe, lanes] + adapters + core,
                                     link=True))
        return exes

    def probe(self, exe, args, env=None, fds=()):
        run_env = dict(self.env, **(env or {}))
        cmd = [str(exe), "--image", str(self.pe), "--preflight-only"] + args
        return subprocess.run(cmd, capture_output=True, text=True, env=run_env,
                              timeout=60, pass_fds=fds)

    def probe_tests(self):
        self.pe = self.dir / "ws2.exe"
        self.pe.write_bytes(synthetic_pe())
        v0, v1, v2, v3 = self.build_probes()
        def has(res, *lines):
            return all(any(ln.startswith(want) for ln in res.stdout.splitlines()) for want in lines)
        def lacks(res, *prefixes):
            return not any(ln.startswith(p) for ln in res.stdout.splitlines() for p in prefixes)
        detail = lambda r: f"rc={r.returncode}\n{r.stdout[-3000:]}\n{r.stderr[-3000:]}"
        log = self.dir / "probe-winsock.jsonl"
        fd = os.open(log, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        r = self.probe(v0, ["--winsock", "real", "--winsock-log-fd", str(fd)], fds=(fd,))
        os.close(fd)
        self.check("real mode, production order: set_mode 0, rc 24 then 30, imports bound",
                   r.returncode == 0 and has(r, "WINSOCK-SETUP set_mode=real rc=0",
                       "LANE socket_stub linked rc=24", "LANE winsock linked rc=30",
                       "WINSOCK mode=real allow=127.0.0.0/8 log=fd socket_stub_rc=24 "
                       "winsock_rc=30 want=30 order=ok",
                       "IMPORT WS2_32!#4 shim lane=winsock", "IMPORT WS2_32!#23 shim lane=winsock",
                       "PREFLIGHT imports=24 bound=24 unbound=0")
                   and lacks(r, "FAIL", "RUN "), detail(r))
        r = self.probe(v0, [], env={"D2R_WINSOCK_MODE": "real",
                                    "D2R_WINSOCK_ALLOW": "127.0.0.1/32,10.80.0.1"})
        self.check("real mode from environment with D2R_WINSOCK_ALLOW",
                   r.returncode == 0 and has(r, "WINSOCK mode=real allow=127.0.0.1/32,"
                                                "10.80.0.1/32 log=none") and lacks(r, "FAIL"),
                   detail(r))
        r = self.probe(v0, [], env={"D2R_WINSOCK_MODE": "real", "D2R_WINSOCK_ALLOW": "1.2.3"})
        self.check("invalid D2R_WINSOCK_ALLOW: registrar -1 fails pre-guest",
                   r.returncode == 1 and has(r, "LANE winsock linked rc=-1",
                                             "FAIL winsock registrar rc=-1 (pre-guest)")
                   and lacks(r, "PREFLIGHT", "RUN "), detail(r))
        r = self.probe(v0, [], env={"D2R_WINSOCK_MODE": "bogus"})
        self.check("invalid D2R_WINSOCK_MODE fails pre-guest",
                   r.returncode == 1 and has(r, "FAIL winsock registrar rc=-1 (pre-guest)")
                   and lacks(r, "PREFLIGHT"), detail(r))
        r = self.probe(v0, ["--winsock", "real", "--winsock-allow", "10.0.0.0/33"])
        self.check("invalid --winsock-allow is a usage failure before lanes",
                   r.returncode == 2 and has(r, "FAIL invalid --winsock-allow")
                   and lacks(r, "LANE "), detail(r))
        r = self.probe(v0, ["--winsock", "real", "--winsock-allow", "none"])
        self.check("--winsock-allow none accepted (everything refused)",
                   r.returncode == 0 and has(r, "WINSOCK mode=real allow=none"), detail(r))
        r = self.probe(v0, [])
        self.check("default offline mode keeps legacy behaviour",
                   r.returncode == 0 and has(r, "WINSOCK mode=offline allow=- log=none "
                                                "socket_stub_rc=24 winsock_rc=30") and
                   lacks(r, "WINSOCK-SETUP", "FAIL"), detail(r))
        r = self.probe(v1, ["--winsock", "real"])
        self.check("reversed lane order fails pre-guest in real mode",
                   r.returncode == 1 and has(r, "OVERRIDE socket_stub replaces winsock",
                       "WINSOCK mode=real", "FAIL real winsock needs socket_stub then winsock")
                   and "order=socket_stub-after-winsock" in r.stdout
                   and lacks(r, "PREFLIGHT"), detail(r))
        r = self.probe(v2, [])
        self.check("failing winsock registrar fails pre-guest even offline",
                   r.returncode == 1 and has(r, "FAIL winsock registrar rc=-1 (pre-guest)")
                   and lacks(r, "PREFLIGHT"), detail(r))
        r = self.probe(v3, [])
        self.check("build without winsock source links (weak refs) and runs offline",
                   r.returncode == 0 and has(r, "LANE winsock no-register-function rc=-")
                   and lacks(r, "WINSOCK", "FAIL"), detail(r))
        r = self.probe(v3, ["--winsock", "real"])
        self.check("--winsock real without the lane fails pre-guest",
                   r.returncode == 1 and has(r, "FAIL winsock options need the linked winsock lane")
                   and lacks(r, "LANE "), detail(r))
        rd = os.open(self.pe, os.O_RDONLY)
        r = self.probe(v0, ["--winsock-log-fd", str(rd)], fds=(rd,))
        os.close(rd)
        self.check("read-only --winsock-log-fd is rejected",
                   r.returncode == 2 and has(r, "FAIL winsock log descriptor"), detail(r))
        text = log.read_text()
        self.check("preflight-only run writes no traffic (no guest calls)", text == "",
                   repr(text[:200]))

    def tool_tests(self):
        res = subprocess.run([sys.executable, "-B", str(HERE / "test_mp_tools.py")],
                             capture_output=True, text=True, env=self.env, timeout=120)
        self.check("tools/mp unit tests", res.returncode == 0, res.stdout + res.stderr)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--cc", default="gcc")
    ap.add_argument("--sanitize", action="store_true")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args(argv)
    r = Runner(args.cc, args.sanitize)
    try:
        r.contain_test()
        r.probe_tests()
        r.tool_tests()
    finally:
        if not args.keep and not r.failures:
            shutil.rmtree(r.dir, ignore_errors=True)
    mode = "sanitize" if args.sanitize else "plain"
    print(f"w80_tcpip: {r.passed} passed, {len(r.failures)} failed ({args.cc}, {mode})"
          + ("" if not r.failures else f"; kept {r.dir}"))
    return 1 if r.failures else 0


if __name__ == "__main__":
    sys.exit(main())
