#!/usr/bin/env python3
"""Authored codegen prerequisite proof, NOT cooperative-exit implementation.

Freeze production inputs before importing Module/FuncLifter/emit_tu. Compile
unchanged emitted C and real runtime with one nice(10) compiler at a time.
Returning legacy exit/trap hooks deliberately expose unsupported continuation.
No PE/game input, production patch, replacement emitter, or nonlocal unwind.
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = [f"runtime/src/{name}.c" for name in (
    "cpu", "address_space", "dispatch", "pe_image", "winshim",
    "kernel32_process_adapters", "user32shim", "user32_adapters")]
SELF = "tests/astra_wave37/test_exit_guard_codegen.py"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_snapshot(run):
    manifest = json.loads((run / "manifest.json").read_text())
    broken = [p for p, h in manifest.items() if digest(run / p) != h]
    drift = [p for p, h in manifest.items()
             if not (ROOT / p).exists() or digest(ROOT / p) != h]
    print("FROZEN_HASH_CHECK", "FAIL " + repr(broken) if broken else "PASS")
    print("MANIFEST_SHA256", digest(run / "manifest.json"))
    print("LIVE_DRIFT", json.dumps(drift))
    return bool(broken)


def generate(pl):
    def vn(space, offset):
        return {"space": space, "offset": offset, "size": 4}

    const = lambda n: vn("const", n)
    reg = lambda n: vn("register", n)
    ram = lambda n: vn("ram", n)
    esp, eip, edx = reg(0x10), reg(0x284), reg(8)
    space = const(417)
    module = pl.Module()
    module.binary = "authored-wave37-exit-guard"
    module.language_id = "x86:LE:32:default"
    module.spaces = {417: "ram"}

    def function(entry, kind, target, marker=None):
        ops = []

        def op(name, inputs, out=None):
            # Multiple ops in one synthetic instruction deliberately ensure
            # a guard must precede even same-PC post-call COPY/STORE ops.
            ops.append({"pc": entry, "next": entry + 1, "seq": len(ops),
                        "op": name, "inputs": inputs,
                        "out": [out] if out else []})

        if kind.startswith("tail"):
            if kind == "tail-direct":
                op("BRANCH", [ram(target)])
            else:
                op("COPY", [const(target)], edx)
                op("BRANCHIND", [edx])
        else:
            op("INT_SUB", [esp, const(4)], esp)
            op("STORE", [space, esp, const(entry + 1)])
            if kind in ("indirect", "computed"):
                op("COPY", [const(target)], edx)
                op("CALLIND" if kind == "indirect" else "CALL", [edx])
            else:
                op("CALL", [ram(target)])
            op("COPY", [const(0x12345678)], reg(0x0C))
            op("STORE", [space, const(marker), const(1)])
            op("LOAD", [space, esp], eip)
            op("INT_ADD", [esp, const(4)], esp)
            op("RETURN", [eip])
        module.functions[entry] = {"entry": entry, "name": f"authored_{entry:x}",
                                   "size": 1, "ops": ops}

    function(0x2000, "external", 0x9000, 0x4004)
    function(0x2100, "tail-direct", 0x2000)
    function(0x2200, "tail-direct", 0x9000)
    function(0x2300, "tail-indirect", 0x9000)
    function(0x2400, "tail-indirect", 0x9000)
    module.jumptables[0x2400] = [0x9000]
    function(0x2500, "tail-indirect", 0x9000)
    module.jumptables[0x2500] = [0x2000]  # exercise switch default
    cases = [
        ("direct-lifted", "direct", 0x2000, 1, 0),
        ("direct-external", "external", 0x9000, 0, 0),
        ("computed-CALL", "computed", 0x9000, 0, 0),
        ("CALLIND", "indirect", 0x9000, 0, 0),
        ("tail-lifted-caller", "direct", 0x2100, 1, 0),
        ("tail-external-caller", "direct", 0x2200, 0, 0),
        ("tail-indirect-caller", "direct", 0x2300, 0, 0),
        ("switch-case-caller", "direct", 0x2400, 0, 0),
        ("switch-default-caller", "direct", 0x2500, 0, 0),
        ("native-callback", "external", 0x9100, 1, 1),
    ]
    rows = []
    for i, (name, kind, target, leaf, callback) in enumerate(cases):
        entry = 0x1000 + i * 0x10
        function(entry, kind, target, 0x4000)
        rows.append(f'{{"{name}", 0x{entry:x}u, {leaf}, {callback}}}')
    module.compute_alt_entries()
    selected = set(module.functions)
    lifters = {e: pl.FuncLifter(f, module, selected)
               for e, f in module.functions.items()}
    code = pl.emit_tu(module, selected, lifters)
    assert all(not lf.trapped and not lf.hooked for lf in lifters.values())
    # Check the actual emitter routes; no handwritten substitute guest body.
    assert "f_00002000(c);" in code and "d2r_call_extern(c," in code
    assert "d2r_dispatch(c," in code and "switch ((uint32_t)" in code
    targets = [f"{{0x{e:x}u, {module.cname_of(e)}}}" for e in sorted(selected)]
    targets += ["{0x9000u, exit_target}", "{0x9100u, callback_target}",
                "{0x9200u, early_return_target}"]
    return code, ",\n".join(rows), ",\n".join(targets)


HARNESS = r'''
#include "d2r/kernel32_process_adapters.h"
#include "d2r/user32_adapters.h"
#include "d2r/user32shim.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "generated.c"
static d2r_shim_fn exit_adapter;
static int signal_exit, exit_traps, imbalance_traps, hook_calls;
int __real_d2r_register_shim(const char *, const char *, d2r_shim_fn,
                            uint32_t, d2r_conv);
int __wrap_d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                            uint32_t nargs, d2r_conv conv) {
    if (!strcmp(name, "ExitProcess")) exit_adapter = fn;
    return __real_d2r_register_shim(dll, name, fn, nargs, conv);
}
static void trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    if (strstr(what, "exit hook returned")) exit_traps++;
    else if (strstr(what, "stack imbalance")) imbalance_traps++;
    else { fprintf(stderr, "UNEXPECTED TRAP: %s\n", what); assert(0); }
}
static void exit_hook(uint32_t code, void *user) {
    (void)user; assert(code == 37); assert(d2r_current_cpu()); hook_calls++;
}
static void request_exit(d2r_cpu *c) {
    if (signal_exit) {
        const uint32_t args[] = {37};
        (void)exit_adapter(c, args);
    }
}
static void native_ret(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4);
}
static void exit_target(d2r_cpu *c) { request_exit(c); native_ret(c); }
static void callback_target(d2r_cpu *c) {
    assert(d2r_current_cpu() == c);
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    (void)d2r_call_guest_wndproc(0x2000, 1, 2, 3, 4);
    assert(d2r_current_cpu() == c);
    assert(d2r_reg_get(c, D2R_REG_ESP, 4) == esp);
    native_ret(c);
}
static void early_return_target(d2r_cpu *c) { request_exit(c); }
static const d2r_target targets[] = { @TARGETS@ };
static const struct { const char *name; uint32_t entry; int leaf, callback; }
cases[] = { @CASES@ };
int main(void) {
    d2r_memory *mem = d2r_mem_create(0x10000);
    assert(mem);
    d2r_cpu cpu;
    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    d2r_cpu_set_trap(trap, NULL);
    assert(d2r_register_kernel32_process() == 0 && exit_adapter);
    for (signal_exit = 0; signal_exit <= 1; signal_exit++) {
        for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
            d2r_kernel32_process_reset();
            d2r_kernel32_process_set_exit_hook(exit_hook, NULL);
            d2r_user32_adapter_reset_stats();
            exit_traps = imbalance_traps = hook_calls = 0;
            d2r_cpu_init(&cpu, mem);
            d2r_reg_put(&cpu, D2R_REG_ESP, 4, 0x8000);
            d2r_store32(mem, 0x4000, 0, 0);
            d2r_store32(mem, 0x4004, 0, 0);
            (void)d2r_call_guest(&cpu, cases[i].entry, NULL, 0);
            uint32_t code = 0;
            assert(d2r_kernel32_process_exit_requested(&code) == signal_exit);
            assert(!signal_exit || code == 37);
            assert(exit_traps == signal_exit && hook_calls == signal_exit);
            assert(imbalance_traps == 0);
            assert(d2r_load32(mem, 0x4000, 0) == 1);
            assert(d2r_load32(mem, 0x4004, 0) == (uint32_t)cases[i].leaf);
            assert(d2r_reg_get(&cpu, D2R_REG_EBX, 4) == 0x12345678);
            assert(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == 0x8000);
            assert(!d2r_current_cpu());
            d2r_user32_adapter_stats stats = d2r_user32_adapter_get_stats();
            assert(stats.callbacks == (uint64_t)cases[i].callback);
            assert(stats.max_depth == (uint32_t)cases[i].callback);
            printf("%s signal=%d caller-write=1 leaf-write=%d register-write=1 "
                   "esp=restored current=restored callback-depth=%u\n",
                   cases[i].name, signal_exit, cases[i].leaf, stats.max_depth);
        }
    }
    signal_exit = 1;
    d2r_kernel32_process_reset();
    d2r_kernel32_process_set_exit_hook(exit_hook, NULL);
    exit_traps = imbalance_traps = hook_calls = 0;
    (void)d2r_call_guest(&cpu, 0x9200, NULL, 0);
    assert(exit_traps == 1 && imbalance_traps == 1);
    assert(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == 0x8000);
    assert(!d2r_current_cpu());
    puts("early-ordinary-return sentinel-diagnostic=1 esp=restored current=restored");
    d2r_kernel32_process_reset();
    d2r_dispatch_shutdown();
    memset(&cpu, 0, sizeof cpu);
    assert(d2r_mem_destroy(mem) == 0);
    puts("PASS: 10 normal controls + 10 actual generated continuation gaps + sentinel blocker");
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-snapshot", type=Path)
    parser.add_argument("--require-zero-after-exit", type=Path,
                        help="check a completed baseline run; expected rejection today")
    args = parser.parse_args()
    if args.check_snapshot:
        return check_snapshot(args.check_snapshot.resolve())
    if args.require_zero_after_exit:
        lines = (args.require_zero_after_exit / "gcc.log").read_text().splitlines()
        violations = [s.split()[0] for s in lines
                      if "signal=1 caller-write=1" in s]
        if len([s for s in lines if "signal=1" in s]) != 10:
            raise RuntimeError("not a complete ten-path baseline log")
        print("ZERO_AFTER_EXIT", "REJECT" if violations else "PASS",
              json.dumps(violations))
        return bool(violations)
    parent = ROOT / "build/w37-exit-propagation-plan"
    parent.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix="frozen-", dir=parent))
    inputs = SOURCES + [SELF, "tools/recomp/pcodelift.py"]
    inputs += [str(p.relative_to(ROOT)) for p in
               sorted((ROOT / "runtime/include").rglob("*.h"))]
    # Read each source once: compiled bytes are exactly those hashed here.
    manifest = {}
    for name in inputs:
        data = (ROOT / name).read_bytes()
        path = run / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        manifest[name] = hashlib.sha256(data).hexdigest()
    (run / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print("FROZEN_RUN", run.relative_to(ROOT), flush=True)
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location("wave37_pcodelift",
                                                run / "tools/recomp/pcodelift.py")
    pl = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(pl)
    code, cases, targets = generate(pl)
    (run / "generated.c").write_text(code)
    (run / "probe.c").write_text(HARNESS.replace("@CASES@", cases)
                                .replace("@TARGETS@", targets))
    commands = []
    for compiler in ("gcc", "clang"):
        if not shutil.which(compiler):
            raise RuntimeError(f"required compiler unavailable: {compiler}")
        command = ["nice", "-n", "10", compiler, "-std=c11", "-O1", "-Wall",
                   "-Wextra", "-Werror", "-fno-strict-aliasing", "-Iruntime/include",
                   "probe.c", *SOURCES, "-pthread", "-lm",
                   "-Wl,--wrap=d2r_register_shim", "-o", f"probe-{compiler}"]
        commands.append(shlex.join(command))
        (run / "commands.txt").write_text("\n".join(commands) + "\n")
        print("COMPILE", shlex.join(command), flush=True)
        subprocess.run(command, cwd=run, check=True, timeout=120)
        result = subprocess.run([f"./probe-{compiler}"], cwd=run, check=True,
                                timeout=20, capture_output=True, text=True)
        (run / f"{compiler}.log").write_text(result.stdout + result.stderr)
        print(compiler + ":\n" + result.stdout, end="", flush=True)
    return check_snapshot(run)


if __name__ == "__main__":
    raise SystemExit(main())
