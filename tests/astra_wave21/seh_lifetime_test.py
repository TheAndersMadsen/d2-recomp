#!/usr/bin/env python3
"""Authored wrapper-lifetime objection proof, NOT production integration.

Emits real lifted bodies from authored P-code, adds a private entry/leave
candidate, and demonstrates that existing nonreturning callback contracts
bypass its leave. No game input; no production CPU/lifter changes.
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
INPUTS += ["runtime/include/d2r/fp80.h", "tests/astra_wave21/seh_lifetime_test.py"]

C = r'''
#include "d2r/seh_activation.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
/* Static storage remains defined after the TEST-ONLY escape. */
static d2r_cpu cpu;
static d2r_seh_activation_registry registry;
static d2r_seh_activation_token saved[256];
static jmp_buf recovery;
static unsigned entered, left, rejected, target_depth, escape_mode, trap_count;
static void candidate(d2r_cpu *c, d2r_fn body) {
    d2r_seh_activation_token owner, parent;
    const d2r_seh_activation_token *p = NULL;
    if (registry.depth) {
        parent = (d2r_seh_activation_token){&registry,
            registry.entries[registry.depth-1].generation};
        p = &parent;
    }
    d2r_seh_activation_result result = d2r_seh_activation_enter(
        &registry, c, p, 0x100, 0x1000, &owner);
    if (result != D2R_SEH_ACTIVATION_OK) {
        assert(result == D2R_SEH_ACTIVATION_EXHAUSTED);
        ++rejected;
        return; /* Test-only rejection observation, not a guest error policy. */
    }
    saved[registry.depth-1] = owner;
    ++entered;
    body(c);
    assert(d2r_seh_activation_leave(&registry, c, owner) == D2R_SEH_ACTIVATION_OK);
    ++left;
}
static void trap(const char *what, uint32_t pc, void *user) {
    (void)what; (void)pc; (void)user;
    ++trap_count;
    if (escape_mode) longjmp(recovery, 1); /* Host recovery only, no guest resume. */
}
static void unresolved(d2r_cpu *c, uint32_t target, uint32_t pc) {
    (void)pc;
    assert(target == 0x9000);
    for (size_t i = 0; i < registry.depth; ++i)
        assert(d2r_seh_activation_validate(&registry, c, saved[i], 0x800)
               == D2R_SEH_ACTIVATION_OK);
    if (escape_mode) longjmp(recovery, 1);
    if (registry.depth < target_depth) f_00005000(c);
}
static void clean(void) {
    assert(registry.depth == 0 && entered == left);
    assert(d2r_seh_activation_validate(&registry, &cpu, saved[0], 0x800)
           == D2R_SEH_ACTIVATION_STALE);
    entered = left = rejected = 0;
}
static void abandoned(d2r_fn entry, unsigned depth) {
    escape_mode = 1;
    if (setjmp(recovery) == 0) {
        entry(&cpu);
        assert(!"expected host escape");
    }
    assert(entered == depth && left == 0 && registry.depth == depth);
    for (unsigned i = 0; i < depth; ++i)
        assert(d2r_seh_activation_validate(&registry, &cpu, saved[i], 0x800)
               == D2R_SEH_ACTIVATION_OK); /* BUG in candidate lifetime inference */
    /* Explicit test teardown; no production recovery integration exists. */
    assert(d2r_seh_activation_invalidate(&registry, &cpu, saved[0]) == 0);
    assert(d2r_seh_activation_validate(&registry, &cpu, saved[depth-1], 0x800)
           == D2R_SEH_ACTIVATION_STALE);
    entered = left = rejected = escape_mode = 0;
}
int main(void) {
    d2r_cpu_init(&cpu, NULL);
    assert(d2r_seh_activation_init(&registry, &cpu, 0x100, 0x1000) == 0);
    d2r_cpu_set_trap(trap, NULL);
    d2r_set_unresolved_hook(unresolved);
    f_00001000(&cpu); assert(entered == 1); clean();
    f_00002000(&cpu); assert(entered == 2); clean();
    f_00003000(&cpu); assert(trap_count == 1); clean();
    target_depth = 4;
    f_00005000(&cpu); assert(entered == 4); clean();
    target_depth = 257;
    f_00005000(&cpu); assert(entered == 256 && rejected == 1); clean();
    puts("controls: PASS (return, nested, recursive, returning trap early exit, capacity cleanup)");
    abandoned(f_00004000, 2);
    puts("objection: REPRODUCED (nested trap escape: 2 abandoned owners still validate)");
    abandoned(f_00005000, 1);
    puts("objection: REPRODUCED (unresolved adapter escape: abandoned owner still validates)");
    d2r_cpu_set_trap(NULL, NULL);
    d2r_set_unresolved_hook(NULL);
    return 0;
}
'''


def main():
    base = ROOT / "build/w21-seh-lifetime"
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
    m = pl.Module()
    def vn(space, offset):
        return dict(space=space, offset=offset, size=4)
    ret = ("RETURN", [vn("register", 644)])
    cases = {0x1000: [ret], 0x2000: [("CALL", [vn("ram", 0x1000)]), ret],
             0x3000: [("PCODEFAIL", [])],
             0x4000: [("CALL", [vn("ram", 0x3000)]), ret],
             0x5000: [("CALL", [vn("ram", 0x9000)]), ret]}
    for entry, ops in cases.items():
        m.functions[entry] = dict(entry=entry, name="authored_lifetime", size=len(ops),
            ops=[dict(pc=entry+i, next=entry+i+1, seq=0, op=op,
                      inputs=inputs, out=[]) for i, (op, inputs) in enumerate(ops)])
    selected = set(cases)
    text = '#include "d2r/cpu.h"\n'
    text += '\n'.join(f'void f_{e:08x}(d2r_cpu *c);' for e in cases) + '\n'
    # Wrap the real emitted bodies rather than rewriting their return statements.
    bodies = []
    for e in cases:
        body = pl.FuncLifter(m.functions[e], m, selected).emit()
        body = body.replace(f'void f_{e:08x}(', f'static void body_{e:08x}(', 1)
        bodies.append(body)
    text += '\n'.join(bodies) + '\n' + C
    for e in cases:
        text += f'\nvoid f_{e:08x}(d2r_cpu *c) {{ candidate(c, body_{e:08x}); }}\n'
    source = run / "candidate.c"
    source.write_text(text)
    results = []
    for cc in ["gcc", "clang"]:
        for mode in ["normal", "san"]:
            exe = run / f"{cc}-{mode}"
            cmd = ["nice", "-n", "10", cc, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror"]
            if mode == "san":
                cmd += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
            cmd += ["-I" + str(snap / "runtime/include"), str(source)]
            cmd += [str(snap / f"runtime/src/{name}.c") for name in ["cpu", "address_space", "seh_activation"]]
            cmd += ["-o", str(exe)]
            for args in [cmd, ["nice", "-n", "10", str(exe)]]:
                result = subprocess.run(args, text=True, capture_output=True)
                results.append(dict(command=args, code=result.returncode,
                                    stdout=result.stdout, stderr=result.stderr))
                (run / "verification.json").write_text(json.dumps(dict(hashes=hashes, results=results), indent=2))
                if result.returncode:
                    raise RuntimeError(result.stdout + result.stderr)
            print(f"{cc} {mode}: {result.stdout.strip()}")
    drift = [p for p, h in hashes.items() if hashlib.sha256((ROOT / p).read_bytes()).hexdigest() != h]
    print("input drift:", drift)
    assert not drift
    print("evidence:", run.relative_to(ROOT))


if __name__ == "__main__":
    main()
