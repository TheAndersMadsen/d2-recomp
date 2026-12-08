#!/usr/bin/env python3
"""Frozen authored cooperative-exit proof using the actual emitter and runtime.
No game data, retranslation, boot, or shutdown acceptance.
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
    "kernel32_process_adapters")]
SELF = "tests/astra_wave38/test_cooperative_exit.py"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_snapshot(run):
    manifest = json.loads((run / "manifest.json").read_text())
    broken = [p for p, h in manifest.items() if digest(run / p) != h]
    drift = [p for p, h in manifest.items()
             if not (ROOT / p).exists() or digest(ROOT / p) != h]
    evidence = json.loads((run / "evidence.json").read_text())
    altered = [p for p, h in evidence.items() if digest(run / p) != h]
    print("EVIDENCE_HASH_CHECK", "FAIL " + repr(altered) if altered else "PASS")
    print("FROZEN_HASH_CHECK", "FAIL " + repr(broken) if broken else "PASS")
    print("MANIFEST_SHA256", digest(run / "manifest.json"))
    print("LIVE_DRIFT", json.dumps(drift))
    return bool(broken or altered)


def generate(pl):
    def vn(space, offset):
        return {"space": space, "offset": offset, "size": 4}

    const = lambda n: vn("const", n)
    reg = lambda n: vn("register", n)
    ram = lambda n: vn("ram", n)
    esp, eip, edx = reg(0x10), reg(0x284), reg(8)
    space = const(417)
    module = pl.Module()
    module.cooperative_exit = True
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
            op("LOAD", [space, const(0x5000)], reg(0x18))
            op("INT_ADD", [reg(0x18), const(1)], reg(0x1C))
            op("INT_EQUAL", [reg(0x1C), const(6)],
               {"space": "register", "offset": 0x200, "size": 1})
            op("INT_SUB", [esp, const(4)], esp)
            op("STORE", [space, esp, const(entry + 1)])
            op("CALL", [ram(0x9400)])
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
    function(0x2600, "external", 0x9000, 0x4004)
    for op in module.functions[0x2600]["ops"]:
        op["pc"], op["next"] = 0x2601, 0x2602
    module.functions[0x2600]["ops"].insert(0, {
        "pc": 0x2600, "next": 0x2601, "seq": 0, "op": "COPY",
        "inputs": [const(7)], "out": [reg(0x14)]})
    module.functions[0x2700] = {"entry": 0x2700, "name": "authored_fallthrough",
        "size": 1, "ops": [{"pc": 0x2700, "next": 0x2000, "seq": 0,
            "op": "COPY", "inputs": [const(7)], "out": [reg(0x14)]}]}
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
        ("native-callback", "external", 0x9100, 1, 2),
        ("alternate-entry", "direct", 0x2601, 1, 0),
        ("cross-body-fallthrough", "direct", 0x2700, 1, 0),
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
    targets = [f"{{0x{e:x}u, {module.cname_of(e)}}}" for e in module.entry_names(selected)]
    targets += ["{0x9000u, exit_target}", "{0x9100u, callback_target}",
                "{0x9200u, early_return_target}"]
    certificates = [f"&d2r_coop_{module.cname_of(e)}" for e in module.entry_names(selected)]
    certificates += ["&cert_exit", "&cert_callback", "&cert_early"]
    # Compile the real CRT wrapper with an authored predicate, never the
    # production CRT replacement. Cooperative certification must reject it.
    function(0x2800, "external", 0x9400, 0x4008)
    crt = pl.Module()
    crt.functions = {0x2800: module.functions[0x2800]}
    crt.spaces = module.spaces
    crt.crt_overrides = {0x2800: "authored_crt_predicate"}
    code += pl.emit_tu(crt, {0x2800}, {0x2800: pl.FuncLifter(crt.functions[0x2800], crt, {0x2800})})
    crt.cooperative_exit = True
    try:
        pl.emit_tu(crt, {0x2800}, {0x2800: pl.FuncLifter(crt.functions[0x2800], crt, {0x2800})})
        raise AssertionError("CRT certification accepted")
    except pl.LiftError as exc:
        assert "CRT" in str(exc)
    # Conservative CALLOTHER rejection includes balanced LOCK/UNLOCK.
    locked = pl.Module()
    locked.cooperative_exit = True
    locked.userops = {0: "LOCK", 1: "UNLOCK"}
    locked.functions = {0x3000: {"entry": 0x3000, "ops": [
        {"pc": 0x3000, "next": 0x3001, "seq": i, "op": "CALLOTHER",
         "inputs": [const(i)], "out": []} for i in range(2)]}}
    try:
        pl.emit_tu(locked, {0x3000}, {0x3000: pl.FuncLifter(locked.functions[0x3000], locked, {0x3000})})
        raise AssertionError("CALLOTHER certification accepted")
    except pl.LiftError as exc:
        assert "CALLOTHER/LOCK" in str(exc)
    print("CODEGEN_GATES PASS: CRT and CALLOTHER/LOCK rejected")
    return code, ",\n".join(rows), ",\n".join(targets), ",".join(certificates)


HARNESS = r'''
#include "d2r/kernel32_process_adapters.h"
#include "d2r/winshim.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
static int authored_crt_predicate(d2r_cpu *c);
#include "generated.c"
#include "fixture.h"
static int signal_exit, exit_traps, imbalance_traps, capability_traps, hook_calls;
static d2r_cpu *diagnostic_cpu;
static int callbacks, native_cleanup, forbidden, postcalls, callback_depth;
static d2r_guest_session *predicate_session;
static int predicate_mode;
static int authored_crt_predicate(d2r_cpu *c) {
    if (predicate_mode) {
        d2r_cpu_bind_session(c, predicate_session);
        assert(d2r_guest_request_stop(c, 71));
    }
    return predicate_mode == 2;
}
static uint32_t exit_thunk, stop_thunk, term_thunk, unsafe_thunk;
static void trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    /* Boundary cleanup must precede even returning diagnostics. */
    if (strstr(what, "exit hook returned")) exit_traps++;
    else if (strstr(what, "stack imbalance")) {
        imbalance_traps++;
        assert(!d2r_current_cpu());
        assert(diagnostic_cpu && d2r_reg_get(diagnostic_cpu, D2R_REG_ESP, 4) == 0x8000);
    } else if (strstr(what, "capability")) capability_traps++;
    else { fprintf(stderr, "UNEXPECTED TRAP: %s\n", what); assert(0); }
}
static void exit_hook(uint32_t code, void *user) {
    (void)user; assert(code == 37); assert(d2r_current_cpu()); hook_calls++;
}
static void native_ret(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4);
}
static void exit_target(d2r_cpu *c) {
    if (signal_exit) {
        uint32_t eax = 0xabad1deau, code = 37;
        assert(d2r_call_guest_ex(c, exit_thunk, &code, 1, &eax) == D2R_GUEST_STOPPED);
        assert(eax == 0xabad1deau);
    }
    if (d2r_guest_stopped(c)) return;
    native_ret(c);
}
static void callback_target(d2r_cpu *c) {
    assert(d2r_current_cpu() == c);
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4), eax = 0;
    callbacks++;
    callback_depth++;
    d2r_guest_outcome outcome = d2r_call_guest_ex(c,
        callback_depth == 1 ? 0x1090 : 0x2000, NULL, 0, &eax);
    callback_depth--;
    assert(d2r_current_cpu() == c);
    assert(d2r_reg_get(c, D2R_REG_ESP, 4) == esp);
    native_cleanup++;
    if (outcome == D2R_GUEST_STOPPED) return;
    native_ret(c);
}
static void early_return_target(d2r_cpu *c) {
    if (signal_exit) assert(d2r_guest_request_stop(c, 37));
}
static void canary_target(d2r_cpu *c) { postcalls++; native_ret(c); }
static const d2r_guest_certificate cert_canary = {canary_target, D2R_COOPERATIVE_ABI};
static void old_target(d2r_cpu *c) { forbidden++; native_ret(c); }
static const d2r_guest_certificate cert_exit = {exit_target, D2R_COOPERATIVE_ABI};
static const d2r_guest_certificate cert_callback = {callback_target, D2R_COOPERATIVE_ABI};
static const d2r_guest_certificate cert_early = {early_return_target, D2R_COOPERATIVE_ABI};
static const d2r_guest_certificate *certificates[] = {@CERTIFICATES@, &cert_canary};
static const d2r_target targets[] = { @TARGETS@, {0x9300u, old_target}, {0x9400u, canary_target} };
static const struct { const char *name; uint32_t entry; int leaf, callback; }
cases[] = { @CASES@ };
static d2r_guest_session *fresh(d2r_cpu *c, d2r_memory *mem) {
    d2r_guest_session *s = d2r_guest_session_create(certificates,
        sizeof certificates / sizeof certificates[0]);
    assert(s);
    d2r_cpu_init(c, mem);
    d2r_cpu_bind_session(c, s);
    d2r_reg_put(c, D2R_REG_ESP, 4, 0x8000);
    return s;
}
static void retire(d2r_cpu *c, d2r_guest_session *s) {
    d2r_cpu_bind_session(c, NULL);
    d2r_guest_session_destroy(s);
}
static uint32_t stop_shim(d2r_cpu *c, const uint32_t *a) {
    (void)a;
    assert(d2r_current_cpu() == c);
    assert(d2r_guest_request_stop(c, 91));
    return 0xdeadbeefu;
}
static uint32_t unsafe_shim(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a; forbidden++; return 0;
}
static void *race_stop(void *arg) {
    d2r_cpu *c = arg;
    assert(d2r_guest_request_stop(c, (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4)));
    return NULL;
}
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    d2r_memory *mem = d2r_mem_reserve();
    assert(mem);
    assert(!d2r_mem_map(mem, 0, 0x10000, D2R_PROT_READ | D2R_PROT_WRITE));
    d2r_cpu cpu;
    diagnostic_cpu = &cpu;
    d2r_dispatch_init(mem, targets, sizeof targets / sizeof targets[0]);
    d2r_cpu_set_trap(trap, NULL);
    assert(d2r_register_kernel32_process() == 0);
    assert(!d2r_register_cooperative_shim("KERNEL32.dll", "Stop", stop_shim,
        0, D2R_CONV_CDECL, D2R_COOPERATIVE_ABI));
    assert(!d2r_register_shim("USER32.dll", "wsprintfA", unsafe_shim, 0, D2R_CONV_CDECL));
    d2r_pe_image *img = NULL;
    uint32_t len = build_pe();
    int load_rc = d2r_pe_load(mem, pe, len, 0, &img);
    if (load_rc) fprintf(stderr, "PE: %s\n", d2r_pe_last_error());
    assert(!load_rc);
    assert(!d2r_dispatch_add_image(img));
    exit_thunk = d2r_load32(mem, IAT_K32, 0);
    stop_thunk = d2r_load32(mem, IAT_K32 + 4, 0);
    term_thunk = d2r_load32(mem, IAT_K32 + 8, 0);
    unsafe_thunk = d2r_load32(mem, IAT_U32, 0);
    for (signal_exit = 0; signal_exit <= 1; signal_exit++) {
        for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
            d2r_guest_session *s = fresh(&cpu, mem);
            callbacks = native_cleanup = postcalls = 0;
            assert(!d2r_mem_protect(mem, 0x5000, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE));
            d2r_store32(mem, 0x5000, 5, 0);
            if (signal_exit) assert(!d2r_mem_unmap(mem, 0x5000, 0x1000));
            d2r_store32(mem, 0x4000, 0, 0);
            d2r_store32(mem, 0x4004, 0, 0);
            uint32_t eax = 0x123u;
            assert(d2r_call_guest_ex(&cpu, cases[i].entry, NULL, 0, &eax) ==
                (signal_exit ? D2R_GUEST_STOPPED : D2R_GUEST_RETURNED));
            uint32_t code = 0;
            assert(d2r_guest_exit_code(s, &code) == signal_exit);
            assert(!signal_exit || (code == 37 && eax == 0x123));
            assert(!exit_traps && !imbalance_traps && !hook_calls);
            assert(d2r_load32(mem, 0x4000, 0) == (uint32_t)!signal_exit);
            assert(d2r_load32(mem, 0x4004, 0) == (uint32_t)(cases[i].leaf && !signal_exit));
            assert(d2r_reg_get(&cpu, D2R_REG_EBX, 4) == (signal_exit ? 0 : 0x12345678));
            assert(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == 0x8000);
            assert(!d2r_current_cpu());
            assert(postcalls == (signal_exit ? 0 : 1 + cases[i].leaf + (cases[i].callback != 0)));
            assert(d2r_reg_get(&cpu, D2R_REG_ESI, 4) == (signal_exit ? 0 : 5));
            assert(d2r_reg_get(&cpu, D2R_REG_EDI, 4) == (signal_exit ? 0 : 6));
            assert(d2r_reg_get(&cpu, 0x200, 1) == (uint32_t)!signal_exit);
            assert(callbacks == cases[i].callback && native_cleanup == callbacks && !callback_depth);
            if (signal_exit) {
                /* Prologue and admission guards: no state changes on reuse. */
                d2r_cpu before = cpu;
                f_00001000(&cpu);
                assert(d2r_call_guest_ex(&cpu, cases[i].entry, NULL, 0, NULL) == D2R_GUEST_STOPPED);
                d2r_dispatch(&cpu, 0xbad, 0);
                d2r_call_extern(&cpu, 0xbad, 0);
                assert(!memcmp(cpu.reg, before.reg, sizeof cpu.reg));
            }
            if (signal_exit) assert(!d2r_mem_map(mem, 0x5000, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE));
            retire(&cpu, s);
            printf("%s stop=%d post-exit-effects=0 esp/current=restored\n", cases[i].name, signal_exit);
        }
    }
    /* Actual CRT wrapper post-predicate guards, with synthetic late session
     * binding only to make the wrapper's stop branches reachable. Production
     * cooperative CRT entry remains rejected before predicate invocation. */
    assert(!d2r_mem_protect(mem, 0x5000, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE));
    for (predicate_mode = 1; predicate_mode <= 2; predicate_mode++) {
        d2r_guest_session *ps = fresh(&cpu, mem);
        predicate_session = ps;
        d2r_cpu_bind_session(&cpu, NULL);
        d2r_store32(mem, 0x4008, 0, 0);
        postcalls = 0;
        f_00002800(&cpu);
        assert(d2r_guest_stopped(&cpu) && !postcalls);
        assert(!d2r_load32(mem, 0x4008, 0));
        retire(&cpu, ps);
    }
    /* Resolver only: invalid return slot must never be read on STOPPED,
     * and guest EAX/EIP/ESP must remain untouched by native return emulation. */
    d2r_guest_session *s = fresh(&cpu, mem);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, 0xffff0000u);
    d2r_reg_put(&cpu, D2R_REG_EAX, 4, 123);
    d2r_reg_put(&cpu, D2R_REG_EIP, 4, 456);
    d2r_dispatch(&cpu, stop_thunk, 0);
    assert(d2r_guest_stopped(&cpu));
    assert(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == 0xffff0000u);
    assert(d2r_reg_get(&cpu, D2R_REG_EAX, 4) == 123);
    assert(d2r_reg_get(&cpu, D2R_REG_EIP, 4) == 456);
    assert(!d2r_current_cpu());
    retire(&cpu, s);
    /* Real stdcall TerminateProcess(self), failure for other handles. */
    s = fresh(&cpu, mem);
    uint32_t args[] = {1234, 0}, eax = 42;
    assert(d2r_call_guest_ex(&cpu, term_thunk, args, 2, &eax) == D2R_GUEST_RETURNED);
    assert(!eax && !d2r_guest_stopped(&cpu));
    args[0] = D2R_CURRENT_PROCESS;
    assert(d2r_call_guest_ex(&cpu, term_thunk, args, 2, &eax) == D2R_GUEST_STOPPED);
    uint32_t code = 123;
    assert(d2r_guest_exit_code(s, &code) && !code);
    assert(d2r_guest_request_stop(&cpu, 999));
    assert(d2r_guest_exit_code(s, &code) && !code);
    retire(&cpu, s);
    /* Shared session publishes one of the racing codes atomically; a second
     * independent session and an unbound CPU stay runnable. */
    s = fresh(&cpu, mem);
    d2r_cpu sibling, independent;
    d2r_cpu_init(&sibling, mem); d2r_cpu_bind_session(&sibling, s);
    d2r_guest_session *other = fresh(&independent, mem);
    d2r_reg_put(&cpu, D2R_REG_EAX, 4, 17);
    d2r_reg_put(&sibling, D2R_REG_EAX, 4, 23);
    pthread_t one, two;
    assert(!pthread_create(&one, NULL, race_stop, &cpu));
    assert(!pthread_create(&two, NULL, race_stop, &sibling));
    assert(!pthread_join(one, NULL) && !pthread_join(two, NULL));
    assert(d2r_guest_exit_code(s, &code) && (code == 17 || code == 23));
    assert(d2r_guest_stopped(&sibling) && !d2r_guest_stopped(&independent));
    d2r_cpu_bind_session(&sibling, NULL);
    retire(&cpu, s); retire(&independent, other);
    /* Uncertified old target and USER32 never execute; returning trap hook is
     * only an observation tool, not a supported capability-recovery policy. */
    s = fresh(&cpu, mem);
    d2r_dispatch(&cpu, 0x9300, 0);
    d2r_dispatch(&cpu, unsafe_thunk, 0);
    assert(capability_traps == 2 && !forbidden);
    retire(&cpu, s);
    /* Replacing an audited shim through ordinary registration clears its
     * cached capability, and stale ABI certificates cannot create a session. */
    s = fresh(&cpu, mem);
    assert(!d2r_register_shim("KERNEL32.dll", "Stop", unsafe_shim, 0, D2R_CONV_CDECL));
    d2r_dispatch(&cpu, stop_thunk, 0);
    assert(capability_traps == 3 && !forbidden);
    retire(&cpu, s);
    d2r_guest_certificate stale = {old_target, D2R_COOPERATIVE_ABI + 1};
    const d2r_guest_certificate *stale_list[] = {&stale};
    assert(!d2r_guest_session_create(stale_list, 1));
    /* Actual selected direct CALL refuses a callee missing from the session
     * allowlist, even though it bypasses dispatch's address lookup. */
    const d2r_guest_certificate *caller_only[] = {&d2r_coop_f_00001000};
    s = d2r_guest_session_create(caller_only, 1);
    assert(s);
    d2r_cpu_init(&cpu, mem); d2r_cpu_bind_session(&cpu, s);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, 0x8000);
    postcalls = 0;
    f_00001000(&cpu);
    assert(capability_traps == 4 && !postcalls);
    assert(!d2r_reg_get(&cpu, D2R_REG_EBX, 4));
    retire(&cpu, s);
    /* Legacy returning exit hook still diagnoses, and unrelated legacy exit
     * must not suppress a normal malformed RET sentinel diagnostic. */
    d2r_cpu_init(&cpu, mem);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, 0x8000);
    d2r_kernel32_process_set_exit_hook(exit_hook, NULL);
    code = 37;
    assert(d2r_call_guest_ex(&cpu, exit_thunk, &code, 1, &eax) == D2R_GUEST_RETURNED);
    assert(exit_traps == 1 && hook_calls == 1);
    assert(d2r_kernel32_process_exit_requested(&code) && code == 37);
    signal_exit = 0;
    (void)d2r_call_guest(&cpu, 0x9200, NULL, 0);
    assert(imbalance_traps == 1 && d2r_reg_get(&cpu, D2R_REG_ESP, 4) == 0x8000);
    s = fresh(&cpu, mem);
    signal_exit = 1;
    assert(d2r_call_guest_ex(&cpu, 0x9200, NULL, 0, &eax) == D2R_GUEST_STOPPED);
    assert(imbalance_traps == 1 && d2r_reg_get(&cpu, D2R_REG_ESP, 4) == 0x8000);
    retire(&cpu, s);
    d2r_kernel32_process_reset();
    d2r_dispatch_shutdown();
    assert(!d2r_pe_destroy(img));
    assert(!d2r_mem_destroy(mem));
    puts("PASS: 12 generated controls + 12 zero-continuation stops; read/arithmetic/flags/call canaries; alt/fallthrough; CRT guards; IAT stdcall/cdecl; first-code/session isolation; capability rejection; legacy/sentinel diagnostics");
    return 0;
}

'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-snapshot", type=Path)
    args = parser.parse_args()
    if args.check_snapshot:
        return check_snapshot(args.check_snapshot.resolve())
    parent = ROOT / "build/w38-exit-propagation"
    parent.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix="frozen-", dir=parent))
    inputs = SOURCES + [SELF, "tools/recomp/pcodelift.py", "runtime/src/dispatch_test.c", "tests/claude_wave4/kernel32_process_test.c"]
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
    fixture = (run / "runtime/src/dispatch_test.c").read_text()
    fixture = fixture[fixture.index("#define BASE "):fixture.index("/* ---- shims")]
    fixture = fixture.replace('"GetTickCount", 13', '"ExitProcess", 12')
    fixture = fixture.replace('"MulDiv", 7', '"Stop", 5')
    fixture = fixture.replace('RDATA + 0x1A0};', 'RDATA + 0x1C0};')
    fixture = fixture.replace('r + 0x1A2, "Sleep", 6', 'r + 0x1C2, "TerminateProcess", 17')
    (run / "fixture.h").write_text(fixture)
    code, cases, targets, certificates = generate(pl)
    (run / "generated.c").write_text(code)
    (run / "probe.c").write_text(HARNESS.replace("@CASES@", cases)
                                .replace("@TARGETS@", targets)
                                .replace("@CERTIFICATES@", certificates))
    commands = []
    for compiler in ("gcc", "clang"):
        if not shutil.which(compiler):
            raise RuntimeError(f"required compiler unavailable: {compiler}")
        command = ["nice", "-n", "10", compiler, "-std=c11", "-O1", "-Wall",
                   "-Wextra", "-Werror", "-fno-strict-aliasing", "-Iruntime/include",
                   "probe.c", *SOURCES, "-pthread", "-lm",
                    "-o", f"probe-{compiler}"]
        commands.append(shlex.join(command))
        (run / "commands.txt").write_text("\n".join(commands) + "\n")
        print("COMPILE", shlex.join(command), flush=True)
        subprocess.run(command, cwd=run, check=True, timeout=120)
        result = subprocess.run([f"./probe-{compiler}"], cwd=run, check=False,
                                timeout=20, capture_output=True, text=True)
        (run / f"{compiler}.log").write_text(result.stdout + result.stderr)
        print(compiler + ":\n" + result.stdout + result.stderr, end="", flush=True)
        result.check_returncode()
        for label, source, closure in (
            ("legacy-dispatch", "runtime/src/dispatch_test.c",
             ["runtime/src/dispatch.c", "runtime/src/address_space.c"]),
            ("legacy-process", "tests/claude_wave4/kernel32_process_test.c", SOURCES),
        ):
            command = ["nice", "-n", "10", compiler, "-std=c11", "-O1", "-Wall",
                       "-Wextra", "-Werror", "-Iruntime/include", source, *closure,
                       "-pthread", "-lm", "-o", f"{label}-{compiler}"]
            commands.append(shlex.join(command))
            (run / "commands.txt").write_text("\n".join(commands) + "\n")
            subprocess.run(command, cwd=run, check=True, timeout=120)
            result = subprocess.run([f"./{label}-{compiler}"], cwd=run,
                capture_output=True, text=True, timeout=30)
            (run / f"{label}-{compiler}.log").write_text(result.stdout + result.stderr)
            print(f"{compiler} {label}: " + result.stdout + result.stderr, end="", flush=True)
            result.check_returncode()
    artifacts = ["generated.c", "probe.c", "fixture.h", "commands.txt"]
    artifacts += [p.name for p in sorted(run.glob("*.log"))]
    (run / "evidence.json").write_text(json.dumps(
        {p: digest(run / p) for p in artifacts}, indent=2) + "\n")
    return check_snapshot(run)


if __name__ == "__main__":
    raise SystemExit(main())
