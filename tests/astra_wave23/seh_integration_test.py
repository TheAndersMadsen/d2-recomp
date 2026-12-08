#!/usr/bin/env python3
"""Emitted-C recovery controls and a remaining memory-callback counterexample.

Passing means the CPU-only integration candidate was rejected, not enabled.
All wrappers and host escapes are private test code; no game input is used.
"""
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
INPUTS = ["tools/recomp/pcodelift.py"] + [
    f"runtime/{folder}/{name}.{ext}"
    for folder, ext in [("src", "c"), ("include/d2r", "h")]
    for name in ["cpu", "address_space", "seh_activation"]]
INPUTS += ["runtime/include/d2r/fp80.h",
           "tests/astra_wave23/seh_integration_test.py",
           "tests/astra_wave22/seh_recovery_test.c"]

C = r'''
#include "d2r/seh_activation.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#define OK D2R_SEH_ACTIVATION_OK
#define STALE D2R_SEH_ACTIVATION_STALE
/* Stable mutable state; recovery's setjmp activation remains live. */
static d2r_cpu cpu;
static d2r_seh_activation_registry registry;
static d2r_seh_activation_token saved[256];
static d2r_seh_recovery_mark boundary;
static jmp_buf recovery;
static unsigned entered, left, cpu_callbacks, mem_callbacks, target_depth;
static unsigned escape_enabled, pre_retire, catch_retire, parent_case;
static unsigned resumed_parent, after_child;

static void valid(d2r_seh_activation_token owner, int expected) {
    assert((int)d2r_seh_activation_validate(&registry, &cpu, owner, 0x800)
           == expected);
}
static void all_live(void) {
    for (size_t i = 0; i < registry.depth; ++i) valid(saved[i], OK);
}
static void candidate(d2r_cpu *c, d2r_fn body) {
    d2r_seh_activation_token owner;
    const d2r_seh_activation_token *parent = registry.depth
        ? &saved[registry.depth - 1] : NULL;
    assert(d2r_seh_activation_enter(&registry, c, parent, 0x100, 0x1000,
                                    &owner) == OK);
    saved[registry.depth - 1] = owner;
    ++entered;
    body(c);
    assert(d2r_seh_activation_leave(&registry, c, owner) == OK);
    ++left;
}
static void escape(void) {
    if (pre_retire)
        assert(d2r_seh_recovery_retire(&registry, &cpu, boundary) == OK);
    longjmp(recovery, 1); /* Only a host recovery; never guest continuation. */
}
static void trap(const char *what, uint32_t pc, void *user) {
    assert(what && pc == 0x3000 && user == &registry);
    ++cpu_callbacks;
    all_live();
    if (escape_enabled) escape();
}
static void run_escape(d2r_fn entry, unsigned children, unsigned preserve,
                       unsigned uncovered) {
    unsigned old_entered = entered, old_left = left;
    assert(d2r_seh_recovery_mark_current(&registry, &cpu, &boundary) == OK);
    if (setjmp(recovery) == 0) {
        entry(&cpu);
        ++after_child;
        assert(!"expected host escape");
    } else {
        /* Positive control retires before any validation/reuse at the catch. */
        if (catch_retire)
            assert(d2r_seh_recovery_retire(&registry, &cpu, boundary) == OK);
    }
    assert(entered == old_entered + children && left == old_left);
    assert(after_child == 0);
    if (uncovered) {
        assert(!pre_retire && !catch_retire);
        assert(registry.depth == preserve + children);
        assert(registry.recovery_depth == 1);
        /* Deliberate contract violation by candidate: record the objection
         * BEFORE teardown. Merely having a mark did not retire anything. */
        for (unsigned i = preserve; i < preserve + children; ++i)
            valid(saved[i], OK);
        assert(d2r_seh_recovery_retire(&registry, &cpu, boundary) == OK);
    }
    assert(registry.depth == preserve && registry.recovery_depth == 0);
    for (unsigned i = 0; i < preserve; ++i) valid(saved[i], OK);
    for (unsigned i = preserve; i < preserve + children; ++i)
        valid(saved[i], STALE);
    assert(d2r_seh_recovery_retire(&registry, &cpu, boundary) == STALE);
}
static void unresolved(d2r_cpu *c, uint32_t target, uint32_t pc) {
    assert(c == &cpu && target == 0x9000 && pc == 0x5000);
    ++cpu_callbacks;
    all_live();
    if (parent_case) {
        /* This callback's live catch preserves its emitted parent wrapper. */
        run_escape(f_00004000, 2, 1, 0);
        valid(saved[0], OK);
        ++resumed_parent;
    } else if (escape_enabled) {
        escape();
    } else if (registry.depth < target_depth) {
        f_00005000(c);
    }
}
static void memory_trap(const d2r_trap_info *info, void *user) {
    assert(user == &registry && info->addr == 0x2000);
    assert(info->pc == 0x6000 && info->width == 4 && !info->is_write);
    ++mem_callbacks;
    all_live();
    if (escape_enabled) longjmp(recovery, 1);
}
static void clean(unsigned count) {
    assert(registry.depth == 0 && registry.recovery_depth == 0);
    assert(entered == count && left == count);
    for (unsigned i = 0; i < count; ++i) valid(saved[i], STALE);
    entered = left = 0;
}
int main(void) {
    d2r_memory *mem = d2r_mem_create_flat(0x1000);
    assert(mem);
    d2r_cpu_init(&cpu, mem);
    assert(d2r_seh_activation_init(&registry, &cpu, 0x100, 0x1000) == OK);
    d2r_cpu_set_trap(trap, &registry);
    d2r_set_unresolved_hook(unresolved);
    f_00001000(&cpu); clean(1);
    f_00002000(&cpu); clean(2);
    target_depth = 4;
    f_00005000(&cpu); clean(4);
    assert(d2r_seh_recovery_mark_current(&registry, &cpu, &boundary) == OK);
    f_00003000(&cpu);
    assert(d2r_seh_recovery_close(&registry, &cpu, boundary) == OK);
    clean(1);
    puts("emitted controls: PASS (return, nested, recursive, returning trap, close)");

    escape_enabled = 1;
    for (pre_retire = 0; pre_retire < 2; ++pre_retire) {
        catch_retire = !pre_retire;
        run_escape(f_00004000, 2, 0, 0);
        run_escape(f_00005000, 1, 0, 0);
        parent_case = 1;
        f_00005000(&cpu);
        assert(registry.depth == 0);
        valid(saved[0], STALE);
        parent_case = 0;
    }
    assert(resumed_parent == 2);
    puts("emitted recovery: PASS (trap/unresolved escapes, pre/catch retirement, surviving emitted parent, no abandoned return)");

    /* Same CPU hooks, but memory callbacks are configured independently. */
    pre_retire = catch_retire = 0;
    cpu_callbacks = mem_callbacks = entered = left = 0;
    d2r_mem_set_trap(mem, memory_trap, &registry);
    escape_enabled = 0;
    f_00007000(&cpu); clean(2);
    assert(cpu_callbacks == 0 && mem_callbacks == 1);
    escape_enabled = 1;
    run_escape(f_00007000, 2, 0, 1);
    assert(cpu_callbacks == 0 && mem_callbacks == 2);
    puts("objection: REPRODUCED (memory escape bypasses CPU hooks; marked boundary retains 2 abandoned owners)");

    /* The same emitted access works when its HOST CATCH cooperates. */
    catch_retire = 1;
    run_escape(f_00007000, 2, 0, 0);
    assert(cpu_callbacks == 0 && mem_callbacks == 3);
    puts("memory control: PASS (explicit catch retirement stales both owners)");
    d2r_cpu_set_trap(NULL, NULL);
    d2r_set_unresolved_hook(NULL);
    assert(d2r_mem_destroy(mem) == 0);
    return 0;
}
'''


def emitted(pl):
    module = pl.Module()

    def vn(space, offset):
        return dict(space=space, offset=offset, size=4)

    ret = ("RETURN", [vn("register", 644)], [])
    cases = {
        0x1000: [ret],
        0x2000: [("CALL", [vn("ram", 0x1000)], []), ret],
        0x3000: [("PCODEFAIL", [], [])],
        0x4000: [("CALL", [vn("ram", 0x3000)], []), ret],
        0x5000: [("CALL", [vn("ram", 0x9000)], []), ret],
        0x6000: [("LOAD", [vn("const", 0), vn("const", 0x2000)],
                  [vn("register", 0)]), ret],
        0x7000: [("CALL", [vn("ram", 0x6000)], []), ret],
    }
    for entry, ops in cases.items():
        module.functions[entry] = dict(
            entry=entry, name="authored_recovery", size=len(ops),
            ops=[dict(pc=entry+i, next=entry+i+1, seq=0, op=op,
                      inputs=inputs, out=out)
                 for i, (op, inputs, out) in enumerate(ops)])
    parts = ['#include "d2r/cpu.h"']
    parts += [f'void f_{e:08x}(d2r_cpu *c);' for e in cases]
    for entry in cases:
        body = pl.FuncLifter(module.functions[entry], module, set(cases)).emit()
        name = f'void f_{entry:08x}('
        assert body.count(name) == 1
        parts.append(body.replace(name, f'static void body_{entry:08x}(', 1))
    parts.append(C)
    parts += [f'void f_{e:08x}(d2r_cpu *c) {{ candidate(c, body_{e:08x}); }}'
              for e in cases]
    return '\n'.join(parts)


def main():
    base = ROOT / "build/w23-seh-integrate"
    base.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix="verify-", dir=base))
    snap = run / "snapshot"
    hashes = {}
    for rel in INPUTS:
        data = (ROOT / rel).read_bytes()
        hashes[rel] = hashlib.sha256(data).hexdigest()
        dest = snap / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location("pcodelift", snap / INPUTS[0])
    pl = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = pl
    spec.loader.exec_module(pl)
    source = run / "candidate.c"
    source.write_text(emitted(pl))
    evidence = dict(hashes=hashes, generated_sha256=hashlib.sha256(
        source.read_bytes()).hexdigest(), results=[])
    record = run / "verification.json"
    for cc in ["gcc", "clang"]:
        for mode in ["normal", "san"]:
            for suite, src in [("emitted", source), ("w22", snap / INPUTS[-1])]:
                exe = run / f"{cc}-{mode}-{suite}"
                cmd = ["nice", "-n", "10", cc, "-std=c11", "-O1",
                       "-Wall", "-Wextra", "-Werror"]
                if mode == "san":
                    cmd += ["-fsanitize=address,undefined",
                            "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
                cmd += ["-I" + str(snap / "runtime/include"), str(src)]
                cmd += [str(snap / f"runtime/src/{name}.c")
                        for name in ["cpu", "address_space", "seh_activation"]]
                cmd += ["-o", str(exe)]
                for args in [cmd, ["nice", "-n", "10", str(exe)]]:
                    result = subprocess.run(args, text=True, capture_output=True,
                                            timeout=120)
                    evidence["results"].append(dict(
                        command=args, code=result.returncode,
                        stdout=result.stdout, stderr=result.stderr))
                    record.write_text(json.dumps(evidence, indent=2))
                    if result.returncode:
                        raise RuntimeError(f"{record}:\n" + result.stdout + result.stderr)
                print(f"{cc} {mode} {suite}: {result.stdout.strip()}", flush=True)
    drift = [p for p, h in hashes.items()
             if hashlib.sha256((ROOT / p).read_bytes()).hexdigest() != h]
    evidence["input_drift"] = drift
    record.write_text(json.dumps(evidence, indent=2))
    print("input drift:", drift)
    assert not drift
    print("evidence:", run.relative_to(ROOT))


if __name__ == "__main__":
    main()
