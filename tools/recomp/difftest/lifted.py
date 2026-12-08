"""lifted.py — build and run the LIFTED side of a differential test.

Per function:
  1. lift it alone with the production lifter (pcodelift.FuncLifter +
     emit_tu, selected = {entry}) — every call out of it becomes
     d2r_call_extern / d2r_dispatch, which the harness turns into stubs;
  2. instrument: insert `dt_step(c, pc);` before the first p-code op of
     every instruction (step budget + per-instruction trace), and append the
     entry thunk the harness calls;
  3. compile with the lifter's release flags and link against the shared
     harness objects (harness.c, address_space.c, cpu.c with the three
     renamed entry points — see harness.c);
  4. write the case file (seeds + oracle-discovered pages), run the binary,
     parse its text output into LiftedResult objects.

The lifter is imported as a library so its current state (it is being
extended concurrently) is what gets tested; the source hash is recorded in
the report.
"""
from __future__ import annotations

import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))

from state import FLAGS, GPRS, PAGE, SeedState              # noqa: E402
from paths import destination                              # noqa: E402

# Lifter + runtime sources under test. A sweep pins them with snapshot():
# the lifter is edited concurrently, so a run copies pcodelift.py and the
# runtime sources it compiles into its workdir first and uses only the copy.
SRC = {"root": ROOT}
LIFTER_FILES = ["tools/recomp/pcodelift.py"]
RUNTIME_FILES = ["runtime/src/cpu.c", "runtime/src/address_space.c"]
DIFFTEST_FILES = ["run.py", "index.py", "image.py", "state.py", "emu.py",
                  "lifted.py", "compare.py", "harness.c", "paths.py",
                  "context.py", "boot.py"]


def runtime_inc() -> Path:
    return SRC["root"] / "runtime" / "include"


def snapshot(dest: Path, extra_runtime: list[str] = (),
             lifter: Path | None = None,
             runtime_root: Path | None = None) -> str:
    """Copy the lifter, runtime/include and the runtime sources the harness
    links into `dest`, make it the source root of this process (and of
    forked workers) and load pcodelift from the copy. Returns its hash.

    Private variants (perf, lifter experiments): `lifter` replaces
    tools/recomp/pcodelift.py; `runtime_root` is a tree laid out like the
    repository root whose runtime/include and runtime/src files replace
    the live ones (missing files fall back to the live tree)."""
    import importlib.util
    dest = destination(dest)
    if dest.exists():
        shutil.rmtree(dest)

    def origin(rel: str) -> Path:
        if lifter is not None and rel in LIFTER_FILES:
            return Path(lifter)
        if runtime_root is not None and (Path(runtime_root) / rel).exists():
            return Path(runtime_root) / rel
        return ROOT / rel
    for rel in LIFTER_FILES + RUNTIME_FILES + list(extra_runtime):
        (dest / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(origin(rel), dest / rel)
    shutil.copytree(ROOT / "runtime/include", dest / "runtime/include")
    if runtime_root is not None and (Path(runtime_root) /
                                     "runtime/include").is_dir():
        shutil.copytree(Path(runtime_root) / "runtime/include",
                        dest / "runtime/include", dirs_exist_ok=True)
    SRC["root"] = dest
    SRC["extra"] = list(extra_runtime)
    spec = importlib.util.spec_from_file_location(
        "pcodelift", dest / "tools/recomp/pcodelift.py")
    mod = importlib.util.module_from_spec(spec)
    sys.modules["pcodelift"] = mod
    spec.loader.exec_module(mod)
    return lifter_hash()


def source_hashes(root: Path | None = None) -> dict[str, str]:
    """sha256 (12 hex) of every lifter/runtime file under `root`."""
    root = root or SRC["root"]
    files = LIFTER_FILES + RUNTIME_FILES + list(SRC.get("extra", []))
    files += sorted(str(p.relative_to(root)) for p in
                    (root / "runtime/include").rglob("*") if p.is_file())
    return {f: hashlib.sha256((root / f).read_bytes()).hexdigest()[:12]
            for f in files if (root / f).exists()}
RENAMES = ["-Dd2r_call_extern=d2r_call_extern__dt_orig",
           "-Dd2r_dispatch=d2r_dispatch__dt_orig",
           "-Dd2r_store=d2r_store__dt_orig"]

OP_COMMENT = re.compile(r"^    /\* ([0-9a-f]{8})\.(\d+) [A-Z0-9_]+ \*/$")


def cc() -> str:
    for c in (os.environ.get("CC"), "cc", "gcc", "clang"):
        if c and shutil.which(c):
            return c
    raise RuntimeError("no C compiler")


def lifter_hash() -> str:
    """Hash of the lifter/runtime under test (the snapshot when pinned)
    plus the difftest sources (always the live tree: they run this
    process)."""
    root = SRC["root"]
    h = hashlib.sha256()
    for p in ("tools/recomp/pcodelift.py", "runtime/src/cpu.c",
              "runtime/include/d2r/cpu.h", "runtime/src/address_space.c",
              "runtime/include/d2r/address_space.h"):
        h.update((root / p).read_bytes())
    for p in SRC.get("extra", []):
        h.update((root / p).read_bytes())
    for name in DIFFTEST_FILES:
        if (HERE / name).exists():
            h.update((HERE / name).read_bytes())
    return h.hexdigest()[:12]


def difftest_hash() -> str:
    h = hashlib.sha256()
    for name in DIFFTEST_FILES:
        if (HERE / name).exists():
            h.update((HERE / name).read_bytes())
    return h.hexdigest()[:12]


# Host-dependent runtime hooks the harness replaces with deterministic
# versions (state.CPUID / TSC0) when the runtime provides them: exact
# prototype in cpu.h -> (rename for cpu.c, feature macro for harness.c).
HOST_HOOKS = [
    ("uint32_t d2r_cpuid(d2r_cpu *c, uint32_t leaf, uint32_t pc);",
     "-Dd2r_cpuid=d2r_cpuid__dt_orig", "-DDT_HAVE_CPUID"),
    ("uint64_t d2r_rdtsc(void);",
     "-Dd2r_rdtsc=d2r_rdtsc__dt_orig", "-DDT_HAVE_RDTSC"),
]


def build_runtime(objdir: Path, opt: str) -> list[str]:
    """Compile the shared harness objects once per run (cheap: 3 TUs)."""
    objdir = destination(objdir)
    objdir.mkdir(parents=True, exist_ok=True)
    root = SRC["root"]
    flags = ["-std=c11", opt, "-g", "-Wall", "-Wextra", "-fno-strict-aliasing",
             f"-I{runtime_inc()}"] + list(SRC.get("cflags", []))
    cpu_h = (runtime_inc() / "d2r" / "cpu.h").read_text()
    renames, feats = list(RENAMES), []
    for proto, ren, feat in HOST_HOOKS:
        if proto in cpu_h:
            renames.append(ren)
            feats.append(feat)
    jobs = [
        (root / "runtime/src/cpu.c", objdir / "cpu_dt.o", renames),
        (root / "runtime/src/address_space.c", objdir / "address_space.o", []),
        (HERE / "harness.c", objdir / "harness.o", feats),
    ] + [(root / rel, objdir / (Path(rel).stem + "_x.o"), [])
         for rel in SRC.get("extra", [])]
    out = []
    for src, obj, extra in jobs:
        obj = destination(obj)
        cmd = [cc()] + flags + extra + ["-c", str(src), "-o", str(obj)]
        p = subprocess.run(cmd, capture_output=True, text=True,
                           env={**os.environ, "TMPDIR": str(objdir)})
        if p.returncode != 0 or p.stderr.strip():
            raise RuntimeError(f"runtime build failed: {' '.join(cmd)}\n"
                               f"{p.stderr}")
        out.append(str(obj))
    return out


# Negative-control mutants (run.py --mutate): rewrite ops BEFORE lifting so
# the lifted C carries a known semantic bug; the oracle must catch it and
# triage must point at the original op. op-rename mutants keep operand shape.
MUTANTS = {
    "SBORROW>SCARRY": ("INT_SBORROW", "INT_SCARRY"),
    "CARRY>LESS": ("INT_CARRY", "INT_LESS"),
    "SRIGHT>RIGHT": ("INT_SRIGHT", "INT_RIGHT"),
    "SEXT>ZEXT": ("INT_SEXT", "INT_ZEXT"),
    "SLESS>LESS": ("INT_SLESS", "INT_LESS"),
    "AND>OR": ("INT_AND", "INT_OR"),
    "SUBPIECE@0": ("SUBPIECE", None),
}


def mutate(func: dict, name: str) -> tuple[dict, int]:
    src, dst = MUTANTS[name]
    hits = 0
    ops = []
    for o in func["ops"]:
        if o["op"] == src:
            o = dict(o)
            if dst is not None:
                o["op"] = dst
                hits += 1
            elif len(o["inputs"]) > 1 and o["inputs"][1]["offset"]:
                o["inputs"] = [o["inputs"][0],
                               dict(o["inputs"][1], offset=0)]
                hits += 1
        ops.append(o)
    return dict(func, ops=ops), hits


def lift(func: dict, all_entries: set[int],
         mutant: str | None = None, code_reader=None,
         context: dict | None = None, start: int | None = None,
         members: list[dict] = (), binary: str = "Game.exe",
         image_base: int = 0x400000) -> tuple[str, dict]:
    """Lift one function with pcodelift; returns (instrumented C, info).
    `code_reader(va, n) -> bytes` gives the lifter the image bytes, as the
    production pipeline does (--image): it decides e.g. whether a hole in
    the body is NOP padding.

    `context` (context.py) carries the whole-module facts production lifts
    with: cross-body alt entries (alt address -> owner entry) and supplement
    jump tables. With it, a body that other bodies enter mid-way is emitted
    exactly as build_game.py emits it (shared-state `switch (at)` prologue +
    one C entry per alt). `start` runs the TU from one of those alt entries
    instead of the function entry; `members` are further bodies lifted into
    the same TU (chain mode: direct transfers between them stay lifted).

    `binary` / `image_base` name the image the P-code came from in the
    emitted TU header (the defaults are Game.exe's)."""
    import pcodelift as pl
    if mutant:
        func, hits = mutate(func, mutant)
    mod = pl.Module()
    mod.binary = binary
    mod.language_id = "x86:LE:32:default"
    mod.image_base = image_base
    mod.code_reader = code_reader
    entry = int(func["entry"])
    funcs = [func] + [m for m in members if int(m["entry"]) != entry]
    for f in funcs:
        mod.functions[int(f["entry"])] = f
    selected = set(mod.functions)
    if context:
        mod.alt_owner = {a: o for a, o in context["alt_owner"].items()
                         if o in selected}
        for pc, t in context.get("jumptables", {}).items():
            mod.jumptables.setdefault(pc, t)
    liftd = {e: pl.FuncLifter(f, mod, selected)
             for e, f in mod.functions.items()}
    text = pl.emit_tu(mod, selected, liftd)
    lf = liftd[entry]
    info = {"ops": len(lf.ops), "lifted": lf.lifted, "hooked": lf.hooked,
            "static_traps": dict(lf.trapped),
            "trapped_opcodes": dict(lf.bad_hist)}
    alts = mod.alt_entries_of(entry) if hasattr(mod, "alt_entries_of") else []
    if alts:
        info["alt_entries"] = alts
    if len(funcs) > 1:
        for e, other in liftd.items():
            if e == entry:
                continue
            info["static_traps"].update({f"{e:#x}:{k}": v for k, v in
                                         other.trapped.items()})
    if mutant:
        info["mutant_hits"] = hits

    first_seq: dict[int, int] = {}
    for f in funcs:
        for o in f["ops"]:
            if o["pc"] not in first_seq or o["seq"] < first_seq[o["pc"]]:
                first_seq[o["pc"]] = o["seq"]
    out = []
    for line in text.split("\n"):
        m = OP_COMMENT.match(line)
        if m:
            pc, seq = int(m.group(1), 16), int(m.group(2))
            if first_seq.get(pc) == seq:
                out.append(f"    dt_step(c, 0x{pc:08x}u);")
        out.append(line)
    text = "\n".join(out)
    text = text.replace('#include "d2r/cpu.h"',
                        '#include "d2r/cpu.h"\nvoid dt_step(d2r_cpu *c, '
                        'uint32_t pc);', 1)
    start = entry if start is None else start
    names = (mod.entry_names(selected) if hasattr(mod, "entry_names")
             else sorted(selected))
    if start not in names:
        raise ValueError(f"start {start:#x} has no lifted C entry")
    # every other lifted C entry of the TU: d2r_dispatch (indirect
    # transfers) runs these lifted instead of stubbing them
    extra = [e for e in names if e != start]
    addrs = ", ".join(f"0x{e:08x}u" for e in extra) or "0u"
    fns = ", ".join(pl.Module.cname_of(e) for e in extra) or "0"
    text += (f"\nvoid (*const dt_entry_fn)(d2r_cpu *c) = "
             f"{pl.Module.cname_of(start)};\n"
             f"const uint32_t dt_entry_addr = 0x{start:08x}u;\n"
             f"const uint32_t dt_extra_n = {len(extra)}u;\n"
             f"const uint32_t dt_extra_addr[] = {{{addrs}}};\n"
             f"void (*const dt_extra_fn[])(d2r_cpu *c) = {{{fns}}};\n")
    return text, info


def native_tu(symbol: str, entry: int) -> str:
    """Harness TU for a native guest-ABI replacement (run.py --native):
    `void SYMBOL(d2r_cpu *c)` is entered exactly like the lifted function
    it replaces ([ESP] = return address, arguments above it) and must
    leave like a lifted RETURN (EIP = popped return address, ESP past it
    and any callee-cleaned arguments). It has no dt_step hooks, so seeds
    get final-state verdicts only (no traces, no prefix checks)."""
    if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", symbol):
        raise ValueError(f"bad C symbol {symbol!r}")
    return ('#include "d2r/cpu.h"\n'
            "void dt_step(d2r_cpu *c, uint32_t pc);\n"
            f"void {symbol}(d2r_cpu *c);\n"
            f"void (*const dt_entry_fn)(d2r_cpu *c) = {symbol};\n"
            f"const uint32_t dt_entry_addr = 0x{entry:08x}u;\n"
            "const uint32_t dt_extra_n = 0u;\n"
            "const uint32_t dt_extra_addr[] = {0u};\n"
            "void (*const dt_extra_fn[])(d2r_cpu *c) = {0};\n")


def compile_function(c_text: str, workdir: Path, runtime_objs: list[str],
                     opt: str) -> tuple[bool, str, Path]:
    workdir = destination(workdir)
    workdir.mkdir(parents=True, exist_ok=True)
    src = destination(workdir / "lifted.c")
    src.write_text(c_text, encoding="utf-8")
    exe = destination(workdir / "harness")
    cmd = [cc(), "-std=c11", opt, "-w", "-fno-strict-aliasing",
           f"-I{runtime_inc()}"] + list(SRC.get("cflags", [])) + [
           str(src)] + runtime_objs + ["-lm", "-o", str(exe)]
    p = subprocess.run(cmd, capture_output=True, text=True,
                       env={**os.environ, "TMPDIR": str(workdir)})
    if p.returncode != 0:
        return False, p.stderr[-4000:], exe
    return True, "", exe


def write_cases(path: Path, entry: int, pcs: list[int], insn_limit: int,
                cases: list[tuple[SeedState, dict[int, bytes], bool]],
                noret: list[int] = ()) -> None:
    """Case file (format 2):
        "D2DC" u32 version=2, u32 entry, u32 npcs, u32 pcs[npcs],
        u32 nnoret, u32 noret_ret_addrs[nnoret], u32 insn_limit, u32 ncases,
        per case: u32 seed, u32 trace, u32 regs[8], u32 flags[7],
                  u32 nvals, u32 vals[3*nvals], u32 npages,
                  {u32 va, u8 data[4096]}*
    """
    with open(destination(path), "wb") as fh:
        fh.write(b"D2DC" + struct.pack("<III", 2, entry, len(pcs)))
        fh.write(struct.pack(f"<{len(pcs)}I", *pcs))
        noret = sorted(noret)
        fh.write(struct.pack(f"<I{len(noret)}I", len(noret), *noret))
        fh.write(struct.pack("<II", insn_limit, len(cases)))
        for st, pages, trace in cases:
            fh.write(struct.pack("<II", st.seed, 1 if trace else 0))
            fh.write(struct.pack("<8I", *(st.regs[n] for n in GPRS)))
            fh.write(struct.pack("<7I", *(st.flags[n] for n, _, _ in FLAGS)))
            fh.write(struct.pack("<I", len(st.stub_vals)))
            for t in st.stub_vals:
                fh.write(struct.pack("<3I", *t))
            fh.write(struct.pack("<I", len(pages)))
            for va in sorted(pages):
                data = pages[va]
                assert len(data) == PAGE
                fh.write(struct.pack("<I", va))
                fh.write(data)


class LiftedResult:
    def __init__(self, seed: int):
        self.seed = seed
        self.status = "?"
        self.status_pc = 0
        self.status_detail = ""
        self.regs: dict[str, int] = {}
        self.flags: dict[str, int] = {}
        self.steps = 0
        self.calls: list[tuple[int, int, int]] = []
        self.dirty: dict[int, int] = {}
        self.trace: list[tuple[int, tuple]] = []
        self.writes: list[tuple[int, int, int, int]] = []


def run_harness(exe: Path, image_bin: str, stubs_bin: str, cases: Path,
                timeout: float) -> tuple[dict[int, LiftedResult], str]:
    try:
        p = subprocess.run([str(exe), image_bin, stubs_bin, str(cases)],
                           capture_output=True, text=True, timeout=timeout)
        out, err, rc = p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired as exc:
        out = exc.stdout.decode() if isinstance(exc.stdout, bytes) else (exc.stdout or "")
        err, rc = "harness timeout", -1
    # Even complete-looking earlier seeds are not evidence from a failed run.
    if rc != 0:
        return {}, f"harness failed rc={rc}: {err.strip()[-500:]}"
    results: dict[int, LiftedResult] = {}
    cur: LiftedResult | None = None
    for line in out.splitlines():
        parts = line.split()
        if not parts:
            continue
        tag = parts[0]
        if tag == "SEED":
            cur = LiftedResult(int(parts[1]))
        elif cur is None:
            continue
        elif tag == "STATUS":
            cur.status = parts[1]
            cur.status_pc = int(parts[2], 16) if len(parts) > 2 else 0
            cur.status_detail = " ".join(parts[3:])
        elif tag == "REGS":
            vals = [int(v, 16) for v in parts[1:]]
            cur.regs = dict(zip(GPRS + ["EIP"], vals))
        elif tag == "FLAGS":
            cur.flags = {n: int(v) for (n, _, _), v in zip(FLAGS, parts[1:])}
        elif tag == "STEPS":
            cur.steps = int(parts[1])
        elif tag == "CALL":
            cur.calls.append(tuple(int(v, 16) for v in parts[1:4]))
        elif tag == "DIRTY":
            a = int(parts[1], 16)
            bs = bytes.fromhex(parts[2])
            for i, b in enumerate(bs):
                cur.dirty[a + i] = b
        elif tag == "T":
            v = [int(x, 16) for x in parts[1:10]]
            fl = tuple(int(x) for x in parts[10:17])
            cur.trace.append((v[0], (tuple(v[1:9]), fl)))
        elif tag == "W":
            cur.writes.append((int(parts[1], 16), int(parts[2], 16),
                               int(parts[3]), int(parts[4], 16)))
        elif tag == "END":
            if (cur.status != "?" and set(cur.regs) == set(GPRS + ["EIP"])
                    and set(cur.flags) == {n for n, _, _ in FLAGS}):
                results[cur.seed] = cur
            cur = None
    if cur is not None:                    # process died mid-seed
        cur.status = "crash"
        cur.status_detail = f"harness died rc={rc}: {err.strip()[-200:]}"
        results[cur.seed] = cur
    return results, (err if rc != 0 else "")
